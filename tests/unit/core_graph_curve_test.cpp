#include <catch2/catch_test_macros.hpp>

#include "lunar/core/graph_curve.hpp"

#include <cmath>
#include <cstddef>
#include <limits>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace {

using lunar::BezierTiming;
using lunar::GraphMode;
using lunar::GraphPoint;
using lunar::GraphSide;
using lunar::InterpMode;
using lunar::Keyframe;
using lunar::SegmentTiming;
using lunar::Tangent;
using lunar::TimeTicks;

[[nodiscard]] bool near(double actual, double expected, double tolerance = 1.0e-12) {
    return std::isfinite(actual) && std::isfinite(expected)
        && std::fabs(actual - expected) <= tolerance;
}

[[nodiscard]] bool near_rel(double actual, double expected, double rel_tol = 1.0e-12) {
    if (!std::isfinite(actual) || !std::isfinite(expected)) {
        return false;
    }
    const double scale = std::fmax(1.0, std::fmax(std::fabs(actual), std::fabs(expected)));
    return std::fabs(actual - expected) <= scale * rel_tol;
}

[[nodiscard]] Keyframe make_scalar_key(
    TimeTicks time,
    double value,
    InterpMode in_interp = InterpMode::Linear,
    InterpMode out_interp = InterpMode::Linear,
    Tangent in_tangent = {},
    Tangent out_tangent = {}) {
    Keyframe key;
    key.time = time;
    key.value = lunar::make_number(value);
    key.in_interp = in_interp;
    key.out_interp = out_interp;
    key.in_tangent = in_tangent;
    key.out_tangent = out_tangent;
    return key;
}

} // namespace

TEST_CASE("Graph curve handles, ordinates, and peak speed scale with non-unit duration", "[core][graph_curve]") {
    constexpr TimeTicks kStart = lunar::kTicksPerSecond;
    constexpr TimeTicks kDurationTicks = 5 * (lunar::kTicksPerSecond / 2); // 2.5 s
    constexpr TimeTicks kEnd = kStart + kDurationTicks;

    SECTION("Linear segment over 2.5 seconds") {
        const Keyframe from = make_scalar_key(kStart, 10.0);
        const Keyframe to = make_scalar_key(kEnd, 110.0);

        const auto val_out = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 0);
        const auto val_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 0);
        const auto spd_out = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Speed, 0);
        const auto spd_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Speed, 0);

        REQUIRE(val_out.has_value());
        REQUIRE(val_in.has_value());
        REQUIRE(spd_out.has_value());
        REQUIRE(spd_in.has_value());

        REQUIRE(near(val_out->position, 1.0 / 3.0));
        REQUIRE(near(val_out->ordinate, 10.0 + 100.0 / 3.0));
        REQUIRE(near(val_in->position, 2.0 / 3.0));
        REQUIRE(near(val_in->ordinate, 10.0 + 200.0 / 3.0));

        REQUIRE(near(spd_out->position, 1.0 / 3.0));
        REQUIRE(near(spd_out->ordinate, 40.0));
        REQUIRE(near(spd_in->position, 2.0 / 3.0));
        REQUIRE(near(spd_in->ordinate, 40.0));

        for (const double u : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            CAPTURE(u);
            const auto value = lunar::graph_ordinate(from, to, GraphMode::Value, 0, u);
            const auto speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, u);
            REQUIRE(value.has_value());
            REQUIRE(speed.has_value());
            REQUIRE(near(*value, 10.0 + 100.0 * u, 1.0e-7));
            REQUIRE(near(*speed, 40.0, 1.0e-7));
        }
        REQUIRE(near(lunar::graph_peak_speed(from, to), 40.0));
    }

    SECTION("Bezier segment over 2.5 seconds and duration halving") {
        // y1 = 0.2 * 100 * 2.5 / 100 = 0.5, y2 = 1 - 0.5 * 16 * 2.5 / 100 = 0.8
        const Keyframe from = make_scalar_key(
            kStart, 10.0, InterpMode::Linear, InterpMode::Bezier, {}, Tangent{0.2, 100.0});
        const Keyframe to = make_scalar_key(
            kEnd, 110.0, InterpMode::Bezier, InterpMode::Linear, Tangent{0.5, 16.0}, {});

        const auto val_out = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 0);
        const auto val_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 0);
        const auto spd_out = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Speed, 0);
        const auto spd_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Speed, 0);

        REQUIRE(val_out.has_value());
        REQUIRE(val_in.has_value());
        REQUIRE(spd_out.has_value());
        REQUIRE(spd_in.has_value());

        REQUIRE(near(val_out->position, 0.2));
        REQUIRE(near(val_out->ordinate, 60.0));
        REQUIRE(near(val_in->position, 0.5));
        REQUIRE(near(val_in->ordinate, 90.0));

        REQUIRE(near(spd_out->position, 0.2));
        REQUIRE(near(spd_out->ordinate, 100.0));
        REQUIRE(near(spd_in->position, 0.5));
        REQUIRE(near(spd_in->ordinate, 16.0));

        const auto start_speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 0.0);
        const auto end_speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 1.0);
        REQUIRE(start_speed.has_value());
        REQUIRE(end_speed.has_value());
        REQUIRE(near(*start_speed, 100.0));
        REQUIRE(near(*end_speed, 16.0));

        const auto rt_out_val = lunar::graph_tangent(
            from, to, GraphSide::Outgoing, GraphMode::Value, 0, *val_out);
        const auto rt_in_val = lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Value, 0, *val_in);
        const auto rt_out_spd = lunar::graph_tangent(
            from, to, GraphSide::Outgoing, GraphMode::Speed, 0, *spd_out);
        const auto rt_in_spd = lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Speed, 0, *spd_in);

        REQUIRE(rt_out_val.has_value());
        REQUIRE(rt_in_val.has_value());
        REQUIRE(rt_out_spd.has_value());
        REQUIRE(rt_in_spd.has_value());
        REQUIRE(near(rt_out_val->influence, 0.2));
        REQUIRE(near(rt_out_val->speed, 100.0));
        REQUIRE(near(rt_in_val->influence, 0.5));
        REQUIRE(near(rt_in_val->speed, 16.0));
        REQUIRE(near(rt_out_spd->influence, 0.2));
        REQUIRE(near(rt_out_spd->speed, 100.0));
        REQUIRE(near(rt_in_spd->influence, 0.5));
        REQUIRE(near(rt_in_spd->speed, 16.0));

        // Halving duration while keeping the same normalized BezierTiming doubles all speeds.
        const BezierTiming timing = lunar::make_segment_timing(from, to).timing;
        Keyframe half_from = make_scalar_key(kStart, 10.0);
        Keyframe half_to = make_scalar_key(kStart + kDurationTicks / 2, 110.0); // 1.25 s
        REQUIRE(lunar::apply_graph_preset(half_from, half_to, timing));
        REQUIRE(near(lunar::graph_peak_speed(half_from, half_to),
                     2.0 * lunar::graph_peak_speed(from, to)));
        const auto half_mid_val = lunar::graph_ordinate(half_from, half_to, GraphMode::Value, 0, 0.4);
        const auto full_mid_val = lunar::graph_ordinate(from, to, GraphMode::Value, 0, 0.4);
        REQUIRE(half_mid_val.has_value());
        REQUIRE(full_mid_val.has_value());
        REQUIRE(near(*half_mid_val, *full_mid_val));
        const auto half_mid_spd = lunar::graph_ordinate(half_from, half_to, GraphMode::Speed, 0, 0.4);
        const auto full_mid_spd = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 0.4);
        REQUIRE(half_mid_spd.has_value());
        REQUIRE(full_mid_spd.has_value());
        REQUIRE(near(*half_mid_spd, 2.0 * *full_mid_spd, 1.0e-6));
    }
}

