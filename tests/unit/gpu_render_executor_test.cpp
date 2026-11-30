#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "../golden/active_compute_scenes.hpp"

#include "lunar/gpu/device.hpp"
#include "lunar/gpu/render_executor.hpp"
#include "lunar/gpu/render_graph.hpp"
#include "lunar/gpu/texture_pool.hpp"

#include <glm/vec4.hpp>

#include <array>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <string>
#include <vector>

namespace {

using namespace lunar;
using namespace lunar::gpu;

struct GpuContext {
    std::unique_ptr<GpuDevice> device;
    std::unique_ptr<TexturePool> pool;
    std::unique_ptr<RenderExecutor> executor;
};

[[nodiscard]] std::unique_ptr<GpuContext> make_context() {
    auto context = std::make_unique<GpuContext>();
    try {
        context->device = GpuDevice::create_headless();
    } catch (const std::exception&) {
        const char* allow_skip = std::getenv("LUNAR_ALLOW_GPU_SKIP");
        if (allow_skip != nullptr && std::string_view(allow_skip) == "1") {
            return nullptr;
        }
        throw;
    }
    context->pool = std::make_unique<TexturePool>(
        context->device->device(),
        256ULL * 1024ULL * 1024ULL);
    context->executor = RenderExecutor::create(
        *context->device,
        *context->pool,
        std::filesystem::path(LUNAR_SHADER_DIR));
    return context;
}

[[nodiscard]] CompState make_comp(std::int32_t width, std::int32_t height, glm::dvec4 background) {
    CompState comp;
    comp.width = width;
    comp.height = height;
    comp.background_color = background;
    comp.duration = 1000;
    return comp;
}

[[nodiscard]] LayerState make_solid_layer(EntityId asset_id, std::string name = "solid") {
    LayerState layer;
    layer.name = std::move(name);
    layer.kind = LayerKind::Solid;
    layer.source_id = asset_id;
    layer.in_point = 0;
    layer.out_point = 1000;
    return layer;
}

[[nodiscard]] Asset make_solid_asset(
    std::int32_t width,
    std::int32_t height,
    glm::dvec4 color) {
    Asset asset;
    asset.kind = AssetKind::Solid;
    asset.width = width;
    asset.height = height;
    asset.color = color;
    return asset;
}

[[nodiscard]] RenderConfig linear_config(std::uint32_t width, std::uint32_t height) {
    RenderConfig config;
    config.width = width;
    config.height = height;
    config.precision = Precision::Half;
    config.include_display_transform = false;
    return config;
}

void add_fused_effect(
    LayerState& layer,
    std::string match_name,
    std::vector<PropValue> parameters) {
    EffectInstance effect;
    effect.match_name = std::move(match_name);
    effect.name = effect.match_name;
    for (PropValue& parameter : parameters) {
        effect.parameters.push_back(
            make_animated_property("param", std::move(parameter)));
    }
    layer.effects.push_back(std::move(effect));
}

void require_pixel(
    const RenderReadback& frame,
    std::uint32_t x,
    std::uint32_t y,
    const glm::vec4& expected,
    float tolerance = 0.003F) {
    REQUIRE(x < frame.width);
    REQUIRE(y < frame.height);
    CAPTURE(x, y);
    const glm::vec4& actual = frame.pixels[static_cast<std::size_t>(y) * frame.width + x];
    REQUIRE(actual.x == Catch::Approx(expected.x).margin(tolerance));
    REQUIRE(actual.y == Catch::Approx(expected.y).margin(tolerance));
    REQUIRE(actual.z == Catch::Approx(expected.z).margin(tolerance));
    REQUIRE(actual.w == Catch::Approx(expected.w).margin(tolerance));
}

} // namespace

