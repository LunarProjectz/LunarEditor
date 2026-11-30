#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace lunar::golden {

/// Tiny RGBA8 reference frame used by the M3.3 shader gate. The on-disk format
/// is intentionally simple so M3.4 can add PNG/EXR encoders around the same
/// comparator without changing tests.
struct Frame {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::uint32_t flags{0};
    std::vector<std::uint8_t> rgba8;
};

[[nodiscard]] Frame load_frame(const std::filesystem::path& path);

/// Peak signal-to-noise ratio over RGB channels, with MAX = 1.0.
/// Throws std::invalid_argument on dimension or channel-count mismatch.
[[nodiscard]] double psnr(const Frame& actual, const Frame& expected);

} // namespace lunar::golden
