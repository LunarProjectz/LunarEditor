#include <catch2/catch_test_macros.hpp>

#include "lunar/core/project.hpp"
#include "lunar/core/scene.hpp"
#include "lunar/core/validate.hpp"

#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using lunar::AssetKind;
using lunar::LayerKind;

[[nodiscard]] const lunar::ValidationIssue* find_issue(
    const std::vector<lunar::ValidationIssue>& issues,
    std::string_view path) {
    for (const lunar::ValidationIssue& issue : issues) {
        if (issue.path == path) {
            return &issue;
        }
    }
    return nullptr;
}

[[nodiscard]] lunar::LayerState make_layer(std::string name, LayerKind kind) {
    lunar::LayerState layer;
    layer.name = std::move(name);
    layer.kind = kind;
    return layer;
}

[[nodiscard]] lunar::Asset make_asset(std::string name, AssetKind kind) {
    lunar::Asset asset;
    asset.name = std::move(name);
    asset.kind = kind;
    asset.source_path = "/media/clip.mov";
    asset.width = 1920;
    asset.height = 1080;
    asset.duration = lunar::kTicksPerSecond * 5;
    return asset;
}

[[nodiscard]] lunar::CompState make_comp(std::string name) {
    lunar::CompState comp;
    comp.name = std::move(name);
    comp.duration = lunar::kTicksPerSecond * 5;
    comp.work_area_start = 0;
    comp.work_area_end = comp.duration;
    return comp;
}

[[nodiscard]] lunar::ProjectState make_populated_project() {
    lunar::Asset footage = make_asset("Clip", AssetKind::Footage);
    lunar::Asset solid = make_asset("Red Solid", AssetKind::Solid);

    lunar::CompState nested = make_comp("Nested");
    nested.layers.push_back(make_layer("Nested BG", LayerKind::Null));

    lunar::CompState main = make_comp("Main");

    lunar::LayerState footage_layer = make_layer("Clip", LayerKind::Footage);
    footage_layer.source_id = footage.id;

    lunar::LayerState solid_layer = make_layer("Red Solid", LayerKind::Solid);
    solid_layer.source_id = solid.id;

    lunar::LayerState null_layer = make_layer("Control", LayerKind::Null);
    null_layer.parent_id = lunar::kInvalidEntityId;

    lunar::LayerState precomp_layer = make_layer("Nested", LayerKind::Precomp);
    precomp_layer.source_id = nested.id;

    main.layers.push_back(footage_layer);
    main.layers.push_back(solid_layer);
    main.layers.push_back(null_layer);
    main.layers.push_back(precomp_layer);

    lunar::ProjectState project;
    project.name = "Benchmark";
    project.assets = {footage, solid};
    project.comps = {main, nested};
    return project;
}

} // namespace

TEST_CASE("Default project is valid and versioned", "[core][project]") {
    const lunar::ProjectState project;
    REQUIRE(lunar::ProjectState::kSchemaVersion == 1);
    REQUIRE(project.schema_version == 1);
    REQUIRE(lunar::is_valid_entity_id(project.id));
    REQUIRE(project.name.empty());
    REQUIRE(project.assets.empty());
    REQUIRE(project.comps.empty());
    REQUIRE(lunar::validate(project).empty());
    REQUIRE(lunar::is_valid(project));
}

TEST_CASE("A populated project validates cleanly", "[core][project]") {
    const lunar::ProjectState project = make_populated_project();
    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    INFO(issues.size());
    REQUIRE(issues.empty());
    REQUIRE(lunar::is_valid(project));
}

TEST_CASE("Schema version must match the core schema", "[core][project]") {
    lunar::ProjectState project;
    project.schema_version = 2;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    const lunar::ValidationIssue* issue = find_issue(issues, "project.schema_version");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "unsupported schema version (expected 1)");
    REQUIRE_FALSE(lunar::is_valid(project));
}

TEST_CASE("Project, asset and comp ids must be nonzero", "[core][project]") {
    lunar::ProjectState project;
    project.id = lunar::kInvalidEntityId;
    project.assets.push_back(make_asset("Clip", AssetKind::Footage));
    project.assets.back().id = lunar::kInvalidEntityId;
    project.comps.push_back(make_comp("Main"));
    project.comps.back().id = lunar::kInvalidEntityId;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(find_issue(issues, "project.id") != nullptr);
    REQUIRE(find_issue(issues, "project.assets[0].id") != nullptr);
    REQUIRE(find_issue(issues, "project.comps[0].id") != nullptr);
}

