#include <catch2/catch_test_macros.hpp>

#include "lunar/core/scene.hpp"
#include "lunar/core/validate.hpp"

#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using lunar::BlendMode;
using lunar::LayerKind;
using lunar::TrackMatteMode;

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

[[nodiscard]] lunar::CompState make_timed_comp() {
    lunar::CompState comp;
    comp.name = "Main";
    comp.duration = lunar::kTicksPerSecond * 10;
    comp.work_area_start = 0;
    comp.work_area_end = comp.duration;
    return comp;
}

} // namespace

TEST_CASE("Scene enums keep the specified order", "[core][scene]") {
    REQUIRE(static_cast<int>(LayerKind::Footage) == 0);
    REQUIRE(static_cast<int>(LayerKind::Solid) == 1);
    REQUIRE(static_cast<int>(LayerKind::Adjustment) == 2);
    REQUIRE(static_cast<int>(LayerKind::Null) == 3);
    REQUIRE(static_cast<int>(LayerKind::Text) == 4);
    REQUIRE(static_cast<int>(LayerKind::Shape) == 5);
    REQUIRE(static_cast<int>(LayerKind::Precomp) == 6);
    REQUIRE(static_cast<int>(LayerKind::Camera3D) == 7);
    REQUIRE(static_cast<int>(LayerKind::Light3D) == 8);
    REQUIRE(static_cast<int>(LayerKind::Mesh3D) == 9);
    REQUIRE(static_cast<int>(LayerKind::ParticleSystem3D) == 10);

    REQUIRE(static_cast<int>(BlendMode::Normal) == 0);
    REQUIRE(static_cast<int>(BlendMode::SoftLight) == 5);
    REQUIRE(static_cast<int>(BlendMode::SilhouetteAlpha) == 13);
    REQUIRE(static_cast<int>(BlendMode::StencilAlpha) == 14);

    REQUIRE(static_cast<int>(TrackMatteMode::None) == 0);
    REQUIRE(static_cast<int>(TrackMatteMode::Alpha) == 1);
    REQUIRE(static_cast<int>(TrackMatteMode::AlphaInverted) == 2);
    REQUIRE(static_cast<int>(TrackMatteMode::Luma) == 3);
    REQUIRE(static_cast<int>(TrackMatteMode::LumaInverted) == 4);

    REQUIRE(static_cast<int>(lunar::AssetKind::Footage) == 0);
    REQUIRE(static_cast<int>(lunar::AssetKind::Solid) == 1);
    REQUIRE(static_cast<int>(lunar::AssetKind::Audio) == 2);
}

TEST_CASE("Default comp and layer validate", "[core][scene]") {
    const lunar::CompState comp;
    REQUIRE(comp.width == 1920);
    REQUIRE(comp.height == 1080);
    REQUIRE(comp.pixel_aspect_ratio == 1.0);
    REQUIRE(comp.frame_rate == lunar::RationalFps{24, 1});
    REQUIRE(comp.duration == 0);
    REQUIRE(comp.background_color == glm::dvec4(0.0, 0.0, 0.0, 1.0));
    REQUIRE(comp.work_area_start == 0);
    REQUIRE(comp.work_area_end == 0);
    REQUIRE(comp.layers.empty());
    REQUIRE(lunar::validate(comp).empty());

    const lunar::LayerState layer;
    REQUIRE(layer.kind == LayerKind::Footage);
    REQUIRE(layer.source_id == lunar::kInvalidEntityId);
    REQUIRE(layer.parent_id == lunar::kInvalidEntityId);
    REQUIRE(layer.track_matte_layer_id == lunar::kInvalidEntityId);
    REQUIRE(layer.mode == TrackMatteMode::None);
    REQUIRE(layer.blend == BlendMode::Normal);
    REQUIRE(layer.enabled);
    REQUIRE(layer.effects_enabled);
    REQUIRE_FALSE(layer.motion_blur);
    REQUIRE_FALSE(layer.frame_blend);
    REQUIRE_FALSE(layer.collapse_transformations);
    REQUIRE_FALSE(layer.three_d);
    REQUIRE_FALSE(layer.solo);
    REQUIRE_FALSE(layer.locked);
    REQUIRE_FALSE(layer.shy);
    REQUIRE(layer.time_stretch == 1.0);
    REQUIRE(layer.transform.scale.base_value == lunar::make_vec3(glm::dvec3{100.0}));
    REQUIRE(layer.opacity.base_value == lunar::make_number(100.0));
    REQUIRE(lunar::validate(layer).empty());
}

