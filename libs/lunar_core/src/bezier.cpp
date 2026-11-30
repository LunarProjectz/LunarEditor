#include "lunar/core/bezier.hpp"

#include <cmath>

namespace lunar {
namespace {

constexpr double kDefaultFirstControl = 1.0 / 3.0;
constexpr double kDefaultSecondControl = 2.0 / 3.0;

[[nodiscard]] constexpr double clamp_unit_interval(double value) noexcept {
    if (value < 0.0) {
        return 0.0;
    }
    if (value > 1.0) {
        return 1.0;
    }
    return value;
}

/// Bernstein form of one axis of a cubic Bezier with P0 = 0 and P3 = 1.
[[nodiscard]] constexpr double bezier_axis(double first, double second, double t) noexcept {
    const double inverse = 1.0 - t;
    return 3.0 * inverse * inverse * t * first
        + 3.0 * inverse * t * t * second
        + t * t * t;
}

/// Derivative of bezier_axis with respect to `t`.
[[nodiscard]] constexpr double bezier_axis_derivative(
    double first,
    double second,
    double t) noexcept {
    const double inverse = 1.0 - t;
    return 3.0 * inverse * inverse * first
        + 6.0 * inverse * t * (second - first)
        + 3.0 * t * t * (1.0 - second);
}

/// Replaces nonfinite controls with the linear defaults and clamps X controls
/// to [0, 1]. Crossed X controls remain crossed; the solver's bracket still
/// bounds a root, but the curve is not guaranteed to be monotonic.
[[nodiscard]] BezierTiming sanitized_timing(const BezierTiming& timing) noexcept {
    BezierTiming result;
    result.x1 = std::isfinite(timing.x1) ? clamp_unit_interval(timing.x1) : kDefaultFirstControl;
    result.y1 = std::isfinite(timing.y1) ? timing.y1 : kDefaultFirstControl;
    result.x2 = std::isfinite(timing.x2) ? clamp_unit_interval(timing.x2) : kDefaultSecondControl;
    result.y2 = std::isfinite(timing.y2) ? timing.y2 : kDefaultSecondControl;
    return result;
}

/// Solves X(s) = progress for sanitized timing. Preconditions: timing has
/// finite, clamped X controls and progress is strictly inside (0, 1).
[[nodiscard]] double solve_normalized(const BezierTiming& timing, double progress) noexcept {
    double lower = 0.0;
    double upper = 1.0;
    double parameter = progress;

    for (int iteration = 0; iteration < kBezierMaxIterations; ++iteration) {
        const double error = bezier_axis(timing.x1, timing.x2, parameter) - progress;
        if (std::fabs(error) <= kBezierSolverTolerance) {
            return parameter;
        }

        if (error > 0.0) {
            upper = parameter;
        } else {
            lower = parameter;
        }

        const double derivative = bezier_axis_derivative(timing.x1, timing.x2, parameter);
        double next = parameter;
        if (std::fabs(derivative) >= kBezierMinDerivative) {
            next = parameter - error / derivative;
        }
        if (!(next > lower && next < upper)) {
            next = lower + (upper - lower) * 0.5;
        }
        if (next == parameter) {
            return parameter;
        }
        parameter = next;
    }

    return parameter;
}

} // namespace

double bezier_x(const BezierTiming& timing, double t) noexcept {
    return bezier_axis(timing.x1, timing.x2, t);
}

double bezier_y(const BezierTiming& timing, double t) noexcept {
    return bezier_axis(timing.y1, timing.y2, t);
}

double bezier_dx(const BezierTiming& timing, double t) noexcept {
    return bezier_axis_derivative(timing.x1, timing.x2, t);
}

double bezier_dy(const BezierTiming& timing, double t) noexcept {
    return bezier_axis_derivative(timing.y1, timing.y2, t);
}

double bezier_solve_s(const BezierTiming& timing, double u) noexcept {
    if (!std::isfinite(u) || u <= 0.0) {
        return 0.0;
    }
    if (u >= 1.0) {
        return 1.0;
    }
    return solve_normalized(sanitized_timing(timing), u);
}

double bezier_ease(const BezierTiming& timing, double u) noexcept {
    if (!std::isfinite(u) || u <= 0.0) {
        return 0.0;
    }
    if (u >= 1.0) {
        return 1.0;
    }

    const BezierTiming sanitized = sanitized_timing(timing);
    return bezier_axis(sanitized.y1, sanitized.y2, solve_normalized(sanitized, u));
}

double bezier_slope(const BezierTiming& timing, double u) noexcept {
    if (!std::isfinite(u)) {
        return 0.0;
    }

    const BezierTiming sanitized = sanitized_timing(timing);
    double progress = u;
    if (progress < 0.0) {
        progress = 0.0;
    } else if (progress > 1.0) {
        progress = 1.0;
    }

    const double parameter = solve_normalized(sanitized, progress);
    const double dx = bezier_axis_derivative(sanitized.x1, sanitized.x2, parameter);
    if (std::fabs(dx) < kBezierMinDerivative) {
        return 0.0;
    }
    return bezier_axis_derivative(sanitized.y1, sanitized.y2, parameter) / dx;
}

} // namespace lunar