TEST_CASE("Decreasing scalar Value handles, Speed slopes, and incoming inverse round-trip", "[core][graph_curve]") {
    constexpr TimeTicks kStart = lunar::kTicksPerSecond;
    constexpr TimeTicks kEnd = 3 * lunar::kTicksPerSecond; // 2.0 s
    constexpr double kDt = 2.0;

    // 100 -> 20 (delta = -80, value_scale = +80)
    // out: influence=0.25, speed=60 => y1 = 0.25 * 60 * 2 / 80 = 0.375
    // in:  influence=0.40, speed=20 => y2 = 1 - 0.40 * 20 * 2 / 80 = 0.8
    Keyframe from = make_scalar_key(
        kStart, 100.0, InterpMode::Linear, InterpMode::Bezier, {}, Tangent{0.25, 60.0});
    Keyframe to = make_scalar_key(
        kEnd, 20.0, InterpMode::Bezier, InterpMode::Linear, Tangent{0.4, 20.0}, {});

    const auto val_out = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 0);
    const auto val_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 0);
    const auto spd_out = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Speed, 0);
    const auto spd_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Speed, 0);

    REQUIRE(val_out.has_value());
    REQUIRE(val_in.has_value());
    REQUIRE(spd_out.has_value());
    REQUIRE(spd_in.has_value());

    // Value controls point downward from 100 -> 70 and into 20 from above (36 -> 20).
    REQUIRE(near(val_out->position, 0.25));
    REQUIRE(near(val_out->ordinate, 70.0));
    REQUIRE(near(val_in->position, 0.6));
    REQUIRE(near(val_in->ordinate, 36.0));

    // Speed uses positive value_scale = |20 - 100| = 80, so forward motion along the decreasing
    // segment has positive timing speed.
    REQUIRE(near(spd_out->position, 0.25));
    REQUIRE(near(spd_out->ordinate, 60.0));
    REQUIRE(near(spd_in->position, 0.6));
    REQUIRE(near(spd_in->ordinate, 20.0));

    const auto start_speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 0.0);
    const auto end_speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 1.0);
    REQUIRE(start_speed.has_value());
    REQUIRE(end_speed.has_value());
    REQUIRE(near(*start_speed, 60.0));
    REQUIRE(near(*end_speed, 20.0));

    // Verify interior Speed ordinate equals -dV/dt on a decreasing scalar curve.
    constexpr double kPos = 0.5;
    constexpr double kStep = 1.0e-4;
    const auto v_minus = lunar::graph_ordinate(from, to, GraphMode::Value, 0, kPos - kStep);
    const auto v_plus = lunar::graph_ordinate(from, to, GraphMode::Value, 0, kPos + kStep);
    const auto mid_speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, kPos);
    REQUIRE(v_minus.has_value());
    REQUIRE(v_plus.has_value());
    REQUIRE(mid_speed.has_value());
    const double dv_dt = (*v_plus - *v_minus) / (2.0 * kStep * kDt);
    REQUIRE(dv_dt < 0.0);
    REQUIRE(near(*mid_speed, -dv_dt, 1.0e-3));

    // Outgoing and incoming inverse round-trips in both Value and Speed modes.
    const auto rt_val_out = lunar::graph_tangent(
        from, to, GraphSide::Outgoing, GraphMode::Value, 0, *val_out);
    const auto rt_val_in = lunar::graph_tangent(
        from, to, GraphSide::Incoming, GraphMode::Value, 0, *val_in);
    const auto rt_spd_out = lunar::graph_tangent(
        from, to, GraphSide::Outgoing, GraphMode::Speed, 0, *spd_out);
    const auto rt_spd_in = lunar::graph_tangent(
        from, to, GraphSide::Incoming, GraphMode::Speed, 0, *spd_in);

    REQUIRE(rt_val_out.has_value());
    REQUIRE(rt_val_in.has_value());
    REQUIRE(rt_spd_out.has_value());
    REQUIRE(rt_spd_in.has_value());
    REQUIRE(near(rt_val_out->influence, 0.25));
    REQUIRE(near(rt_val_out->speed, 60.0));
    REQUIRE(near(rt_val_in->influence, 0.4));
    REQUIRE(near(rt_val_in->speed, 20.0));
    REQUIRE(near(rt_spd_out->influence, 0.25));
    REQUIRE(near(rt_spd_out->speed, 60.0));
    REQUIRE(near(rt_spd_in->influence, 0.4));
    REQUIRE(near(rt_spd_in->speed, 20.0));

    SECTION("Negative incoming speed overshoots below target and round-trips cleanly") {
        // y2 = 1 - 0.4 * (-25) * 2 / 80 = 1.25 => incoming Value ordinate = 20 + (-80) * 0.25 = 0.0
        to.in_tangent = Tangent{0.4, -25.0};

        const auto over_val_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 0);
        const auto over_spd_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Speed, 0);
        REQUIRE(over_val_in.has_value());
        REQUIRE(over_spd_in.has_value());
        REQUIRE(near(over_val_in->position, 0.6));
        REQUIRE(near(over_val_in->ordinate, 0.0));
        REQUIRE(near(over_spd_in->position, 0.6));
        REQUIRE(near(over_spd_in->ordinate, -25.0));

        const auto end_spd = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 1.0);
        REQUIRE(end_spd.has_value());
        REQUIRE(near(*end_spd, -25.0));

        const auto rt_over_val = lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Value, 0, *over_val_in);
        const auto rt_over_spd = lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Speed, 0, *over_spd_in);
        REQUIRE(rt_over_val.has_value());
        REQUIRE(rt_over_spd.has_value());
        REQUIRE(near(rt_over_val->influence, 0.4));
        REQUIRE(near(rt_over_val->speed, -25.0));
        REQUIRE(near(rt_over_spd->influence, 0.4));
        REQUIRE(near(rt_over_spd->speed, -25.0));

        // Direct edit via incoming Value drag updates tangent and lands on the dragged point.
        const GraphPoint dragged{0.7, 52.0};
        const auto edited = lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Value, 0, dragged);
        REQUIRE(edited.has_value());
        REQUIRE(near(edited->influence, 0.3));
        REQUIRE(near(edited->speed, 160.0 / 3.0));
        to.in_tangent = *edited;
        const auto updated = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 0);
        REQUIRE(updated.has_value());
        REQUIRE(near(updated->position, dragged.position));
        REQUIRE(near(updated->ordinate, dragged.ordinate));
    }
}

