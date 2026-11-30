#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace lunar::gpu {

/// Streaming xxHash64 (seedable). The implementation follows the public
/// xxHash specification and is used only for non-cryptographic cache keys.
class XxHash64 {
public:
    explicit XxHash64(std::uint64_t seed = 0) noexcept;

    void reset(std::uint64_t seed = 0) noexcept;
    void update(const void* data, std::size_t size) noexcept;
    [[nodiscard]] std::uint64_t digest() const noexcept;

private:
    std::uint64_t seed_{0};
    std::uint64_t v1_{0};
    std::uint64_t v2_{0};
    std::uint64_t v3_{0};
    std::uint64_t v4_{0};
    std::array<std::uint8_t, 32> buffer_{};
    std::size_t buffered_{0};
    std::uint64_t total_{0};
};

[[nodiscard]] std::uint64_t xxhash64(
    const void* data,
    std::size_t size,
    std::uint64_t seed = 0) noexcept;

} // namespace lunar::gpu
