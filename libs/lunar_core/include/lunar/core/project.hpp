#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec4.hpp>

#include "lunar/core/entity_id.hpp"
#include "lunar/core/scene.hpp"
#include "lunar/core/time.hpp"

namespace lunar {

struct Asset {
    EntityId id{next_entity_id()};
    std::string name;
    AssetKind kind{AssetKind::Footage};
    std::string source_path;
    std::int32_t width{0};
    std::int32_t height{0};
    RationalFps frame_rate{};
    TimeTicks duration{0};
    glm::dvec4 color{0.0, 0.0, 0.0, 1.0};

    [[nodiscard]] friend bool operator==(const Asset&, const Asset&) = default;
};

struct ProjectState {
    static constexpr std::int32_t kSchemaVersion = 1;

    std::int32_t schema_version{kSchemaVersion};
    EntityId id{next_entity_id()};
    std::string name;
    std::vector<Asset> assets;
    std::vector<CompState> comps;

    [[nodiscard]] friend bool operator==(const ProjectState&, const ProjectState&) = default;
};

} // namespace lunar
