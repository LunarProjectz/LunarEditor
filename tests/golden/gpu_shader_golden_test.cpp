#include <catch2/catch_test_macros.hpp>

#include "frame.hpp"

#include "lunar/gpu/device.hpp"
#include "lunar/gpu/render_executor.hpp"
#include "lunar/gpu/render_graph.hpp"
#include "lunar/gpu/texture_pool.hpp"

#include <filesystem>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <stdexcept>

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
        128ULL * 1024ULL * 1024ULL);
    context->executor = RenderExecutor::create(
        *context->device,
        *context->pool,
        std::filesystem::path(LUNAR_SHADER_DIR));
    return context;
}

[[nodiscard]] CompState make_comp(std::int32_t width, std::int32_t height, glm::dvec4 color) {
    CompState comp;
    comp.width = width;
    comp.height = height;
    comp.background_color = color;
    comp.duration = 1000;
    return comp;
}

void compare_with_fixture(
    const RenderReadback& rendered,
    const std::filesystem::path& fixture_path) {
    const golden::Frame expected = golden::load_frame(fixture_path);
    golden::Frame actual;
    actual.width = rendered.width;
    actual.height = rendered.height;
    actual.rgba8 = rendered.to_rgba8();
    REQUIRE(actual.width == expected.width);
    REQUIRE(actual.height == expected.height);
    REQUIRE(actual.rgba8.size() == expected.rgba8.size());
    REQUIRE(golden::psnr(actual, expected) >= 45.0);
}

} // namespace

TEST_CASE("Golden: ACEScg display transform", "[golden][gpu]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    const CompState comp = make_comp(32, 32, glm::dvec4(0.18, 0.18, 0.18, 1.0));
    RenderConfig config;
    config.width = 32;
    config.height = 32;
    config.precision = Precision::Half;
    config.include_display_transform = true;

    const RenderGraph graph = compile_render_graph(comp, 0, config);
    const RenderReadback frame = context->executor->render(graph);
    compare_with_fixture(frame, std::filesystem::path(LUNAR_GOLDEN_DIR) / "ocio_gray_32.rgba");
}

TEST_CASE("Golden: linear solid background", "[golden][gpu]") {
    const auto context = make_context();
    if (!context) {
        SKIP("no Dawn GPU adapter is available");
    }

    const CompState comp = make_comp(8, 8, glm::dvec4(0.25, 0.5, 0.75, 1.0));
    RenderConfig config;
    config.width = 8;
    config.height = 8;
    config.precision = Precision::Half;
    config.include_display_transform = false;

    const RenderGraph graph = compile_render_graph(comp, 0, config);
    const RenderReadback frame = context->executor->render(graph);
    compare_with_fixture(frame, std::filesystem::path(LUNAR_GOLDEN_DIR) / "solid_linear_8.rgba");
}
