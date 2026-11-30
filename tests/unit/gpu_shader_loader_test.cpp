#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/shader_loader.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {

class TempShaderFile {
public:
    explicit TempShaderFile(std::string_view source) {
        static int counter = 0;
        path_ = std::filesystem::temp_directory_path()
            / ("lunar_shader_source_" + std::to_string(++counter) + ".wgsl");
        write(source);
    }

    ~TempShaderFile() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    TempShaderFile(const TempShaderFile&) = delete;
    TempShaderFile& operator=(const TempShaderFile&) = delete;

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

} // namespace

TEST_CASE("Shader source loads exact bytes", "[gpu][shader]") {
    const TempShaderFile file("@compute @workgroup_size(1) fn main() {}\n");
    const auto shader = lunar::gpu::ShaderSource::from_file(file.path());

    REQUIRE(shader.path() == file.path());
    REQUIRE(shader.source() == "@compute @workgroup_size(1) fn main() {}\n");
    REQUIRE(shader.snapshot() == shader.source());
}

TEST_CASE("Shader source reloads after a file change", "[gpu][shader]") {
    const TempShaderFile file("@compute @workgroup_size(1) fn main() {}\n");
    auto shader = lunar::gpu::ShaderSource::from_file(file.path());
    REQUIRE_FALSE(shader.reload_if_changed());

    file.write("@compute @workgroup_size(2) fn main() {}\n");
    REQUIRE(shader.reload_if_changed());
    REQUIRE(shader.source() == "@compute @workgroup_size(2) fn main() {}\n");
    REQUIRE_FALSE(shader.reload_if_changed());
}

TEST_CASE("Missing shader files fail clearly", "[gpu][shader]") {
    const auto path = std::filesystem::temp_directory_path() / "lunar_missing_shader_20261130_absent.wgsl";
    REQUIRE_FALSE(std::filesystem::exists(path));
    REQUIRE_THROWS_AS(lunar::gpu::ShaderSource::from_file(path), std::runtime_error);
}
