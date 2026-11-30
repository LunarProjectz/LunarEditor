#include <catch2/catch_test_macros.hpp>

#include "lunar/core/evaluator.hpp"
#include "lunar/core/keyframe.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using lunar::AnimatedProperty;
using lunar::InterpMode;
using lunar::Keyframe;
using lunar::PropValue;
using lunar::SegmentTiming;
using lunar::TimeTicks;

constexpr TimeTicks kSecond = lunar::kTicksPerSecond;

[[nodiscard]] bool near(double actual, double expected, double tolerance = 1.0e-9) {
    return std::fabs(actual - expected) <= tolerance;
}

[[nodiscard]] bool near(
    const glm::dvec3& actual,
    const glm::dvec3& expected,
    double tolerance = 1.0e-9) {
    return near(actual.x, expected.x, tolerance)
        && near(actual.y, expected.y, tolerance)
        && near(actual.z, expected.z, tolerance);
}

[[nodiscard]] double number_of(const PropValue& value) {
    return std::get<double>(value);
}

[[nodiscard]] Keyframe make_key(TimeTicks time, PropValue value) {
    Keyframe keyframe;
    keyframe.time = time;
    keyframe.value = std::move(value);
    return keyframe;
}

[[nodiscard]] AnimatedProperty make_property(PropValue base) {
    AnimatedProperty property;
    property.match_name = "lunar.test.property";
    property.base_value = std::move(base);
    return property;
}

[[nodiscard]] AnimatedProperty make_number_property(double base, std::vector<Keyframe> keys) {
    AnimatedProperty property = make_property(lunar::make_number(base));
    property.keyframes = std::move(keys);
    return property;
}

} // namespace

TEST_CASE("SegmentTiming defaults describe a unit segment", "[core][evaluator]") {
    const SegmentTiming timing;
    REQUIRE(timing.timing == lunar::BezierTiming{});
    REQUIRE(timing.start_time == 0);
    REQUIRE(timing.end_time == 0);
    REQUIRE(timing.value_scale == 1.0);
    REQUIRE_FALSE(timing.hold);
}

TEST_CASE("Speed handles follow the influence/speed formula", "[core][evaluator]") {
    REQUIRE(near(lunar::outgoing_handle_y(1.0, 2.0, 1.0, 1.0), 2.0));
    REQUIRE(near(lunar::incoming_handle_y(1.0, 2.0, 1.0, 1.0), -1.0));
    REQUIRE(near(SegmentTiming::outgoing_handle_y(1.0, 2.0, 1.0, 1.0), 2.0));
    REQUIRE(near(SegmentTiming::incoming_handle_y(1.0, 2.0, 1.0, 1.0), -1.0));

    // Influence clamps to [0.01, 1] and nonfinite influence falls back to 1/3.
    REQUIRE(near(lunar::outgoing_handle_y(0.0, 1.0, 1.0, 10.0), 0.001));
    REQUIRE(near(lunar::outgoing_handle_y(5.0, 1.0, 1.0, 10.0), 0.1));
    REQUIRE(near(lunar::outgoing_handle_y(-3.0, 1.0, 1.0, 10.0), 0.001));
    REQUIRE(near(
        lunar::outgoing_handle_y(std::numeric_limits<double>::quiet_NaN(), 1.0, 1.0, 10.0),
        (1.0 / 3.0) / 10.0));

    // Nonfinite speed is zero, so the handle collapses onto the key.
    REQUIRE(lunar::outgoing_handle_y(1.0, std::numeric_limits<double>::quiet_NaN(), 1.0, 10.0) == 0.0);
    REQUIRE(lunar::incoming_handle_y(1.0, std::numeric_limits<double>::infinity(), 1.0, 10.0) == 1.0);

    // The incoming handle is 1 - (influence * speed * dt / scale).
    REQUIRE(near(lunar::incoming_handle_y(0.0, 1.0, 1.0, 10.0), 0.999));
    REQUIRE(near(lunar::incoming_handle_y(0.5, 2.0, 0.5, 1.0), 0.5));
}

