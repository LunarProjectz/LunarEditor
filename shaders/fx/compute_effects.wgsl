struct ComputeUniforms {
    width: u32,
    height: u32,
    stage: u32,
    _pad: u32,
    values: array<vec4<f32>, 8>,
};

@group(0) @binding(0) var input_texture: texture_2d<f32>;
@group(0) @binding(1) var input_sampler: sampler;
@group(0) @binding(2) var secondary_texture: texture_2d<f32>;
@group(0) @binding(3) var output_texture: texture_storage_2d<rgba16float, write>;
@group(1) @binding(0) var<uniform> uniforms: ComputeUniforms;

fn sample_input(uv: vec2<f32>) -> vec4<f32> {
    return textureSampleLevel(input_texture, input_sampler, uv, 0.0);
}

fn sample_secondary(uv: vec2<f32>) -> vec4<f32> {
    return textureSampleLevel(secondary_texture, input_sampler, uv, 0.0);
}

fn uv_for(id: vec3<u32>) -> vec2<f32> {
    return (vec2<f32>(f32(id.x), f32(id.y)) + vec2<f32>(0.5))
        / vec2<f32>(f32(uniforms.width), f32(uniforms.height));
}

fn wrap_uv(uv: vec2<f32>, mode_x: u32, mode_y: u32) -> vec2<f32> {
    var result = uv;
    if (mode_x == 0u) {
        result.x = clamp(result.x, 0.0, 1.0);
    } else if (mode_x == 1u) {
        result.x = fract(result.x);
    } else {
        result.x = 1.0 - abs(fract(result.x * 0.5) * 2.0 - 1.0);
    }
    if (mode_y == 0u) {
        result.y = clamp(result.y, 0.0, 1.0);
    } else if (mode_y == 1u) {
        result.y = fract(result.y);
    } else {
        result.y = 1.0 - abs(fract(result.y * 0.5) * 2.0 - 1.0);
    }
    return result;
}

fn luma(color: vec3<f32>) -> f32 {
    return dot(color, vec3<f32>(0.2126, 0.7152, 0.0722));
}

fn sobel(uv: vec2<f32>) -> f32 {
    let texel = vec2<f32>(1.0 / f32(uniforms.width), 1.0 / f32(uniforms.height));
    let tl = luma(sample_input(uv + texel * vec2<f32>(-1.0, -1.0)).rgb);
    let tc = luma(sample_input(uv + texel * vec2<f32>(0.0, -1.0)).rgb);
    let tr = luma(sample_input(uv + texel * vec2<f32>(1.0, -1.0)).rgb);
    let ml = luma(sample_input(uv + texel * vec2<f32>(-1.0, 0.0)).rgb);
    let mr = luma(sample_input(uv + texel * vec2<f32>(1.0, 0.0)).rgb);
    let bl = luma(sample_input(uv + texel * vec2<f32>(-1.0, 1.0)).rgb);
    let bc = luma(sample_input(uv + texel * vec2<f32>(0.0, 1.0)).rgb);
    let br = luma(sample_input(uv + texel * vec2<f32>(1.0, 1.0)).rgb);
    let gx = -tl - 2.0 * ml - bl + tr + 2.0 * mr + br;
    let gy = -tl - 2.0 * tc - tr + bl + 2.0 * bc + br;
    return clamp(sqrt(gx * gx + gy * gy), 0.0, 1.0);
}

fn hash2(point: vec2<f32>) -> f32 {
    return fract(sin(dot(point, vec2<f32>(127.1, 311.7))) * 43758.5453);
}

fn value_noise(point: vec2<f32>) -> f32 {
    let cell = floor(point);
    let fraction = fract(point);
    let smooth_fraction = fraction * fraction * (3.0 - 2.0 * fraction);
    let a = hash2(cell);
    let b = hash2(cell + vec2<f32>(1.0, 0.0));
    let c = hash2(cell + vec2<f32>(0.0, 1.0));
    let d = hash2(cell + vec2<f32>(1.0, 1.0));
    return mix(mix(a, b, smooth_fraction.x), mix(c, d, smooth_fraction.x), smooth_fraction.y);
}

