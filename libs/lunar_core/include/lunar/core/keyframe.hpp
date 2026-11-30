#pragma once

#include <string>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

#include "lunar/core/entity_id.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

namespace lunar {

enum class InterpMode {
    Linear,
    Bezier,
    Hold,
};

/// AE Speed Graph handle: influence in (0, 1], speed in value units per second.
struct Tangent {
    double influence{1.0 / 3.0};
    double speed{0.0};

    [[nodiscard]] friend constexpr bool operator==(const Tangent&, const Tangent&) = default;
};

struct Keyframe {
    TimeTicks time{0};
    PropValue value{0.0};
    InterpMode in_interp{InterpMode::Linear};
    InterpMode out_interp{InterpMode::Linear};
    Tangent in_tangent{};
    Tangent out_tangent{};
    glm::dvec3 spatial_in{0.0};
    glm::dvec3 spatial_out{0.0};
    bool roving{false};

    [[nodiscard]] friend constexpr bool operator==(const Keyframe&, const Keyframe&) = default;
};

/// An animatable property. An empty keyframe list means the base value is used.
/// Keyframes are stored strictly ascending by time; validation enforces it.
struct AnimatedProperty {
    EntityId id{next_entity_id()};
    std::string match_name;
    PropValue base_value{0.0};
    std::vector<Keyframe> keyframes;
    std::string expression_js;
    bool expression_enabled{false};

    [[nodiscard]] bool is_animated() const noexcept {
        return !keyframes.empty();
    }

    [[nodiscard]] friend bool operator==(const AnimatedProperty&, const AnimatedProperty&) = default;
};

/// Builds a property with a canonical match name and base value in one step.
[[nodiscard]] inline AnimatedProperty make_animated_property(
    std::string match_name,
    PropValue base_value) {
    AnimatedProperty property;
    property.match_name = std::move(match_name);
    property.base_value = std::move(base_value);
    return property;
}

} // namespace lunar
