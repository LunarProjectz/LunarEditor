#include "lunar/gpu/render_graph.hpp"

#include "lunar/core/evaluator.hpp"
#include "lunar/gpu/cache_key.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace lunar::gpu {
namespace {

constexpr std::uint32_t kMaxFusedPixelOps = 8;
constexpr int kMaxParentDepth = 64;
constexpr std::uint32_t kRenderGraphSchema = 2;
constexpr double kOpacityEpsilon = 1.0e-6;

[[nodiscard]] const Asset* find_asset(const ProjectState* project, EntityId id) {
    if (project == nullptr || id == kInvalidEntityId) {
        return nullptr;
    }
    for (const auto& asset : project->assets) {
        if (asset.id == id) {
            return &asset;
        }
    }
    return nullptr;
}

[[nodiscard]] const CompState* find_comp(const ProjectState* project, EntityId id) {
    if (project == nullptr || id == kInvalidEntityId) {
        return nullptr;
    }
    for (const auto& comp : project->comps) {
        if (comp.id == id) {
            return &comp;
        }
    }
    return nullptr;
}

[[nodiscard]] std::uint32_t find_comp_index(const ProjectState* project, EntityId id) {
    if (project == nullptr || id == kInvalidEntityId) {
        return kInvalidIndex;
    }
    for (std::uint32_t index = 0; index < project->comps.size(); ++index) {
        if (project->comps[index].id == id) {
            return index;
        }
    }
    return kInvalidIndex;
}

[[nodiscard]] bool is_identity(const glm::dmat4& matrix) noexcept {
    for (glm::length_t column = 0; column < 4; ++column) {
        for (glm::length_t row = 0; row < 4; ++row) {
            const double expected = column == row ? 1.0 : 0.0;
            if (std::abs(matrix[column][row] - expected) > 1.0e-6) {
                return false;
            }
        }
    }
    return true;
}

[[nodiscard]] bool is_3d_kind(LayerKind kind) noexcept {
    switch (kind) {
    case LayerKind::Camera3D:
    case LayerKind::Light3D:
    case LayerKind::Mesh3D:
    case LayerKind::ParticleSystem3D:
        return true;
    default:
        return false;
    }
}

[[nodiscard]] bool has_enabled_effects(const LayerState& layer) noexcept {
    if (!layer.effects_enabled) {
        return false;
    }
    for (const auto& effect : layer.effects) {
        if (effect.enabled) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool has_enabled_modifiers(const LayerState& layer) noexcept {
    for (const auto& modifier : layer.modifiers) {
        if (modifier.enabled) {
            return true;
        }
    }
    return false;
}

enum class EffectRoute {
    Fusable,
    Compute,
    Temporal,
    Scene3D,
    Plugin,
    TimeJitter,
};

struct EffectClassification {
    EffectRoute route{EffectRoute::Plugin};
    PixelOpKind op{PixelOpKind::Transform};
};

[[nodiscard]] EffectClassification classify_effect(std::string_view name) noexcept {
    const auto fusable = [](PixelOpKind kind) {
        return EffectClassification{EffectRoute::Fusable, kind};
    };
    const auto compute = [] {
        return EffectClassification{EffectRoute::Compute, PixelOpKind::Transform};
    };
    const auto temporal = [] {
        return EffectClassification{EffectRoute::Temporal, PixelOpKind::Transform};
    };
    const auto scene3d = [] {
        return EffectClassification{EffectRoute::Scene3D, PixelOpKind::Transform};
    };
    const auto plugin = [] {
        return EffectClassification{EffectRoute::Plugin, PixelOpKind::Transform};
    };
    const auto time_jitter = [] {
        return EffectClassification{EffectRoute::TimeJitter, PixelOpKind::Transform};
    };

    if (name == "fx.fused.brightness_contrast" || name == "ADBE Brightness & Contrast 2") {
        return fusable(PixelOpKind::BrightnessContrast);
    }
    if (name == "fx.fused.curves" || name == "ADBE CurvesCustom") {
        return fusable(PixelOpKind::Curves);
    }
    if (name == "fx.fused.hue_sat" || name == "ADBE HUE SATURATION") {
        return fusable(PixelOpKind::HueSaturation);
    }
    if (name == "fx.fused.change_color" || name == "ADBE Change Color") {
        return fusable(PixelOpKind::ChangeColor);
    }
    if (name == "fx.fused.fill" || name == "ADBE Fill") {
        return fusable(PixelOpKind::Fill);
    }
    if (name == "fx.fused.invert" || name == "ADBE Invert") {
        return fusable(PixelOpKind::Invert);
    }
    if (name == "fx.fused.tritone" || name == "S_TriTone") {
        return fusable(PixelOpKind::TriTone);
    }
    if (name == "fx.motion_tile" || name == "ADBE Tile") {
        return fusable(PixelOpKind::MotionTile);
    }

    if (name == "fx.deep_glow" || name == "PEDG" || name == "PEDG2" || name == "ADBE Glo2"
        || name == "fx.blur_mocurves" || name == "S_BlurMoCurves"
        || name == "fx.edge_rays" || name == "S_EdgeRays"
        || name == "fx.unsharp_mask" || name == "ADBE Sharpen" || name == "ADBE Unsharp Mask2"
        || name == "fx.uv_displace" || name == "ADBE Turbulent Displace"
        || name == "fx.ripple_dissolve" || name == "BCC Ripple Dissolve"
        || name == "fx.drop_shadow" || name == "ADBE Drop Shadow" || name == "S_DropShadow"
        || name == "fx.bevel_alpha" || name == "ADBE Bevel Alpha"
        || name == "fx.stylize_led" || name == "BCC4LED"
        || name == "fx.stylize_jpeg" || name == "S_JpegDamage"
        || name == "fx.stylize_folded" || name == "S_TextureFolded") {
        return compute();
    }

    if (name == "dag.time_jitter" || name == "S_JitterFrames") {
        return time_jitter();
    }
    if (name == "ml.optical_flow_retime" || name == "Twixtor 45 Lite"
        || name == "ml.optical_flow_mblur" || name == "Smart Motion Blur 3.x"
        || name == "ml.ai_roto" || name == "ADBE Samurai") {
        return temporal();
    }
    if (name == "scene3d.replicator_group" || name == "VIDEOCOPILOT 3DArray") {
        return scene3d();
    }
    return plugin();
}

class GraphCompiler {
public:
    GraphCompiler(const CompState& comp, TimeTicks time, RenderConfig config, RenderContext context)
        : comp_(comp), time_(time), config_(config), context_(context) {
        const auto width = comp_.width > 0 ? static_cast<std::uint32_t>(comp_.width) : 1U;
        const auto height = comp_.height > 0 ? static_cast<std::uint32_t>(comp_.height) : 1U;
        graph_.composition_width = width;
        graph_.composition_height = height;
        width_ = config_.width == 0 ? width : config_.width;
        height_ = config_.height == 0 ? height : config_.height;
        width_ = std::max(1U, width_);
        height_ = std::max(1U, height_);

        if (comp_.width <= 0 || comp_.height <= 0) {
            add_issue(CompileIssue::Severity::Error, "comp dimensions must be positive");
        }

        image_cache_.assign(comp_.layers.size(), kInvalidNode);
        image_building_.assign(comp_.layers.size(), 0);
        matrix_state_.assign(comp_.layers.size(), 0);
        matrix_cache_.assign(comp_.layers.size(), glm::dmat4(1.0));
        run_of_.assign(comp_.layers.size(), kInvalidIndex);
    }

    [[nodiscard]] RenderGraph compile() {
        stats_.layers_total = static_cast<std::uint32_t>(comp_.layers.size());
        NodeIndex accumulator = add_solid("background", comp_.background_color);

        collect_3d_runs();
        if (config_.cull_dead_nodes) {
            find_occluder();
        }

        for (std::size_t offset = comp_.layers.size(); offset-- > 0;) {
            const auto index = static_cast<std::uint32_t>(offset);
            const LayerState& layer = comp_.layers[offset];

            if (!is_active(layer) || !layer.enabled) {
                ++stats_.layers_culled;
                continue;
            }

            if (config_.cull_dead_nodes && occluder_ != kInvalidIndex && index > occluder_) {
                ++stats_.layers_culled;
                ++stats_.occluder_culls;
                continue;
            }

            if (layer.kind == LayerKind::Adjustment) {
                if (config_.cull_dead_nodes && layer_opacity(layer) <= kOpacityEpsilon) {
                    ++stats_.layers_culled;
                    continue;
                }
                accumulator = apply_adjustment(index, accumulator);
                ++stats_.layers_rendered;
                continue;
            }

            if (run_of_[index] != kInvalidIndex) {
                const std::uint32_t run = run_of_[index];
                if (run_node_[run] != kInvalidNode) {
                    continue;
                }
                on_3d_run(run, accumulator);
                stats_.layers_rendered += static_cast<std::uint32_t>(runs_[run].size());
                continue;
            }

            if (is_non_rendering(layer)) {
                continue;
            }

            const double opacity = layer_opacity(layer);
            if (config_.cull_dead_nodes && opacity <= kOpacityEpsilon) {
                ++stats_.layers_culled;
                continue;
            }

            const NodeIndex image = build_layer_image(index, false);
            if (image == kInvalidNode) {
                ++stats_.layers_culled;
                continue;
            }

            NodeIndex matte = kInvalidNode;
            const TrackMatteMode matte_mode = resolve_matte(index, matte);
            double matte_opacity = 1.0;
            if (matte != kInvalidNode) {
                const std::uint32_t matte_index = find_layer_index(comp_.layers[index].track_matte_layer_id);
                const std::uint32_t resolved_matte = matte_index != kInvalidIndex
                    ? matte_index
                    : (index > 0 ? index - 1 : kInvalidIndex);
                if (resolved_matte != kInvalidIndex) {
                    matte_opacity = layer_opacity(comp_.layers[resolved_matte]);
                }
            }

            RenderNode composite;
            composite.kind = RenderNodeKind::CompositeBlend;
            composite.debug_name = layer.name.empty() ? "layer/composite" : layer.name + "/composite";
            composite.layer_id = layer.id;
            composite.inputs = {accumulator, image, matte};
            composite.blend = layer.blend;
            composite.opacity = opacity;
            composite.track_matte = matte_mode;
            composite.matte_opacity = matte_opacity;
            accumulator = add_node(std::move(composite));
            ++stats_.layers_rendered;
        }

        NodeIndex root = accumulator;
        if (config_.include_display_transform) {
            RenderNode display;
            display.kind = RenderNodeKind::OCIODisplay;
            display.debug_name = "display";
            display.inputs = {accumulator};
            display.color_pipeline_key = config_.color_pipeline_key;
            root = add_node(std::move(display));
        }

        graph_.root = root;
        graph_.config = config_;
        graph_.config.width = width_;
        graph_.config.height = height_;
        graph_.stats = stats_;
        graph_.stats.nodes_created = static_cast<std::uint32_t>(graph_.nodes.size());
        return std::move(graph_);
    }

private:
    [[nodiscard]] bool is_active(const LayerState& layer) const noexcept {
        return layer.in_point <= time_ && time_ < layer.out_point;
    }

    [[nodiscard]] static bool is_non_rendering(const LayerState& layer) noexcept {
        switch (layer.kind) {
        case LayerKind::Null:
        case LayerKind::Camera3D:
        case LayerKind::Light3D:
        case LayerKind::Mesh3D:
        case LayerKind::ParticleSystem3D:
            return true;
        default:
            return false;
        }
    }

    [[nodiscard]] std::uint32_t find_layer_index(EntityId id) const noexcept {
        if (id == kInvalidEntityId) {
            return kInvalidIndex;
        }
        for (std::uint32_t index = 0; index < comp_.layers.size(); ++index) {
            if (comp_.layers[index].id == id) {
                return index;
            }
        }
        return kInvalidIndex;
    }

    void add_issue(CompileIssue::Severity severity, std::string message, EntityId layer = kInvalidEntityId) {
        graph_.issues.push_back(CompileIssue{severity, std::move(message), layer});
    }

    [[nodiscard]] PropValue eval_property(
        const AnimatedProperty& property,
        EntityId layer_id,
        std::string_view what) {
        if (auto value = try_evaluate_property(property, time_, context_.expressions); value.has_value()) {
            return std::move(*value);
        }
        add_issue(
            CompileIssue::Severity::Warning,
            "invalid " + std::string(what) + "; using the authored base value",
            layer_id);
        return property.base_value;
    }

    [[nodiscard]] double number_property(
        const AnimatedProperty& property,
        double fallback,
        EntityId layer_id,
        std::string_view what) {
        const PropValue value = eval_property(property, layer_id, what);
        if (const auto* number = std::get_if<double>(&value)) {
            return *number;
        }
        add_issue(
            CompileIssue::Severity::Warning,
            std::string(what) + " is not a number; using fallback",
            layer_id);
        return fallback;
    }

    [[nodiscard]] glm::dvec3 vec3_property(
        const AnimatedProperty& property,
        glm::dvec3 fallback,
        EntityId layer_id,
        std::string_view what) {
        const PropValue value = eval_property(property, layer_id, what);
        if (const auto* vector = std::get_if<glm::dvec3>(&value)) {
            return *vector;
        }
        add_issue(
            CompileIssue::Severity::Warning,
            std::string(what) + " is not a vec3; using fallback",
            layer_id);
        return fallback;
    }

    [[nodiscard]] double layer_opacity(const LayerState& layer) {
        const double percent = number_property(layer.opacity, 100.0, layer.id, "layer opacity");
        return std::clamp(percent / 100.0, 0.0, 1.0);
    }

    [[nodiscard]] TimeTicks layer_source_time(const LayerState& layer) {
        double stretch = layer.time_stretch;
        if (!std::isfinite(stretch) || stretch <= 0.0) {
            add_issue(
                CompileIssue::Severity::Error,
                "time_stretch must be finite and positive; using 1.0",
                layer.id);
            stretch = 1.0;
        }

        const long double delta =
            (static_cast<long double>(time_) - static_cast<long double>(layer.in_point))
            / static_cast<long double>(stretch);
        const long double raw =
            static_cast<long double>(layer.start_time) + delta;
        const long double maximum =
            static_cast<long double>(std::numeric_limits<TimeTicks>::max());
        const long double minimum =
            static_cast<long double>(std::numeric_limits<TimeTicks>::min());
        TimeTicks result = 0;
        if (!std::isfinite(raw)) {
            result = 0;
        } else if (raw >= maximum) {
            result = std::numeric_limits<TimeTicks>::max();
        } else if (raw <= minimum) {
            result = std::numeric_limits<TimeTicks>::min();
        } else {
            result = static_cast<TimeTicks>(std::llround(raw));
        }

        if (layer.effects_enabled && comp_.frame_rate.is_valid()) {
            for (const auto& effect : layer.effects) {
                if (!effect.enabled
                    || (effect.match_name != "dag.time_jitter"
                        && effect.match_name != "S_JitterFrames")
                    || effect.parameters.empty()) {
                    continue;
                }
                const std::optional<PropValue> value = try_evaluate_property(
                    effect.parameters[0],
                    time_,
                    context_.expressions);
                if (!value.has_value()) {
                    continue;
                }
                const auto* frames = std::get_if<double>(&*value);
                if (frames == nullptr || !std::isfinite(*frames)) {
                    continue;
                }
                const TimeTicks offset = ticks_from_frame(
                    static_cast<std::int64_t>(std::llround(*frames)),
                    comp_.frame_rate);
                if (offset > 0 && result > std::numeric_limits<TimeTicks>::max() - offset) {
                    result = std::numeric_limits<TimeTicks>::max();
                } else if (offset < 0 && result < std::numeric_limits<TimeTicks>::min() - offset) {
                    result = std::numeric_limits<TimeTicks>::min();
                } else {
                    result += offset;
                }
            }
        }
        return result;
    }

    [[nodiscard]] NodeIndex add_node(RenderNode node) {
        node.cache_key = compute_cache_key(node);
        const NodeIndex index = static_cast<NodeIndex>(graph_.nodes.size());
        graph_.nodes.push_back(std::move(node));
        return index;
    }

    [[nodiscard]] CacheKey compute_cache_key(const RenderNode& node) const {
        CacheKeyBuilder builder;
        builder.add_string("lunar.render_graph");
        builder.add_u32(kRenderGraphSchema);
        builder.add_u8(static_cast<std::uint8_t>(node.kind));
        builder.add_u8(static_cast<std::uint8_t>(node.status));
        builder.add_u32(width_);
        builder.add_u32(height_);
        builder.add_u32(graph_.composition_width);
        builder.add_u32(graph_.composition_height);
        builder.add_u8(static_cast<std::uint8_t>(config_.precision));
        builder.add_u64(config_.color_pipeline_key);
        builder.add_u32(static_cast<std::uint32_t>(node.inputs.size()));
        for (const NodeIndex input : node.inputs) {
            builder.add_u64(input == kInvalidNode ? 0 : graph_.nodes[input].cache_key);
        }

        switch (node.kind) {
        case RenderNodeKind::MediaDecode:
            // Media content hashing arrives with the decoder; until then the
            // source identity prevents false cache hits between assets.
            builder.add_u64(node.source_id);
            builder.add_i64(node.source_time);
            break;
        case RenderNodeKind::TextRaster:
        case RenderNodeKind::ShapeVector:
            builder.add_i64(node.source_time);
            break;
        case RenderNodeKind::Precomp:
            builder.add_i64(node.source_time);
            builder.add_u32(node.source_comp_index);
            break;
        case RenderNodeKind::SolidColor:
            builder.add_double(node.color.x);
            builder.add_double(node.color.y);
            builder.add_double(node.color.z);
            builder.add_double(node.color.w);
            break;
        case RenderNodeKind::MaskRaster:
            builder.add_u8(static_cast<std::uint8_t>(node.mask_quality));
            builder.add_u32(static_cast<std::uint32_t>(node.masks.size()));
            for (const auto& mask : node.masks) {
                builder.add_bool(mask.closed);
                builder.add_bool(mask.inverted);
                builder.add_double(mask.feather);
                builder.add_double(mask.expansion);
                builder.add_double(mask.opacity);
                builder.add_u32(static_cast<std::uint32_t>(mask.vertices.size()));
                for (const auto& vertex : mask.vertices) {
                    builder.add_double(vertex.position.x);
                    builder.add_double(vertex.position.y);
                    builder.add_double(vertex.in_tangent.x);
                    builder.add_double(vertex.in_tangent.y);
                    builder.add_double(vertex.out_tangent.x);
                    builder.add_double(vertex.out_tangent.y);
                    builder.add_bool(vertex.corner);
                }
            }
            break;
        case RenderNodeKind::PixelOp:
            builder.add_u32(static_cast<std::uint32_t>(node.pixel_ops.size()));
            for (const auto& op : node.pixel_ops) {
                builder.add_u8(static_cast<std::uint8_t>(op.kind));
                builder.add_string(op.match_name);
                builder.add_u32(static_cast<std::uint32_t>(op.parameters.size()));
                for (const auto& parameter : op.parameters) {
                    builder.add_property(parameter);
                }
                builder.add_matrix(op.matrix);
            }
            break;
        case RenderNodeKind::ComputeFX:
        case RenderNodeKind::TemporalML:
        case RenderNodeKind::PluginIPC:
            builder.add_string(node.effect_match_name);
            builder.add_u32(static_cast<std::uint32_t>(node.parameters.size()));
            for (const auto& parameter : node.parameters) {
                builder.add_property(parameter);
            }
            break;
        case RenderNodeKind::Scene3DPBR:
            builder.add_u32(static_cast<std::uint32_t>(node.layer_indices.size()));
            for (const std::uint32_t index : node.layer_indices) {
                builder.add_u32(index);
            }
            break;
        case RenderNodeKind::CompositeBlend:
            builder.add_u8(static_cast<std::uint8_t>(node.blend));
            builder.add_u8(static_cast<std::uint8_t>(node.track_matte));
            builder.add_double(node.opacity);
            builder.add_double(node.matte_opacity);
            break;
        case RenderNodeKind::OCIODisplay:
            builder.add_u64(node.color_pipeline_key);
            break;
        }
        return builder.digest();
    }

    [[nodiscard]] NodeIndex add_solid(
        std::string name,
        glm::dvec4 color,
        RenderNodeStatus status = RenderNodeStatus::Ready) {
        RenderNode node;
        node.kind = RenderNodeKind::SolidColor;
        node.status = status;
        node.debug_name = std::move(name);
        node.color = color;
        return add_node(std::move(node));
    }

    [[nodiscard]] NodeIndex make_transparent() {
        if (transparent_ == kInvalidNode) {
            transparent_ = add_solid("transparent", glm::dvec4(0.0));
        }
        return transparent_;
    }

    [[nodiscard]] NodeIndex make_layer_source(std::uint32_t index) {
        const LayerState& layer = comp_.layers[index];
        RenderNode node;
        node.layer_id = layer.id;
        node.source_id = layer.source_id;
        node.source_time = layer_source_time(layer);
        node.debug_name = layer.name.empty() ? "layer" : layer.name;

        switch (layer.kind) {
        case LayerKind::Footage:
            node.kind = RenderNodeKind::MediaDecode;
            node.status = RenderNodeStatus::Deferred;
            return add_node(std::move(node));
        case LayerKind::Solid: {
            node.kind = RenderNodeKind::SolidColor;
            const Asset* asset = find_asset(context_.project, layer.source_id);
            if (asset != nullptr && asset->kind == AssetKind::Solid) {
                node.color = asset->color;
            } else {
                node.status = RenderNodeStatus::Deferred;
                node.color = glm::dvec4(0.0);
                add_issue(
                    CompileIssue::Severity::Warning,
                    "solid layer has no resolvable solid asset; color is deferred",
                    layer.id);
            }
            return add_node(std::move(node));
        }
        case LayerKind::Text:
            node.kind = RenderNodeKind::TextRaster;
            node.status = RenderNodeStatus::Deferred;
            return add_node(std::move(node));
        case LayerKind::Shape:
            node.kind = RenderNodeKind::ShapeVector;
            node.status = RenderNodeStatus::Deferred;
            return add_node(std::move(node));
        case LayerKind::Precomp: {
            node.kind = RenderNodeKind::Precomp;
            node.status = RenderNodeStatus::Deferred;
            node.source_comp_index = find_comp_index(context_.project, layer.source_id);
            if (context_.project == nullptr) {
                add_issue(
                    CompileIssue::Severity::Warning,
                    "precomp asset lookup requires a ProjectState",
                    layer.id);
            } else if (find_comp(context_.project, layer.source_id) == nullptr) {
                node.status = RenderNodeStatus::Invalid;
                add_issue(CompileIssue::Severity::Error, "precomp target comp was not found", layer.id);
            }
            return add_node(std::move(node));
        }
        case LayerKind::Adjustment:
        case LayerKind::Null:
        case LayerKind::Camera3D:
        case LayerKind::Light3D:
        case LayerKind::Mesh3D:
        case LayerKind::ParticleSystem3D:
            return kInvalidNode;
        }
        return kInvalidNode;
    }

    [[nodiscard]] NodeIndex build_layer_image(std::uint32_t index, bool matte_source) {
        if (index >= comp_.layers.size()) {
            return kInvalidNode;
        }
        if (image_cache_[index] != kInvalidNode) {
            return image_cache_[index];
        }
        if (image_building_[index] != 0) {
            add_issue(CompileIssue::Severity::Error, "matte/parent cycle detected", comp_.layers[index].id);
            return make_transparent();
        }

        const LayerState& layer = comp_.layers[index];
        if (!is_active(layer)) {
            image_cache_[index] = make_transparent();
            return image_cache_[index];
        }
        if (!layer.enabled && !matte_source) {
            image_cache_[index] = make_transparent();
            return image_cache_[index];
        }

        image_building_[index] = 1;
        NodeIndex image = make_layer_source(index);
        if (image != kInvalidNode) {
            if (!layer.masks.empty()) {
                image = add_mask_node(image, layer);
            }
            image = apply_effects(image, layer, index, true);
        }
        image_building_[index] = 0;
        image_cache_[index] = image;
        return image;
    }

    [[nodiscard]] NodeIndex build_matte_image(std::uint32_t index) {
        if (index >= comp_.layers.size()) {
            return make_transparent();
        }
        if (!is_active(comp_.layers[index])) {
            return make_transparent();
        }
        const NodeIndex image = build_layer_image(index, true);
        if (image == kInvalidNode) {
            add_issue(
                CompileIssue::Severity::Warning,
                "matte layer has no rasterizable source; using transparency",
                comp_.layers[index].id);
            return make_transparent();
        }
        return image;
    }

    [[nodiscard]] TrackMatteMode resolve_matte(std::uint32_t index, NodeIndex& matte) {
        matte = kInvalidNode;
        const LayerState& layer = comp_.layers[index];
        if (layer.mode == TrackMatteMode::None) {
            return TrackMatteMode::None;
        }

        std::uint32_t matte_index = find_layer_index(layer.track_matte_layer_id);
        if (matte_index == kInvalidIndex && index > 0) {
            matte_index = index - 1;
        }
        if (matte_index == kInvalidIndex || matte_index == index) {
            add_issue(CompileIssue::Severity::Warning, "track matte reference is invalid", layer.id);
            return TrackMatteMode::None;
        }

        matte = build_matte_image(matte_index);
        return matte == kInvalidNode ? TrackMatteMode::None : layer.mode;
    }

    [[nodiscard]] NodeIndex add_mask_node(NodeIndex input, const LayerState& layer) {
        RenderNode node;
        node.kind = RenderNodeKind::MaskRaster;
        node.layer_id = layer.id;
        node.debug_name = layer.name.empty() ? "mask" : layer.name + "/mask";
        node.inputs = {input};
        node.mask_quality = layer.quality;
        node.masks.reserve(layer.masks.size());
        for (const auto& mask : layer.masks) {
            node.masks.push_back(evaluate_mask(mask, layer.id));
        }
        return add_node(std::move(node));
    }

    [[nodiscard]] MaskPathValue evaluate_mask(const MaskPath& mask, EntityId layer_id) {
        MaskPathValue value;
        value.inverted = mask.inverted;
        value.feather = std::max(
            0.0,
            number_property(mask.feather, 0.0, layer_id, "mask feather"));
        value.expansion = number_property(mask.expansion, 0.0, layer_id, "mask expansion");
        value.opacity = std::clamp(
            number_property(mask.opacity, 100.0, layer_id, "mask opacity") / 100.0,
            0.0,
            1.0);

        const auto& keys = mask.shape_keyframes;
        if (keys.empty()) {
            value.vertices = mask.vertices;
            return value;
        }
        if (keys.size() == 1) {
            value.vertices = keys.front().vertices;
            value.closed = keys.front().closed;
            return value;
        }

        const auto it = std::upper_bound(
            keys.begin(),
            keys.end(),
            time_,
            [](TimeTicks time, const MaskShapeKeyframe& key) { return time < key.time; });
        if (it == keys.begin()) {
            value.vertices = keys.front().vertices;
            value.closed = keys.front().closed;
            return value;
        }
        if (it == keys.end()) {
            value.vertices = keys.back().vertices;
            value.closed = keys.back().closed;
            return value;
        }

        const MaskShapeKeyframe& to = *it;
        const MaskShapeKeyframe& from = *(it - 1);
        if (from.time == to.time) {
            value.vertices = from.vertices;
            value.closed = from.closed;
            return value;
        }

        const double progress = std::clamp(
            static_cast<double>(
                (static_cast<long double>(time_) - static_cast<long double>(from.time))
                / (static_cast<long double>(to.time) - static_cast<long double>(from.time))),
            0.0,
            1.0);
        value.closed = progress < 0.5 ? from.closed : to.closed;
        if (from.vertices.size() != to.vertices.size()) {
            value.vertices = progress < 0.5 ? from.vertices : to.vertices;
            return value;
        }

        value.vertices.reserve(from.vertices.size());
        for (std::size_t vertex_index = 0; vertex_index < from.vertices.size(); ++vertex_index) {
            const MaskVertex& left = from.vertices[vertex_index];
            const MaskVertex& right = to.vertices[vertex_index];
            const auto lerp_vec2 = [progress](glm::dvec2 a, glm::dvec2 b) {
                return a + (b - a) * progress;
            };
            MaskVertex vertex;
            vertex.position = lerp_vec2(left.position, right.position);
            vertex.in_tangent = lerp_vec2(left.in_tangent, right.in_tangent);
            vertex.out_tangent = lerp_vec2(left.out_tangent, right.out_tangent);
            vertex.corner = progress < 0.5 ? left.corner : right.corner;
            value.vertices.push_back(vertex);
        }
        return value;
    }

    [[nodiscard]] std::vector<PropValue> evaluate_parameters(const EffectInstance& effect) {
        std::vector<PropValue> parameters;
        parameters.reserve(effect.parameters.size());
        for (std::size_t index = 0; index < effect.parameters.size(); ++index) {
            parameters.push_back(eval_property(
                effect.parameters[index],
                effect.id,
                "effect parameter " + std::to_string(index)));
        }
        return parameters;
    }

    [[nodiscard]] NodeIndex apply_effects(
        NodeIndex input,
        const LayerState& layer,
        std::uint32_t layer_index,
        bool apply_transform) {
        NodeIndex current = input;
        std::vector<PixelOp> fused;

        const auto flush = [&]() {
            if (fused.empty()) {
                return;
            }
            const std::uint32_t count = static_cast<std::uint32_t>(fused.size());
            RenderNode node;
            node.kind = RenderNodeKind::PixelOp;
            node.layer_id = layer.id;
            node.debug_name = layer.name.empty() ? "pixel-ops" : layer.name + "/pixel-ops";
            node.inputs = {current};
            node.pixel_ops = std::move(fused);
            fused.clear();
            current = add_node(std::move(node));
            stats_.pixel_ops_fused += count;
        };

        const auto append = [&](PixelOp op) {
            if (!config_.fuse_pixel_ops) {
                flush();
                fused.push_back(std::move(op));
                flush();
                return;
            }
            if (fused.size() >= kMaxFusedPixelOps) {
                flush();
                ++stats_.fusion_splits;
            }
            fused.push_back(std::move(op));
        };

        if (layer.effects_enabled) {
            for (const auto& effect : layer.effects) {
                if (!effect.enabled) {
                    continue;
                }
                const EffectClassification classification = classify_effect(effect.match_name);
                const std::string name = effect.name.empty() ? effect.match_name : effect.name;

                switch (classification.route) {
                case EffectRoute::Fusable: {
                    PixelOp op;
                    op.kind = classification.op;
                    op.match_name = effect.match_name;
                    op.parameters = evaluate_parameters(effect);
                    append(std::move(op));
                    break;
                }
                case EffectRoute::Compute: {
                    flush();
                    RenderNode node;
                    node.kind = RenderNodeKind::ComputeFX;
                    node.layer_id = layer.id;
                    node.effect_id = effect.id;
                    node.effect_match_name = effect.match_name;
                    node.debug_name = name;
                    node.inputs = {current};
                    node.parameters = evaluate_parameters(effect);
                    current = add_node(std::move(node));
                    break;
                }
                case EffectRoute::Temporal: {
                    flush();
                    RenderNode node;
                    node.kind = RenderNodeKind::TemporalML;
                    node.status = RenderNodeStatus::Deferred;
                    node.layer_id = layer.id;
                    node.effect_id = effect.id;
                    node.effect_match_name = effect.match_name;
                    node.debug_name = name;
                    node.inputs = {current};
                    node.parameters = evaluate_parameters(effect);
                    current = add_node(std::move(node));
                    break;
                }
                case EffectRoute::Scene3D: {
                    flush();
                    RenderNode node;
                    node.kind = RenderNodeKind::Scene3DPBR;
                    node.status = RenderNodeStatus::Deferred;
                    node.layer_id = layer.id;
                    node.effect_id = effect.id;
                    node.effect_match_name = effect.match_name;
                    node.debug_name = name;
                    node.inputs = {current};
                    node.parameters = evaluate_parameters(effect);
                    current = add_node(std::move(node));
                    break;
                }
                case EffectRoute::TimeJitter: {
                    // Applied to the source time in layer_source_time; no
                    // pixel node is needed.
                    break;
                }
                case EffectRoute::Plugin: {
                    flush();
                    RenderNode node;
                    node.kind = RenderNodeKind::PluginIPC;
                    node.status = RenderNodeStatus::Deferred;
                    node.layer_id = layer.id;
                    node.effect_id = effect.id;
                    node.effect_match_name = effect.match_name;
                    node.debug_name = name;
                    node.inputs = {current};
                    node.parameters = evaluate_parameters(effect);
                    current = add_node(std::move(node));
                    break;
                }
                }
            }
        }

        if (apply_transform) {
            const glm::dmat4 matrix = world_matrix(layer_index, 0);
            if (!is_identity(matrix)) {
                PixelOp transform;
                transform.kind = PixelOpKind::Transform;
                transform.matrix = matrix;
                append(std::move(transform));
            }
        }

        flush();
        return current;
    }

    [[nodiscard]] glm::dmat4 local_matrix(const LayerState& layer) {
        const glm::dvec3 anchor = vec3_property(
            layer.transform.anchor_point,
            glm::dvec3(0.0),
            layer.id,
            "anchor point");
        const glm::dvec3 position = vec3_property(
            layer.transform.position,
            glm::dvec3(0.0),
            layer.id,
            "position");
        const glm::dvec3 scale = vec3_property(
            layer.transform.scale,
            glm::dvec3(100.0),
            layer.id,
            "scale");
        const glm::dvec3 orientation = vec3_property(
            layer.transform.orientation,
            glm::dvec3(0.0),
            layer.id,
            "orientation");
        const double rotation_x = number_property(
            layer.transform.rotation_x, 0.0, layer.id, "rotation_x");
        const double rotation_y = number_property(
            layer.transform.rotation_y, 0.0, layer.id, "rotation_y");
        const double rotation_z = number_property(
            layer.transform.rotation_z, 0.0, layer.id, "rotation_z");

        if (layer.transform.auto_orient) {
            add_issue(
                CompileIssue::Severity::Warning,
                "auto-orient is not applied in M3.2",
                layer.id);
        }
        if (layer.collapse_transformations) {
            add_issue(
                CompileIssue::Severity::Warning,
                "collapse_transformations is not applied in M3.2",
                layer.id);
        }

        const glm::dquat orientation_q =
            glm::angleAxis(glm::radians(orientation.z), glm::dvec3(0.0, 0.0, 1.0))
            * glm::angleAxis(glm::radians(orientation.y), glm::dvec3(0.0, 1.0, 0.0))
            * glm::angleAxis(glm::radians(orientation.x), glm::dvec3(1.0, 0.0, 0.0));
        const glm::dquat rotation_q =
            glm::angleAxis(glm::radians(rotation_z), glm::dvec3(0.0, 0.0, 1.0))
            * glm::angleAxis(glm::radians(rotation_y), glm::dvec3(0.0, 1.0, 0.0))
            * glm::angleAxis(glm::radians(rotation_x), glm::dvec3(1.0, 0.0, 0.0));

        glm::dmat4 matrix(1.0);
        matrix = glm::translate(matrix, position);
        matrix *= glm::mat4_cast(orientation_q);
        matrix *= glm::mat4_cast(rotation_q);
        matrix = glm::scale(matrix, scale / 100.0);
        matrix = glm::translate(matrix, -anchor);
        return matrix;
    }

    [[nodiscard]] glm::dmat4 world_matrix(std::uint32_t index, int depth) {
        if (index >= comp_.layers.size()) {
            return glm::dmat4(1.0);
        }
        if (matrix_state_[index] == 2) {
            return matrix_cache_[index];
        }
        if (matrix_state_[index] == 1) {
            add_issue(
                CompileIssue::Severity::Error,
                "parent transform cycle detected",
                comp_.layers[index].id);
            return local_matrix(comp_.layers[index]);
        }
        if (depth > kMaxParentDepth) {
            add_issue(
                CompileIssue::Severity::Error,
                "parent transform chain exceeds the depth limit",
                comp_.layers[index].id);
            return local_matrix(comp_.layers[index]);
        }

        matrix_state_[index] = 1;
        const LayerState& layer = comp_.layers[index];
        glm::dmat4 result = local_matrix(layer);
        const std::uint32_t parent = find_layer_index(layer.parent_id);
        if (parent != kInvalidIndex) {
            result = world_matrix(parent, depth + 1) * result;
        } else if (layer.parent_id != kInvalidEntityId) {
            add_issue(
                CompileIssue::Severity::Warning,
                "parent layer was not found; using the local transform",
                layer.id);
        }
        matrix_cache_[index] = result;
        matrix_state_[index] = 2;
        return result;
    }

    void collect_3d_runs() {
        run_node_.assign(comp_.layers.size(), kInvalidNode);
        for (std::uint32_t index = 0; index < comp_.layers.size(); ++index) {
            const LayerState& layer = comp_.layers[index];
            const bool participant = is_active(layer) && layer.enabled
                && (layer.three_d || is_3d_kind(layer.kind));
            if (!participant) {
                continue;
            }
            if (index > 0 && run_of_[index - 1] != kInvalidIndex) {
                run_of_[index] = run_of_[index - 1];
                runs_[run_of_[index]].push_back(index);
            } else {
                const std::uint32_t run = static_cast<std::uint32_t>(runs_.size());
                runs_.push_back({index});
                run_of_[index] = run;
            }
        }
        run_node_.assign(runs_.size(), kInvalidNode);
    }

    void on_3d_run(std::uint32_t run, NodeIndex& accumulator) {
        RenderNode group;
        group.kind = RenderNodeKind::Scene3DPBR;
        group.status = RenderNodeStatus::Deferred;
        group.debug_name = "3d-group";
        group.layer_indices = runs_[run];
        const NodeIndex group_node = add_node(std::move(group));
        run_node_[run] = group_node;

        RenderNode composite;
        composite.kind = RenderNodeKind::CompositeBlend;
        composite.debug_name = "3d-composite";
        composite.inputs = {accumulator, group_node, kInvalidNode};
        composite.blend = BlendMode::Normal;
        composite.opacity = 1.0;
        accumulator = add_node(std::move(composite));
    }

    [[nodiscard]] bool is_opaque_full_frame(std::uint32_t index) {
        if (context_.project == nullptr) {
            return false;
        }
        const LayerState& layer = comp_.layers[index];
        if (layer.kind != LayerKind::Solid
            || !layer.enabled
            || !is_active(layer)
            || layer.blend != BlendMode::Normal
            || layer.mode != TrackMatteMode::None
            || !layer.masks.empty()
            || layer.motion_blur
            || layer.frame_blend
            || layer.three_d
            || has_enabled_modifiers(layer)
            || has_enabled_effects(layer)) {
            return false;
        }
        if (layer_opacity(layer) < 1.0 - kOpacityEpsilon) {
            return false;
        }
        const Asset* asset = find_asset(context_.project, layer.source_id);
        if (asset == nullptr || asset->kind != AssetKind::Solid) {
            return false;
        }
        if (asset->color.a < 1.0 - kOpacityEpsilon) {
            return false;
        }
        if (asset->width != comp_.width || asset->height != comp_.height) {
            return false;
        }
        return is_identity(world_matrix(index, 0));
    }

    void find_occluder() {
        for (std::uint32_t index = 0; index < comp_.layers.size(); ++index) {
            if (is_opaque_full_frame(index)) {
                occluder_ = index;
                return;
            }
        }
    }

    [[nodiscard]] NodeIndex apply_adjustment(std::uint32_t index, NodeIndex accumulator) {
        const LayerState& layer = comp_.layers[index];
        if (!is_identity(world_matrix(index, 0))) {
            add_issue(
                CompileIssue::Severity::Warning,
                "adjustment layer transform is ignored in M3.2",
                layer.id);
        }
        NodeIndex adjusted = accumulator;
        if (has_enabled_effects(layer)) {
            adjusted = apply_effects(adjusted, layer, index, false);
        }
        if (adjusted == accumulator) {
            return accumulator;
        }

        const double opacity = layer_opacity(layer);
        if (opacity <= kOpacityEpsilon) {
            return accumulator;
        }
        if (opacity >= 1.0 - kOpacityEpsilon && layer.blend == BlendMode::Normal
            && layer.masks.empty() && layer.mode == TrackMatteMode::None) {
            return adjusted;
        }

        if (!layer.masks.empty()) {
            adjusted = add_mask_node(adjusted, layer);
        }
        NodeIndex matte = kInvalidNode;
        const TrackMatteMode matte_mode = resolve_matte(index, matte);
        RenderNode composite;
        composite.kind = RenderNodeKind::CompositeBlend;
        composite.debug_name = layer.name.empty() ? "adjustment" : layer.name + "/adjustment";
        composite.layer_id = layer.id;
        composite.inputs = {accumulator, adjusted, matte};
        composite.blend = layer.blend;
        composite.opacity = opacity;
        composite.track_matte = matte_mode;
        if (matte != kInvalidNode) {
            const std::uint32_t matte_index = find_layer_index(layer.track_matte_layer_id);
            composite.matte_opacity = layer_opacity(
                comp_.layers[matte_index == kInvalidIndex ? index - 1 : matte_index]);
        }
        return add_node(std::move(composite));
    }

    const CompState& comp_;
    TimeTicks time_{0};
    RenderConfig config_;
    RenderContext context_;
    RenderGraph graph_;
    CompileStats stats_;
    std::uint32_t width_{1};
    std::uint32_t height_{1};
    NodeIndex transparent_{kInvalidNode};
    NodeIndex occluder_{kInvalidIndex};
    std::vector<NodeIndex> image_cache_;
    std::vector<std::uint8_t> image_building_;
    std::vector<std::uint8_t> matrix_state_;
    std::vector<glm::dmat4> matrix_cache_;
    std::vector<std::uint32_t> run_of_;
    std::vector<NodeIndex> run_node_;
    std::vector<std::vector<std::uint32_t>> runs_;
};

} // namespace

RenderGraph compile_render_graph(
    const CompState& comp,
    TimeTicks time,
    RenderConfig config,
    RenderContext context) {
    GraphCompiler compiler(comp, time, config, context);
    return compiler.compile();
}

std::string_view render_node_kind_name(RenderNodeKind kind) noexcept {
    switch (kind) {
    case RenderNodeKind::MediaDecode:
        return "media_decode";
    case RenderNodeKind::SolidColor:
        return "solid_color";
    case RenderNodeKind::TextRaster:
        return "text_raster";
    case RenderNodeKind::ShapeVector:
        return "shape_vector";
    case RenderNodeKind::MaskRaster:
        return "mask_raster";
    case RenderNodeKind::PixelOp:
        return "pixel_op";
    case RenderNodeKind::ComputeFX:
        return "compute_fx";
    case RenderNodeKind::TemporalML:
        return "temporal_ml";
    case RenderNodeKind::Scene3DPBR:
        return "scene_3d_pbr";
    case RenderNodeKind::PluginIPC:
        return "plugin_ipc";
    case RenderNodeKind::CompositeBlend:
        return "composite_blend";
    case RenderNodeKind::OCIODisplay:
        return "ocio_display";
    case RenderNodeKind::Precomp:
        return "precomp";
    }
    return "unknown";
}

std::string_view render_node_status_name(RenderNodeStatus status) noexcept {
    switch (status) {
    case RenderNodeStatus::Ready:
        return "ready";
    case RenderNodeStatus::Deferred:
        return "deferred";
    case RenderNodeStatus::Invalid:
        return "invalid";
    }
    return "unknown";
}

std::string_view pixel_op_kind_name(PixelOpKind kind) noexcept {
    switch (kind) {
    case PixelOpKind::Transform:
        return "transform";
    case PixelOpKind::BrightnessContrast:
        return "brightness_contrast";
    case PixelOpKind::Curves:
        return "curves";
    case PixelOpKind::HueSaturation:
        return "hue_saturation";
    case PixelOpKind::ChangeColor:
        return "change_color";
    case PixelOpKind::Fill:
        return "fill";
    case PixelOpKind::Invert:
        return "invert";
    case PixelOpKind::TriTone:
        return "tritone";
    case PixelOpKind::MotionTile:
        return "motion_tile";
    }
    return "unknown";
}

} // namespace lunar::gpu
