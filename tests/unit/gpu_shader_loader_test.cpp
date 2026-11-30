#include <catch2/catch_test_macros.hpp>

#include "gpu_shader_temp.hpp"
#include "lunar/gpu/shader_loader.hpp"

#include <filesystem>
#include <stdexcept>

TEST_CASE("Shader source loads exact bytes", "[gpu][shader]") {
    const lunar::test::TemporaryShaderFile file("@compute @workgroup_size(1) fn main() {}\n");
    const auto shader = lunar::gpu::ShaderSource::from_file(file.path());

    REQUIRE(shader.path() == file.path());
    REQUIRE(shader.source() == "@compute @workgroup_size(1) fn main() {}\n");
    REQUIRE(shader.snapshot() == shader.source());
}

TEST_CASE("Shader source reloads after a file change", "[gpu][shader]") {
    const lunar::test::TemporaryShaderFile file("@compute @workgroup_size(1) fn main() {}\n");
    auto shader = lunar::gpu::ShaderSource::from_file(file.path());
    REQUIRE_FALSE(shader.reload_if_changed());

    file.write("@compute @workgroup_size(2) fn main() {}\n");
    REQUIRE(shader.reload_if_changed());
    REQUIRE(shader.source() == "@compute @workgroup_size(2) fn main() {}\n");
    REQUIRE_FALSE(shader.reload_if_changed());
}

TEST_CASE("Missing shader files fail clearly", "[gpu][shader]") {
    const lunar::test::TemporaryShaderDirectory directory;
    const auto path = directory.path() / "missing.wgsl";
    REQUIRE_FALSE(std::filesystem::exists(path));
    REQUIRE_THROWS_AS(lunar::gpu::ShaderSource::from_file(path), std::runtime_error);
}