TEST_CASE("Duplicate asset ids are rejected", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("First", AssetKind::Footage));
    project.assets.push_back(make_asset("Second", AssetKind::Footage));
    project.assets[1].id = project.assets[0].id;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "project.assets[1]");
    REQUIRE(issues.front().message.find("duplicate entity id") != std::string::npos);
}

TEST_CASE("Duplicate comp ids are rejected", "[core][project]") {
    lunar::ProjectState project;
    project.comps.push_back(make_comp("First"));
    project.comps.push_back(make_comp("Second"));
    project.comps[1].id = project.comps[0].id;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "project.comps[1]");
}

TEST_CASE("Ids are unique across assets and comps", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("Clip", AssetKind::Footage));
    project.comps.push_back(make_comp("Main"));
    project.comps[0].id = project.assets[0].id;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "project.comps[0]");
}

TEST_CASE("Project id participates in global uniqueness", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("Clip", AssetKind::Footage));
    project.assets[0].id = project.id;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "project.assets[0]");
    REQUIRE(issues.front().message.find("duplicate entity id") != std::string::npos);
}

TEST_CASE("Nested ids are unique across comps", "[core][project]") {
    lunar::ProjectState project;
    project.comps.push_back(make_comp("First"));
    project.comps.push_back(make_comp("Second"));
    project.comps[0].layers.push_back(make_layer("A", LayerKind::Null));
    project.comps[1].layers.push_back(make_layer("B", LayerKind::Null));
    project.comps[1].layers[0].id = project.comps[0].layers[0].id;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "project.comps[1].layers[0]");
}

TEST_CASE("Footage layers must reference a footage asset", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("Clip", AssetKind::Footage));
    project.assets.push_back(make_asset("Solid", AssetKind::Solid));
    project.comps.push_back(make_comp("Main"));
    project.comps[0].layers.push_back(make_layer("Clip", LayerKind::Footage));
    project.comps[0].layers[0].source_id = project.assets[0].id;
    REQUIRE(lunar::is_valid(project));

    project.comps[0].layers[0].source_id = 987'654'321;
    std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    const lunar::ValidationIssue* issue =
        find_issue(issues, "project.comps[0].layers[0].source_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "source asset not found");

    project.comps[0].layers[0].source_id = project.assets[1].id;
    issues = lunar::validate(project);
    issue = find_issue(issues, "project.comps[0].layers[0].source_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "footage layer must reference a footage asset");

    project.comps[0].layers[0].source_id = lunar::kInvalidEntityId;
    issues = lunar::validate(project);
    issue = find_issue(issues, "project.comps[0].layers[0].source_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "footage layer requires a footage asset source");
}

TEST_CASE("Solid layers must reference a solid asset", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("Clip", AssetKind::Footage));
    project.assets.push_back(make_asset("Solid", AssetKind::Solid));
    project.comps.push_back(make_comp("Main"));
    project.comps[0].layers.push_back(make_layer("Solid", LayerKind::Solid));
    project.comps[0].layers[0].source_id = project.assets[1].id;
    REQUIRE(lunar::is_valid(project));

    project.comps[0].layers[0].source_id = project.assets[0].id;
    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    const lunar::ValidationIssue* issue =
        find_issue(issues, "project.comps[0].layers[0].source_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "solid layer must reference a solid asset");
}

TEST_CASE("Precomp layers must reference a comp", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("Clip", AssetKind::Footage));
    project.comps.push_back(make_comp("Main"));
    project.comps.push_back(make_comp("Nested"));
    project.comps[0].layers.push_back(make_layer("Nested", LayerKind::Precomp));
    project.comps[0].layers[0].source_id = project.comps[1].id;
    REQUIRE(lunar::is_valid(project));

    project.comps[0].layers[0].source_id = project.assets[0].id;
    std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    const lunar::ValidationIssue* issue =
        find_issue(issues, "project.comps[0].layers[0].source_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "precomp source comp not found");

    project.comps[0].layers[0].source_id = lunar::kInvalidEntityId;
    issues = lunar::validate(project);
    issue = find_issue(issues, "project.comps[0].layers[0].source_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "precomp layer requires a comp source");
}

TEST_CASE("Layer kinds without sources reject a source reference", "[core][project]") {
    for (const LayerKind kind : {LayerKind::Adjustment, LayerKind::Null, LayerKind::Text,
                                 LayerKind::Shape, LayerKind::Camera3D, LayerKind::Light3D,
                                 LayerKind::Mesh3D, LayerKind::ParticleSystem3D}) {
        CAPTURE(static_cast<int>(kind));
        lunar::ProjectState project;
        project.assets.push_back(make_asset("Clip", AssetKind::Footage));
        project.comps.push_back(make_comp("Main"));
        project.comps[0].layers.push_back(make_layer("Layer", kind));
        project.comps[0].layers[0].source_id = project.assets[0].id;

        const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
        const lunar::ValidationIssue* issue =
            find_issue(issues, "project.comps[0].layers[0].source_id");
        REQUIRE(issue != nullptr);
        REQUIRE(issue->message == "layer kind does not accept a source");
    }
}

TEST_CASE("Precomp cycles are rejected", "[core][project]") {
    lunar::ProjectState project;
    project.comps.push_back(make_comp("First"));
    project.comps.push_back(make_comp("Second"));
    project.comps[0].layers.push_back(make_layer("To Second", LayerKind::Precomp));
    project.comps[0].layers[0].source_id = project.comps[1].id;
    project.comps[1].layers.push_back(make_layer("To First", LayerKind::Precomp));
    project.comps[1].layers[0].source_id = project.comps[0].id;

    std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "project.comps[1]");
    REQUIRE(issues.front().message == "precomp cycle detected");
    REQUIRE_FALSE(lunar::is_valid(project));

    project.comps[1].layers.clear();
    REQUIRE(lunar::is_valid(project));
}

TEST_CASE("A precomp cannot contain itself", "[core][project]") {
    lunar::ProjectState project;
    project.comps.push_back(make_comp("Recursive"));
    project.comps[0].layers.push_back(make_layer("Self", LayerKind::Precomp));
    project.comps[0].layers[0].source_id = project.comps[0].id;

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "project.comps[0]");
    REQUIRE(issues.front().message == "precomp cycle detected");
}

TEST_CASE("Asset numeric fields are validated", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("Clip", AssetKind::Footage));
    project.assets[0].width = -1;
    project.assets[0].duration = -1;
    project.assets[0].frame_rate = lunar::RationalFps{0, 1};
    project.assets[0].color = glm::dvec4{0.0, 0.0, std::numeric_limits<double>::quiet_NaN(), 1.0};

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(project);
    REQUIRE(find_issue(issues, "project.assets[0].width") != nullptr);
    REQUIRE(find_issue(issues, "project.assets[0].duration") != nullptr);
    REQUIRE(find_issue(issues, "project.assets[0].frame_rate") != nullptr);
    REQUIRE(find_issue(issues, "project.assets[0].color") != nullptr);

    project.assets[0].kind = static_cast<AssetKind>(99);
    REQUIRE(find_issue(lunar::validate(project), "project.assets[0].kind") != nullptr);
}

