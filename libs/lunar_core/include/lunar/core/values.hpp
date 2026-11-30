#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace lunar {

/// Fixed-resolution lookup table for a user-authored animation curve.
/// Storage only: sampling and evaluation belong to the M1.2 evaluator.
struct CurveLUT {
    static constexpr std::size_t kSampleCount = 256;

    std::array<float, kSampleCount> samples{};

    /// Defaults to the identity curve: sample i is i / (kSampleCount - 1).
    constexpr CurveLUT() noexcept {
        for (std::size_t index = 0; index < kSampleCount; ++index) {
            samples[index] =
                static_cast<float>(index) / static_cast<float>(kSampleCount - 1);
        }
    }

    [[nodiscard]] bool all_finite() const noexcept {
        for (const float sample : samples) {
            if (!std::isfinite(sample)) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] friend constexpr bool operator==(const CurveLUT&, const CurveLUT&) = default;
};

/// Scalar or structured value stored by a property or keyframe.
/// Alternative order is part of the schema and must not change.
using PropValue = std::variant<double, glm::dvec2, glm::dvec3, glm::dvec4, bool, std::string, CurveLUT>;

static_assert(std::variant_size_v<PropValue> == 7);
static_assert(std::is_same_v<std::variant_alternative_t<0, PropValue>, double>);
static_assert(std::is_same_v<std::variant_alternative_t<1, PropValue>, glm::dvec2>);
static_assert(std::is_same_v<std::variant_alternative_t<2, PropValue>, glm::dvec3>);
static_assert(std::is_same_v<std::variant_alternative_t<3, PropValue>, glm::dvec4>);
static_assert(std::is_same_v<std::variant_alternative_t<4, PropValue>, bool>);
static_assert(std::is_same_v<std::variant_alternative_t<5, PropValue>, std::string>);
static_assert(std::is_same_v<std::variant_alternative_t<6, PropValue>, CurveLUT>);

enum class PropValueKind {
    Number,
    Vec2,
    Vec3,
    Vec4,
    Bool,
    Text,
    Curve,
};

/// Factories keep the alternative explicit, so no implicit conversion can
/// select the wrong variant member.
[[nodiscard]] inline PropValue make_number(double value) {
    return PropValue{std::in_place_index<0>, value};
}

[[nodiscard]] inline PropValue make_vec2(glm::dvec2 value) {
    return PropValue{std::in_place_index<1>, value};
}

[[nodiscard]] inline PropValue make_vec3(glm::dvec3 value) {
    return PropValue{std::in_place_index<2>, value};
}

[[nodiscard]] inline PropValue make_vec4(glm::dvec4 value) {
    return PropValue{std::in_place_index<3>, value};
}

[[nodiscard]] inline PropValue make_bool(bool value) {
    return PropValue{std::in_place_index<4>, value};
}

[[nodiscard]] inline PropValue make_text(std::string value) {
    return PropValue{std::in_place_index<5>, std::move(value)};
}

[[nodiscard]] inline PropValue make_curve(CurveLUT value) {
    return PropValue{std::in_place_index<6>, value};
}

[[nodiscard]] inline PropValueKind kind(const PropValue& value) noexcept {
    return static_cast<PropValueKind>(value.index());
}

[[nodiscard]] inline std::string_view kind_name(const PropValue& value) noexcept {
    switch (kind(value)) {
    case PropValueKind::Number:
        return "number";
    case PropValueKind::Vec2:
        return "vec2";
    case PropValueKind::Vec3:
        return "vec3";
    case PropValueKind::Vec4:
        return "vec4";
    case PropValueKind::Bool:
        return "bool";
    case PropValueKind::Text:
        return "text";
    case PropValueKind::Curve:
        return "curve";
    }
    return "unknown";
}

} // namespace lunar
