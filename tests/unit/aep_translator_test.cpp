#include <catch2/catch_test_macros.hpp>

#include "lunar/io_aep/effect_map.hpp"
#include "lunar/io_aep/translator.hpp"

#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using lunar::AssetKind;
using lunar::EffectInstance;
using lunar::LayerKind;
using lunar::ProjectState;

[[nodiscard]] EffectInstance raw_effect(std::string match_name) {
    EffectInstance effect;
    effect.match_name = std::move(match_name);
    effect.name = "Raw Effect";
    effect.enabled = false;
    effect.parameters.push_back(
        lunar::make_animated_property("amount", lunar::make_number(25.0)));
    return effect;
}

[[nodiscard]] ProjectState make_project() {
    ProjectState project;
    project.comps.emplace_back();
    auto& layer = project.comps.front().layers.emplace_back();
    layer.kind = LayerKind::Null;
    layer.name = "Imported";
    return project;
}

[[nodiscard]] std::vector<EffectInstance> all_raw_effects() {
    std::vector<EffectInstance> effects;
    for (const auto& mapping : lunar::io_aep::kEffectMappings) {
        effects.push_back(raw_effect(std::string(mapping.ae_match_name)));
    }
    return effects;
}

} // namespace

TEST_CASE("All 28 effects translate into a project layer", "[aep][effects]") {
    ProjectState project = make_project();
    const auto layer_id = project.comps.front().layers.front().id;
    const auto raw = all_raw_effects();

    const auto report = lunar::io_aep::translate_effects(project, layer_id, raw);
    auto& layer = project.comps.front().layers.front();

    REQUIRE(report.schema_version == 1);
    REQUIRE(report.entries.size() == 28);
    REQUIRE(layer.effects.size() == 28);
    for (std::size_t index = 0; index < raw.size(); ++index) {
        REQUIRE(layer.effects[index].match_name == lunar::io_aep::kEffectMappings[index].native_node_id);
        REQUIRE(layer.effects[index].name == lunar::io_aep::kEffectMappings[index].display_name);
        REQUIRE(layer.effects[index].enabled == raw[index].enabled);
        REQUIRE(layer.effects[index].parameters.size() == 1);
        REQUIRE(report.entries[index].ae_match_name == raw[index].match_name);
    }

    std::size_t native = 0;
    std::size_t ml = 0;
    std::size_t scene3d = 0;
    for (const auto& entry : report.entries) {
        if (entry.status == lunar::io_aep::ImportStatus::TranslatedNative) {
            ++native;
        } else if (entry.status == lunar::io_aep::ImportStatus::RoutedMl) {
            ++ml;
        } else if (entry.status == lunar::io_aep::ImportStatus::RoutedScene3D) {
            ++scene3d;
        }
    }
    REQUIRE(native == 24);
    REQUIRE(ml == 3);
    REQUIRE(scene3d == 1);
}

TEST_CASE("Translation remaps effect and parameter entity ids", "[aep][effects]") {
    ProjectState project = make_project();
    const auto layer_id = project.comps.front().layers.front().id;
    const auto raw = all_raw_effects();

    static_cast<void>(lunar::io_aep::translate_effects(project, layer_id, raw));
    const auto& translated = project.comps.front().layers.front().effects;
    std::set<lunar::EntityId> ids;
    for (std::size_t index = 0; index < translated.size(); ++index) {
        REQUIRE(translated[index].id != raw[index].id);
        REQUIRE(translated[index].parameters.front().id != raw[index].parameters.front().id);
        REQUIRE(ids.insert(translated[index].id).second);
        REQUIRE(ids.insert(translated[index].parameters.front().id).second);
    }
}

TEST_CASE("Unknown effects are preserved and reported", "[aep][effects]") {
    ProjectState project = make_project();
    const auto layer_id = project.comps.front().layers.front().id;
    const std::vector<EffectInstance> raw{raw_effect("Unknown Effect")};

    const auto report = lunar::io_aep::translate_effects(project, layer_id, raw);
    const auto& effect = project.comps.front().layers.front().effects.front();

    REQUIRE(effect.match_name == "Unknown Effect");
    REQUIRE(report.entries.size() == 1);
    REQUIRE(report.entries.front().status == lunar::io_aep::ImportStatus::Unsupported);
    REQUIRE(report.entries.front().native_node_id.empty());
}

TEST_CASE("Unknown effects can be skipped", "[aep][effects]") {
    ProjectState project = make_project();
    const auto layer_id = project.comps.front().layers.front().id;
    const std::vector<EffectInstance> raw{raw_effect("Unknown Effect")};

    const auto report = lunar::io_aep::translate_effects(
        project,
        layer_id,
        raw,
        lunar::io_aep::EffectTranslationOptions{false});

    REQUIRE(project.comps.front().layers.front().effects.empty());
    REQUIRE(report.entries.size() == 1);
    REQUIRE(report.entries.front().status == lunar::io_aep::ImportStatus::Unsupported);
}

TEST_CASE("Translation rejects a missing layer", "[aep][effects]") {
    ProjectState project = make_project();
    REQUIRE_THROWS_AS(
        lunar::io_aep::translate_effects(project, 999'999, {}),
        std::invalid_argument);
}

TEST_CASE("Empty effect input produces an empty report", "[aep][effects]") {
    ProjectState project = make_project();
    const auto layer_id = project.comps.front().layers.front().id;
    const auto report = lunar::io_aep::translate_effects(project, layer_id, {});
    REQUIRE(report.entries.empty());
}

TEST_CASE("Import reports roundtrip through JSON", "[aep][effects]") {
    ProjectState project = make_project();
    const auto layer_id = project.comps.front().layers.front().id;
    const auto raw = all_raw_effects();
    const auto report = lunar::io_aep::translate_effects(project, layer_id, raw);

    const std::string text = lunar::io_aep::serialize_import_report(report);
    const auto restored = lunar::io_aep::import_report_from_json(nlohmann::json::parse(text));
    REQUIRE(restored == report);
}
