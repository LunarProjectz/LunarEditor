struct BlendUniforms {
    blend_mode: u32,
    matte_mode: u32,
    opacity: f32,
    matte_opacity: f32,
};

@group(0) @binding(0) var<uniform> uniforms: BlendUniforms;
@group(0) @binding(1) var input_sampler: sampler;
@group(0) @binding(2) var backdrop_texture: texture_2d<f32>;
@group(0) @binding(3) var layer_texture: texture_2d<f32>;
@group(0) @binding(4) var matte_texture: texture_2d<f32>;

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

fn soft_light_d(x: f32) -> f32 {
    if (x <= 0.25) {
        return ((16.0 * x - 12.0) * x + 4.0) * x;
    }
    return sqrt(max(x, 0.0));
}

fn blend_color(mode: u32, backdrop: vec3<f32>, layer: vec3<f32>) -> vec3<f32> {
    let cb = saturate3(backdrop);
    let cs = saturate3(layer);

    switch (mode) {
    case 0u: { // Normal
        return cs;
    }
    case 2u: { // Multiply
        return cb * cs;
    }
    case 3u: { // Screen
        return cb + cs - cb * cs;
    }
    case 4u: { // Overlay
        var result: vec3<f32>;
        for (var channel = 0u; channel < 3u; channel += 1u) {
            let b = cb[channel];
            let s = cs[channel];
            if (b <= 0.5) {
                result[channel] = 2.0 * b * s;
            } else {
                result[channel] = 1.0 - 2.0 * (1.0 - b) * (1.0 - s);
            }
        }
        return result;
    }
    case 5u: { // SoftLight
        var result: vec3<f32>;
        for (var channel = 0u; channel < 3u; channel += 1u) {
            let b = cb[channel];
            let s = cs[channel];
            if (s <= 0.5) {
                result[channel] = b - (1.0 - 2.0 * s) * b * (1.0 - b);
            } else {
                result[channel] = b + (2.0 * s - 1.0) * (soft_light_d(b) - b);
            }
        }
        return result;
    }
    case 6u: { // HardLight
        var result: vec3<f32>;
        for (var channel = 0u; channel < 3u; channel += 1u) {
            let b = cb[channel];
            let s = cs[channel];
            if (s <= 0.5) {
                result[channel] = 2.0 * b * s;
            } else {
                result[channel] = 1.0 - 2.0 * (1.0 - b) * (1.0 - s);
            }
        }
        return result;
    }
    case 7u: { // Difference
        return abs(cb - cs);
    }
    case 8u: { // Exclusion
        return cb + cs - 2.0 * cb * cs;
    }
    case 9u: { // ColorDodge
        var result: vec3<f32>;
        for (var channel = 0u; channel < 3u; channel += 1u) {
            let b = cb[channel];
            let s = cs[channel];
            if (b <= 0.0) {
                result[channel] = 0.0;
            } else if (s >= 1.0) {
                result[channel] = 1.0;
            } else {
                result[channel] = min(1.0, b / (1.0 - s));
            }
        }
        return result;
    }
    case 10u: { // LinearDodge
        return cb + cs;
    }
    case 11u: { // Darken
        return min(cb, cs);
    }
    case 12u: { // Lighten
        return max(cb, cs);
    }
    default: {
        return cs;
    }
    }
}

fn matte_factor(mode: u32, matte: vec4<f32>) -> f32 {
    switch (mode) {
    case 1u: { // Alpha
        return clamp(matte.a, 0.0, 1.0);
    }
    case 2u: { // AlphaInverted
        return 1.0 - clamp(matte.a, 0.0, 1.0);
    }
    case 3u: { // Luma
        let luma = dot(matte.rgb, vec3<f32>(0.2126, 0.7152, 0.0722));
        return clamp(luma, 0.0, 1.0);
    }
    case 4u: { // LumaInverted
        let luma = dot(matte.rgb, vec3<f32>(0.2126, 0.7152, 0.0722));
        return 1.0 - clamp(luma, 0.0, 1.0);
    }
    default: {
        return 1.0;
    }
    }
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4<f32> {
    let backdrop = textureSampleLevel(backdrop_texture, input_sampler, in.uv, 0.0);
    var source = textureSampleLevel(layer_texture, input_sampler, in.uv, 0.0);
    let matte = textureSampleLevel(matte_texture, input_sampler, in.uv, 0.0);

    let raw_matte = matte_factor(uniforms.matte_mode, matte);
    let matte_strength = (1.0 - uniforms.matte_opacity)
        + uniforms.matte_opacity * raw_matte;
    let layer_factor = uniforms.opacity * matte_strength;
    let layer_alpha = clamp(source.a * layer_factor, 0.0, 1.0);
    source = vec4<f32>(source.rgb * layer_factor, layer_alpha);

    let backdrop_alpha = clamp(backdrop.a, 0.0, 1.0);
    let source_alpha = layer_alpha;
    let backdrop_color = select(
        vec3<f32>(0.0),
        backdrop.rgb / max(backdrop_alpha, 1.0e-6),
        backdrop_alpha > 1.0e-6);
    let source_color = select(
        vec3<f32>(0.0),
        source.rgb / max(source_alpha, 1.0e-6),
        source_alpha > 1.0e-6);

    if (uniforms.blend_mode == 1u) { // Add: plus-lighter emission
        return vec4<f32>(backdrop.rgb + source.rgb, min(1.0, backdrop_alpha + source_alpha));
    }
    if (uniforms.blend_mode == 13u) { // SilhouetteAlpha
        let silhouette = select(0.0, 1.0, source_alpha >= 0.5);
        let output_alpha = silhouette + backdrop_alpha * (1.0 - silhouette);
        let output_rgb = source_color * silhouette
            + backdrop.rgb * (1.0 - silhouette);
        return vec4<f32>(output_rgb, output_alpha);
    }
    if (uniforms.blend_mode == 14u) { // StencilAlpha
        return vec4<f32>(backdrop.rgb * source_alpha, backdrop_alpha * source_alpha);
    }

    let blended = blend_color(uniforms.blend_mode, backdrop_color, source_color);
    let effective_source = (1.0 - backdrop_alpha) * source_color + backdrop_alpha * blended;
    let output_alpha = source_alpha + backdrop_alpha * (1.0 - source_alpha);
    let output_rgb = source_alpha * effective_source
        + backdrop_alpha * (1.0 - source_alpha) * backdrop_color;
    return vec4<f32>(output_rgb, output_alpha);
}