TEST_CASE("A populated comp validates cleanly", "[core][scene]") {
    lunar::CompState comp = make_timed_comp();

    lunar::LayerState background = make_layer("Background", LayerKind::Solid);
    background.blend = BlendMode::Normal;
    background.transform.position.base_value = lunar::make_vec3(glm::dvec3{960.0, 540.0, 0.0});

    lunar::LayerState control = make_layer("Control", LayerKind::Null);

    lunar::LayerState child = make_layer("Child", LayerKind::Adjustment);
    child.parent_id = control.id;
    child.mode = TrackMatteMode::Alpha;
    child.track_matte_layer_id = background.id;
    child.blend = BlendMode::SoftLight;
    child.three_d = true;
    child.motion_blur = true;

    lunar::Keyframe opacity_key;
    opacity_key.time = 0;
    opacity_key.value = lunar::make_number(50.0);
    lunar::Keyframe opacity_key_end;
    opacity_key_end.time = lunar::kTicksPerSecond;
    opacity_key_end.value = lunar::make_number(100.0);
    child.opacity.keyframes = {opacity_key, opacity_key_end};

    lunar::MaskPath mask;
    mask.name = "Mask 1";
    lunar::MaskVertex vertex;
    vertex.position = glm::dvec2{0.0, 0.0};
    vertex.out_tangent = glm::dvec2{10.0, 0.0};
    mask.vertices.push_back(vertex);
    mask.shape_keyframes.push_back(lunar::MaskShapeKeyframe{});
    child.masks.push_back(mask);

    lunar::EffectInstance effect;
    effect.match_name = "lunar.fx.brightness_contrast";
    effect.name = "Brightness & Contrast";
    effect.parameters.push_back(
        lunar::make_animated_property("lunar.fx.brightness", lunar::make_number(0.0)));
    child.effects.push_back(effect);

    lunar::Modifier3D modifier;
    modifier.match_name = "lunar.mod.bend";
    modifier.name = "Bend";
    modifier.parameters.push_back(
        lunar::make_animated_property("lunar.mod.bend.angle", lunar::make_number(0.0)));
    child.modifiers.push_back(modifier);

    comp.layers.push_back(background);
    comp.layers.push_back(control);
    comp.layers.push_back(child);

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(comp);
    INFO(issues.size());
    REQUIRE(issues.empty());
}

TEST_CASE("Comp dimensions and pixel aspect ratio must be positive", "[core][scene]") {
    lunar::CompState comp;
    comp.width = 0;
    REQUIRE(find_issue(lunar::validate(comp), "comp.width") != nullptr);

    comp = lunar::CompState{};
    comp.height = -1;
    REQUIRE(find_issue(lunar::validate(comp), "comp.height") != nullptr);

    comp = lunar::CompState{};
    comp.pixel_aspect_ratio = 0.0;
    REQUIRE(find_issue(lunar::validate(comp), "comp.pixel_aspect_ratio") != nullptr);

    comp = lunar::CompState{};
    comp.pixel_aspect_ratio = std::numeric_limits<double>::quiet_NaN();
    REQUIRE(find_issue(lunar::validate(comp), "comp.pixel_aspect_ratio") != nullptr);
}

TEST_CASE("Comp duration and work area stay consistent", "[core][scene]") {
    lunar::CompState comp;
    comp.duration = -1;
    REQUIRE(find_issue(lunar::validate(comp), "comp.duration") != nullptr);

    comp = lunar::CompState{};
    comp.work_area_start = -1;
    REQUIRE(find_issue(lunar::validate(comp), "comp.work_area_start") != nullptr);

    comp = lunar::CompState{};
    comp.work_area_start = 100;
    comp.work_area_end = 50;
    REQUIRE(find_issue(lunar::validate(comp), "comp.work_area_end") != nullptr);

    comp = lunar::CompState{};
    comp.duration = 100;
    comp.work_area_end = 101;
    REQUIRE(find_issue(lunar::validate(comp), "comp.work_area_end") != nullptr);

    comp = lunar::CompState{};
    comp.duration = 100;
    comp.work_area_start = 10;
    comp.work_area_end = 100;
    REQUIRE(lunar::validate(comp).empty());
}