fn fbm(point: vec2<f32>, octaves: f32) -> f32 {
    var value = 0.0;
    var amplitude = 0.5;
    var frequency = 1.0;
    var total = 0.0;
    let count = u32(clamp(octaves, 1.0, 6.0));
    for (var octave = 0u; octave < count; octave += 1u) {
        value += value_noise(point * frequency) * amplitude;
        total += amplitude;
        amplitude *= 0.5;
        frequency *= 2.0;
    }
    return select(0.0, value / max(total, 1.0e-6), total > 0.0);
}

fn average_blur(uv: vec2<f32>, radius: f32, horizontal: bool) -> vec4<f32> {
    let texel = vec2<f32>(1.0 / f32(uniforms.width), 1.0 / f32(uniforms.height));
    let direction = select(
        vec2<f32>(0.0, texel.y * radius),
        vec2<f32>(texel.x * radius, 0.0),
        horizontal);
    var sum = vec4<f32>(0.0);
    for (var index = 0; index < 9; index += 1) {
        let offset = (f32(index) - 4.0) / 4.0;
        sum += sample_input(uv + direction * offset);
    }
    return sum / 9.0;
}

@compute @workgroup_size(8, 8)
fn deep_glow_main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= uniforms.width || id.y >= uniforms.height) {
        return;
    }
    let uv = uv_for(id);
    let threshold = uniforms.values[0].x;
    let radius = uniforms.values[0].y;
    let intensity = uniforms.values[0].z;
    let tint = vec3<f32>(uniforms.values[1].x, uniforms.values[1].y, uniforms.values[1].z);

    var result = vec4<f32>(0.0);
    if (uniforms.stage == 0u) {
        let source = sample_input(uv);
        let alpha = clamp(source.a, 0.0, 1.0);
        let color = select(
            vec3<f32>(0.0),
            source.rgb / max(alpha, 1.0e-6),
            alpha > 1.0e-6);
        let bright = max(color - vec3<f32>(threshold), vec3<f32>(0.0));
        result = vec4<f32>(bright * alpha, alpha);
    } else if (uniforms.stage == 1u) {
        result = average_blur(uv, radius, true);
    } else if (uniforms.stage == 2u) {
        result = average_blur(uv, radius, false);
    } else {
        let original = sample_input(uv);
        let glow = sample_secondary(uv);
        result = original + vec4<f32>(glow.rgb * tint * intensity, 0.0);
    }
    textureStore(output_texture, id.xy, result);
}

@compute @workgroup_size(8, 8)
fn unsharp_mask_main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= uniforms.width || id.y >= uniforms.height) {
        return;
    }
    let uv = uv_for(id);
    let radius = uniforms.values[0].x;
    let amount = uniforms.values[0].y / 100.0;
    let threshold = uniforms.values[0].z;

    var result = vec4<f32>(0.0);
    if (uniforms.stage == 0u) {
        result = average_blur(uv, radius, true);
    } else if (uniforms.stage == 1u) {
        result = average_blur(uv, radius, false);
    } else {
        let original = sample_input(uv);
        let blurred = sample_secondary(uv);
        let difference = original.rgb - blurred.rgb;
        let gate = step(threshold, length(difference));
        result = original + vec4<f32>(difference * amount * gate, 0.0);
    }
    textureStore(output_texture, id.xy, result);
}