TEST_CASE("Render executor draws a solid layer", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(8, 8, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(8, 8, glm::dvec4(0.25, 0.5, 0.75, 1.0));
    project.assets.push_back(asset);
    project.comps[0].layers = {make_solid_layer(asset.id)};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(8, 8),
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    REQUIRE(frame.width == 8);
    REQUIRE(frame.height == 8);
    for (const glm::vec4& pixel : frame.pixels) {
        REQUIRE(pixel.x == Catch::Approx(0.25F).margin(0.003F));
        REQUIRE(pixel.y == Catch::Approx(0.5F).margin(0.003F));
        REQUIRE(pixel.z == Catch::Approx(0.75F).margin(0.003F));
        REQUIRE(pixel.w == Catch::Approx(1.0F).margin(0.003F));
    }
}

TEST_CASE("Render executor applies a 2D layer transform", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(32, 32, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(32, 32, glm::dvec4(1.0, 0.0, 0.0, 1.0));
    project.assets.push_back(asset);
    LayerState layer = make_solid_layer(asset.id);
    layer.transform.anchor_point = make_animated_property(
        "anchor",
        make_vec3(glm::dvec3(16.0, 16.0, 0.0)));
    layer.transform.position = make_animated_property(
        "position",
        make_vec3(glm::dvec3(16.0, 16.0, 0.0)));
    layer.transform.scale = make_animated_property(
        "scale",
        make_vec3(glm::dvec3(50.0, 50.0, 100.0)));
    project.comps[0].layers = {layer};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(32, 32),
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 16, 16, glm::vec4(1.0, 0.0, 0.0, 1.0));
    require_pixel(frame, 2, 2, glm::vec4(0.0, 0.0, 0.0, 1.0));
    require_pixel(frame, 8, 16, glm::vec4(1.0, 0.0, 0.0, 1.0), 0.02F);
    require_pixel(frame, 6, 16, glm::vec4(0.0, 0.0, 0.0, 1.0), 0.02F);
}

TEST_CASE("Render executor rasterizes a bezier mask", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(32, 32, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(32, 32, glm::dvec4(1.0, 1.0, 1.0, 1.0));
    project.assets.push_back(asset);
    LayerState layer = make_solid_layer(asset.id);
    MaskPath mask;
    mask.name = "rect";
    mask.opacity = make_animated_property("opacity", make_number(100.0));
    mask.vertices = {
        MaskVertex{glm::dvec2(8.0, 8.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(24.0, 8.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(24.0, 24.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(8.0, 24.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
    };
    layer.masks.push_back(mask);
    project.comps[0].layers = {layer};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(32, 32),
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 16, 16, glm::vec4(1.0, 1.0, 1.0, 1.0));
    require_pixel(frame, 2, 2, glm::vec4(0.0, 0.0, 0.0, 1.0));
    require_pixel(frame, 7, 16, glm::vec4(0.0, 0.0, 0.0, 1.0), 0.02F);
    require_pixel(frame, 9, 16, glm::vec4(1.0, 1.0, 1.0, 1.0), 0.02F);
}

TEST_CASE("Render executor evaluates cubic bezier mask curvature", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(32, 32, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(32, 32, glm::dvec4(1.0, 1.0, 1.0, 1.0));
    project.assets.push_back(asset);
    LayerState layer = make_solid_layer(asset.id);

    constexpr double kControl = 5.522847498;
    MaskPath circle;
    circle.name = "circle";
    circle.opacity = make_animated_property("opacity", make_number(100.0));
    circle.vertices = {
        MaskVertex{glm::dvec2(26.0, 16.0), glm::dvec2(0.0, -kControl), glm::dvec2(0.0, kControl), false},
        MaskVertex{glm::dvec2(16.0, 26.0), glm::dvec2(kControl, 0.0), glm::dvec2(-kControl, 0.0), false},
        MaskVertex{glm::dvec2(6.0, 16.0), glm::dvec2(0.0, kControl), glm::dvec2(0.0, -kControl), false},
        MaskVertex{glm::dvec2(16.0, 6.0), glm::dvec2(-kControl, 0.0), glm::dvec2(kControl, 0.0), false},
    };
    layer.masks.push_back(circle);
    project.comps[0].layers = {layer};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(32, 32),
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 16, 16, glm::vec4(1.0, 1.0, 1.0, 1.0));
    require_pixel(frame, 1, 1, glm::vec4(0.0, 0.0, 0.0, 1.0));

    project.comps[0].layers[0].quality = LayerQuality::Draft;
    const RenderGraph draft_graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(32, 32),
        RenderContext{&project, nullptr});
    const RenderReadback draft_frame = context->executor->render(draft_graph);
    require_pixel(draft_frame, 16, 16, glm::vec4(1.0, 1.0, 1.0, 1.0));
    require_pixel(draft_frame, 1, 1, glm::vec4(0.0, 0.0, 0.0, 1.0));
    // This pixel lies near the curve between two draft subdivision points.
    constexpr std::size_t edge_pixel = 21 * 32 + 24;
    REQUIRE(frame.pixels[edge_pixel].r > draft_frame.pixels[edge_pixel].r + 0.02F);
}

TEST_CASE("Render executor performs a projective transform", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    constexpr std::uint32_t width = 32;
    constexpr std::uint32_t height = 32;

    RenderGraph graph;
    graph.config.width = width;
    graph.config.height = height;
    graph.config.precision = Precision::Half;
    graph.config.include_display_transform = false;

    RenderNode source;
    source.kind = RenderNodeKind::SolidColor;
    source.color = glm::dvec4(1.0, 0.0, 0.0, 1.0);
    graph.nodes.push_back(source);

    RenderNode mask;
    mask.kind = RenderNodeKind::MaskRaster;
    mask.inputs = {0};
    MaskPathValue half;
    half.vertices = {
        MaskVertex{glm::dvec2(0.0, 0.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(16.0, 0.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(16.0, 32.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(0.0, 32.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
    };
    mask.masks = {half};
    graph.nodes.push_back(mask);

    glm::dmat4 perspective(1.0);
    perspective[0][3] = 0.5 / static_cast<double>(width);
    PixelOp transform_op;
    transform_op.kind = PixelOpKind::Transform;
    transform_op.matrix = perspective;
    RenderNode transform;
    transform.kind = RenderNodeKind::PixelOp;
    transform.inputs = {1};
    transform.pixel_ops = {transform_op};
    graph.nodes.push_back(transform);
    graph.root = 2;

    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 10, 16, glm::vec4(1.0, 0.0, 0.0, 1.0), 0.02F);
    require_pixel(frame, 14, 16, glm::vec4(0.0, 0.0, 0.0, 0.0), 0.02F);
}

TEST_CASE("Render executor applies mask feather, expansion, and inversion", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(32, 32, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(32, 32, glm::dvec4(1.0, 1.0, 1.0, 1.0));
    project.assets.push_back(asset);
    LayerState layer = make_solid_layer(asset.id);
    MaskPath mask;
    mask.name = "feathered";
    mask.feather = make_animated_property("feather", make_number(4.0));
    mask.expansion = make_animated_property("expansion", make_number(0.0));
    mask.vertices = {
        MaskVertex{glm::dvec2(8.0, 8.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(24.0, 8.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(24.0, 24.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(8.0, 24.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
    };
    layer.masks.push_back(mask);
    project.comps[0].layers = {layer};

    const RenderGraph feathered_graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(32, 32),
        RenderContext{&project, nullptr});
    const RenderReadback feathered_frame = context->executor->render(feathered_graph);
    require_pixel(feathered_frame, 16, 16, glm::vec4(1.0, 1.0, 1.0, 1.0));
    const glm::vec4& feathered_edge = feathered_frame.pixels[16 * 32 + 5];
    REQUIRE(feathered_edge.x == Catch::Approx(0.1875F).margin(0.03F));
    require_pixel(feathered_frame, 0, 16, glm::vec4(0.0, 0.0, 0.0, 1.0), 0.02F);

    project.comps[0].layers[0].masks[0].feather =
        make_animated_property("feather", make_number(0.0));
    project.comps[0].layers[0].masks[0].expansion =
        make_animated_property("expansion", make_number(4.0));
    const RenderGraph expanded = compile_render_graph(
        project.comps[0],
        0,
        linear_config(32, 32),
        RenderContext{&project, nullptr});
    const RenderReadback expanded_frame = context->executor->render(expanded);
    require_pixel(expanded_frame, 5, 16, glm::vec4(1.0, 1.0, 1.0, 1.0), 0.02F);
    require_pixel(expanded_frame, 0, 16, glm::vec4(0.0, 0.0, 0.0, 1.0), 0.02F);

    project.comps[0].layers[0].masks[0].inverted = true;
    const RenderGraph inverted = compile_render_graph(
        project.comps[0],
        0,
        linear_config(32, 32),
        RenderContext{&project, nullptr});
    const RenderReadback inverted_frame = context->executor->render(inverted);
    require_pixel(inverted_frame, 16, 16, glm::vec4(0.0, 0.0, 0.0, 1.0));
    require_pixel(inverted_frame, 0, 16, glm::vec4(1.0, 1.0, 1.0, 1.0), 0.02F);
}

TEST_CASE("Render executor supports full-precision targets", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(4, 4, glm::dvec4(0.125, 0.25, 0.5, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(4, 4, glm::dvec4(0.125, 0.25, 0.5, 1.0));
    project.assets.push_back(asset);
    project.comps[0].layers = {make_solid_layer(asset.id)};

    RenderConfig config = linear_config(4, 4);
    config.precision = Precision::Full;
    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        config,
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 2, 2, glm::vec4(0.125, 0.25, 0.5, 1.0), 0.0001F);
}

TEST_CASE("Fused pixel ops match their parameter contracts", "[gpu][render][fx]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    const auto render_effect = [&](glm::dvec4 input, std::string match_name, std::vector<PropValue> parameters) {
        ProjectState project;
        CompState comp = make_comp(2, 2, glm::dvec4(0.0, 0.0, 0.0, 1.0));
        project.comps.push_back(comp);
        Asset asset = make_solid_asset(2, 2, input);
        project.assets.push_back(asset);
        LayerState layer = make_solid_layer(asset.id);
        add_fused_effect(layer, std::move(match_name), std::move(parameters));
        project.comps[0].layers = {layer};
        const RenderGraph graph = compile_render_graph(
            project.comps[0],
            0,
            linear_config(2, 2),
            RenderContext{&project, nullptr});
        return context->executor->render(graph);
    };

    SECTION("brightness and contrast") {
        const RenderReadback frame = render_effect(
            glm::dvec4(0.5, 0.5, 0.5, 1.0),
            "fx.fused.brightness_contrast",
            {make_number(10.0), make_number(0.0), make_bool(false)});
        require_pixel(frame, 0, 0, glm::vec4(0.6, 0.6, 0.6, 1.0));
    }

    SECTION("invert") {
        const RenderReadback frame = render_effect(
            glm::dvec4(0.25, 0.25, 0.25, 1.0),
            "fx.fused.invert",
            {make_bool(true), make_bool(true), make_bool(true), make_number(100.0)});
        require_pixel(frame, 0, 0, glm::vec4(0.75, 0.75, 0.75, 1.0));
    }

    SECTION("fill") {
        const RenderReadback frame = render_effect(
            glm::dvec4(0.25, 0.25, 0.25, 1.0),
            "fx.fused.fill",
            {make_vec3(glm::dvec3(0.5, 0.6, 0.7)), make_number(100.0)});
        require_pixel(frame, 0, 0, glm::vec4(0.5, 0.6, 0.7, 1.0));
    }

    SECTION("curves LUTs") {
        CurveLUT red;
        CurveLUT green;
        CurveLUT blue;
        CurveLUT alpha;
        red.samples.fill(0.75F);
        green.samples.fill(0.5F);
        blue.samples.fill(0.25F);
        alpha.samples.fill(1.0F);
        const RenderReadback frame = render_effect(
            glm::dvec4(0.25, 0.25, 0.25, 1.0),
            "fx.fused.curves",
            {make_curve(red), make_curve(green), make_curve(blue), make_curve(alpha)});
        require_pixel(frame, 0, 0, glm::vec4(0.75, 0.5, 0.25, 1.0));
    }

    SECTION("hue saturation") {
        std::vector<PropValue> parameters(25, make_number(0.0));
        parameters[0] = make_number(120.0);
        const RenderReadback frame = render_effect(
            glm::dvec4(1.0, 0.0, 0.0, 1.0),
            "fx.fused.hue_sat",
            std::move(parameters));
        require_pixel(frame, 0, 0, glm::vec4(0.0, 1.0, 0.0, 1.0), 0.01F);
    }

    SECTION("change color") {
        const RenderReadback frame = render_effect(
            glm::dvec4(1.0, 0.0, 0.0, 1.0),
            "fx.fused.change_color",
            {
                make_vec3(glm::dvec3(1.0, 0.0, 0.0)),
                make_number(120.0),
                make_number(0.0),
                make_number(0.0),
                make_number(20.0),
                make_number(10.0),
            });
        require_pixel(frame, 0, 0, glm::vec4(0.0, 1.0, 0.0, 1.0), 0.01F);
    }

    SECTION("tri-tone shadows") {
        const RenderReadback frame = render_effect(
            glm::dvec4(0.0, 0.0, 0.0, 1.0),
            "fx.fused.tritone",
            {
                make_vec3(glm::dvec3(1.0, 0.0, 0.0)),
                make_vec3(glm::dvec3(0.0, 1.0, 0.0)),
                make_vec3(glm::dvec3(0.0, 0.0, 1.0)),
                make_number(100.0),
            });
        require_pixel(frame, 0, 0, glm::vec4(1.0, 0.0, 0.0, 1.0), 0.01F);
    }

    SECTION("tri-tone midtones") {
        const RenderReadback frame = render_effect(
            glm::dvec4(0.5, 0.5, 0.5, 1.0),
            "fx.fused.tritone",
            {
                make_vec3(glm::dvec3(1.0, 0.0, 0.0)),
                make_vec3(glm::dvec3(0.0, 1.0, 0.0)),
                make_vec3(glm::dvec3(0.0, 0.0, 1.0)),
                make_number(100.0),
            });
        require_pixel(frame, 0, 0, glm::vec4(0.0, 1.0, 0.0, 1.0), 0.01F);
    }

    SECTION("tri-tone highlights") {
        const RenderReadback frame = render_effect(
            glm::dvec4(1.0, 1.0, 1.0, 1.0),
            "fx.fused.tritone",
            {
                make_vec3(glm::dvec3(1.0, 0.0, 0.0)),
                make_vec3(glm::dvec3(0.0, 1.0, 0.0)),
                make_vec3(glm::dvec3(0.0, 0.0, 1.0)),
                make_number(100.0),
            });
        require_pixel(frame, 0, 0, glm::vec4(0.0, 0.0, 1.0, 1.0), 0.01F);
    }
}

TEST_CASE("Multiple fused ops keep independent parameter blocks", "[gpu][render][fx]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(2, 2, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(2, 2, glm::dvec4(1.0, 0.0, 0.0, 1.0));
    project.assets.push_back(asset);
    LayerState layer = make_solid_layer(asset.id);

    std::vector<PropValue> hue_parameters(25, make_number(0.0));
    hue_parameters[0] = make_number(120.0);
    add_fused_effect(layer, "fx.fused.hue_sat", std::move(hue_parameters));
    add_fused_effect(
        layer,
        "fx.fused.invert",
        {make_bool(true), make_bool(true), make_bool(true), make_number(100.0)});
    project.comps[0].layers = {layer};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(2, 2),
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 0, 0, glm::vec4(1.0, 0.0, 1.0, 1.0), 0.01F);
}

TEST_CASE("Motion Tile wraps the sampled layer", "[gpu][render][fx]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(4, 4, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(4, 4, glm::dvec4(1.0, 0.0, 0.0, 1.0));
    project.assets.push_back(asset);
    LayerState layer = make_solid_layer(asset.id);
    MaskPath left_half;
    left_half.vertices = {
        MaskVertex{glm::dvec2(0.0, 0.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(2.0, 0.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(2.0, 4.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
        MaskVertex{glm::dvec2(0.0, 4.0), glm::dvec2(0.0), glm::dvec2(0.0), false},
    };
    layer.masks.push_back(left_half);
    add_fused_effect(
        layer,
        "fx.motion_tile",
        {
            make_number(50.0),
            make_number(100.0),
            make_number(0.0),
            make_number(0.0),
            make_number(0.0),
            make_number(1.0),
        });
    project.comps[0].layers = {layer};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(4, 4),
        RenderContext{&project, nullptr});
    NodeIndex pixel_node = kInvalidNode;
    for (NodeIndex index = 0; index < graph.nodes.size(); ++index) {
        if (graph.nodes[index].kind == RenderNodeKind::PixelOp
            && graph.nodes[index].layer_id == layer.id) {
            pixel_node = index;
            break;
        }
    }
    REQUIRE(pixel_node != kInvalidNode);
    REQUIRE(graph.nodes[pixel_node].pixel_ops.size() == 1);
    REQUIRE(graph.nodes[pixel_node].pixel_ops[0].kind == PixelOpKind::MotionTile);
    REQUIRE(graph.nodes[pixel_node].pixel_ops[0].parameters.size() == 6);
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 0, 0, glm::vec4(1.0, 0.0, 0.0, 1.0));
    require_pixel(frame, 1, 0, glm::vec4(0.0, 0.0, 0.0, 1.0));
    require_pixel(frame, 2, 0, glm::vec4(1.0, 0.0, 0.0, 1.0));
    require_pixel(frame, 3, 0, glm::vec4(0.0, 0.0, 0.0, 1.0));
}

TEST_CASE("Compute effects execute and neutral parameters pass through", "[gpu][render][fx]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    struct EffectCase {
        const char* match_name;
        std::vector<PropValue> parameters;
    };

    const std::array<EffectCase, 11> cases{{
        {
            "fx.deep_glow",
            {
                make_number(0.0),
                make_number(20.0),
                make_number(0.0),
                make_vec3(glm::dvec3(1.0)),
                make_number(1.0),
                make_number(1.0),
            },
        },
        {
            "fx.blur_mocurves",
            {
                make_number(0.0),
                make_number(0.0),
                make_number(8.0),
                make_number(1.0),
                make_number(1.0),
            },
        },
        {
            "fx.edge_rays",
            {
                make_number(0.0),
                make_number(100.0),
                make_number(16.0),
                make_vec3(glm::dvec3(1.0)),
                make_number(0.5),
                make_number(0.5),
            },
        },
        {
            "fx.unsharp_mask",
            {
                make_number(5.0),
                make_number(0.0),
                make_number(0.0),
            },
        },
        {
            "fx.uv_displace",
            {
                make_number(0.0),
                make_number(50.0),
                make_number(2.0),
                make_number(0.0),
                make_number(0.0),
            },
        },
        {
            "fx.ripple_dissolve",
            {
                make_number(0.0),
                make_number(10.0),
                make_number(0.0),
                make_number(0.5),
                make_number(0.5),
                make_number(0.0),
            },
        },
        {
            "fx.drop_shadow",
            {
                make_number(0.0),
                make_number(135.0),
                make_number(0.0),
                make_vec3(glm::dvec3(0.0)),
                make_number(0.0),
            },
        },
        {
            "fx.bevel_alpha",
            {
                make_number(5.0),
                make_number(0.0),
                make_number(135.0),
                make_vec3(glm::dvec3(1.0)),
            },
        },
        {
            "fx.stylize_led",
            {
                make_number(8.0),
                make_number(0.0),
                make_number(0.0),
                make_vec3(glm::dvec3(1.0)),
                make_number(0.0),
            },
        },
        {
            "fx.stylize_jpeg",
            {
                make_number(0.0),
                make_number(8.0),
                make_number(2.0),
                make_number(0.0),
            },
        },
        {
            "fx.stylize_folded",
            {
                make_number(50.0),
                make_number(0.0),
                make_number(135.0),
                make_vec3(glm::dvec3(1.0)),
                make_number(0.0),
            },
        },
    }};

    for (const EffectCase& effect : cases) {
        CAPTURE(effect.match_name);
        ProjectState project;
        CompState comp = make_comp(4, 4, glm::dvec4(0.0, 0.0, 0.0, 1.0));
        project.comps.push_back(comp);
        Asset asset = make_solid_asset(4, 4, glm::dvec4(0.25, 0.5, 0.75, 1.0));
        project.assets.push_back(asset);
        LayerState layer = make_solid_layer(asset.id);
        add_fused_effect(layer, effect.match_name, effect.parameters);
        project.comps[0].layers = {layer};

        const RenderGraph graph = compile_render_graph(
            project.comps[0],
            0,
            linear_config(4, 4),
            RenderContext{&project, nullptr});
        bool found_compute = false;
        for (const RenderNode& node : graph.nodes) {
            if (node.kind == RenderNodeKind::ComputeFX
                && node.effect_match_name == effect.match_name) {
                found_compute = true;
                break;
            }
        }
        REQUIRE(found_compute);
        const RenderReadback frame = context->executor->render(graph);
        require_pixel(frame, 0, 0, glm::vec4(0.25, 0.5, 0.75, 1.0), 0.01F);
    }
}

TEST_CASE("Deep Glow combines blurred highlights", "[gpu][render][fx]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(4, 4, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    project.comps.push_back(comp);
    Asset asset = make_solid_asset(4, 4, glm::dvec4(0.25, 0.25, 0.25, 1.0));
    project.assets.push_back(asset);
    LayerState layer = make_solid_layer(asset.id);
    add_fused_effect(
        layer,
        "fx.deep_glow",
        {
            make_number(0.0),
            make_number(4.0),
            make_number(1.0),
            make_vec3(glm::dvec3(1.0)),
            make_number(1.0),
            make_number(1.0),
        });
    project.comps[0].layers = {layer};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(4, 4),
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 0, 0, glm::vec4(0.5, 0.5, 0.5, 1.0), 0.01F);
}

TEST_CASE("Active compute effects change patterned linear pixels", "[gpu][render][fx]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    struct Probe {
        const char* effect;
        std::uint32_t x;
        std::uint32_t y;
        glm::vec4 expected;
    };
    // CPU raster samples before RGBA8 clipping (generate_fixtures.py).
    const std::array<Probe, 12> probes{{
        {"deep-glow", 7, 7, {0.2006F, 0.0621F, 0.0116F, 0.0F}},
        {"blur-mocurves", 6, 4, {0.25F, 0.125F, 0.0417F, 0.3333F}},
        {"edge-rays", 5, 12, {1.2891F, 0.1641F, 0.6680F, 0.75F}},
        {"unsharp-mask", 5, 13, {1.5234F, 0.1227F, 0.9224F, 0.75F}},
        {"unsharp-mask", 7, 8, {-0.2465F, -0.1858F, -0.1146F, 0.0F}},
        {"turbulent-displace", 6, 5, {0.0F, 0.0F, 0.0F, 0.0F}},
        {"ripple-dissolve", 1, 0, {0.46875F, 0.234375F, 0.078125F, 0.625F}},
        {"drop-shadow", 8, 7, {0.0862F, 0.1725F, 0.2588F, 0.3450F}},
        {"bevel-alpha", 6, 8, {0.8569F, 0.5884F, 0.5518F, 1.0F}},
        {"led", 6, 9, {0.1875F, 0.09375F, 0.03125F, 1.0F}},
        {"jpeg", 8, 12, {0.6816F, 0.0682F, 0.4092F, 0.0F}},
        {"folded", 6, 9, {1.0713F, 0.5356F, 0.6069F, 1.0F}},
    }};
    for (const golden::ComputeScene& scene : golden::kActiveComputeScenes) {
        CAPTURE(scene.name);
        const RenderGraph graph = golden::active_compute_graph(scene);
        REQUIRE(graph.nodes.at(graph.root).kind == RenderNodeKind::ComputeFX);
        REQUIRE(graph.nodes.at(graph.root).effect_match_name == scene.match_name);
        const RenderReadback frame = context->executor->render(graph);
        bool checked = false;
        for (const Probe& probe : probes) {
            if (scene.name == probe.effect) {
                require_pixel(frame, probe.x, probe.y, probe.expected);
                checked = true;
            }
        }
        REQUIRE(checked);
    }
}

TEST_CASE("HDR blends preserve signed premultiplied scene values", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    project.assets.push_back(make_solid_asset(4, 4, {6.0, -5.0, 1.5, 0.5}));
    CompState comp = make_comp(4, 4, {-0.5, 2.0, 0.75, 0.5});
    comp.layers.push_back(make_solid_layer(project.assets[0].id));
    comp.layers[0].opacity = make_animated_property("opacity", make_number(50));

    for (const Precision precision : {Precision::Half, Precision::Full}) {
        for (const BlendMode mode : {BlendMode::Normal, BlendMode::LinearDodge}) {
            CAPTURE(static_cast<int>(precision), static_cast<int>(mode));
            RenderConfig config = linear_config(4, 4);
            config.precision = precision;
            comp.layers[0].blend = mode;
            const RenderGraph graph = compile_render_graph(
                comp, 0, config, RenderContext{&project, nullptr});
            REQUIRE(graph.nodes.at(graph.root).kind == RenderNodeKind::CompositeBlend);
            // As = 1/4, Ab = 1/2. Normal uses 1/4 Cs + 3/8 Cb.
            // LinearDodge adds the overlap term 1/8 Cb.
            const glm::vec4 expected = mode == BlendMode::Normal
                ? glm::vec4(1.3125F, -0.5F, 0.65625F, 0.625F)
                : glm::vec4(1.25F, -0.25F, 0.75F, 0.625F);
            require_pixel(context->executor->render(graph), 0, 0, expected, 0.0001F);
        }
    }
}

TEST_CASE("Render executor matches the 15 blend-mode formulas", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    struct Expected {
        BlendMode mode;
        float value;
    };
    const std::array<Expected, 15> expected{{
        {BlendMode::Normal, 0.75F},
        {BlendMode::Add, 0.95F},
        {BlendMode::Multiply, 0.15F},
        {BlendMode::Screen, 0.8F},
        {BlendMode::Overlay, 0.3F},
        {BlendMode::SoftLight, 0.324F},
        {BlendMode::HardLight, 0.6F},
        {BlendMode::Difference, 0.55F},
        {BlendMode::Exclusion, 0.65F},
        {BlendMode::ColorDodge, 0.8F},
        {BlendMode::LinearDodge, 0.95F},
        {BlendMode::Darken, 0.2F},
        {BlendMode::Lighten, 0.75F},
        {BlendMode::SilhouetteAlpha, 0.75F},
        {BlendMode::StencilAlpha, 0.2F},
    }};

    ProjectState project;
    CompState comp = make_comp(4, 4, glm::dvec4(0.2, 0.2, 0.2, 1.0));
    project.comps.push_back(comp);
    Asset backdrop_asset = make_solid_asset(4, 4, glm::dvec4(0.2, 0.2, 0.2, 1.0));
    Asset layer_asset = make_solid_asset(4, 4, glm::dvec4(0.75, 0.75, 0.75, 1.0));
    project.assets.push_back(backdrop_asset);
    project.assets.push_back(layer_asset);

    for (const Expected& entry : expected) {
        project.comps[0].layers = {
            make_solid_layer(layer_asset.id, "top"),
            make_solid_layer(backdrop_asset.id, "bottom"),
        };
        project.comps[0].layers[0].blend = entry.mode;
        const RenderGraph graph = compile_render_graph(
            project.comps[0],
            0,
            linear_config(4, 4),
            RenderContext{&project, nullptr});
        const RenderReadback frame = context->executor->render(graph);
        const glm::vec4& pixel = frame.pixels[0];
        REQUIRE(pixel.x == Catch::Approx(entry.value).margin(0.004F));
        REQUIRE(pixel.y == Catch::Approx(entry.value).margin(0.004F));
        REQUIRE(pixel.z == Catch::Approx(entry.value).margin(0.004F));
        REQUIRE(pixel.w == Catch::Approx(1.0F).margin(0.004F));
    }
}

TEST_CASE("Render executor applies an alpha track matte", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(4, 4, glm::dvec4(0.1, 0.2, 0.3, 1.0));
    project.comps.push_back(comp);
    Asset background_asset = make_solid_asset(4, 4, glm::dvec4(0.1, 0.2, 0.3, 1.0));
    Asset layer_asset = make_solid_asset(4, 4, glm::dvec4(1.0, 1.0, 1.0, 1.0));
    Asset matte_asset = make_solid_asset(4, 4, glm::dvec4(1.0, 1.0, 1.0, 0.5));
    project.assets.push_back(background_asset);
    project.assets.push_back(layer_asset);
    project.assets.push_back(matte_asset);

    LayerState target = make_solid_layer(layer_asset.id, "target");
    target.mode = TrackMatteMode::Alpha;
    target.track_matte_layer_id = 0;
    LayerState matte = make_solid_layer(matte_asset.id, "matte");
    matte.enabled = false;
    target.track_matte_layer_id = matte.id;
    project.comps[0].layers = {
        target,
        matte,
        make_solid_layer(background_asset.id, "background"),
    };

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        linear_config(4, 4),
        RenderContext{&project, nullptr});
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 0, 0, glm::vec4(0.55, 0.6, 0.65, 1.0), 0.005F);
}

TEST_CASE("Render executor applies the ACEScg to sRGB display transform", "[gpu][render]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    ProjectState project;
    CompState comp = make_comp(4, 4, glm::dvec4(0.18, 0.18, 0.18, 1.0));
    project.comps.push_back(comp);

    RenderConfig config;
    config.width = 4;
    config.height = 4;
    config.precision = Precision::Half;
    config.include_display_transform = true;
    const RenderGraph graph = compile_render_graph(project.comps[0], 0, config);
    const RenderReadback frame = context->executor->render(graph);
    require_pixel(frame, 0, 0, glm::vec4(0.461356, 0.461356, 0.461356, 1.0), 0.01F);
}