TEST_CASE("Handle conversion sanitizes invalid duration and scale", "[core][evaluator]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    REQUIRE(lunar::outgoing_handle_y(1.0, 1.0, 0.0, 1.0) == 1.0 / 3.0);
    REQUIRE(lunar::incoming_handle_y(1.0, 1.0, 0.0, 1.0) == 2.0 / 3.0);
    REQUIRE(lunar::outgoing_handle_y(1.0, 1.0, 1.0, 0.0) == 1.0 / 3.0);
    REQUIRE(lunar::incoming_handle_y(1.0, 1.0, 1.0, 0.0) == 2.0 / 3.0);
    REQUIRE(lunar::outgoing_handle_y(1.0, 1.0, nan, 1.0) == 1.0 / 3.0);
    REQUIRE(lunar::incoming_handle_y(1.0, 1.0, inf, 1.0) == 2.0 / 3.0);
    REQUIRE(lunar::outgoing_handle_y(1.0, 1.0, 1.0, nan) == 1.0 / 3.0);
    REQUIRE(lunar::incoming_handle_y(1.0, 1.0, 1.0, inf) == 2.0 / 3.0);
}

TEST_CASE("Linear sides keep the default handles", "[core][evaluator]") {
    const Keyframe from = make_key(0, lunar::make_number(0.0));
    const Keyframe to = make_key(kSecond, lunar::make_number(10.0));

    const SegmentTiming timing = lunar::make_segment_timing(from, to);
    REQUIRE_FALSE(timing.hold);
    REQUIRE(timing.start_time == 0);
    REQUIRE(timing.end_time == kSecond);
    REQUIRE(near(timing.value_scale, 10.0));
    REQUIRE(near(timing.timing.x1, 1.0 / 3.0));
    REQUIRE(near(timing.timing.y1, 1.0 / 3.0));
    REQUIRE(near(timing.timing.x2, 2.0 / 3.0));
    REQUIRE(near(timing.timing.y2, 2.0 / 3.0));

    // Default handles are the identity, so linear motion stays linear.
    REQUIRE(near(timing.evaluate_progress(kSecond / 4), 0.25));
    REQUIRE(near(timing.evaluate_progress(kSecond / 2), 0.5));
}

TEST_CASE("Bezier sides convert influence and speed into handles", "[core][evaluator]") {
    Keyframe from = make_key(0, lunar::make_number(0.0));
    Keyframe to = make_key(kSecond, lunar::make_number(1.0));
    from.out_interp = InterpMode::Bezier;
    from.out_tangent.influence = 1.0;
    from.out_tangent.speed = 2.0;
    to.in_interp = InterpMode::Bezier;
    to.in_tangent.influence = 1.0;
    to.in_tangent.speed = 2.0;

    const SegmentTiming timing = lunar::make_segment_timing(from, to);
    REQUIRE_FALSE(timing.hold);
    REQUIRE(near(timing.timing.x1, 1.0));
    REQUIRE(near(timing.timing.y1, 2.0));
    REQUIRE(near(timing.timing.x2, 0.0));
    REQUIRE(near(timing.timing.y2, -1.0));
    REQUIRE(near(timing.value_scale, 1.0));
}

TEST_CASE("Nonfinite tangents sanitize instead of poisoning the segment", "[core][evaluator]") {
    Keyframe from = make_key(0, lunar::make_number(0.0));
    Keyframe to = make_key(kSecond, lunar::make_number(1.0));
    from.out_interp = InterpMode::Bezier;
    from.out_tangent.influence = std::numeric_limits<double>::quiet_NaN();
    from.out_tangent.speed = std::numeric_limits<double>::quiet_NaN();

    const SegmentTiming timing = lunar::make_segment_timing(from, to);
    REQUIRE_FALSE(timing.hold);
    REQUIRE(near(timing.timing.x1, 1.0 / 3.0));
    REQUIRE(timing.timing.y1 == 0.0);
    REQUIRE(std::isfinite(timing.evaluate_progress(kSecond / 2)));
}