TEST_CASE("Spatial vector Value handles match per-component endpoint derivatives", "[core][graph_curve]") {
    constexpr TimeTicks kDuration = 5 * (lunar::kTicksPerSecond / 2); // 2.5 s

    SECTION("Vec3 with asymmetric spatial handles including a zero outgoing Z component") {
        Keyframe from;
        from.time = 0;
        from.value = lunar::make_vec3(glm::dvec3{10.0, 20.0, 30.0});
        from.out_interp = InterpMode::Bezier;
        from.out_tangent = Tangent{0.3, 45.0};
        from.spatial_out = glm::dvec3{12.0, -8.0, 0.0};

        Keyframe to;
        to.time = kDuration;
        to.value = lunar::make_vec3(glm::dvec3{50.0, -10.0, 90.0});
        to.in_interp = InterpMode::Bezier;
        to.in_tangent = Tangent{0.4, 25.0};
        to.spatial_in = glm::dvec3{-6.0, 15.0, -10.0};

        const SegmentTiming segment = lunar::make_segment_timing(from, to);
        REQUIRE_FALSE(segment.hold);
        const double start_timing_slope = lunar::bezier_slope(segment.timing, 0.0);
        const double end_timing_slope = lunar::bezier_slope(segment.timing, 1.0);

        const glm::dvec3 start_vec = std::get<glm::dvec3>(from.value);
        const glm::dvec3 end_vec = std::get<glm::dvec3>(to.value);
        constexpr double kEps = 1.0e-3;

        for (std::size_t component = 0; component < 3; ++component) {
            CAPTURE(component);
            const auto axis = static_cast<glm::length_t>(component);

            const auto h_out = lunar::graph_handle(
                from, to, GraphSide::Outgoing, GraphMode::Value, component);
            const auto h_in = lunar::graph_handle(
                from, to, GraphSide::Incoming, GraphMode::Value, component);
            REQUIRE(h_out.has_value());
            REQUIRE(h_in.has_value());

            const double expected_out_slope = 3.0 * from.spatial_out[axis] * start_timing_slope;
            const double expected_in_slope = -3.0 * to.spatial_in[axis] * end_timing_slope;
            const double handle_out_slope = (h_out->ordinate - start_vec[axis]) / h_out->position;
            const double handle_in_slope = (end_vec[axis] - h_in->ordinate) / (1.0 - h_in->position);

            REQUIRE(near(h_out->position, segment.timing.x1));
            REQUIRE(near(h_in->position, segment.timing.x2));
            REQUIRE(near(handle_out_slope, expected_out_slope));
            REQUIRE(near(handle_in_slope, expected_in_slope));

            // Cross-check against 2nd-order one-sided finite differences of evaluated Value curve.
            const auto v0 = lunar::graph_ordinate(from, to, GraphMode::Value, component, 0.0);
            const auto v1 = lunar::graph_ordinate(from, to, GraphMode::Value, component, kEps);
            const auto v2 = lunar::graph_ordinate(from, to, GraphMode::Value, component, 2.0 * kEps);
            REQUIRE(v0.has_value());
            REQUIRE(v1.has_value());
            REQUIRE(v2.has_value());
            const double fd_out = (-3.0 * *v0 + 4.0 * *v1 - *v2) / (2.0 * kEps);
            REQUIRE(near(handle_out_slope, fd_out, 1.0e-3));

            const auto w0 = lunar::graph_ordinate(from, to, GraphMode::Value, component, 1.0);
            const auto w1 = lunar::graph_ordinate(from, to, GraphMode::Value, component, 1.0 - kEps);
            const auto w2 = lunar::graph_ordinate(from, to, GraphMode::Value, component, 1.0 - 2.0 * kEps);
            REQUIRE(w0.has_value());
            REQUIRE(w1.has_value());
            REQUIRE(w2.has_value());
            const double fd_in = (3.0 * *w0 - 4.0 * *w1 + *w2) / (2.0 * kEps);
            REQUIRE(near(handle_in_slope, fd_in, 1.0e-3));

            const auto rt_out = lunar::graph_tangent(
                from, to, GraphSide::Outgoing, GraphMode::Value, component, *h_out);
            const auto rt_in = lunar::graph_tangent(
                from, to, GraphSide::Incoming, GraphMode::Value, component, *h_in);
            if (component == 2) {
                // Zero outgoing Z spatial handle yields a singular zero endpoint slope.
                REQUIRE(near(h_out->ordinate, start_vec[axis]));
                REQUIRE_FALSE(rt_out.has_value());
            } else {
                REQUIRE(rt_out.has_value());
                REQUIRE(near(rt_out->influence, from.out_tangent.influence));
                REQUIRE(near(rt_out->speed, from.out_tangent.speed));
            }
            REQUIRE(rt_in.has_value());
            REQUIRE(near(rt_in->influence, to.in_tangent.influence));
            REQUIRE(near(rt_in->speed, to.in_tangent.speed));
        }
    }

    SECTION("Vec2 closed spatial loop uses spatial handles even when endpoints coincide") {
        Keyframe from;
        from.time = 0;
        from.value = lunar::make_vec2(glm::dvec2{10.0, 20.0});
        from.out_interp = InterpMode::Bezier;
        from.out_tangent = Tangent{0.35, 30.0};
        from.spatial_out = glm::dvec3{15.0, -5.0, 0.0};

        Keyframe to;
        to.time = 2 * lunar::kTicksPerSecond;
        to.value = lunar::make_vec2(glm::dvec2{10.0, 20.0});
        to.in_interp = InterpMode::Bezier;
        to.in_tangent = Tangent{0.25, 18.0};
        to.spatial_in = glm::dvec3{-10.0, 8.0, 0.0};

        const SegmentTiming segment = lunar::make_segment_timing(from, to);
        REQUIRE_FALSE(segment.hold);
        REQUIRE(segment.value_scale > 0.0);

        for (std::size_t component = 0; component < 2; ++component) {
            const auto axis = static_cast<glm::length_t>(component);
            const auto h_out = lunar::graph_handle(
                from, to, GraphSide::Outgoing, GraphMode::Value, component);
            const auto h_in = lunar::graph_handle(
                from, to, GraphSide::Incoming, GraphMode::Value, component);
            REQUIRE(h_out.has_value());
            REQUIRE(h_in.has_value());

            const double origin = std::get<glm::dvec2>(from.value)[axis];
            REQUIRE(near(h_out->ordinate, origin + 3.0 * from.spatial_out[axis] * segment.timing.y1));
            REQUIRE(near(h_in->ordinate, origin - 3.0 * to.spatial_in[axis] * (segment.timing.y2 - 1.0)));

            const auto rt_out = lunar::graph_tangent(
                from, to, GraphSide::Outgoing, GraphMode::Value, component, *h_out);
            const auto rt_in = lunar::graph_tangent(
                from, to, GraphSide::Incoming, GraphMode::Value, component, *h_in);
            REQUIRE(rt_out.has_value());
            REQUIRE(rt_in.has_value());
            REQUIRE(near(rt_out->influence, from.out_tangent.influence));
            REQUIRE(near(rt_out->speed, from.out_tangent.speed));
            REQUIRE(near(rt_in->influence, to.in_tangent.influence));
            REQUIRE(near(rt_in->speed, to.in_tangent.speed));
        }
    }

    SECTION("Vec2 with zero spatial handles falls back to chord component slope") {
        Keyframe from;
        from.time = 0;
        from.value = lunar::make_vec2(glm::dvec2{5.0, 40.0});
        from.out_interp = InterpMode::Bezier;
        from.out_tangent = Tangent{0.3, 25.0};

        Keyframe to;
        to.time = 2 * lunar::kTicksPerSecond;
        to.value = lunar::make_vec2(glm::dvec2{35.0, 0.0});
        to.in_interp = InterpMode::Bezier;
        to.in_tangent = Tangent{0.4, 15.0};

        const SegmentTiming segment = lunar::make_segment_timing(from, to);
        const auto h_out_y = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 1);
        const auto h_in_y = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 1);
        REQUIRE(h_out_y.has_value());
        REQUIRE(h_in_y.has_value());
        REQUIRE(near(h_out_y->ordinate, 40.0 + (-40.0) * segment.timing.y1));
        REQUIRE(near(h_in_y->ordinate, 0.0 + (-40.0) * (segment.timing.y2 - 1.0)));

        const auto rt_in_y = lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Value, 1, *h_in_y);
        REQUIRE(rt_in_y.has_value());
        REQUIRE(near(rt_in_y->influence, 0.4));
        REQUIRE(near(rt_in_y->speed, 15.0));
    }
}

