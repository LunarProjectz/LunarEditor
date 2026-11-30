#include <catch2/catch_test_macros.hpp>

#include "lunar/core/bezier.hpp"

#include <array>
#include <cmath>
#include <limits>

namespace {

using lunar::BezierTiming;

[[nodiscard]] bool near(double actual, double expected, double tolerance) {
    return std::fabs(actual - expected) <= tolerance;
}

constexpr BezierTiming kEaseIn{0.42, 0.0, 1.0, 1.0};
constexpr BezierTiming kEaseOut{0.0, 0.0, 0.58, 1.0};
constexpr BezierTiming kEaseInOut{0.42, 0.0, 0.58, 1.0};

} // namespace

TEST_CASE("BezierTiming defaults are the linear identity", "[core][bezier]") {
    const BezierTiming timing;
    REQUIRE(timing.x1 == 1.0 / 3.0);
    REQUIRE(timing.y1 == 1.0 / 3.0);
    REQUIRE(timing.x2 == 2.0 / 3.0);
    REQUIRE(timing.y2 == 2.0 / 3.0);

    REQUIRE(lunar::kBezierSolverTolerance == 1.0e-7);
    REQUIRE(lunar::kBezierMaxIterations == 64);
    REQUIRE(lunar::kBezierMinDerivative == 1.0e-12);
}

TEST_CASE("Bezier axes hit the curve endpoints", "[core][bezier]") {
    for (const BezierTiming& timing : {BezierTiming{}, kEaseIn, kEaseOut, kEaseInOut}) {
        REQUIRE(lunar::bezier_x(timing, 0.0) == 0.0);
        REQUIRE(lunar::bezier_y(timing, 0.0) == 0.0);
        REQUIRE(near(lunar::bezier_x(timing, 1.0), 1.0, 1.0e-12));
        REQUIRE(near(lunar::bezier_y(timing, 1.0), 1.0, 1.0e-12));
    }
}

TEST_CASE("Default timing is exactly y = x", "[core][bezier]") {
    const BezierTiming timing;
    for (const double t : {0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 1.0}) {
        CAPTURE(t);
        REQUIRE(near(lunar::bezier_x(timing, t), t, 1.0e-12));
        REQUIRE(near(lunar::bezier_y(timing, t), t, 1.0e-12));
    }
    for (const double u : {0.01, 0.1, 0.25, 0.5, 0.75, 0.99}) {
        CAPTURE(u);
        REQUIRE(near(lunar::bezier_solve_s(timing, u), u, 1.0e-9));
        REQUIRE(near(lunar::bezier_ease(timing, u), u, 1.0e-9));
    }
}

TEST_CASE("Bezier derivatives match central differences", "[core][bezier]") {
    const BezierTiming timing = kEaseInOut;
    constexpr double kStep = 1.0e-6;
    for (const double t : {0.1, 0.25, 0.4, 0.6, 0.75, 0.9}) {
        CAPTURE(t);
        const double numeric_dx =
            (lunar::bezier_x(timing, t + kStep) - lunar::bezier_x(timing, t - kStep))
            / (2.0 * kStep);
        const double numeric_dy =
            (lunar::bezier_y(timing, t + kStep) - lunar::bezier_y(timing, t - kStep))
            / (2.0 * kStep);
        REQUIRE(near(lunar::bezier_dx(timing, t), numeric_dx, 1.0e-6));
        REQUIRE(near(lunar::bezier_dy(timing, t), numeric_dy, 1.0e-6));
    }
}

TEST_CASE("bezier_solve_s inverts the X axis within tolerance", "[core][bezier]") {
    for (const BezierTiming& timing : {BezierTiming{}, kEaseIn, kEaseOut, kEaseInOut}) {
        double previous = -1.0;
        for (const double u : {1.0e-6, 0.01, 0.1, 0.25, 0.5, 0.75, 0.9, 0.99, 1.0 - 1.0e-6}) {
            CAPTURE(u);
            const double s = lunar::bezier_solve_s(timing, u);
            REQUIRE(s >= 0.0);
            REQUIRE(s <= 1.0);
            REQUIRE(std::fabs(lunar::bezier_x(timing, s) - u) <= lunar::kBezierSolverTolerance);
            REQUIRE(s >= previous);
            previous = s;
        }
    }
}