TEST_CASE("Audio assets are allowed without a layer reference", "[core][project]") {
    lunar::ProjectState project;
    project.assets.push_back(make_asset("Voiceover", AssetKind::Audio));
    project.assets[0].width = 0;
    project.assets[0].height = 0;
    project.comps.push_back(make_comp("Main"));
    REQUIRE(lunar::is_valid(project));
}

TEST_CASE("Nested comp invalidity fails project validation", "[core][project]") {
    lunar::ProjectState project;
    project.comps.push_back(make_comp("Main"));
    project.comps[0].width = 0;
    REQUIRE_FALSE(lunar::is_valid(project));
    REQUIRE(find_issue(lunar::validate(project), "project.comps[0].width") != nullptr);
}

TEST_CASE("Project copies are equal and keep their ids", "[core][project]") {
    const lunar::ProjectState project = make_populated_project();
    lunar::ProjectState copy = project;

    REQUIRE(copy == project);
    REQUIRE(copy.id == project.id);
    REQUIRE(copy.schema_version == project.schema_version);
    REQUIRE(copy.comps.at(0).id == project.comps.at(0).id);
    REQUIRE(copy.comps.at(0).layers.at(0).id == project.comps.at(0).layers.at(0).id);
    REQUIRE(copy.assets.at(0).id == project.assets.at(0).id);

    copy.name = "Changed";
    REQUIRE(copy != project);
    REQUIRE(copy.comps.at(0).layers.at(0).id == project.comps.at(0).layers.at(0).id);

    copy.comps.at(0).layers.at(0).name = "Renamed";
    REQUIRE(copy.comps.at(0).layers.at(0).name == "Renamed");
    REQUIRE(project.comps.at(0).layers.at(0).name == "Clip");
}

TEST_CASE("Project validation is deterministic", "[core][project]") {
    lunar::ProjectState project = make_populated_project();
    project.schema_version = 9;
    project.assets[1].id = project.assets[0].id;
    project.comps[0].layers[0].source_id = 42;

    const std::vector<lunar::ValidationIssue> first = lunar::validate(project);
    const std::vector<lunar::ValidationIssue> second = lunar::validate(project);
    REQUIRE_FALSE(first.empty());
    REQUIRE(first == second);
    REQUIRE(lunar::is_valid(project) == first.empty());
}
