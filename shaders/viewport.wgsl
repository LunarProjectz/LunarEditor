struct Presentation {
    origin: vec2<f32>,
    size: vec2<f32>,
    tile: f32,
    channels: u32,
    checkerboard: u32,
    padding: u32,
};

@group(0) @binding(0) var<uniform> view: Presentation;
@group(0) @binding(1) var frame_sampler: sampler;
@group(0) @binding(2) var frame_texture: texture_2d<f32>;

@vertex
fn vs_main(@builtin(vertex_index) index: u32) -> @builtin(position) vec4<f32> {
    let positions = array<vec2<f32>, 3>(
        vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));
    return vec4<f32>(positions[index], 0.0, 1.0);
}

@fragment
fn fs_main(@builtin(position) position: vec4<f32>) -> @location(0) vec4<f32> {
    let local = position.xy - view.origin;
    let uv = local / view.size;
    let outside = vec4<f32>(0.055, 0.058, 0.07, 1.0);
    if (any(uv < vec2<f32>(0.0)) || any(uv >= vec2<f32>(1.0))) {
        return outside;
    }
    let frame = textureSampleLevel(frame_texture, frame_sampler, uv, 0.0);
    let rgb_channels = view.channels & 7u;
    if (rgb_channels == 0u && (view.channels & 8u) != 0u) {
        return vec4<f32>(vec3<f32>(frame.a), 1.0);
    }
    let enabled = vec3<bool>(
        (rgb_channels & 1u) != 0u, (rgb_channels & 2u) != 0u, (rgb_channels & 4u) != 0u);
    let rgb = select(vec3<f32>(0.0), frame.rgb, enabled);
    let tile = vec2<i32>(floor(local / view.tile));
    let gray = select(0.115, 0.18, view.checkerboard != 0u && ((tile.x + tile.y) & 1) == 1);
    let sample_alpha = select(1.0, frame.a, (view.channels & 8u) != 0u);
    return vec4<f32>(mix(vec3<f32>(gray), rgb, sample_alpha), 1.0);
}