TEST_CASE("Hold on either side keeps the left value", "[core][evaluator]") {
    const Keyframe base_from = make_key(0, lunar::make_number(10.0));
    const Keyframe base_to = make_key(kSecond, lunar::make_number(20.0));

    SECTION("outgoing Hold") {
        Keyframe from = base_from;
        from.out_interp = InterpMode::Hold;
        const SegmentTiming timing = lunar::make_segment_timing(from, base_to);
        REQUIRE(timing.hold);
        REQUIRE(timing.evaluate_progress(kSecond / 2) == 0.0);
    }

    SECTION("incoming Hold") {
        Keyframe to = base_to;
        to.in_interp = InterpMode::Hold;
        const SegmentTiming timing = lunar::make_segment_timing(base_from, to);
        REQUIRE(timing.hold);
        REQUIRE(timing.evaluate_progress(kSecond / 2) == 0.0);
    }

    SECTION("both sides Hold") {
        Keyframe from = base_from;
        Keyframe to = base_to;
        from.out_interp = InterpMode::Hold;
        to.in_interp = InterpMode::Hold;
        REQUIRE(lunar::make_segment_timing(from, to).hold);
    }

    SECTION("equal values have zero scale") {
        const SegmentTiming timing = lunar::make_segment_timing(
            base_from,
            make_key(kSecond, lunar::make_number(10.0)));
        REQUIRE(timing.hold);
        REQUIRE(timing.value_scale == 0.0);
    }

    SECTION("nonfinite values keep conversion finite") {
        const SegmentTiming timing = lunar::make_segment_timing(
            make_key(0, lunar::make_number(std::numeric_limits<double>::quiet_NaN())),
            base_to);
        REQUIRE_FALSE(timing.hold);
        REQUIRE_FALSE(std::isfinite(timing.value_scale));
        REQUIRE(near(timing.timing.x1, 1.0 / 3.0));
        REQUIRE(near(timing.timing.y1, 1.0 / 3.0));
        REQUIRE(near(timing.timing.x2, 2.0 / 3.0));
        REQUIRE(near(timing.timing.y2, 2.0 / 3.0));
        REQUIRE(std::isfinite(timing.evaluate_progress(kSecond / 2)));
    }

    SECTION("kind mismatch") {
        const SegmentTiming timing = lunar::make_segment_timing(
            base_from,
            make_key(kSecond, lunar::make_vec3(glm::dvec3{20.0})));
        REQUIRE(timing.hold);
    }

    SECTION("non-numeric values") {
        const SegmentTiming timing = lunar::make_segment_timing(
            make_key(0, lunar::make_bool(false)),
            make_key(kSecond, lunar::make_bool(true)));
        REQUIRE(timing.hold);
    }
}

TEST_CASE("Hold segments return the left value until the right key", "[core][evaluator]") {
    Keyframe from = make_key(0, lunar::make_number(10.0));
    from.out_interp = InterpMode::Hold;
    const AnimatedProperty property = make_number_property(
        0.0,
        {from, make_key(kSecond, lunar::make_number(20.0))});

    REQUIRE(number_of(lunar::evaluate_property_value_only(property, 1)) == 10.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(property, kSecond / 2)) == 10.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(property, kSecond - 1)) == 10.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(property, kSecond)) == 20.0);
}

TEST_CASE("Nonpositive durations hold", "[core][evaluator]") {
    const Keyframe from = make_key(100, lunar::make_number(1.0));
    REQUIRE(lunar::make_segment_timing(from, make_key(100, lunar::make_number(2.0))).hold);
    REQUIRE(lunar::make_segment_timing(from, make_key(50, lunar::make_number(2.0))).hold);

    const SegmentTiming timing = lunar::make_segment_timing(
        from,
        make_key(100, lunar::make_number(2.0)));
    REQUIRE(timing.evaluate_progress(99) == 0.0);
    REQUIRE(timing.evaluate_progress(100) == 1.0);
}

