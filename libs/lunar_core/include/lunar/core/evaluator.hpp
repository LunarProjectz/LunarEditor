#pragma once

#include <optional>
#include <vector>

#include "lunar/core/bezier.hpp"
#include "lunar/core/expression.hpp"
#include "lunar/core/keyframe.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

namespace lunar {

/// Normalized Y coordinate of the outgoing (left) Speed Graph handle.
///
/// `influence` is clamped to [0.01, 1] and nonfinite influence falls back to
/// 1/3. Nonfinite `speed` is treated as 0. `dt_seconds` is the segment duration
/// and `value_scale` is the segment's value magnitude (absolute delta for
/// scalars, path length for vectors), so the result is dimensionless:
///
///     y1 = influence * speed * dt_seconds / value_scale
///
/// Nonpositive/nonfinite duration or scale returns the linear default (1/3).
[[nodiscard]] double outgoing_handle_y(
    double influence,
    double speed,
    double dt_seconds,
    double value_scale) noexcept;

/// Normalized Y coordinate of the incoming (right) Speed Graph handle:
///
///     y2 = 1 - influence * speed * dt_seconds / value_scale
///
/// Influence, speed, duration, and scale are sanitized exactly like
/// outgoing_handle_y; invalid duration/scale returns the linear default (2/3).
[[nodiscard]] double incoming_handle_y(
    double influence,
    double speed,
    double dt_seconds,
    double value_scale) noexcept;

/// Everything the evaluator needs to walk one keyframe-to-keyframe segment.
///
/// `start_time`/`end_time` are the resolved (roving-aware) key times.
/// `value_scale` is the segment magnitude used for Speed Graph conversion.
/// `hold` means "keep the left value until the right key": either side uses
/// Hold interpolation, the times are not forward-moving, the values are not
/// interpolatable, or the value scale is zero.
struct SegmentTiming {
    BezierTiming timing{};
    TimeTicks start_time{0};
    TimeTicks end_time{0};
    double value_scale{1.0};
    bool hold{false};

    /// Eased progress at `time`: 0 at/before start_time, 1 at/after end_time,
    /// bezier_ease in between. Hold segments report 0 until end_time. Interior
    /// progress may leave [0, 1] when the Y handles overshoot.
    [[nodiscard]] double evaluate_progress(TimeTicks time) const noexcept;

    [[nodiscard]] static double outgoing_handle_y(
        double influence,
        double speed,
        double dt_seconds,
        double value_scale) noexcept {
        return lunar::outgoing_handle_y(influence, speed, dt_seconds, value_scale);
    }

    [[nodiscard]] static double incoming_handle_y(
        double influence,
        double speed,
        double dt_seconds,
        double value_scale) noexcept {
        return lunar::incoming_handle_y(influence, speed, dt_seconds, value_scale);
    }

    [[nodiscard]] friend constexpr bool operator==(const SegmentTiming&, const SegmentTiming&) = default;
};

/// Converts one keyframe pair into Bezier control points.
///
/// A Linear side keeps the linear defaults (x = 1/3 or 2/3, y = x), which makes
/// the segment exactly linear. A Bezier side converts its AE-style influence
/// and speed through outgoing_handle_y/incoming_handle_y. Any Hold side forces
/// `hold`, as do non-numeric or mismatched value kinds, equal values (zero
/// scale), and nonpositive durations.
///
/// Clean-room note: the influence/speed conversion is original math derived
/// from docs/SPEC_CORE_DATA.md. AE-exact Speed Graph equivalence is unverified
/// (see docs/RESEARCH_NOTES.md).
[[nodiscard]] SegmentTiming make_segment_timing(const Keyframe& from, const Keyframe& to) noexcept;

/// Value of the `from` -> `to` segment at normalized `progress`.
///
/// Scalars and vec4 interpolate component-wise. Vec2/vec3 follow the spatial
/// cubic P0 = v0, P1 = v0 + spatial_out, P2 = v1 + spatial_in, P3 = v1 when
/// either sanitized spatial handle is nonzero; with both handles zero they
/// interpolate component-wise, which keeps linear motion exactly linear.
/// Non-interpolatable kinds (bool, text, curve) step at the right key.
///
/// Clean-room note: treating spatial handles as offsets from their own key and
/// feeding temporal progress straight into the cubic is a LunarEditor policy.
/// AE's exact spatial parameterization is unverified.
[[nodiscard]] PropValue evaluate_spatial_path(
    const Keyframe& from,
    const Keyframe& to,
    double progress);

/// Keyframe/base evaluation with no expression pass.
///
/// - No keyframes: the base value.
/// - Invalid or unsorted keyframe times: the base value (defensive).
/// - One keyframe: that value.
/// - Exact resolved key time: that keyframe's value.
/// - Before/after the range: the nearest keyframe value.
/// - Otherwise: interpolate the containing segment with Bezier progress.
///
/// Roving keys are resolved first, so evaluation uses resolved times.
[[nodiscard]] PropValue evaluate_property_value_only(
    const AnimatedProperty& property,
    TimeTicks time);

/// Resolved keyframe times plus whether any time moved.
///
/// Clean-room roving policy (AE-unverified): only dvec2/dvec3 properties with
/// at least three valid, strictly ascending keys participate. The first and
/// last keys are always fixed. Each maximal run of `roving` interior keys is
/// redistributed between its fixed anchors proportionally to the approximate
/// spatial arc length of the surrounding segments (subdivision tolerance 1e-6,
/// max depth 16). A zero or nonfinite total length distributes evenly. Times
/// round half away from zero and are clamped strictly increasing, reserving one
/// tick per remaining key. Runs without enough room are left untouched.
/// Keyframes are never mutated.
struct RovingResolution {
    std::vector<TimeTicks> times;
    bool changed{false};

    [[nodiscard]] friend bool operator==(const RovingResolution&, const RovingResolution&) = default;
};

[[nodiscard]] RovingResolution resolve_roving_times(const AnimatedProperty& property);

/// Full evaluation: keyframes, then the expression pass when it is enabled.
///
/// The expression result is accepted only when the context returns a value of
/// the same PropValue kind as the pre-expression value and that value validates
/// (finite numbers/vectors, finite curve samples). Otherwise the pre-expression
/// value is returned unchanged. A null context, disabled expression, or empty
/// expression source skips the context entirely.
[[nodiscard]] PropValue evaluate_property(
    const AnimatedProperty& property,
    TimeTicks time,
    const ExprEvalContext* expr_ctx = nullptr);

/// evaluate_property, but `std::nullopt` when the final value fails validation.
[[nodiscard]] std::optional<PropValue> try_evaluate_property(
    const AnimatedProperty& property,
    TimeTicks time,
    const ExprEvalContext* expr_ctx = nullptr);

} // namespace lunar
