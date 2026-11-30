#pragma once

#include <cstddef>
#include <optional>

#include "lunar/core/evaluator.hpp"

namespace lunar {

enum class GraphMode { Value, Speed };
enum class GraphSide { Outgoing, Incoming };

struct GraphPoint {
    double position; // Fraction of the segment's time interval.
    double ordinate; // Property component or signed timing speed in units/s.
};

/// Segment positions can use roving-resolved key copies supplied by the caller.
/// Value channels are zero-based. Speed uses the evaluator's timing scale.
[[nodiscard]] std::optional<GraphPoint> graph_handle(
    const Keyframe& from, const Keyframe& to, GraphSide side,
    GraphMode mode, std::size_t component) noexcept;
[[nodiscard]] std::optional<Tangent> graph_tangent(
    const Keyframe& from, const Keyframe& to, GraphSide side,
    GraphMode mode, std::size_t component, GraphPoint point) noexcept;
[[nodiscard]] std::optional<double> graph_ordinate(
    const Keyframe& from, const Keyframe& to, GraphMode mode,
    std::size_t component, double position);
[[nodiscard]] double graph_peak_speed(const Keyframe& from, const Keyframe& to) noexcept;
[[nodiscard]] bool apply_graph_preset(Keyframe& from, Keyframe& to, BezierTiming preset) noexcept;

} // namespace lunar
