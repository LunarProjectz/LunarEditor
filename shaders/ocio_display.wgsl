struct DisplayUniforms {
    _pad: vec4<f32>,
};

@group(0) @binding(0) var<uniform> uniforms: DisplayUniforms;
@group(0) @binding(1) var source_sampler: sampler;
@group(0) @binding(2) var source_texture: texture_2d<f32>;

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

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4<f32> {
    let source = textureSampleLevel(source_texture, source_sampler, in.uv, 0.0);
    let alpha = clamp(source.a, 0.0, 1.0);
    let straight = select(
        vec3<f32>(0.0),
        source.rgb / max(alpha, 1.0e-6),
        alpha > 1.0e-6);

    // ACEScg (AP1) -> XYZ -> Bradford CAT (ACES white -> D65) -> linear Rec.709.
    let linear_srgb = vec3<f32>(
        dot(vec3<f32>(1.7050509927, -0.6217921207, -0.0832588720), straight),
        dot(vec3<f32>(-0.1302564175, 1.1408047366, -0.0105483191), straight),
        dot(vec3<f32>(-0.0240033568, -0.1289689761, 1.1529723329), straight));

    let nonneg = max(linear_srgb, vec3<f32>(0.0));
    let encoded = select(
        12.92 * nonneg,
        1.055 * pow(nonneg, vec3<f32>(1.0 / 2.4)) - 0.055,
        nonneg > vec3<f32>(0.0031308));
    return vec4<f32>(clamp(encoded, vec3<f32>(0.0), vec3<f32>(1.0)), alpha);
}
