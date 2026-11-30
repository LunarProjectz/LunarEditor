#include "golden_runner.hpp"

#include "../../tests/golden/active_compute_scenes.hpp"

#include "lunar/core/project.hpp"
#include "lunar/core/time.hpp"
#include "lunar/gpu/device.hpp"
#include "lunar/gpu/render_executor.hpp"
#include "lunar/gpu/render_graph.hpp"
#include "lunar/gpu/texture_pool.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifndef LUNAR_SHADER_DIR
#define LUNAR_SHADER_DIR "shaders"
#endif

#ifndef LUNAR_GOLDEN_DIR
#define LUNAR_GOLDEN_DIR "tests/golden/fixtures"
#endif

namespace lunar::cli {
namespace {

using gpu::Precision;
using gpu::RenderConfig;
using gpu::RenderExecutor;
using gpu::RenderGraph;
using gpu::RenderReadback;
using gpu::TexturePool;

constexpr std::array<char, 8> kGoldenMagic{'L', 'U', 'N', 'A', 'R', 'G', 'F', '1'};
constexpr std::uint32_t kGoldenFormatRgba8 = 0;
constexpr std::uint32_t kGoldenHeaderBytes = 24;

struct GoldenFrame {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::vector<std::uint8_t> rgba8;
};

struct GoldenScene {
    std::string name;
    ProjectState project;
    RenderConfig config;
    std::string fixture;
};

[[nodiscard]] std::uint32_t read_u32(const std::uint8_t* bytes) noexcept {
    return static_cast<std::uint32_t>(bytes[0])
        | (static_cast<std::uint32_t>(bytes[1]) << 8U)
        | (static_cast<std::uint32_t>(bytes[2]) << 16U)
        | (static_cast<std::uint32_t>(bytes[3]) << 24U);
}

[[nodiscard]] GoldenFrame load_golden(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("unable to open golden fixture: " + path.string());
    }

    std::array<std::uint8_t, kGoldenHeaderBytes> header{};
    input.read(reinterpret_cast<char*>(header.data()), header.size());
    if (!input || input.gcount() != static_cast<std::streamsize>(header.size())) {
        throw std::runtime_error("golden fixture header is truncated: " + path.string());
    }
    if (!std::equal(kGoldenMagic.begin(), kGoldenMagic.end(), header.begin())) {
        throw std::runtime_error("golden fixture magic is invalid: " + path.string());
    }

    GoldenFrame frame;
    frame.width = read_u32(header.data() + 8);
    frame.height = read_u32(header.data() + 12);
    const std::uint32_t format = read_u32(header.data() + 16);
    if (format != kGoldenFormatRgba8 || frame.width == 0 || frame.height == 0) {
        throw std::runtime_error("golden fixture has an unsupported format: " + path.string());
    }