TEST_CASE("Segment value scale covers scalar and vector magnitudes", "[core][evaluator]") {
    const Keyframe scalar_from = make_key(0, lunar::make_number(0.0));
    const Keyframe scalar_to = make_key(kSecond, lunar::make_number(10.0));
    REQUIRE(near(lunar::make_segment_timing(scalar_from, scalar_to).value_scale, 10.0));

    const Keyframe vec2_from = make_key(0, lunar::make_vec2(glm::dvec2{0.0, 0.0}));
    const Keyframe vec2_to = make_key(kSecond, lunar::make_vec2(glm::dvec2{3.0, 4.0}));
    REQUIRE(near(lunar::make_segment_timing(vec2_from, vec2_to).value_scale, 5.0));

    const Keyframe vec3_from = make_key(0, lunar::make_vec3(glm::dvec3{0.0}));
    const Keyframe vec3_to = make_key(kSecond, lunar::make_vec3(glm::dvec3{1.0, 2.0, 2.0}));
    REQUIRE(near(lunar::make_segment_timing(vec3_from, vec3_to).value_scale, 3.0));

    const Keyframe vec4_from = make_key(0, lunar::make_vec4(glm::dvec4{0.0}));
    const Keyframe vec4_to = make_key(kSecond, lunar::make_vec4(glm::dvec4{1.0, 1.0, 1.0, 1.0}));
    REQUIRE(near(lunar::make_segment_timing(vec4_from, vec4_to).value_scale, 2.0));
}

TEST_CASE("Spatial handles extend the segment scale beyond the chord", "[core][evaluator]") {
    Keyframe from = make_key(0, lunar::make_vec3(glm::dvec3{0.0}));
    Keyframe to = make_key(kSecond, lunar::make_vec3(glm::dvec3{10.0, 0.0, 0.0}));
    from.spatial_out = glm::dvec3{0.0, 5.0, 0.0};
    to.spatial_in = glm::dvec3{0.0, -5.0, 0.0};

    const SegmentTiming timing = lunar::make_segment_timing(from, to);
    REQUIRE_FALSE(timing.hold);
    REQUIRE(timing.value_scale > 10.0);
    REQUIRE(std::isfinite(timing.value_scale));
}

TEST_CASE("Value-only evaluation handles empty, single, and clamped ranges", "[core][evaluator]") {
    const AnimatedProperty empty = make_property(lunar::make_number(7.0));
    REQUIRE(number_of(lunar::evaluate_property_value_only(empty, 0)) == 7.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(empty, kSecond)) == 7.0);

    const AnimatedProperty single =
        make_number_property(0.0, {make_key(500, lunar::make_number(3.0))});
    REQUIRE(number_of(lunar::evaluate_property_value_only(single, -100)) == 3.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(single, 500)) == 3.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(single, 100000)) == 3.0);

    const AnimatedProperty pair = make_number_property(
        0.0,
        {make_key(0, lunar::make_number(10.0)), make_key(kSecond, lunar::make_number(20.0))});
    REQUIRE(number_of(lunar::evaluate_property_value_only(pair, -kSecond)) == 10.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(pair, 0)) == 10.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(pair, kSecond)) == 20.0);
    REQUIRE(number_of(lunar::evaluate_property_value_only(pair, 2 * kSecond)) == 20.0);
}

TEST_CASE("Scalar linear segments interpolate linearly", "[core][evaluator]") {
    const AnimatedProperty property = make_number_property(
        0.0,
        {make_key(0, lunar::make_number(0.0)), make_key(kSecond, lunar::make_number(100.0))});

    REQUIRE(near(number_of(lunar::evaluate_property_value_only(property, kSecond / 4)), 25.0));
    REQUIRE(near(number_of(lunar::evaluate_property_value_only(property, kSecond / 2)), 50.0));
    REQUIRE(near(number_of(lunar::evaluate_property_value_only(property, 3 * kSecond / 4)), 75.0));

    // Negative times work just like positive ones.
    const AnimatedProperty negative = make_number_property(
        0.0,
        {make_key(-kSecond, lunar::make_number(0.0)), make_key(kSecond, lunar::make_number(100.0))});
    REQUIRE(near(number_of(lunar::evaluate_property_value_only(negative, 0)), 50.0));
}

