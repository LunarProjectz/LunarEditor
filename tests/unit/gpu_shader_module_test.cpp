#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/device.hpp"
#include "lunar/gpu/shader_module.hpp"

#include <filesystem>
#include <fstream>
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
