#include "lunar/core/evaluator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "lunar/core/validate.hpp"

namespace lunar {
namespace {

constexpr double kMinInfluence = 0.01;
constexpr double kMaxInfluence = 1.0;
constexpr double kDefaultInfluence = 1.0 / 3.0;
constexpr double kDefaultOutgoingHandle = 1.0 / 3.0;
constexpr double kDefaultIncomingHandle = 2.0 / 3.0;
constexpr double kArcLengthTolerance = 1.0e-6;
constexpr int kArcLengthMaxDepth = 16;

[[nodiscard]] double sanitized_influence(double influence) noexcept {
    if (!std::isfinite(influence)) {
        return kDefaultInfluence;
    }
    if (influence < kMinInfluence) {
        return kMinInfluence;
    }
    if (influence > kMaxInfluence) {
        return kMaxInfluence;
    }
    return influence;
}

[[nodiscard]] double sanitized_speed(double speed) noexcept {
    return std::isfinite(speed) ? speed : 0.0;
}

[[nodiscard]] bool is_zero(const glm::dvec3& value) noexcept {
    return value.x == 0.0 && value.y == 0.0 && value.z == 0.0;
}

[[nodiscard]] glm::dvec3 sanitized_handle(const glm::dvec3& handle) noexcept {
    return glm::dvec3{
        std::isfinite(handle.x) ? handle.x : 0.0,
        std::isfinite(handle.y) ? handle.y : 0.0,
        std::isfinite(handle.z) ? handle.z : 0.0,
    };
}

[[nodiscard]] glm::dvec3 cubic_point(
    const glm::dvec3& p0,
    const glm::dvec3& p1,
    const glm::dvec3& p2,
    const glm::dvec3& p3,
    double parameter) noexcept {
    const double inverse = 1.0 - parameter;
    return p0 * (inverse * inverse * inverse)
        + p1 * (3.0 * inverse * inverse * parameter)
        + p2 * (3.0 * inverse * parameter * parameter)
        + p3 * (parameter * parameter * parameter);
}

/// Recursive de Casteljau flattening: averages chord and control polygon
/// length until they agree within kArcLengthTolerance.
[[nodiscard]] double approximate_arc_length(
    const glm::dvec3& p0,
    const glm::dvec3& p1,
    const glm::dvec3& p2,
    const glm::dvec3& p3,
    int depth) noexcept {
    const double chord = glm::length(p3 - p0);
    const double polygon = glm::length(p1 - p0) + glm::length(p2 - p1) + glm::length(p3 - p2);
    if (!std::isfinite(chord) || !std::isfinite(polygon)) {
        return chord;
    }
    if (depth >= kArcLengthMaxDepth || polygon - chord <= kArcLengthTolerance) {
        return 0.5 * (polygon + chord);
    }

    const glm::dvec3 p01 = (p0 + p1) * 0.5;
    const glm::dvec3 p12 = (p1 + p2) * 0.5;
    const glm::dvec3 p23 = (p2 + p3) * 0.5;
    const glm::dvec3 p012 = (p01 + p12) * 0.5;
    const glm::dvec3 p123 = (p12 + p23) * 0.5;
    const glm::dvec3 p0123 = (p012 + p123) * 0.5;

    return approximate_arc_length(p0, p01, p012, p0123, depth + 1)
        + approximate_arc_length(p0123, p123, p23, p3, depth + 1);
}

/// Spatial magnitude of a segment: chord when both handles are zero, otherwise
/// the approximate arc length of the spatial cubic.
[[nodiscard]] double spatial_segment_scale(
    const glm::dvec3& from,
    const glm::dvec3& to,
    const glm::dvec3& out_handle,
    const glm::dvec3& in_handle) noexcept {
    const glm::dvec3 sanitized_out = sanitized_handle(out_handle);
    const glm::dvec3 sanitized_in = sanitized_handle(in_handle);
    if (is_zero(sanitized_out) && is_zero(sanitized_in)) {
        return glm::length(to - from);
    }
    return approximate_arc_length(
        from,
        from + sanitized_out,
        to + sanitized_in,
        to,
        0);
}

/// Value magnitude for Speed Graph conversion, or nullopt when the values
/// cannot be interpolated (non-numeric or kind mismatch).
[[nodiscard]] std::optional<double> segment_value_scale(
    const Keyframe& from,
    const Keyframe& to) {
    const PropValueKind from_kind = kind(from.value);
    if (from_kind != kind(to.value)) {
        return std::nullopt;
    }

    switch (from_kind) {
    case PropValueKind::Number:
        return std::fabs(std::get<double>(to.value) - std::get<double>(from.value));
    case PropValueKind::Vec2: {
        const glm::dvec2 from_value = std::get<glm::dvec2>(from.value);
        const glm::dvec2 to_value = std::get<glm::dvec2>(to.value);
        return spatial_segment_scale(
            glm::dvec3{from_value.x, from_value.y, 0.0},
            glm::dvec3{to_value.x, to_value.y, 0.0},
            glm::dvec3{from.spatial_out.x, from.spatial_out.y, 0.0},
            glm::dvec3{to.spatial_in.x, to.spatial_in.y, 0.0});
    }
    case PropValueKind::Vec3:
        return spatial_segment_scale(
            std::get<glm::dvec3>(from.value),
            std::get<glm::dvec3>(to.value),
            from.spatial_out,
            to.spatial_in);
    case PropValueKind::Vec4:
        return glm::length(
            std::get<glm::dvec4>(to.value) - std::get<glm::dvec4>(from.value));
    case PropValueKind::Bool:
    case PropValueKind::Text:
    case PropValueKind::Curve:
        return std::nullopt;
    }

    return std::nullopt;
}

[[nodiscard]] double lerp_component(double from, double to, double progress) noexcept {
    return from + (to - from) * progress;
}

/// Segment value at normalized progress. Vec2/vec3 follow the spatial cubic
/// when either spatial handle is nonzero; both-zero handles interpolate
/// component-wise so linear motion stays exactly linear.
[[nodiscard]] PropValue interpolate_segment(
    const Keyframe& from,
    const Keyframe& to,
    double progress) {
    if (kind(from.value) != kind(to.value)) {
        return from.value;
    }

    switch (kind(from.value)) {
    case PropValueKind::Number:
        return make_number(lerp_component(
            std::get<double>(from.value),
            std::get<double>(to.value),
            progress));
    case PropValueKind::Vec2: {
        const glm::dvec2 from_value = std::get<glm::dvec2>(from.value);
        const glm::dvec2 to_value = std::get<glm::dvec2>(to.value);
        const glm::dvec3 out_handle = sanitized_handle({from.spatial_out.x, from.spatial_out.y, 0.0});
        const glm::dvec3 in_handle = sanitized_handle({to.spatial_in.x, to.spatial_in.y, 0.0});
        if (is_zero(out_handle) && is_zero(in_handle)) {
            return make_vec2(glm::dvec2{
                lerp_component(from_value.x, to_value.x, progress),
                lerp_component(from_value.y, to_value.y, progress),
            });
        }
        const glm::dvec3 start{from_value.x, from_value.y, 0.0};
        const glm::dvec3 end{to_value.x, to_value.y, 0.0};
        const glm::dvec3 point = cubic_point(
            start,
            start + out_handle,
            end + in_handle,
            end,
            progress);
        return make_vec2(glm::dvec2{point.x, point.y});
    }
    case PropValueKind::Vec3: {
        const glm::dvec3 from_value = std::get<glm::dvec3>(from.value);
        const glm::dvec3 to_value = std::get<glm::dvec3>(to.value);
        const glm::dvec3 out_handle = sanitized_handle(from.spatial_out);
        const glm::dvec3 in_handle = sanitized_handle(to.spatial_in);
        if (is_zero(out_handle) && is_zero(in_handle)) {
            return make_vec3(glm::dvec3{
                lerp_component(from_value.x, to_value.x, progress),
                lerp_component(from_value.y, to_value.y, progress),
                lerp_component(from_value.z, to_value.z, progress),
            });
        }
        return make_vec3(cubic_point(
            from_value,
            from_value + out_handle,
            to_value + in_handle,
            to_value,
            progress));
    }
    case PropValueKind::Vec4: {
        const glm::dvec4 from_value = std::get<glm::dvec4>(from.value);
        const glm::dvec4 to_value = std::get<glm::dvec4>(to.value);
        return make_vec4(glm::dvec4{
            lerp_component(from_value.x, to_value.x, progress),
            lerp_component(from_value.y, to_value.y, progress),
            lerp_component(from_value.z, to_value.z, progress),
            lerp_component(from_value.w, to_value.w, progress),
        });
    }
    case PropValueKind::Bool:
    case PropValueKind::Text:
    case PropValueKind::Curve:
        return from.value;
    }

    return from.value;
}

[[nodiscard]] bool has_strictly_ascending_times(const std::vector<Keyframe>& keyframes) noexcept {
    for (std::size_t index = 1; index < keyframes.size(); ++index) {
        if (keyframes[index].time <= keyframes[index - 1].time) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool has_interior_roving_keyframe(const std::vector<Keyframe>& keyframes) noexcept {
    for (std::size_t index = 1; index + 1 < keyframes.size(); ++index) {
        if (keyframes[index].roving) {
            return true;
        }
    }
    return false;
}

/// Spatial length between two vec2/vec3 keys. The caller guarantees matching
/// Vec2 or Vec3 kinds.
[[nodiscard]] double keyframe_segment_length(const Keyframe& from, const Keyframe& to) {
    if (kind(from.value) == PropValueKind::Vec2) {
        const glm::dvec2 from_value = std::get<glm::dvec2>(from.value);
        const glm::dvec2 to_value = std::get<glm::dvec2>(to.value);
        return spatial_segment_scale(
            glm::dvec3{from_value.x, from_value.y, 0.0},
            glm::dvec3{to_value.x, to_value.y, 0.0},
            glm::dvec3{from.spatial_out.x, from.spatial_out.y, 0.0},
            glm::dvec3{to.spatial_in.x, to.spatial_in.y, 0.0});
    }
    return spatial_segment_scale(
        std::get<glm::dvec3>(from.value),
        std::get<glm::dvec3>(to.value),
        from.spatial_out,
        to.spatial_in);
}

/// Distributes times[first..last] (a maximal interior roving run) between the
/// fixed anchors at first - 1 and last + 1.
void redistribute_roving_run(
    const std::vector<Keyframe>& keyframes,
    std::size_t first,
    std::size_t last,
    std::vector<TimeTicks>& times) {
    const std::size_t count = last - first + 1;
    const TimeTicks anchor_start = times[first - 1];
    const TimeTicks anchor_end = times[last + 1];
    const long double span = static_cast<long double>(anchor_end)
        - static_cast<long double>(anchor_start);
    if (!(span >= static_cast<long double>(count) + 1.0L)) {
        return;
    }

    std::vector<double> cumulative(count + 2, 0.0);
    for (std::size_t offset = 0; offset <= count; ++offset) {
        cumulative[offset + 1] = cumulative[offset]
            + keyframe_segment_length(keyframes[first - 1 + offset], keyframes[first + offset]);
    }
    const double total = cumulative.back();
    const bool distribute_evenly = !(total > 0.0) || !std::isfinite(total);

    TimeTicks previous = anchor_start;
    for (std::size_t offset = 0; offset < count; ++offset) {
        const long double fraction = distribute_evenly
            ? static_cast<long double>(offset + 1) / static_cast<long double>(count + 1)
            : static_cast<long double>(cumulative[offset + 1] / total);
        const long double ideal = static_cast<long double>(anchor_start) + fraction * span;
        TimeTicks candidate = static_cast<TimeTicks>(std::round(ideal));
        const TimeTicks lower = previous + 1;
        const TimeTicks upper = anchor_end - static_cast<TimeTicks>(count - offset);
        candidate = std::clamp(candidate, lower, upper);
        times[first + offset] = candidate;
        previous = candidate;
    }
}

} // namespace

double outgoing_handle_y(
    double influence,
    double speed,
    double dt_seconds,
    double value_scale) noexcept {
    if (!(dt_seconds > 0.0) || !std::isfinite(dt_seconds)
        || !(value_scale > 0.0) || !std::isfinite(value_scale)) {
        return kDefaultOutgoingHandle;
    }
    return sanitized_influence(influence) * sanitized_speed(speed) * dt_seconds / value_scale;
}

double incoming_handle_y(
    double influence,
    double speed,
    double dt_seconds,
    double value_scale) noexcept {
    if (!(dt_seconds > 0.0) || !std::isfinite(dt_seconds)
        || !(value_scale > 0.0) || !std::isfinite(value_scale)) {
        return kDefaultIncomingHandle;
    }
    const double clamped = sanitized_influence(influence);
    return 1.0 - clamped * sanitized_speed(speed) * dt_seconds / value_scale;
}

double SegmentTiming::evaluate_progress(TimeTicks time) const noexcept {
    if (hold || end_time <= start_time) {
        return time >= end_time ? 1.0 : 0.0;
    }
    if (time <= start_time) {
        return 0.0;
    }
    if (time >= end_time) {
        return 1.0;
    }

    const auto span = static_cast<std::uint64_t>(end_time) - static_cast<std::uint64_t>(start_time);
    const auto offset = static_cast<std::uint64_t>(time) - static_cast<std::uint64_t>(start_time);
    long double progress = static_cast<long double>(offset) / static_cast<long double>(span);
    if (!(progress > 0.0L)) {
        progress = 0.0L;
    }
    if (progress > 1.0L) {
        progress = 1.0L;
    }
    return bezier_ease(timing, static_cast<double>(progress));
}

namespace {

[[nodiscard]] SegmentTiming make_segment_timing_between(
    const Keyframe& from,
    const Keyframe& to,
    TimeTicks start_time,
    TimeTicks end_time) noexcept {
    SegmentTiming result;
    result.start_time = start_time;
    result.end_time = end_time;

    const auto tick_span = end_time > start_time
        ? static_cast<std::uint64_t>(end_time) - static_cast<std::uint64_t>(start_time)
        : 0U;
    const double dt_seconds =
        static_cast<double>(static_cast<long double>(tick_span) / static_cast<long double>(kTicksPerSecond));

    const std::optional<double> scale = segment_value_scale(from, to);
    result.value_scale = scale.value_or(0.0);
    result.hold = from.out_interp == InterpMode::Hold
        || to.in_interp == InterpMode::Hold
        || !(dt_seconds > 0.0)
        || !scale.has_value()
        || *scale == 0.0;
    if (result.hold) {
        return result;
    }

    const bool outgoing_bezier = from.out_interp == InterpMode::Bezier;
    const bool incoming_bezier = to.in_interp == InterpMode::Bezier;

    const double out_influence = outgoing_bezier
        ? sanitized_influence(from.out_tangent.influence)
        : kDefaultInfluence;
    const double in_influence = incoming_bezier
        ? sanitized_influence(to.in_tangent.influence)
        : kDefaultInfluence;

    result.timing.x1 = out_influence;
    result.timing.y1 = outgoing_bezier
        ? outgoing_handle_y(
              from.out_tangent.influence,
              from.out_tangent.speed,
              dt_seconds,
              *scale)
        : kDefaultOutgoingHandle;
    result.timing.x2 = 1.0 - in_influence;
    result.timing.y2 = incoming_bezier
        ? incoming_handle_y(
              to.in_tangent.influence,
              to.in_tangent.speed,
              dt_seconds,
              *scale)
        : kDefaultIncomingHandle;

    return result;
}

} // namespace

SegmentTiming make_segment_timing(const Keyframe& from, const Keyframe& to) noexcept {
    return make_segment_timing_between(from, to, from.time, to.time);
}

PropValue evaluate_spatial_path(
    const Keyframe& from,
    const Keyframe& to,
    double progress) {
    return interpolate_segment(from, to, progress);
}

RovingResolution resolve_roving_times(const AnimatedProperty& property) {
    RovingResolution result;
    const std::vector<Keyframe>& keyframes = property.keyframes;
    result.times.reserve(keyframes.size());
    for (const Keyframe& keyframe : keyframes) {
        result.times.push_back(keyframe.time);
    }

    if (keyframes.size() < 3 || !has_strictly_ascending_times(keyframes)) {
        return result;
    }

    const PropValueKind path_kind = kind(keyframes.front().value);
    if (path_kind != PropValueKind::Vec2 && path_kind != PropValueKind::Vec3) {
        return result;
    }
    for (const Keyframe& keyframe : keyframes) {
        if (kind(keyframe.value) != path_kind) {
            return result;
        }
    }

    std::size_t index = 1;
    while (index + 1 < keyframes.size()) {
        if (!keyframes[index].roving) {
            ++index;
            continue;
        }
        std::size_t last = index;
        while (last + 1 < keyframes.size() - 1 && keyframes[last + 1].roving) {
            ++last;
        }
        redistribute_roving_run(keyframes, index, last, result.times);
        index = last + 1;
    }

    for (std::size_t key_index = 0; key_index < keyframes.size(); ++key_index) {
        if (result.times[key_index] != keyframes[key_index].time) {
            result.changed = true;
            break;
        }
    }
    return result;
}

PropValue evaluate_property_value_only(const AnimatedProperty& property, TimeTicks time) {
    const std::vector<Keyframe>& keyframes = property.keyframes;
    if (keyframes.empty()) {
        return property.base_value;
    }
    if (!has_strictly_ascending_times(keyframes)) {
        return property.base_value;
    }
    if (keyframes.size() == 1) {
        return keyframes.front().value;
    }

    RovingResolution roving;
    const bool roving_active = has_interior_roving_keyframe(keyframes);
    if (roving_active) {
        roving = resolve_roving_times(property);
        if (roving.times.size() != keyframes.size()) {
            return property.base_value;
        }
    }

    const auto time_at = [&keyframes, &roving, roving_active](std::size_t index) noexcept {
        return roving_active ? roving.times[index] : keyframes[index].time;
    };

    std::size_t low = 0;
    std::size_t high = keyframes.size();
    while (low < high) {
        const std::size_t middle = low + (high - low) / 2;
        if (time_at(middle) < time) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }

    const std::size_t right = low;
    if (right < keyframes.size() && time_at(right) == time) {
        return keyframes[right].value;
    }
    if (right == 0) {
        return keyframes.front().value;
    }
    if (right >= keyframes.size()) {
        return keyframes.back().value;
    }

    const std::size_t left = right - 1;
    const SegmentTiming timing = make_segment_timing_between(
        keyframes[left],
        keyframes[right],
        time_at(left),
        time_at(right));
    return interpolate_segment(
        keyframes[left],
        keyframes[right],
        timing.evaluate_progress(time));
}

PropValue evaluate_property(
    const AnimatedProperty& property,
    TimeTicks time,
    const ExprEvalContext* expr_ctx) {
    const PropValue pre_expression = evaluate_property_value_only(property, time);
    if (!property.expression_enabled || property.expression_js.empty() || expr_ctx == nullptr) {
        return pre_expression;
    }

    const std::optional<PropValue> evaluated = expr_ctx->evaluate(property, time, pre_expression);
    if (!evaluated.has_value()) {
        return pre_expression;
    }
    if (kind(*evaluated) != kind(pre_expression)) {
        return pre_expression;
    }
    if (!validate(*evaluated).empty()) {
        return pre_expression;
    }
    return *evaluated;
}

std::optional<PropValue> try_evaluate_property(
    const AnimatedProperty& property,
    TimeTicks time,
    const ExprEvalContext* expr_ctx) {
    PropValue value = evaluate_property(property, time, expr_ctx);
    if (!validate(value).empty()) {
        return std::nullopt;
    }
    return value;
}

} // namespace lunar