@compute @workgroup_size(8, 8)
fn blur_mocurves_main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= uniforms.width || id.y >= uniforms.height) {
        return;
    }
    let uv = uv_for(id);
    let amount = uniforms.values[0].x;
    let angle = radians(uniforms.values[0].y);
    let sample_count = u32(clamp(uniforms.values[0].z, 1.0, 32.0));
    let wrap_x = u32(uniforms.values[1].x);
    let wrap_y = u32(uniforms.values[1].y);
    let texel = vec2<f32>(1.0 / f32(uniforms.width), 1.0 / f32(uniforms.height));
    let direction = vec2<f32>(cos(angle), sin(angle)) * amount * texel;
    var sum = vec4<f32>(0.0);
    for (var index = 0u; index < sample_count; index += 1u) {
        let position = select(
            0.0,
            f32(index) / f32(sample_count - 1u) - 0.5,
            sample_count > 1u);
        sum += sample_input(wrap_uv(uv + direction * position, wrap_x, wrap_y));
    }
    textureStore(output_texture, id.xy, sum / f32(sample_count));
}

@compute @workgroup_size(8, 8)
fn edge_rays_main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= uniforms.width || id.y >= uniforms.height) {
        return;
    }
    let uv = uv_for(id);
    let intensity = uniforms.values[0].x / 100.0;
    let ray_length = uniforms.values[0].y;
    let sample_count = u32(clamp(uniforms.values[0].z, 1.0, 32.0));
    let tint = vec3<f32>(uniforms.values[1].x, uniforms.values[1].y, uniforms.values[1].z);
    let center = vec2<f32>(uniforms.values[2].x, uniforms.values[2].y);
    let texel = vec2<f32>(1.0 / f32(uniforms.width), 1.0 / f32(uniforms.height));
    let direction = normalize(uv - center + vec2<f32>(1.0e-6));
    var rays = vec3<f32>(0.0);
    for (var index = 0u; index < sample_count; index += 1u) {
        let distance = ray_length * (f32(index) / f32(sample_count));
        let sample_position = uv + direction * distance * texel;
        let edge = sobel(sample_position);
        rays += sample_input(sample_position).rgb * edge;
    }
    let source = sample_input(uv);
    let result = source + vec4<f32>(rays * tint * intensity / f32(sample_count), 0.0);
    textureStore(output_texture, id.xy, result);
}

@compute @workgroup_size(8, 8)
fn turbulent_displace_main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= uniforms.width || id.y >= uniforms.height) {
        return;
    }
    let uv = uv_for(id);
    let amount = uniforms.values[0].x;
    let size = max(uniforms.values[0].y, 1.0);
    let complexity = uniforms.values[0].z;
    let evolution = uniforms.values[1].x;
    let seed = uniforms.values[1].y;
    let texel = vec2<f32>(1.0 / f32(uniforms.width), 1.0 / f32(uniforms.height));
    let point = uv * size + vec2<f32>(evolution + seed);
    let noise_x = fbm(point, complexity);
    let noise_y = fbm(point + vec2<f32>(37.17, 91.31), complexity);
    let offset = (vec2<f32>(noise_x, noise_y) - vec2<f32>(0.5))
        * amount * texel;
    let result = sample_input(clamp(uv + offset, vec2<f32>(0.0), vec2<f32>(1.0)));
    textureStore(output_texture, id.xy, result);
}

@compute @workgroup_size(8, 8)
fn ripple_dissolve_main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= uniforms.width || id.y >= uniforms.height) {
        return;
    }
    let uv = uv_for(id);
    let amplitude = uniforms.values[0].x;
    let frequency = uniforms.values[0].y;
    let phase = uniforms.values[0].z;
    let center = vec2<f32>(uniforms.values[1].x, uniforms.values[1].y);
    let dissolve = clamp(uniforms.values[1].z, 0.0, 1.0);
    let texel = vec2<f32>(1.0 / f32(uniforms.width), 1.0 / f32(uniforms.height));
    let delta = uv - center;
    let distance = length(delta);
    let direction = delta / max(distance, 1.0e-6);
    let wave = sin(distance * frequency + phase) * amplitude;
    let result = sample_input(clamp(uv + direction * wave * texel, vec2<f32>(0.0), vec2<f32>(1.0)));
    textureStore(output_texture, id.xy, vec4<f32>(result.rgb * (1.0 - dissolve), result.a * (1.0 - dissolve)));
}
