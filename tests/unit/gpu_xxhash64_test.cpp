#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/xxhash64.hpp"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace {

constexpr std::uint64_t kPrime32 = 2654435761ULL;
constexpr std::uint64_t kPrime64 = 11400714785074694797ULL;

[[nodiscard]] std::array<std::uint8_t, 2367> sanity_buffer() {
    std::array<std::uint8_t, 2367> buffer{};
    std::uint64_t generator = kPrime32;
    for (auto& byte : buffer) {
        byte = static_cast<std::uint8_t>(generator >> 56);
        generator *= kPrime64;
    }
    return buffer;
}

} // namespace

TEST_CASE("xxHash64 matches official sanity vectors", "[gpu][hash]") {
    const auto buffer = sanity_buffer();

    SECTION("empty seed 0") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 0, 0) == 0xEF46DB3751D8E999ULL);
    }
    SECTION("empty seed PRIME32") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 0, kPrime32) == 0xAC75FDA2929B17EFULL);
    }
    SECTION("one byte seed 0") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 1, 0) == 0xE934A84ADB052768ULL);
    }
    SECTION("one byte seed PRIME32") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 1, kPrime32) == 0x5014607643A9B4C3ULL);
    }
    SECTION("four bytes seed 0") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 4, 0) == 0x9136A0DCA57457EEULL);
    }
    SECTION("fourteen bytes seed 0") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 14, 0) == 0x8282DCC4994E35C8ULL);
    }
    SECTION("fourteen bytes seed PRIME32") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 14, kPrime32) == 0xC3BD6BF63DEB6DF0ULL);
    }
    SECTION("222 bytes seed 0") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 222, 0) == 0xB641AE8CB691C174ULL);
    }
    SECTION("222 bytes seed PRIME32") {
        REQUIRE(lunar::gpu::xxhash64(buffer.data(), 222, kPrime32) == 0x20CB8AB7AE10C14AULL);
    }
}

TEST_CASE("xxHash64 string vectors", "[gpu][hash]") {
    REQUIRE(lunar::gpu::xxhash64("", 0) == 0xEF46DB3751D8E999ULL);
    REQUIRE(lunar::gpu::xxhash64("a", 1) == 0xD24EC4F1A98C6E5BULL);
    REQUIRE(lunar::gpu::xxhash64("abc", 3) == 0x44BC2CF5AD770999ULL);
    REQUIRE(lunar::gpu::xxhash64("message digest", 14) == 0x066ED728FCEEB3BEULL);
    REQUIRE(
        lunar::gpu::xxhash64("The quick brown fox jumps over the lazy dog", 43)
        == 0x0B242D361FDA71BCULL);
    REQUIRE(lunar::gpu::xxhash64("", 0, 1234) == 0xE80DC1AD52E210E4ULL);
    REQUIRE(lunar::gpu::xxhash64("abc", 3, 1234) == 0x2151859F42F363E2ULL);
}

TEST_CASE("xxHash64 streaming is chunk-boundary independent", "[gpu][hash]") {
    const auto buffer = sanity_buffer();
    constexpr std::array<std::size_t, 14> lengths{0, 1, 3, 4, 7, 8, 9, 31, 32, 33, 36, 40, 64, 222};

    for (const std::size_t length : lengths) {
        const std::uint64_t expected = lunar::gpu::xxhash64(buffer.data(), length);

        lunar::gpu::XxHash64 hasher;
        hasher.update(buffer.data(), length);
        REQUIRE(hasher.digest() == expected);

        lunar::gpu::XxHash64 byte_hasher;
        for (std::size_t index = 0; index < length; ++index) {
            byte_hasher.update(buffer.data() + index, 1);
        }
        REQUIRE(byte_hasher.digest() == expected);
    }

    constexpr std::size_t sample_length = 100;
    const std::uint64_t expected = lunar::gpu::xxhash64(buffer.data(), sample_length);
    for (std::size_t split = 0; split <= sample_length; ++split) {
        lunar::gpu::XxHash64 hasher;
        hasher.update(buffer.data(), split);
        hasher.update(buffer.data() + split, sample_length - split);
        REQUIRE(hasher.digest() == expected);
    }
}

TEST_CASE("xxHash64 reset reuses the hasher", "[gpu][hash]") {
    lunar::gpu::XxHash64 hasher(1234);
    hasher.update("abc", 3);
    REQUIRE(hasher.digest() == 0x2151859F42F363E2ULL);

    hasher.reset(0);
    hasher.update("abc", 3);
    REQUIRE(hasher.digest() == 0x44BC2CF5AD770999ULL);
}
