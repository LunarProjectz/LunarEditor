#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace lunar::gpu {

/// Owns one WGSL source file and reloads it when its file metadata changes.
/// Intended for Debug frame-boundary polling; Release builds may skip calls.
class ShaderSource {
public:
    [[nodiscard]] static ShaderSource from_file(const std::filesystem::path& path);

    ShaderSource(ShaderSource&& other) noexcept;
    ShaderSource& operator=(ShaderSource&& other) noexcept;
    ShaderSource(const ShaderSource&) = delete;
    ShaderSource& operator=(const ShaderSource&) = delete;

    [[nodiscard]] bool reload_if_changed();
    [[nodiscard]] bool file_changed() const;
    /// Reads the file at the current path without mutating the cached source.
    [[nodiscard]] std::string read_current() const;
    /// Replaces the cached source and records the current file metadata.
    void commit(std::string source);
    [[nodiscard]] std::string_view source() const;
    [[nodiscard]] std::string snapshot() const;
    [[nodiscard]] const std::filesystem::path& path() const noexcept;

private:
    ShaderSource(std::filesystem::path path, std::string source);

    static std::string read_file(const std::filesystem::path& path);
    [[nodiscard]] bool metadata_changed() const;

    std::filesystem::path path_;
    mutable std::mutex mutex_;
    std::string source_;
    std::filesystem::file_time_type modified_{};
    std::uintmax_t size_{0};
};

} // namespace lunar::gpu
