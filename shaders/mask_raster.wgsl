struct MaskUniforms {
    resolution: vec2<f32>,
    mask_count: u32,
    subdivisions: u32,
};

struct GpuMask {
    segment_offset: u32,
    segment_count: u32,
    flags: u32,
    _pad0: u32,
    feather: f32,
    expansion: f32,
    opacity: f32,
    _pad1: f32,
    bbox_min: vec2<f32>,
    bbox_max: vec2<f32>,
    _pad2: vec2<f32>,
    _pad3: vec2<f32>,
};

struct GpuSegment {
    p0: vec2<f32>,
    p1: vec2<f32>,
    p2: vec2<f32>,
    p3: vec2<f32>,
};

@group(0) @binding(0) var<uniform> uniforms: MaskUniforms;
@group(0) @binding(1) var<storage, read> masks: array<GpuMask>;
@group(0) @binding(2) var<storage, read> segments: array<GpuSegment>;
@group(0) @binding(3) var source_sampler: sampler;
@group(0) @binding(4) var source_texture: texture_2d<f32>;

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

fn cubic_point(segment: GpuSegment, t: f32) -> vec2<f32> {
    let mt = 1.0 - t;
    return mt * mt * mt * segment.p0
        + 3.0 * mt * mt * t * segment.p1
        + 3.0 * mt * t * t * segment.p2
        + t * t * t * segment.p3;
}

fn distance_to_segment(p: vec2<f32>, a: vec2<f32>, b: vec2<f32>) -> f32 {
    let ab = b - a;
    let denominator = max(dot(ab, ab), 1.0e-12);
    let t = clamp(dot(p - a, ab) / denominator, 0.0, 1.0);
    return length(p - (a + ab * t));
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4<f32> {
    let source = textureSampleLevel(source_texture, source_sampler, in.uv, 0.0);
    if (uniforms.mask_count == 0u) {
        return source;
    }

    let p = in.uv * uniforms.resolution;
    var combined = 0.0;

    for (var mask_index = 0u; mask_index < uniforms.mask_count; mask_index += 1u) {
        let mask = masks[mask_index];
        let inverted = (mask.flags & 2u) != 0u;
        var coverage = 0.0;

        if (p.x >= mask.bbox_min.x && p.x <= mask.bbox_max.x
            && p.y >= mask.bbox_min.y && p.y <= mask.bbox_max.y) {
            var winding = 0;
            var minimum_distance = 1.0e20;

            for (var segment_index = 0u; segment_index < mask.segment_count; segment_index += 1u) {
                let segment = segments[mask.segment_offset + segment_index];
                var previous = segment.p0;
                for (var step = 1u; step <= uniforms.subdivisions; step += 1u) {
                    let current = cubic_point(segment, f32(step) / f32(uniforms.subdivisions));
                    if ((previous.y <= p.y && current.y > p.y)
                        || (current.y <= p.y && previous.y > p.y)) {
                        let x_intersection = previous.x
                            + (p.y - previous.y) * (current.x - previous.x)
                            / (current.y - previous.y);
                        if (p.x < x_intersection) {
                            winding += select(-1, 1, current.y > previous.y);
                        }
                    }
                    minimum_distance = min(
                        minimum_distance,
                        distance_to_segment(p, previous, current));
                    previous = current;
                }
            }

            let inside = winding != 0;
            let signed_distance = select(minimum_distance, -minimum_distance, inside);
            let adjusted = signed_distance - mask.expansion;
            let width = max(2.0 * max(mask.feather, 0.5), 1.0e-4);
            coverage = clamp(0.5 - adjusted / width, 0.0, 1.0);
        }

        if (inverted) {
            coverage = 1.0 - coverage;
        }
        coverage *= mask.opacity;

        if (mask_index == 0u) {
            combined = coverage;
        } else if (inverted) {
            combined = combined * coverage;
        } else {
            combined = combined + (1.0 - combined) * coverage;
        }
    }

    return vec4<f32>(source.rgb * combined, source.a * combined);
}
