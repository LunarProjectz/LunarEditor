#pragma once

#include "lunar/core/project.hpp"
#include "lunar/gpu/render_graph.hpp"

#include <array>
#include <string>
#include <vector>

namespace lunar::golden {

inline constexpr int kPatternSize = 16;

struct ComputeScene {
    std::string name;
    std::string match_name;
    std::vector<PropValue> parameters;
};

inline const std::array<ComputeScene, 11> kActiveComputeScenes{{
    {"deep-glow", "fx.deep_glow", {make_number(0.25), make_number(4), make_number(1),
        make_vec3({1.0, 0.5, 0.25})}},
    {"blur-mocurves", "fx.blur_mocurves", {make_number(12), make_number(0), make_number(3),
        make_number(1), make_number(0)}},
    {"edge-rays", "fx.edge_rays", {make_number(75), make_number(4), make_number(3),
        make_vec3({0.5, 1.0, 0.25}), make_number(0.1875), make_number(0.6875)}},
    {"unsharp-mask", "fx.unsharp_mask", {make_number(4), make_number(75), make_number(0.125)}},
    {"turbulent-displace", "fx.uv_displace", {make_number(7), make_number(2), make_number(2),
        make_number(0), make_number(0)}},
    {"ripple-dissolve", "fx.ripple_dissolve", {make_number(3.25), make_number(9),
        make_number(0.25), make_number(0.375), make_number(0.5), make_number(0.375)}},
    {"drop-shadow", "fx.drop_shadow", {make_number(4), make_number(0), make_number(4),
        make_vec3({0.25, 0.5, 0.75}), make_number(75)}},
    {"bevel-alpha", "fx.bevel_alpha", {make_number(3), make_number(75), make_number(0),
        make_vec3({0.25, 0.5, 1.0})}},
    {"led", "fx.stylize_led", {make_number(5), make_number(75), make_number(25),
        make_vec3({0.5, 1.0, 0.75}), make_number(1)}},
    {"jpeg", "fx.stylize_jpeg", {make_number(75), make_number(5), make_number(2), make_number(20)}},
    {"folded", "fx.stylize_folded", {make_number(3), make_number(80), make_number(35),
        make_vec3({0.5, 0.25, 0.75}), make_number(0)}},
}};

inline gpu::RenderGraph active_compute_graph(const ComputeScene& scene) {
    ProjectState project;
    CompState comp;
    comp.width = kPatternSize;
    comp.height = kPatternSize;
    comp.duration = 1000;
    comp.background_color = glm::dvec4(0.0);

    // Render asymmetric rectangles with sharp pixel-aligned edges. The CPU
    // oracle constructs the raster directly in generate_fixtures.py.
    const auto add_patch = [&](int x, int y, int width, int height, glm::dvec4 color) {
        Asset asset;
        asset.kind = AssetKind::Solid;
        asset.width = kPatternSize;
        asset.height = kPatternSize;
        asset.color = color;
        project.assets.push_back(asset);

        LayerState patch;
        patch.kind = LayerKind::Solid;
        patch.source_id = asset.id;
        patch.out_point = comp.duration;
        patch.transform.position = make_animated_property("position", make_vec3({x, y, 0}));
        patch.transform.scale = make_animated_property("scale",
            make_vec3({100.0 * width / kPatternSize, 100.0 * height / kPatternSize, 100.0}));
        comp.layers.push_back(patch);
    };

    LayerState adjustment;
    adjustment.kind = LayerKind::Adjustment;
    adjustment.out_point = comp.duration;
    EffectInstance effect;
    effect.match_name = scene.match_name;
    for (const PropValue& value : scene.parameters) {
        effect.parameters.push_back(make_animated_property("param", value));
    }
    adjustment.effects.push_back(effect);
    comp.layers.push_back(adjustment);
    add_patch(2, 3, 5, 7, {0.75, 0.375, 0.125, 1.0});
    add_patch(9, 5, 5, 8, {0.25, 0.875, 0.5, 0.5});
    add_patch(5, 11, 3, 3, {1.25, 0.125, 0.75, 0.75});

    gpu::RenderConfig config;
    config.width = kPatternSize;
    config.height = kPatternSize;
    config.precision = gpu::Precision::Half;
    config.include_display_transform = false;
    return gpu::compile_render_graph(comp, 0, config, gpu::RenderContext{&project, nullptr});
}

inline std::string active_compute_fixture(const ComputeScene& scene) {
    return "active_" + scene.name + "_16.rgba";
}

} // namespace lunar::golden