TEST_CASE("Bezier segments ease toward the target", "[core][evaluator]") {
    Keyframe ease_in_from = make_key(0, lunar::make_number(0.0));
    ease_in_from.out_interp = InterpMode::Bezier;
    ease_in_from.out_tangent.influence = 1.0 / 3.0;
    ease_in_from.out_tangent.speed = 0.0;
    const AnimatedProperty ease_in = make_number_property(
        0.0,
        {ease_in_from, make_key(kSecond, lunar::make_number(100.0))});

    REQUIRE(number_of(lunar::evaluate_property_value_only(ease_in, kSecond / 4)) < 25.0);
    REQUIRE(near(number_of(lunar::evaluate_property_value_only(ease_in, kSecond / 2)), 37.5));
    REQUIRE(number_of(lunar::evaluate_property_value_only(ease_in, 3 * kSecond / 4)) < 75.0);

    Keyframe ease_out_to = make_key(kSecond, lunar::make_number(100.0));
    ease_out_to.in_interp = InterpMode::Bezier;
    ease_out_to.in_tangent.influence = 1.0 / 3.0;
    ease_out_to.in_tangent.speed = 0.0;
    const AnimatedProperty ease_out = make_number_property(
        0.0,
        {make_key(0, lunar::make_number(0.0)), ease_out_to});

    REQUIRE(number_of(lunar::evaluate_property_value_only(ease_out, kSecond / 4)) > 25.0);
    REQUIRE(near(number_of(lunar::evaluate_property_value_only(ease_out, kSecond / 2)), 62.5));
    REQUIRE(number_of(lunar::evaluate_property_value_only(ease_out, 3 * kSecond / 4)) > 75.0);
}

TEST_CASE("Vec2, vec3, and vec4 interpolate component-wise", "[core][evaluator]") {
    const AnimatedProperty vec2 = make_property(lunar::make_vec2(glm::dvec2{0.0}));
    AnimatedProperty vec2_keys = vec2;
    vec2_keys.keyframes = {
        make_key(0, lunar::make_vec2(glm::dvec2{0.0, 0.0})),
        make_key(kSecond, lunar::make_vec2(glm::dvec2{10.0, 20.0}))};
    const glm::dvec2 vec2_value =
        std::get<glm::dvec2>(lunar::evaluate_property_value_only(vec2_keys, kSecond / 4));
    REQUIRE(near(vec2_value.x, 2.5));
    REQUIRE(near(vec2_value.y, 5.0));

    AnimatedProperty vec3_keys = make_property(lunar::make_vec3(glm::dvec3{0.0}));
    vec3_keys.keyframes = {
        make_key(0, lunar::make_vec3(glm::dvec3{0.0})),
        make_key(kSecond, lunar::make_vec3(glm::dvec3{10.0, 20.0, 30.0}))};
    const glm::dvec3 vec3_value =
        std::get<glm::dvec3>(lunar::evaluate_property_value_only(vec3_keys, kSecond / 4));
    REQUIRE(near(vec3_value, glm::dvec3{2.5, 5.0, 7.5}));

    AnimatedProperty vec4_keys = make_property(lunar::make_vec4(glm::dvec4{0.0}));
    vec4_keys.keyframes = {
        make_key(0, lunar::make_vec4(glm::dvec4{0.0})),
        make_key(kSecond, lunar::make_vec4(glm::dvec4{4.0, 8.0, 12.0, 16.0}))};
    const glm::dvec4 vec4_value =
        std::get<glm::dvec4>(lunar::evaluate_property_value_only(vec4_keys, kSecond / 4));
    REQUIRE(near(vec4_value.x, 1.0));
    REQUIRE(near(vec4_value.y, 2.0));
    REQUIRE(near(vec4_value.z, 3.0));
    REQUIRE(near(vec4_value.w, 4.0));
}

TEST_CASE("Spatial handles bend the motion path", "[core][evaluator]") {
    Keyframe from = make_key(0, lunar::make_vec3(glm::dvec3{0.0}));
    const Keyframe to = make_key(kSecond, lunar::make_vec3(glm::dvec3{100.0, 0.0, 0.0}));
    from.spatial_out = glm::dvec3{0.0, 50.0, 0.0};

    const AnimatedProperty property = make_property(lunar::make_vec3(glm::dvec3{0.0}));
    AnimatedProperty animated = property;
    animated.keyframes = {from, to};

    const glm::dvec3 midpoint =
        std::get<glm::dvec3>(lunar::evaluate_property_value_only(animated, kSecond / 2));
    REQUIRE(near(midpoint, glm::dvec3{50.0, 18.75, 0.0}));
    REQUIRE(midpoint.y > 0.0);
}

