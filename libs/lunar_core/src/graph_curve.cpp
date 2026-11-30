#include "lunar/core/graph_curve.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace lunar {
namespace {

double duration(const SegmentTiming& segment) noexcept {
    if (segment.end_time <= segment.start_time)
        return 0.0;
    const auto ticks = static_cast<std::uint64_t>(segment.end_time)
        - static_cast<std::uint64_t>(segment.start_time);
    return static_cast<double>(ticks) / static_cast<double>(kTicksPerSecond);
}

std::optional<double> channel(const PropValue& value, std::size_t component) noexcept {
    return std::visit([component](const auto& data) -> std::optional<double> {
        using T = std::decay_t<decltype(data)>;
        if constexpr (std::is_same_v<T, double>) {
            if (component == 0)
                return data;
        } else if constexpr (std::is_same_v<T, glm::dvec2> || std::is_same_v<T, glm::dvec3>
                             || std::is_same_v<T, glm::dvec4>) {
            if (component < static_cast<std::size_t>(T::length()))
                return data[static_cast<glm::length_t>(component)];
        }
        return {};
    }, value);
}

std::optional<std::array<double, 2>> endpoint_slope(
    const Keyframe& from, const Keyframe& to, GraphSide side, std::size_t component) noexcept {
    const auto start = channel(from.value, component);
    const auto end = channel(to.value, component);
    if (!start || !end || !std::isfinite(*start) || !std::isfinite(*end))
        return {};
    const bool outgoing = side == GraphSide::Outgoing;
    double slope = *end - *start;
    if (kind(from.value) == PropValueKind::Vec2 || kind(from.value) == PropValueKind::Vec3) {
        const auto clean = [](const glm::dvec3& tangent) {
            return glm::dvec3(std::isfinite(tangent.x) ? tangent.x : 0.0,
                              std::isfinite(tangent.y) ? tangent.y : 0.0,
                              std::isfinite(tangent.z) ? tangent.z : 0.0);
        };
        auto a = clean(from.spatial_out);
        auto b = clean(to.spatial_in);
        if (kind(from.value) == PropValueKind::Vec2)
            a.z = b.z = 0.0;
        if (a != glm::dvec3(0.0) || b != glm::dvec3(0.0)) {
            const auto axis = static_cast<glm::length_t>(component);
            slope = outgoing ? 3.0 * a[axis] : -3.0 * b[axis];
        }
    }
    return std::array{outgoing ? *start : *end, slope};
}

bool usable(const SegmentTiming& timing) noexcept {
    return !timing.hold && std::isfinite(timing.value_scale) && timing.value_scale > 0.0;
}

} // namespace

std::optional<GraphPoint> graph_handle(const Keyframe& from, const Keyframe& to, GraphSide side,
                                       GraphMode mode, std::size_t component) noexcept {
    const auto segment = make_segment_timing(from, to);
    if (!usable(segment))
        return {};
    const bool outgoing = side == GraphSide::Outgoing;
    const double x = outgoing ? segment.timing.x1 : segment.timing.x2;
    const double dy = outgoing ? segment.timing.y1 : segment.timing.y2 - 1.0;
    if (mode == GraphMode::Speed) {
        const double dx = outgoing ? x : x - 1.0;
        const double ordinate = (dy / dx) * segment.value_scale / duration(segment);
        return std::isfinite(ordinate) ? std::optional(GraphPoint{x, ordinate}) : std::nullopt;
    }
    const auto point = endpoint_slope(from, to, side, component);
    if (!point)
        return {};
    const double ordinate = (*point)[0] + (*point)[1] * dy;
    return std::isfinite(ordinate) ? std::optional(GraphPoint{x, ordinate}) : std::nullopt;
}

