#include "lunar/gpu/xxhash64.hpp"

#include <cstring>

namespace lunar::gpu {
namespace {

constexpr std::uint64_t kPrime1 = 0x9E3779B185EBCA87ULL;
constexpr std::uint64_t kPrime2 = 0xC2B2AE3D27D4EB4FULL;
constexpr std::uint64_t kPrime3 = 0x165667B19E3779F9ULL;
constexpr std::uint64_t kPrime4 = 0x85EBCA77C2B2AE63ULL;
constexpr std::uint64_t kPrime5 = 0x27D4EB2F165667C5ULL;

[[nodiscard]] constexpr std::uint64_t rotate_left(std::uint64_t value, int bits) noexcept {
    return (value << bits) | (value >> (64 - bits));
}

[[nodiscard]] constexpr std::uint64_t round(std::uint64_t accumulator, std::uint64_t lane) noexcept {
    accumulator += lane * kPrime2;
    accumulator = rotate_left(accumulator, 31);
    return accumulator * kPrime1;
}

[[nodiscard]] constexpr std::uint64_t merge_round(
    std::uint64_t accumulator,
    std::uint64_t lane) noexcept {
    accumulator ^= round(0, lane);
    return accumulator * kPrime1 + kPrime4;
}

[[nodiscard]] std::uint64_t read_u64_le(const std::uint8_t* bytes) noexcept {
    std::uint64_t value = 0;
    std::memcpy(&value, bytes, sizeof(value));
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    value = __builtin_bswap64(value);
#endif
    return value;
}

[[nodiscard]] std::uint32_t read_u32_le(const std::uint8_t* bytes) noexcept {
    std::uint32_t value = 0;
    std::memcpy(&value, bytes, sizeof(value));
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    value = __builtin_bswap32(value);
#endif
    return value;
}

void consume_stripe(
    const std::uint8_t* bytes,
    std::uint64_t& v1,
    std::uint64_t& v2,
    std::uint64_t& v3,
    std::uint64_t& v4) noexcept {
    v1 = round(v1, read_u64_le(bytes));
    v2 = round(v2, read_u64_le(bytes + 8));
    v3 = round(v3, read_u64_le(bytes + 16));
    v4 = round(v4, read_u64_le(bytes + 24));
}

[[nodiscard]] std::uint64_t avalanche(std::uint64_t hash) noexcept {
    hash ^= hash >> 33;
    hash *= kPrime2;
    hash ^= hash >> 29;
    hash *= kPrime3;
    hash ^= hash >> 32;
    return hash;
}

} // namespace

XxHash64::XxHash64(std::uint64_t seed) noexcept {
    reset(seed);
}

void XxHash64::reset(std::uint64_t seed) noexcept {
    seed_ = seed;
    v1_ = seed + kPrime1 + kPrime2;
    v2_ = seed + kPrime2;
    v3_ = seed;
    v4_ = seed - kPrime1;
    buffer_.fill(0);
    buffered_ = 0;
    total_ = 0;
}

void XxHash64::update(const void* data, std::size_t size) noexcept {
    if (size == 0) {
        return;
    }

    const auto* bytes = static_cast<const std::uint8_t*>(data);
    total_ += size;

    if (buffered_ + size < buffer_.size()) {
        std::memcpy(buffer_.data() + buffered_, bytes, size);
        buffered_ += size;
        return;
    }

    std::size_t offset = 0;
    if (buffered_ != 0) {
        const std::size_t fill = buffer_.size() - buffered_;
        std::memcpy(buffer_.data() + buffered_, bytes, fill);
        consume_stripe(buffer_.data(), v1_, v2_, v3_, v4_);
        buffered_ = 0;
        offset += fill;
    }

    while (offset + buffer_.size() <= size) {
        consume_stripe(bytes + offset, v1_, v2_, v3_, v4_);
        offset += buffer_.size();
    }

    if (offset < size) {
        buffered_ = size - offset;
        std::memcpy(buffer_.data(), bytes + offset, buffered_);
    }
}

std::uint64_t XxHash64::digest() const noexcept {
    std::uint64_t hash = 0;
    if (total_ >= buffer_.size()) {
        hash = rotate_left(v1_, 1)
            + rotate_left(v2_, 7)
            + rotate_left(v3_, 12)
            + rotate_left(v4_, 18);
        hash = merge_round(hash, v1_);
        hash = merge_round(hash, v2_);
        hash = merge_round(hash, v3_);
        hash = merge_round(hash, v4_);
    } else {
        hash = seed_ + kPrime5;
    }

    hash += total_;

    std::size_t offset = 0;
    while (offset + 8 <= buffered_) {
        hash ^= round(0, read_u64_le(buffer_.data() + offset));
        hash = rotate_left(hash, 27) * kPrime1 + kPrime4;
        offset += 8;
    }
    if (offset + 4 <= buffered_) {
        hash ^= static_cast<std::uint64_t>(read_u32_le(buffer_.data() + offset)) * kPrime1;
        hash = rotate_left(hash, 23) * kPrime2 + kPrime3;
        offset += 4;
    }
    while (offset < buffered_) {
        hash ^= static_cast<std::uint64_t>(buffer_[offset]) * kPrime5;
        hash = rotate_left(hash, 11) * kPrime1;
        ++offset;
    }

    return avalanche(hash);
}

std::uint64_t xxhash64(const void* data, std::size_t size, std::uint64_t seed) noexcept {
    XxHash64 hasher(seed);
    hasher.update(data, size);
    return hasher.digest();
}

} // namespace lunar::gpu