TEST_CASE("Exact interior peak speed matches analytic known cubics", "[core][graph_curve]") {
    SECTION("Asymmetric non-linear X cubic with golden-ratio stationary point (a != 0)") {
        // x1 = 0.5, x2 = 0.5 => X'(t)/3 = 0.5 - t + t^2
        // y1 = 0.0, y2 = 0.5 => Y'(t)/3 = t - 0.5*t^2
        // Stationary condition: t^2 + t - 1 = 0 => t* = (sqrt(5) - 1) / 2
        // Exact normalized peak slope: Y'(t*)/X'(t*) = (1 + sqrt(5)) / 2 (golden ratio)
        constexpr TimeTicks kDuration = 5 * (lunar::kTicksPerSecond / 2); // 2.5 s
        const Keyframe from = make_scalar_key(
            0, 10.0, InterpMode::Linear, InterpMode::Bezier, {}, Tangent{0.5, 0.0});
        const Keyframe to = make_scalar_key(
            kDuration, 60.0, InterpMode::Bezier, InterpMode::Linear, Tangent{0.5, 20.0}, {});

        const SegmentTiming segment = lunar::make_segment_timing(from, to);
        REQUIRE(near(segment.timing.x1, 0.5));
        REQUIRE(near(segment.timing.y1, 0.0));
        REQUIRE(near(segment.timing.x2, 0.5));
        REQUIRE(near(segment.timing.y2, 0.5));

        const double phi = 0.5 * (1.0 + std::sqrt(5.0));
        const double expected_peak = phi * (50.0 / 2.5);
        const double peak = lunar::graph_peak_speed(from, to);
        REQUIRE(near(peak, expected_peak));
        REQUIRE(peak > 20.0);

        const double t_star = 0.5 * (std::sqrt(5.0) - 1.0);
        const double u_star = lunar::bezier_x(segment.timing, t_star);
        const auto speed_at_peak = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, u_star);
        REQUIRE(speed_at_peak.has_value());
        REQUIRE(near(*speed_at_peak, expected_peak, 1.0e-5));

        // No sampled interior point exceeds the analytic peak.
        for (int i = 0; i <= 200; ++i) {
            const double u = static_cast<double>(i) / 200.0;
            const auto speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, u);
            REQUIRE(speed.has_value());
            REQUIRE(std::fabs(*speed) <= expected_peak + 1.0e-6);
        }
    }

    SECTION("Linear-X asymmetric overshoot cubic (a == 0 branch)") {
        // x1 = 1/3, x2 = 2/3 => X(t) = t, X'(t) = 1
        // y1 = 0.0, y2 = 1.5 => Y'(t) = 9t - 10.5 t^2, peak at t* = 3/7 => Y'(3/7) = 27/14
        // With value_scale = 28 and dt = 2 s => exact peak speed = (27/14) * 14 = 27.0
        const Keyframe from = make_scalar_key(
            0, 0.0, InterpMode::Linear, InterpMode::Bezier, {}, Tangent{1.0 / 3.0, 0.0});
        const Keyframe to = make_scalar_key(
            2 * lunar::kTicksPerSecond, 28.0, InterpMode::Bezier, InterpMode::Linear,
            Tangent{1.0 / 3.0, -21.0}, {});

        REQUIRE(near(lunar::graph_peak_speed(from, to), 27.0));
        const auto speed_at_peak = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 3.0 / 7.0);
        REQUIRE(speed_at_peak.has_value());
        REQUIRE(near(*speed_at_peak, 27.0, 1.0e-5));
    }

    SECTION("Negative interior extremum dominates positive endpoints via absolute magnitude") {
        // x1 = 0.9, x2 = 0.1 => X'(0.5)/3 = 0.05
        // y1 = 1.5, y2 = -0.5 => Y'(0.5)/3 = -0.25 => Y'(0.5)/X'(0.5) = -5.0
        // With value_scale = 40 and dt = 2 s => ups = 20 => speed(0.5) = -100, endpoints = +33.333...
        Keyframe from = make_scalar_key(0, 0.0);
        Keyframe to = make_scalar_key(2 * lunar::kTicksPerSecond, 40.0);
        REQUIRE(lunar::apply_graph_preset(from, to, BezierTiming{0.9, 1.5, 0.1, -0.5}));

        const auto mid_speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, 0.5);
        REQUIRE(mid_speed.has_value());
        REQUIRE(near(*mid_speed, -100.0, 1.0e-4));
        REQUIRE(near(lunar::graph_peak_speed(from, to), 100.0));
    }
}

