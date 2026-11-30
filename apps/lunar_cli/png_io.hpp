#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

namespace lunar::cli {

/// Writes 8-bit RGBA pixels as a PNG. Missing parent directories are created.
/// Throws std::runtime_error on failure.
void write_png(
    const std::filesystem::path& path,
    std::uint32_t width,
    std::uint32_t height,
    std::span<const std::uint8_t> rgba8);

} // namespace lunar::cli
