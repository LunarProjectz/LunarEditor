#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace lunar::gpu {

struct ShaderFileSnapshot {
    std::string source;
    std::filesystem::file_time_type modified{};
    std::uintmax_t size{0};
};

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
    /// Reads the file and records matching metadata atomically with the bytes.
    [[nodiscard]] ShaderFileSnapshot read_snapshot() const;
    /// Replaces the cached source and records the snapshot's metadata.
    void commit(ShaderFileSnapshot snapshot);
    /// Returns a copy so concurrent reloads cannot invalidate the caller's view.
    [[nodiscard]] std::string source() const;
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