TEST_CASE("Graph preset preserves asymmetric overshoot", "[core][graph_curve]") {
    constexpr BezierTiming kAsymmetricOvershoot{0.25, -0.35, 0.70, 1.45};
    constexpr TimeTicks kDuration = 3 * (lunar::kTicksPerSecond / 2); // 1.5 s

    SECTION("Promotes Hold segment to Bezier and preserves exact asymmetric overshoot") {
        Keyframe from = make_scalar_key(0, 20.0, InterpMode::Hold, InterpMode::Hold);
        Keyframe to = make_scalar_key(kDuration, 80.0, InterpMode::Hold, InterpMode::Hold);

        REQUIRE(lunar::apply_graph_preset(from, to, kAsymmetricOvershoot));
        REQUIRE(from.out_interp == InterpMode::Bezier);
        REQUIRE(to.in_interp == InterpMode::Bezier);
        REQUIRE(from.in_interp == InterpMode::Hold);
        REQUIRE(to.out_interp == InterpMode::Hold);

        // ups = 60 / 1.5 = 40; out_speed = -0.35 * 40 / 0.25 = -56; in_speed = -0.45 * 40 / 0.30 = -60
        REQUIRE(near(from.out_tangent.influence, 0.25));
        REQUIRE(near(from.out_tangent.speed, -56.0));
        REQUIRE(near(to.in_tangent.influence, 0.30));
        REQUIRE(near(to.in_tangent.speed, -60.0));

        const SegmentTiming segment = lunar::make_segment_timing(from, to);
        REQUIRE_FALSE(segment.hold);
        REQUIRE(near(segment.timing.x1, kAsymmetricOvershoot.x1));
        REQUIRE(near(segment.timing.y1, kAsymmetricOvershoot.y1));
        REQUIRE(near(segment.timing.x2, kAsymmetricOvershoot.x2));
        REQUIRE(near(segment.timing.y2, kAsymmetricOvershoot.y2));

        const auto h_out = lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 0);
        const auto h_in = lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 0);
        REQUIRE(h_out.has_value());
        REQUIRE(h_in.has_value());
        REQUIRE(near(h_out->position, 0.25));
        REQUIRE(near(h_out->ordinate, 20.0 + 60.0 * (-0.35)));
        REQUIRE(near(h_in->position, 0.70));
        REQUIRE(near(h_in->ordinate, 80.0 + 60.0 * (1.45 - 1.0)));

        const auto early = lunar::graph_ordinate(from, to, GraphMode::Value, 0, 0.1);
        const auto late = lunar::graph_ordinate(from, to, GraphMode::Value, 0, 0.9);
        REQUIRE(early.has_value());
        REQUIRE(late.has_value());
        REQUIRE(*early < 20.0);
        REQUIRE(*late > 80.0);
        REQUIRE(near(*early, 20.0 + 60.0 * lunar::bezier_ease(kAsymmetricOvershoot, 0.1), 1.0e-7));
        REQUIRE(near(*late, 20.0 + 60.0 * lunar::bezier_ease(kAsymmetricOvershoot, 0.9), 1.0e-7));
    }

    SECTION("Decreasing scalar also preserves asymmetric overshoot") {
        Keyframe from = make_scalar_key(0, 80.0);
        Keyframe to = make_scalar_key(kDuration, 20.0);

        REQUIRE(lunar::apply_graph_preset(from, to, kAsymmetricOvershoot));
        const SegmentTiming segment = lunar::make_segment_timing(from, to);
        REQUIRE(near(segment.timing.x1, kAsymmetricOvershoot.x1));
        REQUIRE(near(segment.timing.y1, kAsymmetricOvershoot.y1));
        REQUIRE(near(segment.timing.x2, kAsymmetricOvershoot.x2));
        REQUIRE(near(segment.timing.y2, kAsymmetricOvershoot.y2));

        const auto early = lunar::graph_ordinate(from, to, GraphMode::Value, 0, 0.1);
        const auto late = lunar::graph_ordinate(from, to, GraphMode::Value, 0, 0.9);
        REQUIRE(early.has_value());
        REQUIRE(late.has_value());
        REQUIRE(*early > 80.0);
        REQUIRE(*late < 20.0);
    }

    SECTION("Non-finite preset is rejected without mutating keys") {
        Keyframe from = make_scalar_key(
            0, 20.0, InterpMode::Linear, InterpMode::Bezier, {}, Tangent{0.4, 10.0});
        Keyframe to = make_scalar_key(
            kDuration, 80.0, InterpMode::Bezier, InterpMode::Linear, Tangent{0.5, 12.0}, {});
        const Keyframe orig_from = from;
        const Keyframe orig_to = to;

        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        REQUIRE_FALSE(lunar::apply_graph_preset(from, to, BezierTiming{nan, 0.0, 0.5, 1.0}));
        REQUIRE_FALSE(lunar::apply_graph_preset(from, to, BezierTiming{0.2, inf, 0.5, 1.0}));
        REQUIRE(from == orig_from);
        REQUIRE(to == orig_to);
    }
}

