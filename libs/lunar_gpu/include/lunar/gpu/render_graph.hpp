#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

#include "lunar/core/expression.hpp"
#include "lunar/core/project.hpp"
#include "lunar/core/scene.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

namespace lunar::gpu {

using CacheKey = std::uint64_t;
using NodeIndex = std::uint32_t;

inline constexpr NodeIndex kInvalidNode = std::numeric_limits<NodeIndex>::max();
inline constexpr std::uint32_t kInvalidIndex = std::numeric_limits<std::uint32_t>::max();

enum class RenderNodeKind : std::uint8_t {
    MediaDecode = 0,
    SolidColor,
    TextRaster,
    ShapeVector,
    MaskRaster,
    PixelOp,
    ComputeFX,
    TemporalML,
    Scene3DPBR,
    PluginIPC,
    CompositeBlend,
    OCIODisplay,
    Precomp,
};
inline constexpr std::size_t kRenderNodeKindCount = 13;

enum class RenderNodeStatus : std::uint8_t {
    Ready = 0,
    Deferred,
    Invalid,
};

enum class PixelOpKind : std::uint8_t {
    Transform = 0,
    BrightnessContrast,
    Curves,
    HueSaturation,
    ChangeColor,
    Fill,
    Invert,
    TriTone,
    MotionTile,
};
inline constexpr std::size_t kPixelOpKindCount = 9;

enum class Precision : std::uint8_t {
    Half = 0, // RGBA16Float
    Full = 1, // RGBA32Float
};

struct PixelOp {
    PixelOpKind kind{PixelOpKind::Transform};
    std::string match_name;
    std::vector<PropValue> parameters;
    glm::dmat4 matrix{1.0};
};

/// One mask path resolved at the requested time.
struct MaskPathValue {
    std::vector<MaskVertex> vertices;
    bool closed{true};
    bool inverted{false};
    double feather{0.0};
    double expansion{0.0};
    double opacity{1.0};

    [[nodiscard]] friend bool operator==(const MaskPathValue&, const MaskPathValue&) = default;
};

/// A typed logical render node. Which payload fields are meaningful depends on
/// `kind`; the invariants are documented in docs/SPEC_RENDER_GRAPH.md.
struct RenderNode {
    RenderNodeKind kind{RenderNodeKind::SolidColor};
    RenderNodeStatus status{RenderNodeStatus::Ready};
    std::string debug_name;
    EntityId layer_id{kInvalidEntityId};
    EntityId source_id{kInvalidEntityId};
    EntityId effect_id{kInvalidEntityId};
    std::string effect_match_name;
    std::vector<NodeIndex> inputs;
    std::vector<PixelOp> pixel_ops;
    std::vector<MaskPathValue> masks;
    LayerQuality mask_quality{LayerQuality::Best};
    std::vector<PropValue> parameters;
    std::vector<std::uint32_t> layer_indices;
    std::uint32_t source_comp_index{kInvalidIndex};
    TimeTicks source_time{0};
    glm::dvec4 color{0.0};
    double opacity{1.0};
    double matte_opacity{1.0};
    BlendMode blend{BlendMode::Normal};
    TrackMatteMode track_matte{TrackMatteMode::None};
    std::uint64_t color_pipeline_key{0};
    /// Compiler-generated content identity. Set to zero for manually edited
    /// nodes and their dependent outputs when the identity is no longer valid.
    CacheKey cache_key{0};
};

struct RenderConfig {
    /// Zero selects the comp dimension.
    std::uint32_t width{0};
    std::uint32_t height{0};
    Precision precision{Precision::Half};
    bool include_display_transform{true};
    bool cull_dead_nodes{true};
    bool fuse_pixel_ops{true};
    std::uint64_t color_pipeline_key{0};
};

struct RenderContext {
    /// Optional asset/comp resolver. Without it, solid colors and precomp
    /// targets cannot be resolved and those layers are marked Deferred/Invalid.
    const ProjectState* project{nullptr};
    /// Optional expression runtime (M6.3). Null uses keyframe/base values only.
    const ExprEvalContext* expressions{nullptr};
};

struct CompileIssue {
    enum class Severity : std::uint8_t {
        Warning = 0,
        Error,
    };

    Severity severity{Severity::Warning};
    std::string message;
    EntityId layer_id{kInvalidEntityId};
};

struct CompileStats {
    std::uint32_t layers_total{0};
    std::uint32_t layers_rendered{0};
    std::uint32_t layers_culled{0};
    std::uint32_t nodes_created{0};
    std::uint32_t pixel_ops_fused{0};
    std::uint32_t fusion_splits{0};
    std::uint32_t occluder_culls{0};
};

struct RenderGraph {
    std::vector<RenderNode> nodes;
    NodeIndex root{kInvalidNode};
    RenderConfig config{};
    CompileStats stats{};
    std::vector<CompileIssue> issues;
    /// Coordinate space of authored transforms and masks. Zero means the
    /// output extent for graphs constructed directly by callers.
    std::uint32_t composition_width{0};
    std::uint32_t composition_height{0};
};

/// Compiles the visible 2D layer stack into a typed logical DAG. No GPU
/// resources are created; M3.3 owns WGSL execution of these nodes.
[[nodiscard]] RenderGraph compile_render_graph(
    const CompState& comp,
    TimeTicks time,
    RenderConfig config = {},
    RenderContext context = {});

[[nodiscard]] std::string_view render_node_kind_name(RenderNodeKind kind) noexcept;
[[nodiscard]] std::string_view render_node_status_name(RenderNodeStatus status) noexcept;
[[nodiscard]] std::string_view pixel_op_kind_name(PixelOpKind kind) noexcept;

} // namespace lunar::gpu
