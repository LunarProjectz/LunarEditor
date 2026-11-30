#pragma once

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "lunar/core/project.hpp"

namespace lunar {

/// Schema-v1 `.lunarproj` codec. All fields are required and type-checked;
/// unknown object keys are ignored for forward compatibility. Invalid models
/// are rejected on both save and load.
using ProjectJson = nlohmann::ordered_json;

[[nodiscard]] ProjectJson project_to_json(const ProjectState& project);
[[nodiscard]] ProjectState project_from_json(const nlohmann::json& json);
[[nodiscard]] std::string serialize_project(const ProjectState& project);
[[nodiscard]] ProjectState deserialize_project(std::string_view text);

} // namespace lunar