TEST_CASE("Degenerate and Hold segments behave safely", "[core][graph_curve]") {
    const auto assert_unusable = [](const Keyframe& from, const Keyframe& to, bool expect_value) {
        REQUIRE_FALSE(lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 0).has_value());
        REQUIRE_FALSE(lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, 0).has_value());
        REQUIRE_FALSE(lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Speed, 0).has_value());
        REQUIRE_FALSE(lunar::graph_handle(from, to, GraphSide::Incoming, GraphMode::Speed, 0).has_value());

        REQUIRE_FALSE(lunar::graph_tangent(
            from, to, GraphSide::Outgoing, GraphMode::Value, 0, GraphPoint{0.3, 10.0}).has_value());
        REQUIRE_FALSE(lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Speed, 0, GraphPoint{0.7, 10.0}).has_value());

        for (const double pos : {0.0, 0.5, 1.0}) {
            const auto speed = lunar::graph_ordinate(from, to, GraphMode::Speed, 0, pos);
            REQUIRE(speed.has_value());
            REQUIRE(*speed == 0.0);
        }

        const auto mid_val = lunar::graph_ordinate(from, to, GraphMode::Value, 0, 0.5);
        REQUIRE(mid_val.has_value() == expect_value);
        REQUIRE(lunar::graph_peak_speed(from, to) == 0.0);
    };

    SECTION("Hold on outgoing or incoming side steps cleanly at position 1.0") {
        const Keyframe from_hold = make_scalar_key(0, 15.0, InterpMode::Linear, InterpMode::Hold);
        const Keyframe to_lin = make_scalar_key(lunar::kTicksPerSecond, 45.0);
        assert_unusable(from_hold, to_lin, true);
        REQUIRE(near(*lunar::graph_ordinate(from_hold, to_lin, GraphMode::Value, 0, 0.0), 15.0));
        REQUIRE(near(*lunar::graph_ordinate(from_hold, to_lin, GraphMode::Value, 0, 0.999), 15.0));
        REQUIRE(near(*lunar::graph_ordinate(
            from_hold, to_lin, GraphMode::Value, 0, std::numeric_limits<double>::quiet_NaN()), 15.0));
        REQUIRE(near(*lunar::graph_ordinate(from_hold, to_lin, GraphMode::Value, 0, 1.0), 45.0));

        const Keyframe from_lin = make_scalar_key(0, 15.0);
        const Keyframe to_hold = make_scalar_key(
            lunar::kTicksPerSecond, 45.0, InterpMode::Hold, InterpMode::Linear);
        assert_unusable(from_lin, to_hold, true);
        REQUIRE(near(*lunar::graph_ordinate(from_lin, to_hold, GraphMode::Value, 0, 0.5), 15.0));
        REQUIRE(near(*lunar::graph_ordinate(from_lin, to_hold, GraphMode::Value, 0, 1.0), 45.0));
    }

    SECTION("Zero duration, reversed duration, equal values, mismatched and non-numeric kinds") {
        const Keyframe same_a = make_scalar_key(lunar::kTicksPerSecond, 10.0);
        const Keyframe same_b = make_scalar_key(lunar::kTicksPerSecond, 50.0);
        assert_unusable(same_a, same_b, true);

        const Keyframe rev_a = make_scalar_key(2 * lunar::kTicksPerSecond, 10.0);
        const Keyframe rev_b = make_scalar_key(lunar::kTicksPerSecond, 50.0);
        assert_unusable(rev_a, rev_b, true);

        const Keyframe flat_a = make_scalar_key(0, 42.0);
        const Keyframe flat_b = make_scalar_key(lunar::kTicksPerSecond, 42.0);
        assert_unusable(flat_a, flat_b, true);
        REQUIRE(near(*lunar::graph_ordinate(flat_a, flat_b, GraphMode::Value, 0, 0.5), 42.0));

        Keyframe bool_a;
        bool_a.time = 0;
        bool_a.value = lunar::make_bool(false);
        Keyframe bool_b;
        bool_b.time = lunar::kTicksPerSecond;
        bool_b.value = lunar::make_bool(true);
        assert_unusable(bool_a, bool_b, false);

        Keyframe mismatch_a = make_scalar_key(0, 10.0);
        Keyframe mismatch_b;
        mismatch_b.time = lunar::kTicksPerSecond;
        mismatch_b.value = lunar::make_vec2(glm::dvec2{20.0, 30.0});
        assert_unusable(mismatch_a, mismatch_b, true);

        // apply_graph_preset rejects degenerate segments without mutating keys.
        for (auto [a, b] : {
                 std::pair{same_a, same_b},
                 std::pair{rev_a, rev_b},
                 std::pair{flat_a, flat_b},
                 std::pair{bool_a, bool_b},
                 std::pair{mismatch_a, mismatch_b},
             }) {
            const Keyframe orig_a = a;
            const Keyframe orig_b = b;
            REQUIRE_FALSE(lunar::apply_graph_preset(a, b, BezierTiming{0.42, 0.0, 0.58, 1.0}));
            REQUIRE(a == orig_a);
            REQUIRE(b == orig_b);
        }
    }

    SECTION("Out-of-range component, non-finite point, influence clamping, and vertical peak") {
        const Keyframe from = make_scalar_key(0, 0.0);
        const Keyframe to = make_scalar_key(lunar::kTicksPerSecond, 100.0);

        REQUIRE_FALSE(lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 1).has_value());
        REQUIRE_FALSE(lunar::graph_tangent(
            from, to, GraphSide::Outgoing, GraphMode::Value, 1, GraphPoint{0.3, 30.0}).has_value());
        REQUIRE_FALSE(lunar::graph_ordinate(from, to, GraphMode::Value, 1, 0.5).has_value());

        const double nan = std::numeric_limits<double>::quiet_NaN();
        REQUIRE_FALSE(lunar::graph_tangent(
            from, to, GraphSide::Outgoing, GraphMode::Speed, 0, GraphPoint{nan, 10.0}).has_value());
        REQUIRE_FALSE(lunar::graph_tangent(
            from, to, GraphSide::Outgoing, GraphMode::Speed, 0, GraphPoint{0.5, nan}).has_value());

        const auto clamped_lo = lunar::graph_tangent(
            from, to, GraphSide::Outgoing, GraphMode::Speed, 0, GraphPoint{-0.5, 25.0});
        const auto clamped_hi = lunar::graph_tangent(
            from, to, GraphSide::Incoming, GraphMode::Speed, 0, GraphPoint{-0.2, 25.0});
        REQUIRE(clamped_lo.has_value());
        REQUIRE(clamped_hi.has_value());
        REQUIRE(near(clamped_lo->influence, 0.01));
        REQUIRE(near(clamped_lo->speed, 25.0));
        REQUIRE(near(clamped_hi->influence, 1.0));
        REQUIRE(near(clamped_hi->speed, 25.0));

        // Vertical midpoint tangent: x1 = 1.0, x2 = 0.0 => X'(0.5) = 0 while Y'(0.5) = 1.5.
        const Keyframe v_from = make_scalar_key(
            0, 0.0, InterpMode::Linear, InterpMode::Bezier, {}, Tangent{1.0, 0.0});
        const Keyframe v_to = make_scalar_key(
            lunar::kTicksPerSecond, 100.0, InterpMode::Bezier, InterpMode::Linear,
            Tangent{1.0, 0.0}, {});
        REQUIRE(std::isinf(lunar::graph_peak_speed(v_from, v_to)));
        REQUIRE(lunar::graph_peak_speed(v_from, v_to) > 0.0);
    }
}

