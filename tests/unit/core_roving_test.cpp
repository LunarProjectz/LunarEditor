#include <catch2/catch_test_macros.hpp>

#include "lunar/core/evaluator.hpp"
#include "lunar/core/keyframe.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace {

using lunar::AnimatedProperty;
using lunar::Keyframe;
using lunar::RovingResolution;
using lunar::TimeTicks;

[[nodiscard]] bool near(double actual, double expected, double tolerance = 1.0e-9) {
    return std::fabs(actual - expected) <= tolerance;
}

[[nodiscard]] Keyframe path_key(TimeTicks time, glm::dvec3 position) {
    Keyframe keyframe;
    keyframe.time = time;
    keyframe.value = lunar::make_vec3(position);
    return keyframe;
}

[[nodiscard]] AnimatedProperty path_property(std::vector<Keyframe> keys) {
    AnimatedProperty property;
    property.match_name = "lunar.test.position";
    property.base_value = lunar::make_vec3(glm::dvec3{0.0});
    property.keyframes = std::move(keys);
    return property;
}

[[nodiscard]] Keyframe roving(Keyframe keyframe) {
    keyframe.roving = true;
    return keyframe;
}

} // namespace

TEST_CASE("Non-spatial properties keep their key times", "[core][roving]") {
    AnimatedProperty property;
    property.match_name = "lunar.test.opacity";
    property.base_value = lunar::make_number(0.0);

    Keyframe first;
    first.time = 0;
    first.value = lunar::make_number(0.0);
    Keyframe middle;
    middle.time = 100;
    middle.value = lunar::make_number(50.0);
    middle.roving = true;
    Keyframe last;
    last.time = 1000;
    last.value = lunar::make_number(100.0);
    property.keyframes = {first, middle, last};

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 100, 1000});
    REQUIRE_FALSE(resolution.changed);
}

TEST_CASE("Properties with fewer than three keys keep their times", "[core][roving]") {
    const AnimatedProperty property =
        path_property({roving(path_key(0, glm::dvec3{0.0})), roving(path_key(100, glm::dvec3{10.0}))});

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 100});
    REQUIRE_FALSE(resolution.changed);
}

TEST_CASE("Mixed vec2/vec3 keys are left alone", "[core][roving]") {
    AnimatedProperty property;
    property.match_name = "lunar.test.mixed";
    property.base_value = lunar::make_vec2(glm::dvec2{0.0});
    Keyframe first;
    first.time = 0;
    first.value = lunar::make_vec2(glm::dvec2{0.0});
    Keyframe middle;
    middle.time = 100;
    middle.value = lunar::make_vec3(glm::dvec3{10.0});
    middle.roving = true;
    Keyframe last;
    last.time = 1000;
    last.value = lunar::make_vec2(glm::dvec2{100.0});
    property.keyframes = {first, middle, last};

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 100, 1000});
    REQUIRE_FALSE(resolution.changed);
}

TEST_CASE("First and last keys are never moved", "[core][roving]") {
    const AnimatedProperty property = path_property({
        roving(path_key(0, glm::dvec3{0.0})),
        roving(path_key(100, glm::dvec3{100.0})),
        roving(path_key(300, glm::dvec3{200.0})),
        roving(path_key(1000, glm::dvec3{400.0})),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times.size() == 4);
    REQUIRE(resolution.times.front() == 0);
    REQUIRE(resolution.times.back() == 1000);
    REQUIRE(resolution.changed);
}

TEST_CASE("Interior times follow arc-length proportions", "[core][roving]") {
    // Segment lengths are 100 and 300, so the middle key sits at 1/4 of the span.
    const AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{0.0, 0.0, 0.0}),
        roving(path_key(100, glm::dvec3{100.0, 0.0, 0.0})),
        path_key(1000, glm::dvec3{400.0, 0.0, 0.0}),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 250, 1000});
    REQUIRE(resolution.changed);
}

TEST_CASE("Equal segment lengths distribute evenly", "[core][roving]") {
    const AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{0.0}),
        roving(path_key(100, glm::dvec3{100.0})),
        roving(path_key(200, glm::dvec3{200.0})),
        path_key(900, glm::dvec3{300.0}),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 300, 600, 900});
    REQUIRE(resolution.changed);
}

TEST_CASE("Zero total length distributes evenly", "[core][roving]") {
    const AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{5.0}),
        roving(path_key(5, glm::dvec3{5.0})),
        roving(path_key(7, glm::dvec3{5.0})),
        path_key(100, glm::dvec3{5.0}),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 33, 67, 100});
    REQUIRE(resolution.changed);
}

TEST_CASE("Roving times round half away from zero", "[core][roving]") {
    // Lengths 1 and 3 put the key at 25% of a 10-tick span: 2.5 -> 3.
    const AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{0.0}),
        roving(path_key(1, glm::dvec3{1.0})),
        path_key(10, glm::dvec3{4.0}),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 3, 10});
}

TEST_CASE("Invalid key times leave the resolution untouched", "[core][roving]") {
    const AnimatedProperty unsorted = path_property({
        path_key(1000, glm::dvec3{0.0}),
        roving(path_key(100, glm::dvec3{100.0})),
        path_key(0, glm::dvec3{200.0}),
    });
    RovingResolution resolution = lunar::resolve_roving_times(unsorted);
    REQUIRE(resolution.times == std::vector<TimeTicks>{1000, 100, 0});
    REQUIRE_FALSE(resolution.changed);

    const AnimatedProperty duplicate = path_property({
        path_key(0, glm::dvec3{0.0}),
        roving(path_key(100, glm::dvec3{100.0})),
        path_key(100, glm::dvec3{200.0}),
    });
    resolution = lunar::resolve_roving_times(duplicate);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 100, 100});
    REQUIRE_FALSE(resolution.changed);
}