    const std::size_t bytes = static_cast<std::size_t>(frame.width) * frame.height * 4U;
    frame.rgba8.resize(bytes);
    input.read(reinterpret_cast<char*>(frame.rgba8.data()), static_cast<std::streamsize>(bytes));
    if (!input || input.gcount() != static_cast<std::streamsize>(bytes)) {
        throw std::runtime_error("golden fixture payload is truncated: " + path.string());
    }
    return frame;
}

[[nodiscard]] double psnr(
    const GoldenFrame& actual,
    const GoldenFrame& expected, std::size_t first_channel, std::size_t end_channel) {
    if (actual.width != expected.width || actual.height != expected.height
        || actual.rgba8.size() != expected.rgba8.size()) {
        throw std::runtime_error("golden fixture dimensions do not match");
    }

    long double squared_error = 0.0L;
    std::size_t samples = 0;
    for (std::size_t index = 0; index < actual.rgba8.size(); index += 4U) {
        for (std::size_t channel = first_channel; channel < end_channel; ++channel) {
            const long double difference =
                (static_cast<long double>(actual.rgba8[index + channel])
                 - static_cast<long double>(expected.rgba8[index + channel]))
                / 255.0L;
            squared_error += difference * difference;
            ++samples;
        }
    }
    if (samples == 0) {
        return 0.0;
    }
    const long double mse =
        squared_error / static_cast<long double>(samples);
    if (mse <= 0.0L) {
        return std::numeric_limits<double>::infinity();
    }
    return static_cast<double>(10.0L * std::log10(1.0L / mse));
}

[[nodiscard]] CompState make_comp(
    std::int32_t width,
    std::int32_t height,
    glm::dvec4 background) {
    CompState comp;
    comp.width = width;
    comp.height = height;
    comp.background_color = background;
    comp.duration = 1000;
    return comp;
}

[[nodiscard]] LayerState make_layer(
    EntityId source_id,
    std::string name,
    LayerKind kind = LayerKind::Solid) {
    LayerState layer;
    layer.name = std::move(name);
    layer.kind = kind;
    layer.source_id = source_id;
    layer.in_point = 0;
    layer.out_point = 1000;
    return layer;
}

[[nodiscard]] Asset make_solid(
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

[[nodiscard]] GoldenScene solid_scene() {
    GoldenScene scene;
    scene.name = "solid-linear";
    scene.project.comps.push_back(
        make_comp(8, 8, glm::dvec4(0.25, 0.5, 0.75, 1.0)));
    scene.config.width = 8;
    scene.config.height = 8;
    scene.config.precision = Precision::Half;
    scene.config.include_display_transform = false;
    scene.fixture = "solid_linear_8.rgba";
    return scene;
}

[[nodiscard]] GoldenScene display_scene() {
    GoldenScene scene;
    scene.name = "ocio-gray";
    scene.project.comps.push_back(
        make_comp(32, 32, glm::dvec4(0.18, 0.18, 0.18, 1.0)));
    scene.config.width = 32;
    scene.config.height = 32;
    scene.config.precision = Precision::Half;
    scene.config.include_display_transform = true;
    scene.fixture = "ocio_gray_32.rgba";
    return scene;
}

[[nodiscard]] GoldenScene blend_scene() {
    GoldenScene scene;
    scene.name = "blend-multiply";
    CompState comp = make_comp(4, 4, glm::dvec4(0.2, 0.2, 0.2, 1.0));
    Asset layer_asset = make_solid(4, 4, glm::dvec4(0.75, 0.75, 0.75, 1.0));
    scene.project.assets.push_back(layer_asset);
    LayerState layer = make_layer(layer_asset.id, "top");
    layer.blend = BlendMode::Multiply;
    comp.layers = {layer};
    scene.project.comps.push_back(comp);
    scene.config.width = 4;
    scene.config.height = 4;
    scene.config.precision = Precision::Half;
    scene.config.include_display_transform = false;
    scene.fixture = "blend_multiply_4.rgba";
    return scene;
}

[[nodiscard]] GoldenScene matte_scene() {
    GoldenScene scene;
    scene.name = "alpha-matte";
    CompState comp = make_comp(4, 4, glm::dvec4(0.1, 0.2, 0.3, 1.0));
    Asset target_asset = make_solid(4, 4, glm::dvec4(1.0, 1.0, 1.0, 1.0));
    Asset matte_asset = make_solid(4, 4, glm::dvec4(1.0, 1.0, 1.0, 0.5));
    scene.project.assets.push_back(target_asset);
    scene.project.assets.push_back(matte_asset);

    LayerState target = make_layer(target_asset.id, "target");
    target.mode = TrackMatteMode::Alpha;
    LayerState matte = make_layer(matte_asset.id, "matte");
    matte.enabled = false;
    target.track_matte_layer_id = matte.id;
    comp.layers = {target, matte};
    scene.project.comps.push_back(comp);
    scene.config.width = 4;
    scene.config.height = 4;
    scene.config.precision = Precision::Half;
    scene.config.include_display_transform = false;
    scene.fixture = "matte_alpha_4.rgba";
    return scene;
}

[[nodiscard]] GoldenScene fused_invert_scene() {
    GoldenScene scene;
    scene.name = "fused-invert";
    CompState comp = make_comp(4, 4, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    Asset asset = make_solid(4, 4, glm::dvec4(0.25, 0.25, 0.25, 1.0));
    scene.project.assets.push_back(asset);
    LayerState layer = make_layer(asset.id, "invert");

    EffectInstance effect;
    effect.match_name = "fx.fused.invert";
    effect.name = "Invert";
    effect.parameters = {
        make_animated_property("invert_red", make_bool(true)),
        make_animated_property("invert_green", make_bool(true)),
        make_animated_property("invert_blue", make_bool(true)),
        make_animated_property("blend", make_number(100.0)),
    };
    layer.effects.push_back(std::move(effect));
    comp.layers = {layer};
    scene.project.comps.push_back(comp);
    scene.config.width = 4;
    scene.config.height = 4;
    scene.config.precision = Precision::Half;
    scene.config.include_display_transform = false;
    scene.fixture = "fused_invert_4.rgba";
    return scene;
}

[[nodiscard]] GoldenScene compute_identity_scene() {
    GoldenScene scene;
    scene.name = "compute-identity";
    CompState comp = make_comp(4, 4, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    Asset asset = make_solid(4, 4, glm::dvec4(0.25, 0.25, 0.25, 1.0));
    scene.project.assets.push_back(asset);
    LayerState layer = make_layer(asset.id, "glow");

    EffectInstance effect;
    effect.match_name = "fx.deep_glow";
    effect.name = "Deep Glow";
    effect.parameters = {
        make_animated_property("threshold", make_number(0.0)),
        make_animated_property("radius", make_number(20.0)),
        make_animated_property("intensity", make_number(0.0)),
        make_animated_property("tint", make_vec3(glm::dvec3(1.0))),
        make_animated_property("aspect", make_number(1.0)),
        make_animated_property("falloff", make_number(1.0)),
    };
    layer.effects.push_back(std::move(effect));
    comp.layers = {layer};
    scene.project.comps.push_back(comp);
    scene.config.width = 4;
    scene.config.height = 4;
    scene.config.precision = Precision::Half;
    scene.config.include_display_transform = false;
    scene.fixture = "compute_identity_4.rgba";
    return scene;
}

[[nodiscard]] GoldenScene neutral_effect_scene(
    std::string name,
    std::string match_name,
    std::vector<PropValue> parameters) {
    GoldenScene scene;
    scene.name = std::move(name);
    CompState comp = make_comp(4, 4, glm::dvec4(0.0, 0.0, 0.0, 1.0));
    Asset asset = make_solid(4, 4, glm::dvec4(0.25, 0.25, 0.25, 1.0));
    scene.project.assets.push_back(asset);
    LayerState layer = make_layer(asset.id, "effect");

    EffectInstance effect;
    effect.match_name = std::move(match_name);
    effect.name = effect.match_name;
    for (PropValue& parameter : parameters) {
        effect.parameters.push_back(
            make_animated_property("param", std::move(parameter)));
    }
    layer.effects.push_back(std::move(effect));
    comp.layers = {layer};
    scene.project.comps.push_back(comp);
    scene.config.width = 4;
    scene.config.height = 4;
    scene.config.precision = Precision::Half;
    scene.config.include_display_transform = false;
    scene.fixture = "compute_identity_4.rgba";
    return scene;
}

[[nodiscard]] std::vector<GoldenScene> golden_scenes() {
    return {
        solid_scene(),
        display_scene(),
        blend_scene(),
        matte_scene(),
        fused_invert_scene(),
        compute_identity_scene(),
        neutral_effect_scene(
            "drop-shadow-neutral",
            "fx.drop_shadow",
            {
                make_number(0.0),
                make_number(135.0),
                make_number(0.0),
                make_vec3(glm::dvec3(0.0)),
                make_number(0.0),
            }),
        neutral_effect_scene(
            "bevel-neutral",
            "fx.bevel_alpha",
            {
                make_number(5.0),
                make_number(0.0),
                make_number(135.0),
                make_vec3(glm::dvec3(1.0)),
            }),
        neutral_effect_scene(
            "led-neutral",
            "fx.stylize_led",
            {
                make_number(8.0),
                make_number(0.0),
                make_number(0.0),
                make_vec3(glm::dvec3(1.0)),
                make_number(0.0),
            }),
        neutral_effect_scene(
            "jpeg-neutral",
            "fx.stylize_jpeg",
            {
                make_number(0.0),
                make_number(8.0),
                make_number(2.0),
                make_number(0.0),
            }),
        neutral_effect_scene(
            "folded-neutral",
            "fx.stylize_folded",
            {
                make_number(50.0),
                make_number(0.0),
                make_number(135.0),
                make_vec3(glm::dvec3(1.0)),
                make_number(0.0),
            }),
    };
}

} // namespace

int run_golden_tests(std::ostream& output, std::ostream& error) {
    try {
        auto device = gpu::GpuDevice::create_headless();
        TexturePool textures(device->device(), 256ULL * 1024ULL * 1024ULL);
        const std::filesystem::path shader_directory = [] {
            if (const char* environment = std::getenv("LUNAR_SHADER_DIR");
                environment != nullptr && environment[0] != '\0') {
                return std::filesystem::path(environment);
            }
            return std::filesystem::path(LUNAR_SHADER_DIR);
        }();
        auto executor = RenderExecutor::create(
            *device,
            textures,
            shader_directory);

        const std::filesystem::path golden_directory = [] {
            if (const char* environment = std::getenv("LUNAR_GOLDEN_DIR");
                environment != nullptr && environment[0] != '\0') {
                return std::filesystem::path(environment);
            }
            return std::filesystem::path(LUNAR_GOLDEN_DIR);
        }();
        std::uint32_t passed = 0;
        bool failed = false;
        const auto compare = [&](const std::string& name, const RenderGraph& graph,
                                 const std::string& fixture) {
            const RenderReadback rendered = executor->render(graph);
            const GoldenFrame actual{rendered.width, rendered.height, rendered.to_rgba8()};
            const GoldenFrame expected = load_golden(golden_directory / fixture);
            const double rgb = psnr(actual, expected, 0, 3);
            const double alpha = psnr(actual, expected, 3, 4);
            if (!(rgb >= 45.0 && alpha >= 45.0)) {
                error << "golden scene '" << name << "' failed: RGB PSNR " << rgb
                      << " dB, alpha PSNR " << alpha << " dB (require 45.0 dB each)\n";
                failed = true;
                return;
            }
            output << "golden scene '" << name << "': RGB PSNR " << rgb
                   << " dB, alpha PSNR " << alpha << " dB\n";
            ++passed;
        };
        for (const GoldenScene& scene : golden_scenes()) {
            const RenderGraph graph = gpu::compile_render_graph(
                scene.project.comps.at(0), 0, scene.config,
                gpu::RenderContext{&scene.project, nullptr});
            compare(scene.name, graph, scene.fixture);
        }
        for (const golden::ComputeScene& scene : golden::kActiveComputeScenes) {
            compare(scene.name + "-active", golden::active_compute_graph(scene),
                    golden::active_compute_fixture(scene));
        }
        if (failed) {
            return 1;
        }
        output << "golden tests passed: " << passed << " scenes\n";
        return 0;
    } catch (const std::exception& exception) {
        error << "lunar_cli: golden tests failed: " << exception.what() << '\n';
        return 1;
    }
}

} // namespace lunar::cli