TEST_CASE("Huge absolute ticks with small span preserve exact timing and graph math", "[core][graph_curve]") {
    constexpr BezierTiming kPreset{0.30, -0.20, 0.65, 1.25};

    const auto check_shifted = [&](TimeTicks base, TimeTicks span) {
        CAPTURE(base, span);
        Keyframe ref_from = make_scalar_key(0, 120.0);
        Keyframe ref_to = make_scalar_key(span, 40.0);
        REQUIRE(lunar::apply_graph_preset(ref_from, ref_to, kPreset));

        Keyframe huge_from = make_scalar_key(base, 120.0);
        Keyframe huge_to = make_scalar_key(base + span, 40.0);
        REQUIRE(lunar::apply_graph_preset(huge_from, huge_to, kPreset));

        REQUIRE(near_rel(huge_from.out_tangent.influence, ref_from.out_tangent.influence));
        REQUIRE(near_rel(huge_from.out_tangent.speed, ref_from.out_tangent.speed));
        REQUIRE(near_rel(huge_to.in_tangent.influence, ref_to.in_tangent.influence));
        REQUIRE(near_rel(huge_to.in_tangent.speed, ref_to.in_tangent.speed));

        const SegmentTiming ref_seg = lunar::make_segment_timing(ref_from, ref_to);
        const SegmentTiming huge_seg = lunar::make_segment_timing(huge_from, huge_to);
        REQUIRE_FALSE(ref_seg.hold);
        REQUIRE_FALSE(huge_seg.hold);
        REQUIRE(near(huge_seg.timing.x1, ref_seg.timing.x1));
        REQUIRE(near(huge_seg.timing.y1, ref_seg.timing.y1));
        REQUIRE(near(huge_seg.timing.x2, ref_seg.timing.x2));
        REQUIRE(near(huge_seg.timing.y2, ref_seg.timing.y2));

        // Verify evaluator progress directly at an interior tick inside a sub-ULP span.
        const TimeTicks quarter_offset = span / 4;
        REQUIRE(quarter_offset > 0);
        const double ref_prog = ref_seg.evaluate_progress(quarter_offset);
        const double huge_prog = huge_seg.evaluate_progress(base + quarter_offset);
        REQUIRE(near(huge_prog, ref_prog));

        for (const GraphSide side : {GraphSide::Outgoing, GraphSide::Incoming}) {
            for (const GraphMode mode : {GraphMode::Value, GraphMode::Speed}) {
                const auto ref_h = lunar::graph_handle(ref_from, ref_to, side, mode, 0);
                const auto huge_h = lunar::graph_handle(huge_from, huge_to, side, mode, 0);
                REQUIRE(ref_h.has_value());
                REQUIRE(huge_h.has_value());
                REQUIRE(near(huge_h->position, ref_h->position));
                REQUIRE(near_rel(huge_h->ordinate, ref_h->ordinate));

                const auto huge_rt = lunar::graph_tangent(huge_from, huge_to, side, mode, 0, *huge_h);
                const auto ref_rt = lunar::graph_tangent(ref_from, ref_to, side, mode, 0, *ref_h);
                REQUIRE(huge_rt.has_value());
                REQUIRE(ref_rt.has_value());
                REQUIRE(near(huge_rt->influence, ref_rt->influence));
                REQUIRE(near_rel(huge_rt->speed, ref_rt->speed));
            }
        }

        for (const double u : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            const auto ref_val = lunar::graph_ordinate(ref_from, ref_to, GraphMode::Value, 0, u);
            const auto huge_val = lunar::graph_ordinate(huge_from, huge_to, GraphMode::Value, 0, u);
            const auto ref_spd = lunar::graph_ordinate(ref_from, ref_to, GraphMode::Speed, 0, u);
            const auto huge_spd = lunar::graph_ordinate(huge_from, huge_to, GraphMode::Speed, 0, u);
            REQUIRE(ref_val.has_value());
            REQUIRE(huge_val.has_value());
            REQUIRE(ref_spd.has_value());
            REQUIRE(huge_spd.has_value());
            REQUIRE(near_rel(*huge_val, *ref_val));
            REQUIRE(near_rel(*huge_spd, *ref_spd));
        }

        REQUIRE(near_rel(lunar::graph_peak_speed(huge_from, huge_to),
                         lunar::graph_peak_speed(ref_from, ref_to)));
    };

    // Span of 400 ticks is smaller than 1 double-ULP (1024) near INT64_MAX / INT64_MIN,
    // catching precision loss from floating-point timestamp subtraction.
    check_shifted(std::numeric_limits<TimeTicks>::max() - 400, 400);
    check_shifted(std::numeric_limits<TimeTicks>::min(), 400);
    check_shifted(TimeTicks{1} << 60, lunar::kTicksPerSecond / 2);
}

TEST_CASE("Planar graph controls ignore out-of-plane spatial handles", "[core][graph_curve]") {
    Keyframe from;
    Keyframe to;
    from.value = glm::dvec2(0, 0);
    to.value = glm::dvec2(10, 0);
    to.time = lunar::kTicksPerSecond;
    from.spatial_out.z = 100;
    to.spatial_in.z = -100;

    REQUIRE(lunar::make_segment_timing(from, to).value_scale == 10.0);
    REQUIRE(near(*lunar::graph_ordinate(from, to, GraphMode::Value, 0, 0.25), 2.5));
    REQUIRE(near(lunar::graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, 0)->ordinate,
                 10.0 / 3.0));
}
