#include <catch2/catch_test_macros.hpp>

#include "lunar/core/entity_id.hpp"
#include "lunar/core/keyframe.hpp"
#include "lunar/core/project.hpp"
#include "lunar/core/scene.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <unordered_set>
#include <vector>

namespace {

using lunar::EntityId;

} // namespace

TEST_CASE("Entity ids are nonzero and strictly increasing", "[core][entity]") {
    EntityId previous = lunar::kInvalidEntityId;
    for (int index = 0; index < 1000; ++index) {
        const EntityId id = lunar::next_entity_id();
        CAPTURE(index, id);
        REQUIRE(lunar::is_valid_entity_id(id));
        REQUIRE(id > previous);
        previous = id;
    }
}

TEST_CASE("Default constructed core entities draw unique ids", "[core][entity]") {
    lunar::ProjectState project;
    lunar::Asset asset;
    lunar::CompState comp;
    lunar::LayerState layer;
    lunar::MaskPath mask;
    lunar::EffectInstance effect;
    lunar::Modifier3D modifier;
    lunar::AnimatedProperty property;

    const std::vector<EntityId> ids{
        project.id,
        asset.id,
        comp.id,
        layer.id,
        mask.id,
        effect.id,
        modifier.id,
        property.id,
        layer.transform.anchor_point.id,
        layer.transform.position.id,
        layer.transform.scale.id,
        layer.transform.orientation.id,
        layer.transform.rotation_x.id,
        layer.transform.rotation_y.id,
        layer.transform.rotation_z.id,
        layer.opacity.id,
        mask.feather.id,
        mask.expansion.id,
        mask.opacity.id,
    };

    std::unordered_set<EntityId> unique;
    for (const EntityId id : ids) {
        CAPTURE(id);
        REQUIRE(lunar::is_valid_entity_id(id));
        REQUIRE(unique.insert(id).second);
    }
}

TEST_CASE("Copies preserve entity ids", "[core][entity]") {
    lunar::LayerState layer;
    layer.name = "Layer";
    layer.masks.push_back(lunar::MaskPath{});
    layer.effects.push_back(lunar::EffectInstance{});
    layer.modifiers.push_back(lunar::Modifier3D{});

    const lunar::LayerState copied = layer;
    REQUIRE(copied.id == layer.id);
    REQUIRE(copied.transform.position.id == layer.transform.position.id);
    REQUIRE(copied.masks.at(0).id == layer.masks.at(0).id);
    REQUIRE(copied.effects.at(0).id == layer.effects.at(0).id);
    REQUIRE(copied.modifiers.at(0).id == layer.modifiers.at(0).id);
    REQUIRE(copied == layer);

    lunar::LayerState assigned;
    const EntityId assigned_id = assigned.id;
    assigned = layer;
    REQUIRE(assigned.id == layer.id);
    REQUIRE(assigned.id != assigned_id);
    REQUIRE(assigned == layer);
}

TEST_CASE("Only zero is an invalid entity id", "[core][entity]") {
    REQUIRE_FALSE(lunar::is_valid_entity_id(lunar::kInvalidEntityId));
    REQUIRE(lunar::kInvalidEntityId == 0);
    REQUIRE(lunar::is_valid_entity_id(1));
    REQUIRE(lunar::is_valid_entity_id(std::numeric_limits<EntityId>::max()));
}

TEST_CASE("All entity kinds share one global id sequence", "[core][entity]") {
    std::vector<EntityId> ids;
    for (int index = 0; index < 40; ++index) {
        ids.push_back(lunar::CompState{}.id);
        ids.push_back(lunar::Asset{}.id);
        ids.push_back(lunar::EffectInstance{}.id);
        ids.push_back(lunar::AnimatedProperty{}.id);
    }

    std::sort(ids.begin(), ids.end());
    REQUIRE(std::adjacent_find(ids.begin(), ids.end()) == ids.end());
    REQUIRE(ids.front() != lunar::kInvalidEntityId);
}