TEST_CASE("Rounding collisions stay strictly increasing", "[core][roving]") {
    // Zero-length trailing segments push both interior keys toward the right
    // anchor; the clamp still reserves one tick per key.
    const AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{0.0}),
        roving(path_key(1, glm::dvec3{100.0})),
        roving(path_key(2, glm::dvec3{100.0})),
        path_key(5, glm::dvec3{100.0}),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.changed);
    REQUIRE(resolution.times.size() == 4);
    REQUIRE(resolution.times[0] == 0);
    REQUIRE(resolution.times[3] == 5);
    REQUIRE(resolution.times[1] > resolution.times[0]);
    REQUIRE(resolution.times[2] > resolution.times[1]);
    REQUIRE(resolution.times[3] > resolution.times[2]);
}

TEST_CASE("Non-roving interior keys stay fixed", "[core][roving]") {
    const AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{0.0}),
        roving(path_key(100, glm::dvec3{100.0})),
        path_key(200, glm::dvec3{200.0}),
        roving(path_key(300, glm::dvec3{300.0})),
        path_key(1000, glm::dvec3{500.0}),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times.size() == 5);
    REQUIRE(resolution.times[0] == 0);
    REQUIRE(resolution.times[2] == 200);
    REQUIRE(resolution.times[4] == 1000);

    // First run: lengths 100 and 100 over [0, 200] -> 100.
    REQUIRE(resolution.times[1] == 100);
    // Second run: lengths 100 and 200 over [200, 1000] -> 200 + 800/3 = 466.67 -> 467.
    REQUIRE(resolution.times[3] == 467);
    REQUIRE(resolution.changed);
}

TEST_CASE("Curved segments receive proportionally more time", "[core][roving]") {
    Keyframe first = path_key(0, glm::dvec3{0.0});
    first.spatial_out = glm::dvec3{0.0, 100.0, 0.0};
    const AnimatedProperty property = path_property({
        first,
        roving(path_key(100, glm::dvec3{100.0})),
        path_key(1000, glm::dvec3{200.0}),
    });

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.changed);
    REQUIRE(resolution.times[1] > 500);
    REQUIRE(resolution.times[1] < 1000);
}

TEST_CASE("Resolution reports whether any time moved", "[core][roving]") {
    const AnimatedProperty already_even = path_property({
        path_key(0, glm::dvec3{0.0}),
        roving(path_key(250, glm::dvec3{100.0})),
        path_key(1000, glm::dvec3{400.0}),
    });
    REQUIRE_FALSE(lunar::resolve_roving_times(already_even).changed);

    const AnimatedProperty no_roving = path_property({
        path_key(0, glm::dvec3{0.0}),
        path_key(100, glm::dvec3{100.0}),
        path_key(1000, glm::dvec3{400.0}),
    });
    const RovingResolution resolution = lunar::resolve_roving_times(no_roving);
    REQUIRE_FALSE(resolution.changed);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 100, 1000});
}

TEST_CASE("Resolving roving times does not mutate keyframes", "[core][roving]") {
    AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{0.0}),
        roving(path_key(100, glm::dvec3{100.0})),
        path_key(1000, glm::dvec3{400.0}),
    });

    const std::vector<TimeTicks> before{0, 100, 1000};
    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.changed);

    REQUIRE(property.keyframes.size() == before.size());
    for (std::size_t index = 0; index < before.size(); ++index) {
        REQUIRE(property.keyframes[index].time == before[index]);
    }
}

TEST_CASE("Evaluation uses resolved roving times", "[core][roving]") {
    const AnimatedProperty property = path_property({
        path_key(0, glm::dvec3{0.0, 0.0, 0.0}),
        roving(path_key(10, glm::dvec3{100.0, 0.0, 0.0})),
        path_key(1000, glm::dvec3{400.0, 0.0, 0.0}),
    });

    // The roving key resolves to tick 250, so that tick is an exact key time.
    const lunar::PropValue at_resolved_key =
        lunar::evaluate_property_value_only(property, 250);
    REQUIRE(at_resolved_key == lunar::make_vec3(glm::dvec3{100.0, 0.0, 0.0}));

    // The original key time now falls inside the first segment.
    const lunar::PropValue at_original_key =
        lunar::evaluate_property_value_only(property, 10);
    const glm::dvec3 value = std::get<glm::dvec3>(at_original_key);
    REQUIRE(near(value.x, 4.0));
    REQUIRE(near(value.y, 0.0));
    REQUIRE(near(value.z, 0.0));
}

TEST_CASE("Vec2 properties also rove", "[core][roving]") {
    AnimatedProperty property;
    property.match_name = "lunar.test.vec2";
    property.base_value = lunar::make_vec2(glm::dvec2{0.0});

    Keyframe first;
    first.time = 0;
    first.value = lunar::make_vec2(glm::dvec2{0.0});
    Keyframe middle;
    middle.time = 100;
    middle.value = lunar::make_vec2(glm::dvec2{15.0});
    middle.roving = true;
    Keyframe last;
    last.time = 1000;
    last.value = lunar::make_vec2(glm::dvec2{30.0});
    property.keyframes = {first, middle, last};

    const RovingResolution resolution = lunar::resolve_roving_times(property);
    REQUIRE(resolution.times == std::vector<TimeTicks>{0, 500, 1000});
}
