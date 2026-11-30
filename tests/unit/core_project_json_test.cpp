#include <catch2/catch_test_macros.hpp>

#include "lunar/core/project_json.hpp"
#include "lunar/core/validate.hpp"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

using lunar::AssetKind;
using lunar::BlendMode;
using lunar::InterpMode;
using lunar::LayerKind;
using lunar::ProjectState;
using lunar::TimeTicks;
using lunar::TrackMatteMode;

[[nodiscard]] lunar::AnimatedProperty property(
    std::string name,
    lunar::PropValue base) {
    return lunar::make_animated_property(std::move(name), std::move(base));
}

[[nodiscard]] ProjectState make_project() {
    ProjectState project;
    project.id = 0x8000'0000'0000'0001ULL;
    project.name = "Lunar \xF0\x9F\x8C\x99";

    lunar::Asset footage;
    footage.id = 0x8000'0000'0000'0002ULL;
    footage.name = "Clip";
    footage.kind = AssetKind::Footage;
    footage.source_path = "/media/\xE7\xBA\xBF\xE7\xB7\xBF.mov";
    footage.width = 1920;
    footage.height = 1080;
    footage.frame_rate = {30000, 1001};
    footage.duration = lunar::kTicksPerSecond * 10;
    project.assets.push_back(footage);

    lunar::Asset solid;
    solid.id = 0x8000'0000'0000'0003ULL;
    solid.name = "Solid";
    solid.kind = AssetKind::Solid;
    solid.color = {0.25, 0.5, 0.75, 1.0};
    project.assets.push_back(solid);

    lunar::Asset audio;
    audio.id = 0x8000'0000'0000'0004ULL;
    audio.name = "Audio";
    audio.kind = AssetKind::Audio;
    audio.source_path = "/media/audio.wav";
    audio.duration = lunar::kTicksPerSecond * 10;
    project.assets.push_back(audio);

    lunar::CompState nested;
    nested.id = 0x8000'0000'0000'0005ULL;
    nested.name = "Nested";
    nested.duration = lunar::kTicksPerSecond * 5;
    nested.work_area_end = nested.duration;
    project.comps.push_back(nested);

    lunar::CompState main;
    main.id = 0x8000'0000'0000'0006ULL;
    main.name = "Main";
    main.width = 1080;
    main.height = 1080;
    main.pixel_aspect_ratio = 1.25;
    main.frame_rate = {60000, 1001};
    main.duration = std::numeric_limits<TimeTicks>::max();
    main.work_area_start = 0;
    main.work_area_end = main.duration;
    main.background_color = {0.01, 0.02, 0.03, 1.0};

    lunar::LayerState control;
    control.id = 0x8000'0000'0000'0007ULL;
    control.name = "Control";
    control.kind = LayerKind::Null;
    control.shy = true;

    lunar::LayerState clip;
    clip.id = 0x8000'0000'0000'0008ULL;
    clip.name = "Clip";
    clip.kind = LayerKind::Footage;
    clip.source_id = footage.id;
    clip.parent_id = control.id;
    clip.track_matte_layer_id = 0x8000'0000'0000'000AULL;
    clip.mode = TrackMatteMode::LumaInverted;
    clip.blend = BlendMode::Screen;
    clip.effects_enabled = false;
    clip.motion_blur = true;
    clip.frame_blend = true;
    clip.collapse_transformations = true;
    clip.three_d = true;
    clip.solo = true;
    clip.locked = true;
    clip.time_stretch = -50.0;
    clip.in_point = -lunar::kTicksPerSecond;
    clip.out_point = main.duration;
    clip.start_time = 123;
    clip.transform.auto_orient = true;

    lunar::Keyframe position_start;
    position_start.time = std::numeric_limits<TimeTicks>::min();
    position_start.value = lunar::make_vec3({0.0, 0.0, 0.0});
    position_start.in_interp = InterpMode::Bezier;
    position_start.out_interp = InterpMode::Bezier;
    position_start.in_tangent = {0.01, -2.0};
    position_start.out_tangent = {1.0, 3.0};
    position_start.spatial_out = {10.0, 20.0, 30.0};
    position_start.roving = true;
    lunar::Keyframe position_end;
    position_end.time = std::numeric_limits<TimeTicks>::max();
    position_end.value = lunar::make_vec3({100.0, 200.0, 300.0});
    position_end.in_tangent = {0.5, 4.0};
    clip.transform.position.keyframes = {position_start, position_end};

    lunar::Keyframe opacity_key;
    opacity_key.time = 0;
    opacity_key.value = lunar::make_number(25.0);
    opacity_key.out_interp = InterpMode::Hold;
    clip.opacity.keyframes = {opacity_key};

    lunar::MaskPath mask;
    mask.id = 0x8000'0000'0000'0009ULL;
    mask.name = "Mask";
    mask.inverted = true;
    mask.vertices = {
        {{0.0, 0.0}, {1.0, 2.0}, {3.0, 4.0}, false},
        {{10.0, 0.0}, {5.0, 6.0}, {7.0, 8.0}, true},
        {{10.0, 10.0}, {9.0, 10.0}, {11.0, 12.0}, false},
    };
    lunar::MaskShapeKeyframe shape;
    shape.time = 42;
    shape.vertices = mask.vertices;
    shape.closed = false;
    mask.shape_keyframes = {shape};
    mask.feather.keyframes.push_back(lunar::Keyframe{0, lunar::make_number(2.0)});
    clip.masks.push_back(mask);

    lunar::EffectInstance effect;
    effect.id = 0x8000'0000'0000'000BULL;
    effect.match_name = "fx.test";
    effect.name = "Effect";
    effect.enabled = false;
    effect.parameters.push_back(property("number", lunar::make_number(-0.0)));
    effect.parameters.push_back(property("vec2", lunar::make_vec2({1.0, 2.0})));
    effect.parameters.push_back(property("vec3", lunar::make_vec3({3.0, 4.0, 5.0})));
    effect.parameters.push_back(property("vec4", lunar::make_vec4({6.0, 7.0, 8.0, 9.0})));
    effect.parameters.push_back(property("bool", lunar::make_bool(true)));
    effect.parameters.push_back(property("text", lunar::make_text("\xCE\xA9")));
    lunar::CurveLUT curve;
    curve.samples[0] = -0.5F;
    curve.samples[255] = 2.0F;
    effect.parameters.push_back(property("curve", lunar::make_curve(curve)));
    clip.effects.push_back(effect);

    lunar::Modifier3D modifier;
    modifier.id = 0x8000'0000'0000'000CULL;
    modifier.match_name = "mod.bend";
    modifier.name = "Bend";
    modifier.enabled = false;
    modifier.parameters.push_back(property("amount", lunar::make_number(45.0)));
    clip.modifiers.push_back(modifier);
    clip.opacity.expression_js = "100";
    clip.opacity.expression_enabled = true;

    lunar::LayerState solid_layer;
    solid_layer.id = 0x8000'0000'0000'000AULL;
    solid_layer.name = "Matte";
    solid_layer.kind = LayerKind::Solid;
    solid_layer.source_id = solid.id;

    lunar::LayerState precomp;
    precomp.id = 0x8000'0000'0000'000DULL;
    precomp.name = "Nested";
    precomp.kind = LayerKind::Precomp;
    precomp.source_id = nested.id;

    main.layers = {clip, control, solid_layer, precomp};
    project.comps.push_back(main);
    return project;
}