TEST_CASE("bezier_solve_s clamps and rejects nonfinite progress", "[core][bezier]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    REQUIRE(lunar::bezier_solve_s(kEaseIn, -1.0) == 0.0);
    REQUIRE(lunar::bezier_solve_s(kEaseIn, 0.0) == 0.0);
    REQUIRE(lunar::bezier_solve_s(kEaseIn, 2.0) == 1.0);
    REQUIRE(lunar::bezier_solve_s(kEaseIn, 1.0) == 1.0);
    REQUIRE(lunar::bezier_solve_s(kEaseIn, nan) == 0.0);
    REQUIRE(lunar::bezier_solve_s(kEaseIn, std::numeric_limits<double>::infinity()) == 0.0);
    REQUIRE(lunar::bezier_solve_s(kEaseIn, -std::numeric_limits<double>::infinity()) == 0.0);
}

TEST_CASE("bezier_solve_s handles degenerate X controls", "[core][bezier]") {
    // x1 = x2 = 0 collapses the X axis to t^3.
    const BezierTiming cubic{0.0, 0.0, 0.0, 1.0};
    REQUIRE(near(lunar::bezier_solve_s(cubic, 0.125), 0.5, 1.0e-6));
    REQUIRE(near(lunar::bezier_solve_s(cubic, 0.001), 0.1, 1.0e-4));

    // x1 = x2 = 1 mirrors it: X = 1 - (1 - t)^3.
    const BezierTiming mirrored{1.0, 0.0, 1.0, 1.0};
    REQUIRE(near(lunar::bezier_solve_s(mirrored, 0.875), 0.5, 1.0e-6));
    REQUIRE(near(lunar::bezier_solve_s(mirrored, 0.999), 0.9, 1.0e-4));

    // A steep middle still solves monotonically.
    const BezierTiming steep{1.0, 0.0, 0.0, 1.0};
    double previous = -1.0;
    for (const double u : {0.01, 0.1, 0.5, 0.9, 0.99}) {
        CAPTURE(u);
        const double s = lunar::bezier_solve_s(steep, u);
        REQUIRE(std::fabs(lunar::bezier_x(steep, s) - u) <= lunar::kBezierSolverTolerance);
        REQUIRE(s >= previous);
        previous = s;
    }
}

TEST_CASE("Bezier inversion stays within tolerance across crossed X controls", "[core][bezier]") {
    const std::array<double, 5> controls{0.0, 0.01, 0.5, 0.99, 1.0};
    for (const double x1 : controls) {
        for (const double x2 : controls) {
            const BezierTiming timing{x1, 0.0, x2, 1.0};
            for (const double u : {0.001, 0.01, 0.1, 0.25, 0.5, 0.75, 0.9, 0.99, 0.999}) {
                CAPTURE(x1, x2, u);
                const double parameter = lunar::bezier_solve_s(timing, u);
                REQUIRE(parameter >= 0.0);
                REQUIRE(parameter <= 1.0);
                REQUIRE(std::fabs(lunar::bezier_x(timing, parameter) - u)
                        <= lunar::kBezierSolverTolerance);
            }
        }
    }
}

TEST_CASE("Ease-in and ease-out sit on opposite sides of linear", "[core][bezier]") {
    const double ease_in_mid = lunar::bezier_ease(kEaseIn, 0.5);
    const double ease_out_mid = lunar::bezier_ease(kEaseOut, 0.5);
    REQUIRE(ease_in_mid > 0.0);
    REQUIRE(ease_in_mid < 0.5);
    REQUIRE(ease_out_mid > 0.5);
    REQUIRE(ease_out_mid < 1.0);
    REQUIRE(near(ease_in_mid + ease_out_mid, 1.0, 1.0e-9));

    REQUIRE(lunar::bezier_ease(kEaseIn, 0.25) < 0.25);
    REQUIRE(lunar::bezier_ease(kEaseOut, 0.25) > 0.25);
    REQUIRE(lunar::bezier_ease(kEaseIn, 0.75) < 0.75);
    REQUIRE(lunar::bezier_ease(kEaseOut, 0.75) > 0.75);
}

TEST_CASE("Mixed timing is monotonic and symmetric", "[core][bezier]") {
    double previous = -1.0;
    for (int step = 0; step <= 20; ++step) {
        const double u = static_cast<double>(step) / 20.0;
        CAPTURE(u);
        const double eased = lunar::bezier_ease(kEaseInOut, u);
        REQUIRE(eased >= previous);
        REQUIRE(near(eased, 1.0 - lunar::bezier_ease(kEaseInOut, 1.0 - u), 1.0e-9));
        previous = eased;
    }
    REQUIRE(near(lunar::bezier_ease(kEaseInOut, 0.5), 0.5, 1.0e-9));
    REQUIRE(lunar::bezier_slope(kEaseInOut, 0.5) > 1.0);
}

