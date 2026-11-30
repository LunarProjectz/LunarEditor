#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/device.hpp"
#include "lunar/gpu/render_executor.hpp"
#include "lunar/gpu/shader_module.hpp"
#include "lunar/gpu/texture_pool.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {

class TempWgsl {
public:
    explicit TempWgsl(std::string_view source) {
        static int counter = 0;
        path_ = std::filesystem::temp_directory_path()
            / ("lunar_shader_module_" + std::to_string(++counter) + ".wgsl");
        write(source);
    }

    ~TempWgsl() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    TempWgsl(const TempWgsl&) = delete;
    TempWgsl& operator=(const TempWgsl&) = delete;

    void write(std::string_view source) const {
        std::ofstream output(path_, std::ios::binary | std::ios::trunc);
        output.write(source.data(), static_cast<std::streamsize>(source.size()));
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }

private:
    std::filesystem::path path_;
};

constexpr std::string_view kShaderV1 = "@compute @workgroup_size(1) fn main() {}\n";
constexpr std::string_view kShaderV2 = "@compute @workgroup_size(4) fn main() {}\n";
constexpr std::string_view kInvalidShader = "@compute @workgroup_size(1 fn main() {}\n";

} // namespace

TEST_CASE("Shader module compiles and hot-reloads WGSL", "[gpu][shader]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    TempWgsl file(kShaderV1);

    const auto module = lunar::gpu::ShaderModule::create(
        device->instance(),
        device->device(),
        file.path());
    REQUIRE(module->get() != nullptr);
    REQUIRE_FALSE(module->reload_if_changed());

    file.write(kShaderV2);
    REQUIRE(module->reload_if_changed());
    REQUIRE(module->get() != nullptr);
    REQUIRE(module->source().source() == kShaderV2);
}

TEST_CASE("Invalid WGSL is rejected at creation", "[gpu][shader]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    const TempWgsl file(kInvalidShader);

    REQUIRE_THROWS_AS(
        lunar::gpu::ShaderModule::create(
            device->instance(),
            device->device(),
            file.path()),
        std::runtime_error);
}

TEST_CASE("Invalid hot reload keeps the last good module", "[gpu][shader]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    TempWgsl file(kShaderV1);

    const auto module = lunar::gpu::ShaderModule::create(
        device->instance(),
        device->device(),
        file.path());
    WGPUShaderModule const previous = module->get();

    file.write(kInvalidShader);
    REQUIRE_FALSE(module->reload_if_changed());
    REQUIRE(module->get() == previous);
    REQUIRE(module->source().source() == kShaderV1);

    file.write(kShaderV2);
    REQUIRE(module->reload_if_changed());
    REQUIRE(module->get() != previous);
    REQUIRE(module->source().source() == kShaderV2);
}

