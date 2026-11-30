#pragma once

#include <cstdint>
#include <string_view>

#include <glm/mat4x4.hpp>

#include "lunar/core/values.hpp"
#include "lunar/gpu/xxhash64.hpp"

namespace lunar::gpu {

inline constexpr std::uint64_t kCacheSeed = 0x9E3779B97F4A7C15ULL;

/// Canonical, platform-stable byte stream for render-graph cache keys.
/// Floating point values are quantized so tiny evaluation jitter does not
/// invalidate caches; NaN and infinities get distinct markers.
class CacheKeyBuilder {
public:
    explicit CacheKeyBuilder(std::uint64_t seed = kCacheSeed) noexcept;

    void add_bool(bool value) noexcept;
    void add_u8(std::uint8_t value) noexcept;
    void add_u32(std::uint32_t value) noexcept;
    void add_u64(std::uint64_t value) noexcept;
    void add_i64(std::int64_t value) noexcept;
    void add_double(double value) noexcept;
    void add_string(std::string_view value) noexcept;
    void add_property(const PropValue& value) noexcept;
    void add_matrix(const glm::dmat4& matrix) noexcept;

    [[nodiscard]] std::uint64_t digest() const noexcept;

private:
    XxHash64 hash_;
};

/// Quantizes a scalar to a 1e-6 grid. Nonfinite values are preserved as
/// separate markers by CacheKeyBuilder::add_double.
[[nodiscard]] std::int64_t quantize_scalar(double value) noexcept;

} // namespace lunar::gpu