TEST_CASE("Y overshoot and undershoot are preserved", "[core][bezier]") {
    const BezierTiming overshoot{1.0 / 3.0, 2.0, 2.0 / 3.0, 2.0};
    REQUIRE(lunar::bezier_ease(overshoot, 0.5) > 1.0);
    REQUIRE(near(lunar::bezier_ease(overshoot, 0.5), 1.625, 1.0e-9));

    const BezierTiming undershoot{1.0 / 3.0, -1.0, 2.0 / 3.0, -1.0};
    REQUIRE(lunar::bezier_ease(undershoot, 0.5) < 0.0);
    REQUIRE(near(lunar::bezier_ease(undershoot, 0.5), -0.625, 1.0e-9));

    // Endpoints stay exact even with overshooting controls.
    REQUIRE(lunar::bezier_ease(overshoot, 0.0) == 0.0);
    REQUIRE(lunar::bezier_ease(overshoot, 1.0) == 1.0);
}

TEST_CASE("Nonfinite controls sanitize to the linear defaults", "[core][bezier]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const BezierTiming broken{nan, inf, -inf, nan};
    for (const double u : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        CAPTURE(u);
        REQUIRE(near(lunar::bezier_ease(broken, u), u, 1.0e-9));
        REQUIRE(near(lunar::bezier_solve_s(broken, u), u, 1.0e-9));
        REQUIRE(near(lunar::bezier_slope(broken, u), 1.0, 1.0e-9));
    }
}

TEST_CASE("X controls clamp to the unit interval before solving", "[core][bezier]") {
    const BezierTiming outside{2.0, 0.25, -1.0, 0.75};
    const BezierTiming clamped{1.0, 0.25, 0.0, 0.75};
    for (const double u : {0.01, 0.1, 0.3, 0.5, 0.7, 0.9, 0.99}) {
        CAPTURE(u);
        REQUIRE(near(
            lunar::bezier_solve_s(outside, u),
            lunar::bezier_solve_s(clamped, u),
            1.0e-12));
        REQUIRE(near(lunar::bezier_ease(outside, u), lunar::bezier_ease(clamped, u), 1.0e-12));
    }

    // Solving still lands inside the bracket for extreme controls.
    const BezierTiming extreme{1.0e9, 0.5, -1.0e9, 0.5};
    for (const double u : {0.1, 0.5, 0.9}) {
        CAPTURE(u);
        const double s = lunar::bezier_solve_s(extreme, u);
        REQUIRE(s >= 0.0);
        REQUIRE(s <= 1.0);
        REQUIRE(std::isfinite(s));
    }
}

TEST_CASE("bezier_slope reports graph-editor tangents", "[core][bezier]") {
    const BezierTiming timing;
    REQUIRE(near(lunar::bezier_slope(timing, 0.25), 1.0, 1.0e-9));
    REQUIRE(near(lunar::bezier_slope(timing, 0.5), 1.0, 1.0e-9));

    // Ease-in-out: flat at both ends, steeper than linear in the middle.
    REQUIRE(near(lunar::bezier_slope(kEaseInOut, 0.0), 0.0, 1.0e-9));
    REQUIRE(near(lunar::bezier_slope(kEaseInOut, 1.0), 0.0, 1.0e-9));
    REQUIRE(lunar::bezier_slope(kEaseInOut, 0.5) > 1.0);

    // Ease-in with a nonzero X handle keeps a finite start slope of y1/x1.
    const BezierTiming ease_in_slope{0.42, 0.21, 1.0, 1.0};
    REQUIRE(near(lunar::bezier_slope(ease_in_slope, 0.0), 0.5, 1.0e-9));
}

TEST_CASE("bezier_slope degrades safely on a vanishing X derivative", "[core][bezier]") {
    const BezierTiming degenerate{0.0, 1.0, 0.0, 1.0};
    REQUIRE(lunar::bezier_slope(degenerate, 0.0) == 0.0);
    REQUIRE(std::isfinite(lunar::bezier_slope(degenerate, 0.5)));
    REQUIRE(lunar::bezier_slope(degenerate, 1.0) == 0.0);

    REQUIRE(lunar::bezier_slope(kEaseIn, std::numeric_limits<double>::quiet_NaN()) == 0.0);
    REQUIRE(lunar::bezier_slope(kEaseIn, -5.0) >= 0.0);
    REQUIRE(std::isfinite(lunar::bezier_slope(kEaseIn, 5.0)));
}
