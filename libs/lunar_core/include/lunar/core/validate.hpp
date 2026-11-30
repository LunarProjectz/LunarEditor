#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "lunar/core/keyframe.hpp"
#include "lunar/core/project.hpp"
#include "lunar/core/scene.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

namespace lunar {

/// One validation failure. `path` is a stable dotted/indexed locator such as
/// "project.comps[0].layers[2].transform.position".
struct ValidationIssue {
    std::string path;
    std::string message;

    [[nodiscard]] friend bool operator==(const ValidationIssue&, const ValidationIssue&) = default;
};

/// Deterministic validation in declaration/traversal order. Each overload
/// reports every issue it finds instead of stopping at the first one.
/// Layer/comp overloads validate internal structure and comp-local references;
/// project-level source resolution and global id uniqueness require validate(ProjectState).
[[nodiscard]] std::vector<ValidationIssue> validate(const RationalFps& fps, std::string_view path = "fps");
[[nodiscard]] std::vector<ValidationIssue> validate(const CurveLUT& curve, std::string_view path = "curve");
[[nodiscard]] std::vector<ValidationIssue> validate(const PropValue& value, std::string_view path = "value");
[[nodiscard]] std::vector<ValidationIssue> validate(const Keyframe& keyframe, std::string_view path = "keyframe");
[[nodiscard]] std::vector<ValidationIssue> validate(const AnimatedProperty& property, std::string_view path = "property");
[[nodiscard]] std::vector<ValidationIssue> validate(const MaskPath& mask, std::string_view path = "mask");
[[nodiscard]] std::vector<ValidationIssue> validate(const EffectInstance& effect, std::string_view path = "effect");
[[nodiscard]] std::vector<ValidationIssue> validate(const Modifier3D& modifier, std::string_view path = "modifier");
[[nodiscard]] std::vector<ValidationIssue> validate(const LayerState& layer, std::string_view path = "layer");
[[nodiscard]] std::vector<ValidationIssue> validate(const CompState& comp, std::string_view path = "comp");
[[nodiscard]] std::vector<ValidationIssue> validate(const ProjectState& project, std::string_view path = "project");

[[nodiscard]] bool is_valid(const ProjectState& project);

} // namespace lunar