TEST_CASE("Comp frame rate and background must be valid", "[core][scene]") {
    lunar::CompState comp;
    comp.frame_rate = lunar::RationalFps{0, 1};
    REQUIRE(find_issue(lunar::validate(comp), "comp.frame_rate") != nullptr);

    comp = lunar::CompState{};
    comp.background_color = glm::dvec4{
        0.0, std::numeric_limits<double>::infinity(), 0.0, 1.0};
    REQUIRE(find_issue(lunar::validate(comp), "comp.background_color") != nullptr);
}

TEST_CASE("Layer parent references must resolve inside the comp", "[core][scene]") {
    lunar::CompState comp;
    lunar::LayerState layer = make_layer("Orphan", LayerKind::Null);
    layer.parent_id = 123'456'789;
    comp.layers.push_back(layer);

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(comp);
    const lunar::ValidationIssue* issue = find_issue(issues, "comp.layers[0].parent_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "parent layer not found in comp");
}

TEST_CASE("Parent cycles are reported once", "[core][scene]") {
    lunar::CompState comp;
    lunar::LayerState first = make_layer("First", LayerKind::Null);
    lunar::LayerState second = make_layer("Second", LayerKind::Null);
    first.parent_id = second.id;
    second.parent_id = first.id;
    comp.layers.push_back(first);
    comp.layers.push_back(second);

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(comp);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "comp.layers[0].parent_id");
    REQUIRE(issues.front().message == "parent cycle detected");
}

TEST_CASE("Self parenting is a cycle", "[core][scene]") {
    lunar::CompState comp;
    lunar::LayerState layer = make_layer("Self", LayerKind::Null);
    layer.parent_id = layer.id;
    comp.layers.push_back(layer);

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(comp);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().message == "parent cycle detected");
}

TEST_CASE("Track matte references must resolve and stay acyclic", "[core][scene]") {
    lunar::CompState comp;
    lunar::LayerState layer = make_layer("Matte user", LayerKind::Null);
    layer.track_matte_layer_id = 123'456'789;
    comp.layers.push_back(layer);

    std::vector<lunar::ValidationIssue> issues = lunar::validate(comp);
    const lunar::ValidationIssue* issue =
        find_issue(issues, "comp.layers[0].track_matte_layer_id");
    REQUIRE(issue != nullptr);
    REQUIRE(issue->message == "track matte layer not found in comp");

    comp = lunar::CompState{};
    lunar::LayerState first = make_layer("First", LayerKind::Null);
    lunar::LayerState second = make_layer("Second", LayerKind::Null);
    first.track_matte_layer_id = second.id;
    second.track_matte_layer_id = first.id;
    comp.layers.push_back(first);
    comp.layers.push_back(second);

    issues = lunar::validate(comp);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "comp.layers[0].track_matte_layer_id");
    REQUIRE(issues.front().message == "track matte cycle detected");
}

TEST_CASE("Duplicate layer ids are rejected", "[core][scene]") {
    lunar::CompState comp;
    lunar::LayerState first = make_layer("First", LayerKind::Null);
    lunar::LayerState second = make_layer("Second", LayerKind::Null);
    second.id = first.id;
    comp.layers.push_back(first);
    comp.layers.push_back(second);

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(comp);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "comp.layers[1]");
    REQUIRE(issues.front().message.find("duplicate entity id") != std::string::npos);
}

TEST_CASE("Nested id collisions inside a layer are rejected", "[core][scene]") {
    lunar::LayerState layer = make_layer("Layer", LayerKind::Null);
    lunar::MaskPath mask;
    mask.id = layer.id;
    layer.masks.push_back(mask);

    const std::vector<lunar::ValidationIssue> layer_issues = lunar::validate(layer);
    REQUIRE(layer_issues.size() == 1);
    REQUIRE(layer_issues.front().path == "layer.masks[0]");
    REQUIRE(layer_issues.front().message.find("duplicate entity id") != std::string::npos);

    lunar::CompState comp;
    comp.layers.push_back(layer);
    REQUIRE(lunar::validate(comp).size() == 1);
}