std::optional<Tangent> graph_tangent(const Keyframe& from, const Keyframe& to, GraphSide side,
                                     GraphMode mode, std::size_t component, GraphPoint point) noexcept {
    const auto segment = make_segment_timing(from, to);
    if (!usable(segment) || !std::isfinite(point.position) || !std::isfinite(point.ordinate))
        return {};
    const bool outgoing = side == GraphSide::Outgoing;
    const double influence = std::clamp(outgoing ? point.position : 1.0 - point.position, 0.01, 1.0);
    double speed = point.ordinate;
    if (mode == GraphMode::Value) {
        const auto value = endpoint_slope(from, to, side, component);
        if (!value || (*value)[1] == 0.0)
            return {};
        const double progress = (point.ordinate - (*value)[0]) / (*value)[1];
        speed = (outgoing ? progress : -progress) * segment.value_scale / (duration(segment) * influence);
    }
    return std::isfinite(speed) ? std::optional(Tangent{influence, speed}) : std::nullopt;
}

std::optional<double> graph_ordinate(const Keyframe& from, const Keyframe& to, GraphMode mode,
                                     std::size_t component, double position) {
    const auto segment = make_segment_timing(from, to);
    if (mode == GraphMode::Speed) {
        return usable(segment) ? bezier_slope(segment.timing, position)
            * segment.value_scale / duration(segment) : 0.0;
    }
    if (!usable(segment))
        return channel(!std::isfinite(position) || position < 1.0 ? from.value : to.value, component);
    return channel(evaluate_spatial_path(from, to, bezier_ease(segment.timing, position)), component);
}

double graph_peak_speed(const Keyframe& from, const Keyframe& to) noexcept {
    const auto segment = make_segment_timing(from, to);
    if (!usable(segment))
        return 0.0;
    const auto& curve = segment.timing;
    const auto coefficients = [](double a, double b) {
        return std::array{a, 2.0 * (b - 2.0 * a), 1.0 + 3.0 * (a - b)};
    };
    const auto [x0, x1, x2] = coefficients(curve.x1, curve.x2);
    const auto [y0, y1, y2] = coefficients(curve.y1, curve.y2);
    double peak = 0.0;
    const auto sample = [&](double t) {
        if (t < 0.0 || t > 1.0 || !std::isfinite(t))
            return;
        const double dx = bezier_dx(curve, t);
        const double dy = bezier_dy(curve, t);
        if (dx > kBezierMinDerivative)
            peak = std::max(peak, std::abs(dy / dx));
        else if (std::abs(dy) > kBezierMinDerivative)
            peak = std::numeric_limits<double>::infinity();
    };
    sample(0.0);
    sample(1.0);
    if (x2 > 0.0)
        sample(-x1 / (2.0 * x2));

    // Stationary points of Y'/X'; the cubic terms cancel.
    const double a = y2 * x1 - y1 * x2;
    const double b = 2.0 * (y2 * x0 - y0 * x2);
    const double c = y1 * x0 - y0 * x1;
    if (a == 0.0) {
        if (b != 0.0)
            sample(-c / b);
    } else if (const double discriminant = b * b - 4.0 * a * c; discriminant >= 0.0) {
        const double q = -0.5 * (b + std::copysign(std::sqrt(discriminant), b));
        sample(q / a);
        if (q != 0.0)
            sample(c / q);
    }
    return peak * segment.value_scale / duration(segment);
}

bool apply_graph_preset(Keyframe& from, Keyframe& to, BezierTiming preset) noexcept {
    if (!std::isfinite(preset.x1) || !std::isfinite(preset.y1)
        || !std::isfinite(preset.x2) || !std::isfinite(preset.y2))
        return false;
    const auto outgoing = from.out_interp;
    const auto incoming = to.in_interp;
    from.out_interp = InterpMode::Linear;
    to.in_interp = InterpMode::Linear;
    const auto segment = make_segment_timing(from, to);
    from.out_interp = outgoing;
    to.in_interp = incoming;
    if (!usable(segment))
        return false;
    const double out = std::clamp(preset.x1, 0.01, 1.0);
    const double in = std::clamp(1.0 - preset.x2, 0.01, 1.0);
    const double units_per_second = segment.value_scale / duration(segment);
    const double out_speed = preset.y1 * units_per_second / out;
    const double in_speed = (1.0 - preset.y2) * units_per_second / in;
    if (!std::isfinite(out_speed) || !std::isfinite(in_speed))
        return false;
    from.out_interp = to.in_interp = InterpMode::Bezier;
    from.out_tangent = {out, out_speed};
    to.in_tangent = {in, in_speed};
    return true;
}

} // namespace lunar
