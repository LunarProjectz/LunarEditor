#include "lunar/gpu/cache_key.hpp"

#include <cmath>
#include <cstring>
#include <limits>

namespace lunar::gpu {
namespace {

constexpr double kQuantizationScale = 1'000'000.0;
constexpr double kQuantizationLimit = 9.0e18;

} // namespace

std::int64_t quantize_scalar(double value) noexcept {
    const double scaled = value * kQuantizationScale;
    if (!std::isfinite(scaled) || std::abs(scaled) > kQuantizationLimit) {
        return std::numeric_limits<std::int64_t>::max();
    }
    return static_cast<std::int64_t>(std::llround(scaled));
}

CacheKeyBuilder::CacheKeyBuilder(std::uint64_t seed) noexcept : hash_(seed) {}

void CacheKeyBuilder::add_bool(bool value) noexcept {
    add_u8(value ? 1 : 0);
}

void CacheKeyBuilder::add_u8(std::uint8_t value) noexcept {
    hash_.update(&value, sizeof(value));
}

void CacheKeyBuilder::add_u32(std::uint32_t value) noexcept {
    hash_.update(&value, sizeof(value));
}

void CacheKeyBuilder::add_u64(std::uint64_t value) noexcept {
    hash_.update(&value, sizeof(value));
}

void CacheKeyBuilder::add_i64(std::int64_t value) noexcept {
    add_u64(static_cast<std::uint64_t>(value));
}

void CacheKeyBuilder::add_double(double value) noexcept {
    if (std::isnan(value)) {
        add_u8(1);
        return;
    }
    if (std::isinf(value)) {
        add_u8(value > 0.0 ? 2 : 3);
        return;
    }

    const double scaled = value * kQuantizationScale;
    if (std::abs(scaled) <= kQuantizationLimit) {
        add_u8(0);
        add_i64(static_cast<std::int64_t>(std::llround(scaled)));
        return;
    }

    add_u8(4);
    std::uint64_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    add_u64(bits);
}

void CacheKeyBuilder::add_string(std::string_view value) noexcept {
    add_u64(value.size());
    if (!value.empty()) {
        hash_.update(value.data(), value.size());
    }
}

void CacheKeyBuilder::add_property(const PropValue& value) noexcept {
    add_u8(static_cast<std::uint8_t>(value.index()));
    if (const auto* number = std::get_if<double>(&value)) {
        add_double(*number);
    } else if (const auto* vec2 = std::get_if<glm::dvec2>(&value)) {
        add_double(vec2->x);
        add_double(vec2->y);
    } else if (const auto* vec3 = std::get_if<glm::dvec3>(&value)) {
        add_double(vec3->x);
        add_double(vec3->y);
        add_double(vec3->z);
    } else if (const auto* vec4 = std::get_if<glm::dvec4>(&value)) {
        add_double(vec4->x);
        add_double(vec4->y);
        add_double(vec4->z);
        add_double(vec4->w);
    } else if (const auto* boolean = std::get_if<bool>(&value)) {
        add_bool(*boolean);
    } else if (const auto* text = std::get_if<std::string>(&value)) {
        add_string(*text);
    } else if (const auto* curve = std::get_if<CurveLUT>(&value)) {
        for (const float sample : curve->samples) {
            add_double(static_cast<double>(sample));
        }
    }
}

void CacheKeyBuilder::add_matrix(const glm::dmat4& matrix) noexcept {
    add_u32(16);
    for (glm::length_t column = 0; column < 4; ++column) {
        for (glm::length_t row = 0; row < 4; ++row) {
            add_double(matrix[column][row]);
        }
    }
}

std::uint64_t CacheKeyBuilder::digest() const noexcept {
    return hash_.digest();
}

} // namespace lunar::gpu