[[nodiscard]] bool contains_null(const nlohmann::json& value) {
    if (value.is_null()) {
        return true;
    }
    if (value.is_array()) {
        for (const auto& item : value) {
            if (contains_null(item)) {
                return true;
            }
        }
    } else if (value.is_object()) {
        for (const auto& item : value.items()) {
            if (contains_null(item.value())) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

TEST_CASE("Populated project roundtrips exactly", "[core][json]") {
    const ProjectState project = make_project();
    REQUIRE(lunar::is_valid(project));

    const std::string text = lunar::serialize_project(project);
    const ProjectState restored = lunar::deserialize_project(text);

    REQUIRE(restored == project);
    REQUIRE(lunar::serialize_project(restored) == text);
    REQUIRE(text.find('\n') != std::string::npos);
    REQUIRE(text.find("\"schema_version\": 1") != std::string::npos);
    REQUIRE_FALSE(contains_null(lunar::project_to_json(project)));
}

TEST_CASE("Layer quality persists and defaults to Best in older projects", "[core][json]") {
    auto project = make_project();
    project.comps[1].layers[0].quality = lunar::LayerQuality::Draft;

    auto json = lunar::project_to_json(project);
    auto& layer = json["comps"][1]["layers"][0];
    REQUIRE(json["schema_version"] == 1);
    REQUIRE(layer["quality"] == "draft");
    REQUIRE(lunar::project_from_json(json) == project);

    layer.erase("quality");
    project.comps[1].layers[0].quality = lunar::LayerQuality::Best;
    REQUIRE(lunar::project_from_json(json) == project);
    REQUIRE(lunar::deserialize_project(lunar::serialize_project(project)) == project);

    layer["quality"] = "unknown";
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);
}

TEST_CASE("Empty project roundtrips", "[core][json]") {
    const ProjectState project;
    const ProjectState restored = lunar::deserialize_project(lunar::serialize_project(project));
    REQUIRE(restored == project);
}

TEST_CASE("High ids and extreme integer times survive JSON", "[core][json]") {
    const ProjectState restored = lunar::deserialize_project(lunar::serialize_project(make_project()));
    REQUIRE(restored.id == 0x8000'0000'0000'0001ULL);
    REQUIRE(restored.comps[1].duration == std::numeric_limits<TimeTicks>::max());
    REQUIRE(restored.comps[1].layers[0].transform.position.keyframes.front().time
            == std::numeric_limits<TimeTicks>::min());
    REQUIRE(restored.comps[1].layers[0].transform.position.keyframes.back().time
            == std::numeric_limits<TimeTicks>::max());
}

TEST_CASE("Malformed JSON is rejected", "[core][json]") {
    REQUIRE_THROWS(lunar::deserialize_project("{"));
}

TEST_CASE("Missing required fields are rejected", "[core][json]") {
    auto json = lunar::project_to_json(make_project());
    json.erase("comps");
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);
}

TEST_CASE("Unknown enum strings are rejected", "[core][json]") {
    auto json = lunar::project_to_json(make_project());
    json["comps"][1]["layers"][0]["kind"] = "not_a_layer_kind";
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);
}

TEST_CASE("Unknown property value tags are rejected", "[core][json]") {
    auto json = lunar::project_to_json(make_project());
    json["comps"][1]["layers"][0]["effects"][0]["parameters"][0]["base_value"]["type"] = "mystery";
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);
}

TEST_CASE("Malformed property payloads are rejected", "[core][json]") {
    auto json = lunar::project_to_json(make_project());
    json["comps"][1]["layers"][0]["effects"][0]["parameters"][2]["base_value"]["value"][1] = "bad";
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);

    json = lunar::project_to_json(make_project());
    json["comps"][1]["layers"][0]["effects"][0]["parameters"][6]["base_value"]["value"][0] = "bad";
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);
}

TEST_CASE("Schema and model validation run during load", "[core][json]") {
    auto json = lunar::project_to_json(make_project());
    json["schema_version"] = 2;
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);

    json = lunar::project_to_json(make_project());
    json["comps"][1]["width"] = 0;
    REQUIRE_THROWS_AS(lunar::project_from_json(json), std::invalid_argument);
}

TEST_CASE("Serialization rejects invalid projects", "[core][json]") {
    ProjectState project = make_project();
    project.id = lunar::kInvalidEntityId;
    REQUIRE_THROWS_AS(lunar::serialize_project(project), std::invalid_argument);
    REQUIRE_THROWS_AS(lunar::project_to_json(project), std::invalid_argument);
}
