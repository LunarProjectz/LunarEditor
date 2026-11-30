#pragma once

#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <string_view>

namespace lunar::test {

class TemporaryShaderDirectory {
public:
    TemporaryShaderDirectory() {
        std::random_device random;
        const auto base = std::filesystem::temp_directory_path();
        do {
            path_ = base / ("lunar-shader-test-" + std::to_string(random()) + "-" + std::to_string(random()));
        } while (!std::filesystem::create_directory(path_));
    }
    ~TemporaryShaderDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    TemporaryShaderDirectory(const TemporaryShaderDirectory&) = delete;
    TemporaryShaderDirectory& operator=(const TemporaryShaderDirectory&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

class TemporaryShaderFile {
public:
    explicit TemporaryShaderFile(std::string_view source) { write(source); }

    void write(std::string_view source) const {
        std::ofstream output(path_, std::ios::binary | std::ios::trunc);
        output.exceptions(std::ios::badbit | std::ios::failbit);
        output.write(source.data(), static_cast<std::streamsize>(source.size()));
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    TemporaryShaderDirectory directory_;
    std::filesystem::path path_ = directory_.path() / "test.wgsl";
};

} // namespace lunar::test
