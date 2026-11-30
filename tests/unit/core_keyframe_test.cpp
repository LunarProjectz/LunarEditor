#include <catch2/catch_test_macros.hpp>

#include "lunar/core/keyframe.hpp"
#include "lunar/core/validate.hpp"

#include <limits>
#include <string_view>
#include <vector>

namespace {

using lunar::InterpMode;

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

[[nodiscard]] lunar::Keyframe keyframe_with_influence(double influence) {
    lunar::Keyframe keyframe;
    keyframe.in_tangent.influence = influence;
    return keyframe;
}

} // namespace

TEST_CASE("Keyframe defaults describe a linear key at tick zero", "[core][keyframe]") {
    const lunar::Keyframe keyframe;
    REQUIRE(keyframe.time == 0);
    REQUIRE(keyframe.value == lunar::make_number(0.0));
    REQUIRE(keyframe.in_interp == InterpMode::Linear);
    REQUIRE(keyframe.out_interp == InterpMode::Linear);
    REQUIRE(keyframe.in_tangent.influence == 1.0 / 3.0);
    REQUIRE(keyframe.in_tangent.speed == 0.0);
    REQUIRE(keyframe.out_tangent.influence == 1.0 / 3.0);
    REQUIRE(keyframe.out_tangent.speed == 0.0);
    REQUIRE(keyframe.spatial_in == glm::dvec3(0.0));
    REQUIRE(keyframe.spatial_out == glm::dvec3(0.0));
    REQUIRE_FALSE(keyframe.roving);
}

TEST_CASE("Keyframe equality covers every field", "[core][keyframe]") {
    const lunar::Keyframe base;
    lunar::Keyframe other = base;
    REQUIRE(other == base);

    other.time = 10;
    REQUIRE(other != base);

    other = base;
    other.value = lunar::make_number(2.0);
    REQUIRE(other != base);

    other = base;
    other.in_interp = InterpMode::Hold;
    REQUIRE(other != base);

    other = base;
    other.out_interp = InterpMode::Bezier;
    REQUIRE(other != base);

    other = base;
    other.in_tangent.speed = 1.0;
    REQUIRE(other != base);

    other = base;
    other.out_tangent.influence = 1.0;
    REQUIRE(other != base);

    other = base;
    other.spatial_in = glm::dvec3(1.0, 2.0, 3.0);
    REQUIRE(other != base);

    other = base;
    other.spatial_out = glm::dvec3(0.0, 0.0, 1.0);
    REQUIRE(other != base);

    other = base;
    other.roving = true;
    REQUIRE(other != base);
}

TEST_CASE("AnimatedProperty starts unanimated", "[core][keyframe]") {
    const lunar::AnimatedProperty property;
    REQUIRE(lunar::is_valid_entity_id(property.id));
    REQUIRE(property.match_name.empty());
    REQUIRE(property.base_value == lunar::make_number(0.0));
    REQUIRE(property.keyframes.empty());
    REQUIRE(property.expression_js.empty());
    REQUIRE_FALSE(property.expression_enabled);
    REQUIRE_FALSE(property.is_animated());

    lunar::AnimatedProperty animated = property;
    animated.keyframes.push_back(lunar::Keyframe{});
    REQUIRE(animated.is_animated());
    REQUIRE(animated.keyframes.size() == 1);
}

TEST_CASE("AnimatedProperty equality covers keyframes and expressions", "[core][keyframe]") {
    const lunar::AnimatedProperty property =
        lunar::make_animated_property("lunar.transform.position", lunar::make_vec3(glm::dvec3{1.0}));
    lunar::AnimatedProperty other = property;
    REQUIRE(other == property);

    other.keyframes.push_back(lunar::Keyframe{});
    REQUIRE(other != property);

    other = property;
    other.expression_js = "value + 1";
    REQUIRE(other != property);

    other = property;
    other.expression_enabled = true;
    REQUIRE(other != property);

    other = property;
    other.base_value = lunar::make_vec3(glm::dvec3{2.0});
    REQUIRE(other != property);
}

TEST_CASE("make_animated_property sets the name and base value", "[core][keyframe]") {
    const lunar::AnimatedProperty property =
        lunar::make_animated_property("lunar.transform.scale", lunar::make_vec3(glm::dvec3{100.0}));

    REQUIRE(property.match_name == "lunar.transform.scale");
    REQUIRE(property.base_value == lunar::make_vec3(glm::dvec3{100.0}));
    REQUIRE(lunar::is_valid_entity_id(property.id));
    REQUIRE(property.keyframes.empty());
}

TEST_CASE("Default keyframes and properties with names validate", "[core][keyframe]") {
    REQUIRE(lunar::validate(lunar::Keyframe{}).empty());

    const lunar::AnimatedProperty property =
        lunar::make_animated_property("lunar.transform.position", lunar::make_vec3(glm::dvec3{0.0}));
    REQUIRE(lunar::validate(property).empty());
}