TEST_CASE("Nested id collisions across layers are rejected", "[core][scene]") {
    lunar::CompState comp;
    lunar::LayerState first = make_layer("First", LayerKind::Null);
    lunar::LayerState second = make_layer("Second", LayerKind::Null);

    lunar::EffectInstance effect;
    effect.match_name = "lunar.fx.invert";
    first.effects.push_back(effect);
    second.opacity.id = effect.id;

    comp.layers.push_back(first);
    comp.layers.push_back(second);

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(comp);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "comp.layers[1].opacity");
}

TEST_CASE("Layer time stretch must be finite and nonzero", "[core][scene]") {
    lunar::LayerState layer = make_layer("Layer", LayerKind::Null);

    layer.time_stretch = 0.0;
    REQUIRE(find_issue(lunar::validate(layer), "layer.time_stretch") != nullptr);

    layer.time_stretch = std::numeric_limits<double>::quiet_NaN();
    REQUIRE(find_issue(lunar::validate(layer), "layer.time_stretch") != nullptr);

    layer.time_stretch = std::numeric_limits<double>::infinity();
    REQUIRE(find_issue(lunar::validate(layer), "layer.time_stretch") != nullptr);

    layer.time_stretch = -2.0;
    REQUIRE(lunar::validate(layer).empty());
}

TEST_CASE("Unknown layer enum values are rejected", "[core][scene]") {
    lunar::LayerState layer = make_layer("Layer", LayerKind::Null);
    layer.kind = static_cast<LayerKind>(99);
    REQUIRE(find_issue(lunar::validate(layer), "layer.kind") != nullptr);

    layer = make_layer("Layer", LayerKind::Null);
    layer.mode = static_cast<TrackMatteMode>(9);
    REQUIRE(find_issue(lunar::validate(layer), "layer.mode") != nullptr);

    layer = make_layer("Layer", LayerKind::Null);
    layer.blend = static_cast<BlendMode>(99);
    REQUIRE(find_issue(lunar::validate(layer), "layer.blend") != nullptr);
}

TEST_CASE("Mask vertices and shape keyframes are validated", "[core][scene]") {
    lunar::MaskPath mask;
    lunar::MaskVertex vertex;
    vertex.position = glm::dvec2{std::numeric_limits<double>::quiet_NaN(), 0.0};
    mask.vertices.push_back(vertex);
    REQUIRE(find_issue(lunar::validate(mask), "mask.vertices[0].position") != nullptr);

    mask = lunar::MaskPath{};
    mask.shape_keyframes.push_back(lunar::MaskShapeKeyframe{});
    mask.shape_keyframes.push_back(lunar::MaskShapeKeyframe{});
    const std::vector<lunar::ValidationIssue> issues = lunar::validate(mask);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "mask.shape_keyframes[1]");
    REQUIRE(issues.front().message == "shape keyframe times must be strictly ascending and unique");
}

TEST_CASE("Effects and modifiers require match names", "[core][scene]") {
    REQUIRE(find_issue(lunar::validate(lunar::EffectInstance{}), "effect.match_name") != nullptr);
    REQUIRE(find_issue(lunar::validate(lunar::Modifier3D{}), "modifier.match_name") != nullptr);

    lunar::EffectInstance effect;
    effect.match_name = "lunar.fx.invert";
    REQUIRE(lunar::validate(effect).empty());

    lunar::Modifier3D modifier;
    modifier.match_name = "lunar.mod.twist";
    REQUIRE(lunar::validate(modifier).empty());
}

TEST_CASE("Effect parameter id collisions are reported at layer scope", "[core][scene]") {
    lunar::LayerState layer = make_layer("Layer", LayerKind::Null);
    lunar::EffectInstance effect;
    effect.match_name = "lunar.fx.invert";
    effect.parameters.push_back(
        lunar::make_animated_property("lunar.fx.invert.amount", lunar::make_number(100.0)));
    effect.parameters.push_back(
        lunar::make_animated_property("lunar.fx.invert.blend", lunar::make_number(0.0)));
    effect.parameters[1].id = effect.parameters[0].id;
    layer.effects.push_back(effect);

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(layer);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "layer.effects[0].parameters[1]");
}
