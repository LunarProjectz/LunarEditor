#pragma once

namespace lunar {

/// Normalized cubic Bezier timing curve on the unit square.
///
/// P0 = (0, 0), P1 = (x1, y1), P2 = (x2, y2), P3 = (1, 1).
/// The default handles describe the identity curve y = x, so the default timing
/// is exactly linear. Y control points may overshoot [0, 1]; X control points
/// are clamped before solving so the curve stays a function of progress.
struct BezierTiming {
    double x1{1.0 / 3.0};
    double y1{1.0 / 3.0};
    double x2{2.0 / 3.0};
    double y2{2.0 / 3.0};

    [[nodiscard]] friend constexpr bool operator==(const BezierTiming&, const BezierTiming&) = default;
};

/// Accepted absolute residual |x(s) - u| for the time-to-progress solve.
inline constexpr double kBezierSolverTolerance = 1.0e-7;
/// Upper bound on Newton/bisection iterations for one solve.
inline constexpr int kBezierMaxIterations = 64;
/// Below this |dx/dt| the solver and slope report degenerate behaviour instead
/// of dividing by a vanishing derivative.
inline constexpr double kBezierMinDerivative = 1.0e-12;

/// Cubic X coordinate at curve parameter `t`. Evaluates the literal control
/// points; no sanitizing. `t` outside [0, 1] extrapolates.
[[nodiscard]] double bezier_x(const BezierTiming& timing, double t) noexcept;

/// Cubic Y coordinate at curve parameter `t`. Evaluates the literal control
/// points; no clamping, so overshoot is preserved.
[[nodiscard]] double bezier_y(const BezierTiming& timing, double t) noexcept;

/// dX/dt at curve parameter `t`.
[[nodiscard]] double bezier_dx(const BezierTiming& timing, double t) noexcept;

/// dY/dt at curve parameter `t`.
[[nodiscard]] double bezier_dy(const BezierTiming& timing, double t) noexcept;

/// Curve parameter `s` whose X coordinate equals `u`, i.e. the inverse of
/// bezier_x. Nonfinite `u` and `u <= 0` return 0; `u >= 1` returns 1.
/// Otherwise Newton-Raphson runs inside a maintained [0, 1] bracket with a
/// bisection fallback, stopping at kBezierSolverTolerance or
/// kBezierMaxIterations. Nonfinite control points fall back to the defaults and
/// X controls are clamped to [0, 1] first.
[[nodiscard]] double bezier_solve_s(const BezierTiming& timing, double u) noexcept;

/// Eased progress: bezier_y evaluated at bezier_solve_s(timing, u).
/// Endpoints are exact (0 and 1); interior values may overshoot [0, 1] when the
/// Y control points do.
[[nodiscard]] double bezier_ease(const BezierTiming& timing, double u) noexcept;

/// dY/dX at progress `u` (the graph-editor tangent). Returns 0 when the X
/// derivative is below kBezierMinDerivative, which only happens for degenerate
/// timing controls.
[[nodiscard]] double bezier_slope(const BezierTiming& timing, double u) noexcept;

} // namespace lunar