TEST_CASE("Tangent influence is bounded to [0.01, 1]", "[core][keyframe]") {
    for (const double influence : {0.01, 1.0 / 3.0, 0.5, 1.0}) {
        CAPTURE(influence);
        REQUIRE(lunar::validate(keyframe_with_influence(influence)).empty());
    }

    for (const double influence : {0.0, 0.009, -0.5, 1.001, 2.0}) {
        CAPTURE(influence);
        const std::vector<lunar::ValidationIssue> issues =
            lunar::validate(keyframe_with_influence(influence));
        const lunar::ValidationIssue* issue =
            find_issue(issues, "keyframe.in_tangent.influence");
        REQUIRE(issue != nullptr);
        REQUIRE(issue->message == "influence must be within [0.01, 1]");
    }
}

TEST_CASE("Tangent influence and speed must be finite", "[core][keyframe]") {
    lunar::Keyframe keyframe;
    keyframe.in_tangent.influence = std::numeric_limits<double>::quiet_NaN();
    keyframe.out_tangent.speed = std::numeric_limits<double>::infinity();

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(keyframe);
    const lunar::ValidationIssue* influence = find_issue(issues, "keyframe.in_tangent.influence");
    const lunar::ValidationIssue* speed = find_issue(issues, "keyframe.out_tangent.speed");
    REQUIRE(influence != nullptr);
    REQUIRE(influence->message == "influence must be finite");
    REQUIRE(speed != nullptr);
    REQUIRE(speed->message == "speed must be finite");
}

TEST_CASE("Keyframe values and spatial handles must be finite", "[core][keyframe]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();

    lunar::Keyframe keyframe;
    keyframe.value = lunar::make_number(nan);
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.value") != nullptr);

    keyframe = lunar::Keyframe{};
    keyframe.value = lunar::make_vec3(glm::dvec3{0.0, nan, 0.0});
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.value") != nullptr);

    keyframe = lunar::Keyframe{};
    keyframe.value = lunar::make_vec4(glm::dvec4{0.0, 0.0, 0.0, nan});
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.value") != nullptr);

    keyframe = lunar::Keyframe{};
    lunar::CurveLUT curve;
    curve.samples[3] = std::numeric_limits<float>::infinity();
    keyframe.value = lunar::make_curve(curve);
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.value") != nullptr);

    keyframe = lunar::Keyframe{};
    keyframe.spatial_in = glm::dvec3{nan, 0.0, 0.0};
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.spatial_in") != nullptr);

    keyframe = lunar::Keyframe{};
    keyframe.spatial_out = glm::dvec3{0.0, 0.0, nan};
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.spatial_out") != nullptr);

    keyframe = lunar::Keyframe{};
    keyframe.value = lunar::make_text("not a number");
    REQUIRE(lunar::validate(keyframe).empty());
}

TEST_CASE("Keyframe interpolation modes must be known", "[core][keyframe]") {
    lunar::Keyframe keyframe;
    keyframe.in_interp = static_cast<InterpMode>(3);
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.in_interp") != nullptr);

    keyframe = lunar::Keyframe{};
    keyframe.out_interp = static_cast<InterpMode>(99);
    REQUIRE(find_issue(lunar::validate(keyframe), "keyframe.out_interp") != nullptr);
}

TEST_CASE("Keyframe times must be strictly ascending and unique", "[core][keyframe]") {
    const lunar::AnimatedProperty base =
        lunar::make_animated_property("lunar.transform.opacity", lunar::make_number(100.0));

    lunar::AnimatedProperty property = base;
    property.keyframes = {lunar::Keyframe{}, lunar::Keyframe{}};
    std::vector<lunar::ValidationIssue> issues = lunar::validate(property);
    REQUIRE(issues.size() == 1);
    REQUIRE(issues.front().path == "property.keyframes[1]");
    REQUIRE(issues.front().message == "keyframe times must be strictly ascending and unique");

    property = base;
    lunar::Keyframe late;
    late.time = 10;
    lunar::Keyframe early;
    early.time = 5;
    property.keyframes = {late, early};
    REQUIRE(find_issue(lunar::validate(property), "property.keyframes[1]") != nullptr);

    property = base;
    lunar::Keyframe first;
    first.time = -10;
    lunar::Keyframe second;
    second.time = 0;
    lunar::Keyframe third;
    third.time = 10;
    property.keyframes = {first, second, third};
    REQUIRE(lunar::validate(property).empty());
}

TEST_CASE("AnimatedProperty requires a nonzero id and a match name", "[core][keyframe]") {
    lunar::AnimatedProperty property =
        lunar::make_animated_property("lunar.transform.position", lunar::make_vec3(glm::dvec3{0.0}));
    property.id = lunar::kInvalidEntityId;
    property.match_name.clear();

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(property);
    REQUIRE(find_issue(issues, "property.id") != nullptr);
    REQUIRE(find_issue(issues, "property.match_name") != nullptr);
}

TEST_CASE("AnimatedProperty base values must be finite", "[core][keyframe]") {
    lunar::AnimatedProperty property =
        lunar::make_animated_property("lunar.transform.opacity", lunar::make_number(100.0));
    property.base_value = lunar::make_number(std::numeric_limits<double>::quiet_NaN());

    const std::vector<lunar::ValidationIssue> issues = lunar::validate(property);
    REQUIRE(find_issue(issues, "property.base_value") != nullptr);
    REQUIRE(issues.size() == 1);
}