TEST_CASE("Spatial handles can loop and overshoot", "[core][evaluator]") {
    Keyframe loop_from = make_key(0, lunar::make_vec3(glm::dvec3{0.0}));
    loop_from.spatial_out = glm::dvec3{-100.0, 100.0, 0.0};
    Keyframe loop_to = make_key(kSecond, lunar::make_vec3(glm::dvec3{100.0, 0.0, 0.0}));
    loop_to.spatial_in = glm::dvec3{-100.0, -100.0, 0.0};

    AnimatedProperty loop = make_property(lunar::make_vec3(glm::dvec3{0.0}));
    loop.keyframes = {loop_from, loop_to};
    const glm::dvec3 loop_midpoint =
        std::get<glm::dvec3>(lunar::evaluate_property_value_only(loop, kSecond / 2));
    REQUIRE(loop_midpoint.x < 0.0);

    Keyframe overshoot_from = make_key(0, lunar::make_vec3(glm::dvec3{0.0}));
    overshoot_from.spatial_out = glm::dvec3{20.0, 0.0, 0.0};
    AnimatedProperty overshoot = make_property(lunar::make_vec3(glm::dvec3{0.0}));
    overshoot.keyframes = {
        overshoot_from,
        make_key(kSecond, lunar::make_vec3(glm::dvec3{10.0, 0.0, 0.0}))};
    const glm::dvec3 overshoot_midpoint =
        std::get<glm::dvec3>(lunar::evaluate_property_value_only(overshoot, kSecond / 2));
    REQUIRE(overshoot_midpoint.x > 10.0);
}

TEST_CASE("Nonfinite spatial handles sanitize to zero", "[core][evaluator]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Keyframe from = make_key(0, lunar::make_vec3(glm::dvec3{0.0}));
    from.spatial_out = glm::dvec3{nan, nan, nan};
    Keyframe to = make_key(kSecond, lunar::make_vec3(glm::dvec3{10.0, 20.0, 30.0}));
    to.spatial_in = glm::dvec3{nan, 0.0, nan};

    AnimatedProperty property = make_property(lunar::make_vec3(glm::dvec3{0.0}));
    property.keyframes = {from, to};
    const glm::dvec3 value =
        std::get<glm::dvec3>(lunar::evaluate_property_value_only(property, kSecond / 4));
    REQUIRE(near(value, glm::dvec3{2.5, 5.0, 7.5}));
}

TEST_CASE("Bool, text, and curve values step at the next key", "[core][evaluator]") {
    AnimatedProperty booleans = make_property(lunar::make_bool(false));
    booleans.keyframes = {
        make_key(0, lunar::make_bool(false)),
        make_key(1000, lunar::make_bool(true))};
    REQUIRE(lunar::evaluate_property_value_only(booleans, 500) == lunar::make_bool(false));
    REQUIRE(lunar::evaluate_property_value_only(booleans, 1000) == lunar::make_bool(true));

    AnimatedProperty texts = make_property(lunar::make_text("a"));
    texts.keyframes = {
        make_key(0, lunar::make_text("a")),
        make_key(1000, lunar::make_text("b"))};
    REQUIRE(lunar::evaluate_property_value_only(texts, 999) == lunar::make_text("a"));
    REQUIRE(lunar::evaluate_property_value_only(texts, 1000) == lunar::make_text("b"));

    lunar::CurveLUT second_curve;
    second_curve.samples[0] = 1.0F;
    AnimatedProperty curves = make_property(lunar::make_curve(lunar::CurveLUT{}));
    curves.keyframes = {
        make_key(0, lunar::make_curve(lunar::CurveLUT{})),
        make_key(1000, lunar::make_curve(second_curve))};
    REQUIRE(lunar::evaluate_property_value_only(curves, 500) == lunar::make_curve(lunar::CurveLUT{}));
    REQUIRE(lunar::evaluate_property_value_only(curves, 1000) == lunar::make_curve(second_curve));
}

