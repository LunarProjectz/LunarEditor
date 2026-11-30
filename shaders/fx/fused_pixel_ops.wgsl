struct FusedUniforms {
    op_count: u32,
    has_transform: u32,
    width: f32,
    height: f32,
    inverse_transform: mat4x4<f32>,
    kinds: array<vec4<u32>, 8>,
    params: array<vec4<f32>, 256>,
    curve_lut: array<vec4<f32>, 2048>,
};

@group(0) @binding(0) var input_texture: texture_2d<f32>;
@group(0) @binding(1) var input_sampler: sampler;
@group(1) @binding(0) var<uniform> uniforms: FusedUniforms;

const KIND_TRANSFORM: u32 = 0u;
const KIND_BRIGHTNESS_CONTRAST: u32 = 1u;
const KIND_CURVES: u32 = 2u;
const KIND_HUE_SAT: u32 = 3u;
const KIND_CHANGE_COLOR: u32 = 4u;
const KIND_FILL: u32 = 5u;
const KIND_INVERT: u32 = 6u;
const KIND_TRITONE: u32 = 7u;
const KIND_MOTION_TILE: u32 = 8u;

struct VertexOutput {
    @builtin(position) position: vec4<f32>,
    @location(0) uv: vec2<f32>,
};

@vertex
fn vs_main(@builtin(vertex_index) vertex_index: u32) -> VertexOutput {
    var positions = array<vec2<f32>, 3>(
        vec2<f32>(-1.0, -1.0),
        vec2<f32>(3.0, -1.0),
        vec2<f32>(-1.0, 3.0));
    let p = positions[vertex_index];
    var out: VertexOutput;
    out.position = vec4<f32>(p, 0.0, 1.0);
    out.uv = vec2<f32>(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    return out;
}

fn saturate3(value: vec3<f32>) -> vec3<f32> {
    return clamp(value, vec3<f32>(0.0), vec3<f32>(1.0));
}

fn rgb_to_hsl(color: vec3<f32>) -> vec3<f32> {
    let maximum = max(max(color.r, color.g), color.b);
    let minimum = min(min(color.r, color.g), color.b);
    let lightness = (maximum + minimum) * 0.5;
    var hue = 0.0;
    var saturation = 0.0;

    if (maximum > minimum) {
        let delta = maximum - minimum;
        if (lightness < 0.5) {
            saturation = delta / (maximum + minimum);
        } else {
            saturation = delta / (2.0 - maximum - minimum);
        }
        if (maximum == color.r) {
            hue = (color.g - color.b) / delta + select(0.0, 6.0, color.g < color.b);
        } else if (maximum == color.g) {
            hue = (color.b - color.r) / delta + 2.0;
        } else {
            hue = (color.r - color.g) / delta + 4.0;
        }
        hue *= 60.0;
    }
    return vec3<f32>(hue, saturation, lightness);
}

fn hue_to_rgb(p: f32, q: f32, input_t: f32) -> f32 {
    var t = input_t;
    if (t < 0.0) {
        t += 1.0;
    }
    if (t > 1.0) {
        t -= 1.0;
    }
    if (t < 1.0 / 6.0) {
        return p + (q - p) * 6.0 * t;
    }
    if (t < 0.5) {
        return q;
    }
    if (t < 2.0 / 3.0) {
        return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
    }
    return p;
}

fn hsl_to_rgb(hsl: vec3<f32>) -> vec3<f32> {
    let hue = fract(hsl.x / 360.0);
    let saturation = clamp(hsl.y, 0.0, 1.0);
    let lightness = clamp(hsl.z, 0.0, 1.0);
    if (saturation <= 0.0) {
        return vec3<f32>(lightness);
    }
    let q = select(
        lightness * (1.0 + saturation),
        lightness + saturation - lightness * saturation,
        lightness < 0.5);
    let p = 2.0 * lightness - q;
    return vec3<f32>(
        hue_to_rgb(p, q, hue + 1.0 / 3.0),
        hue_to_rgb(p, q, hue),
        hue_to_rgb(p, q, hue - 1.0 / 3.0));
}

fn hue_weight(hue: f32, center: f32) -> f32 {
    let direct = abs(hue - center);
    let distance = min(direct, 360.0 - direct);
    return max(0.0, 1.0 - distance / 60.0);
}

fn curve_sample(value: f32, channel: u32, op_index: u32) -> f32 {
    let position = clamp(value, 0.0, 1.0) * 255.0;
    let lower = u32(floor(position));
    let upper = min(lower + 1u, 255u);
    let fraction = fract(position);
    let table = op_index * 256u;
    let a = uniforms.curve_lut[table + lower][channel];
    let b = uniforms.curve_lut[table + upper][channel];
    return mix(a, b, fraction);
}

fn mirror_uv(value: vec2<f32>) -> vec2<f32> {
    let folded = fract(value * 0.5);
    return vec2<f32>(
        1.0 - abs(folded.x * 2.0 - 1.0),
        1.0 - abs(folded.y * 2.0 - 1.0));
}

fn apply_motion_tile(uv: vec2<f32>, base: u32) -> vec2<f32> {
    let tile = vec2<f32>(
        100.0 / max(uniforms.params[base + 0u].x, 0.001),
        100.0 / max(uniforms.params[base + 1u].x, 0.001));
    let center = vec2<f32>(
        uniforms.params[base + 2u].x,
        uniforms.params[base + 3u].x);
    let phase = uniforms.params[base + 4u].x / 100.0;
    var result = (uv - center) * tile + center + phase;
    let edge_mode = u32(uniforms.params[base + 5u].x);
    if (edge_mode == 0u) {
        result = clamp(result, vec2<f32>(0.0), vec2<f32>(1.0));
    } else if (edge_mode == 1u) {
        result = fract(result);
    } else {
        result = mirror_uv(result);
    }
    return result;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4<f32> {
    var uv = in.uv;

    if (uniforms.has_transform != 0u) {
        let mapped = uniforms.inverse_transform * vec4<f32>(uv, 0.0, 1.0);
        if (abs(mapped.w) < 1.0e-8) {
            return vec4<f32>(0.0);
        }
        uv = mapped.xy / mapped.w;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
            return vec4<f32>(0.0);
        }
    }

    for (var index = 0u; index < uniforms.op_count; index += 1u) {
        if (uniforms.kinds[index].x == KIND_MOTION_TILE) {
            uv = apply_motion_tile(uv, index * 32u);
        }
    }

    var source = textureSampleLevel(input_texture, input_sampler, uv, 0.0);
    var alpha = clamp(source.a, 0.0, 1.0);
    var color = select(
        vec3<f32>(0.0),
        source.rgb / max(alpha, 1.0e-6),
        alpha > 1.0e-6);

    for (var index = 0u; index < uniforms.op_count; index += 1u) {
        let kind = uniforms.kinds[index].x;
        let base = index * 32u;
        if (kind == KIND_BRIGHTNESS_CONTRAST) {
            let brightness = uniforms.params[base + 0u].x / 100.0;
            let contrast = uniforms.params[base + 1u].x / 100.0;
            color = (color - vec3<f32>(0.5)) * (1.0 + contrast)
                + vec3<f32>(0.5) + vec3<f32>(brightness);
        } else if (kind == KIND_CURVES) {
            color = vec3<f32>(
                curve_sample(color.r, 0u, index),
                curve_sample(color.g, 1u, index),
                curve_sample(color.b, 2u, index));
            alpha = curve_sample(alpha, 3u, index);
        } else if (kind == KIND_HUE_SAT) {
            var hsl = rgb_to_hsl(color);
            let master_hue = uniforms.params[base + 0u].x;
            let master_saturation = uniforms.params[base + 1u].x / 100.0;
            let master_lightness = uniforms.params[base + 2u].x / 100.0;
            let colorize = uniforms.params[base + 3u].x;

            if (colorize > 0.5) {
                hsl = vec3<f32>(
                    uniforms.params[base + 4u].x,
                    uniforms.params[base + 5u].x / 100.0,
                    uniforms.params[base + 6u].x / 100.0);
            }

            hsl.x += master_hue;
            hsl.y += master_saturation;
            hsl.z += master_lightness;

            let centers = array<f32, 6>(0.0, 60.0, 120.0, 180.0, 240.0, 300.0);
            for (var range = 0u; range < 6u; range += 1u) {
                let weight = hue_weight(hsl.x, centers[range]);
                let range_base = base + 7u + range * 3u;
                hsl.x += uniforms.params[range_base + 0u].x * weight;
                hsl.y += uniforms.params[range_base + 1u].x / 100.0 * weight;
                hsl.z += uniforms.params[range_base + 2u].x / 100.0 * weight;
            }
            hsl.y = clamp(hsl.y, 0.0, 1.0);
            hsl.z = clamp(hsl.z, 0.0, 1.0);
            color = hsl_to_rgb(hsl);
        } else if (kind == KIND_CHANGE_COLOR) {
            let target_color = vec3<f32>(
                uniforms.params[base + 0u].x,
                uniforms.params[base + 1u].x,
                uniforms.params[base + 2u].x);
            let hue_shift = uniforms.params[base + 3u].x;
            let lightness_shift = uniforms.params[base + 4u].x / 100.0;
            let saturation_shift = uniforms.params[base + 5u].x / 100.0;
            let tolerance = max(uniforms.params[base + 6u].x / 100.0, 0.0);
            let softness = max(uniforms.params[base + 7u].x / 100.0, 1.0e-4);
            let target_hsl = rgb_to_hsl(target_color);
            var hsl = rgb_to_hsl(color);
            let direct = abs(hsl.x - target_hsl.x);
            let hue_distance = min(direct, 360.0 - direct) / 180.0;
            let distance = hue_distance
                + abs(hsl.y - target_hsl.y)
                + abs(hsl.z - target_hsl.z);
            let weight = 1.0 - smoothstep(tolerance, tolerance + softness, distance);
            hsl.x += hue_shift * weight;
            hsl.y = clamp(hsl.y + saturation_shift * weight, 0.0, 1.0);
            hsl.z = clamp(hsl.z + lightness_shift * weight, 0.0, 1.0);
            color = hsl_to_rgb(hsl);
        } else if (kind == KIND_FILL) {
            let fill = vec3<f32>(
                uniforms.params[base + 0u].x,
                uniforms.params[base + 1u].x,
                uniforms.params[base + 2u].x);
            let opacity = clamp(uniforms.params[base + 3u].x / 100.0, 0.0, 1.0);
            color = mix(color, fill, opacity);
        } else if (kind == KIND_INVERT) {
            let blend = clamp(uniforms.params[base + 3u].x / 100.0, 0.0, 1.0);
            color = vec3<f32>(
                mix(color.r, 1.0 - color.r, uniforms.params[base + 0u].x * blend),
                mix(color.g, 1.0 - color.g, uniforms.params[base + 1u].x * blend),
                mix(color.b, 1.0 - color.b, uniforms.params[base + 2u].x * blend));
        } else if (kind == KIND_TRITONE) {
            let shadows = vec3<f32>(
                uniforms.params[base + 0u].x,
                uniforms.params[base + 1u].x,
                uniforms.params[base + 2u].x);
            let midtones = vec3<f32>(
                uniforms.params[base + 3u].x,
                uniforms.params[base + 4u].x,
                uniforms.params[base + 5u].x);
            let highlights = vec3<f32>(
                uniforms.params[base + 6u].x,
                uniforms.params[base + 7u].x,
                uniforms.params[base + 8u].x);
            let blend = clamp(uniforms.params[base + 9u].x / 100.0, 0.0, 1.0);
            let luma = clamp(dot(color, vec3<f32>(0.2126, 0.7152, 0.0722)), 0.0, 1.0);
            let tone = select(
                mix(midtones, highlights, (luma - 0.5) * 2.0),
                mix(shadows, midtones, luma * 2.0),
                luma < 0.5);
            color = mix(color, tone, blend);
        }
    }

    color = max(color, vec3<f32>(0.0));
    return vec4<f32>(color * alpha, alpha);
}