TEST_CASE("Shader reload invalidates cached graph pixels and FX pipelines", "[gpu][shader][cache]") {
    namespace fs = std::filesystem;
    using namespace lunar;
    using namespace lunar::gpu;
    struct TemporaryShaders {
        fs::path path = fs::temp_directory_path() / ("lunar-reload-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
        ~TemporaryShaders() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } shaders;
    fs::copy(LUNAR_SHADER_DIR, shaders.path, fs::copy_options::recursive);
    const auto device = GpuDevice::create_headless();
    TexturePool pool(device->device());
    const auto executor = RenderExecutor::create(*device, pool, shaders.path);

    RenderGraph graph;
    graph.config.width = 4;
    graph.config.height = 4;
    RenderNode source;
    source.kind = RenderNodeKind::SolidColor;
    source.color = glm::dvec4(0.25, 0.25, 0.25, 1.0);
    source.cache_key = 1;
    RenderNode effect;
    effect.kind = RenderNodeKind::ComputeFX;
    effect.effect_match_name = "fx.stylize_led";
    effect.parameters = {make_number(2), make_number(100), make_number(0)};
    effect.inputs = {0};
    effect.cache_key = 2;
    graph.root = 1;
    graph.nodes = {source, effect};
    const auto initial = executor->render(graph);
    REQUIRE(initial.pixels.front().r == Catch::Approx(0.25));
    REQUIRE(executor->last_execution_stats().rendered_nodes == 2);
    REQUIRE(executor->render(graph).pixels == initial.pixels);
    REQUIRE(executor->last_execution_stats().rendered_nodes == 0);
    REQUIRE(executor->last_execution_stats().cached_nodes == 1);

    auto fused_graph = graph;
    auto& fused = fused_graph.nodes.back();
    fused.kind = RenderNodeKind::PixelOp;
    fused.pixel_ops = {PixelOp{PixelOpKind::Invert, "fx.fused.invert", {}, glm::dmat4(1.0)}};
    fused.cache_key = 3;
    REQUIRE(executor->render(fused_graph).pixels.front().r == Catch::Approx(0.75));

    const auto replace_wgsl = [&](const char* relative_path, std::string_view original,
                                  std::string_view replacement) {
        const auto path = shaders.path / relative_path;
        std::ifstream input(path);
        std::string wgsl{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        input.close();
        const auto position = wgsl.find(original);
        REQUIRE(position != std::string::npos);
        wgsl.replace(position, original.size(), replacement);
        std::ofstream(path) << wgsl;
    };
    replace_wgsl("fx/compute_effects.wgsl", "let result = mix(source.rgb, lit, intensity);",
                 "let result = vec3<f32>(0.75);");
    replace_wgsl("fx/fused_pixel_ops.wgsl", "1.0 - color.r, uniforms.params[base + 0u]",
                 "0.5 - color.r, uniforms.params[base + 0u]");
    REQUIRE(executor->reload_shaders());
    const auto reloaded = executor->render(graph);
    REQUIRE(executor->last_execution_stats().rendered_nodes == 2);
    REQUIRE(reloaded.pixels.front().r == Catch::Approx(0.75));
    REQUIRE(executor->render(fused_graph).pixels.front().r == Catch::Approx(0.25));
}

TEST_CASE("Masked adjustment keeps the backdrop outside a choked mask", "[gpu][adjustment]") {
    using namespace lunar;
    using namespace lunar::gpu;
    const auto device = GpuDevice::create_headless();
    TexturePool pool(device->device());
    const auto executor = RenderExecutor::create(*device, pool, LUNAR_SHADER_DIR);

    CompState comp;
    comp.width = 16;
    comp.height = 16;
    comp.duration = kTicksPerSecond;
    comp.background_color = glm::dvec4(0.25, 0.25, 0.25, 1.0);
    LayerState adjustment;
    adjustment.kind = LayerKind::Adjustment;
    adjustment.out_point = comp.duration;
    EffectInstance invert;
    invert.match_name = "fx.fused.invert";
    adjustment.effects = {invert};
    MaskPath square;
    for (const auto& point : {glm::dvec2(2, 2), glm::dvec2(14, 2),
                              glm::dvec2(14, 14), glm::dvec2(2, 14)}) {
        MaskVertex vertex;
        vertex.position = point;
        square.vertices.push_back(vertex);
    }
    square.expansion.base_value = make_number(-2.0);
    adjustment.masks.push_back(square);
    comp.layers = {adjustment};
    RenderConfig config;
    config.include_display_transform = false;
    const auto frame = executor->render(compile_render_graph(comp, 0, config));
    const auto around_choke = frame.pixels.at(8 * 16 + 3);
    const auto center = frame.pixels.at(8 * 16 + 8);
    REQUIRE(around_choke.r == Catch::Approx(0.25));
    REQUIRE(around_choke.a == Catch::Approx(1.0));
    REQUIRE(center.r == Catch::Approx(0.75));
    REQUIRE(center.a == Catch::Approx(1.0));
}