TEST_CASE("Unsorted and duplicate key times fall back to the base value", "[core][evaluator]") {
    AnimatedProperty unsorted = make_number_property(
        42.0,
        {make_key(1000, lunar::make_number(1.0)), make_key(0, lunar::make_number(2.0))});
    REQUIRE(number_of(lunar::evaluate_property_value_only(unsorted, 500)) == 42.0);

    AnimatedProperty duplicates = make_number_property(
        42.0,
        {make_key(0, lunar::make_number(1.0)), make_key(0, lunar::make_number(2.0))});
    REQUIRE(number_of(lunar::evaluate_property_value_only(duplicates, 0)) == 42.0);

    AnimatedProperty decreasing = make_number_property(
        42.0,
        {make_key(0, lunar::make_number(1.0)),
         make_key(1000, lunar::make_number(2.0)),
         make_key(500, lunar::make_number(3.0))});
    REQUIRE(number_of(lunar::evaluate_property_value_only(decreasing, 750)) == 42.0);
}

TEST_CASE("Nonfinite values propagate through interpolation", "[core][evaluator]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const AnimatedProperty property = make_number_property(
        0.0,
        {make_key(0, lunar::make_number(nan)), make_key(1000, lunar::make_number(1.0))});
    REQUIRE(std::isnan(number_of(lunar::evaluate_property_value_only(property, 500))));

    const AnimatedProperty infinite = make_number_property(
        0.0,
        {make_key(0, lunar::make_number(0.0)),
         make_key(1000, lunar::make_number(std::numeric_limits<double>::infinity()))});
    REQUIRE(std::isinf(number_of(lunar::evaluate_property_value_only(infinite, 500))));
}

TEST_CASE("Extreme tick times evaluate without overflow", "[core][evaluator]") {
    const AnimatedProperty property = make_number_property(
        0.0,
        {make_key(std::numeric_limits<TimeTicks>::min(), lunar::make_number(0.0)),
         make_key(std::numeric_limits<TimeTicks>::max(), lunar::make_number(100.0))});

    REQUIRE(near(number_of(lunar::evaluate_property_value_only(property, 0)), 50.0, 1.0e-6));
    REQUIRE(near(
        number_of(lunar::evaluate_property_value_only(
            property,
            std::numeric_limits<TimeTicks>::min())),
        0.0));
    REQUIRE(near(
        number_of(lunar::evaluate_property_value_only(
            property,
            std::numeric_limits<TimeTicks>::max())),
        100.0));
}

TEST_CASE("Segment progress clamps outside its range", "[core][evaluator]") {
    SegmentTiming timing;
    timing.start_time = 100;
    timing.end_time = 200;
    timing.value_scale = 1.0;

    REQUIRE(timing.evaluate_progress(50) == 0.0);
    REQUIRE(timing.evaluate_progress(100) == 0.0);
    REQUIRE(near(timing.evaluate_progress(150), 0.5));
    REQUIRE(timing.evaluate_progress(200) == 1.0);
    REQUIRE(timing.evaluate_progress(250) == 1.0);
}

TEST_CASE("evaluate_spatial_path matches value-only interpolation", "[core][evaluator]") {
    Keyframe from = make_key(0, lunar::make_vec3(glm::dvec3{0.0}));
    from.spatial_out = glm::dvec3{0.0, 10.0, 0.0};
    const Keyframe to = make_key(kSecond, lunar::make_vec3(glm::dvec3{20.0, 0.0, 0.0}));

    AnimatedProperty property = make_property(lunar::make_vec3(glm::dvec3{0.0}));
    property.keyframes = {from, to};

    const PropValue direct = lunar::evaluate_spatial_path(from, to, 0.5);
    const PropValue evaluated = lunar::evaluate_property_value_only(property, kSecond / 2);
    REQUIRE(direct == evaluated);

    // Endpoints are the key values.
    REQUIRE(lunar::evaluate_spatial_path(from, to, 0.0) == from.value);
    REQUIRE(lunar::evaluate_spatial_path(from, to, 1.0) == to.value);
}
