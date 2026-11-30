#include "lunar/core/validate.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace lunar {
namespace {

using IssueList = std::vector<ValidationIssue>;

constexpr double kMinTangentInfluence = 0.01;
constexpr double kMaxTangentInfluence = 1.0;

void add_issue(IssueList& issues, std::string_view path, std::string message) {
    issues.push_back(ValidationIssue{std::string{path}, std::move(message)});
}

[[nodiscard]] std::string join_path(std::string_view parent, std::string_view field) {
    std::string result;
    result.reserve(parent.size() + field.size() + 1);
    if (!parent.empty()) {
        result.append(parent);
        result.push_back('.');
    }
    result.append(field);
    return result;
}

[[nodiscard]] std::string index_path(
    std::string_view parent,
    std::string_view field,
    std::size_t index) {
    std::string result = join_path(parent, field);
    result.push_back('[');
    result.append(std::to_string(index));
    result.push_back(']');
    return result;
}

[[nodiscard]] bool is_finite_value(double value) noexcept {
    return std::isfinite(value);
}

[[nodiscard]] bool is_finite_value(const glm::dvec2& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

[[nodiscard]] bool is_finite_value(const glm::dvec3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

[[nodiscard]] bool is_finite_value(const glm::dvec4& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z)
        && std::isfinite(value.w);
}

[[nodiscard]] constexpr bool is_known(LayerKind kind) noexcept {
    return static_cast<unsigned int>(kind) <= static_cast<unsigned int>(LayerKind::ParticleSystem3D);
}

[[nodiscard]] constexpr bool is_known(BlendMode blend) noexcept {
    return static_cast<unsigned int>(blend) <= static_cast<unsigned int>(BlendMode::StencilAlpha);
}

[[nodiscard]] constexpr bool is_known(TrackMatteMode mode) noexcept {
    return static_cast<unsigned int>(mode) <= static_cast<unsigned int>(TrackMatteMode::LumaInverted);
}

[[nodiscard]] constexpr bool is_known(AssetKind kind) noexcept {
    return static_cast<unsigned int>(kind) <= static_cast<unsigned int>(AssetKind::Audio);
}

[[nodiscard]] constexpr bool is_known(InterpMode mode) noexcept {
    return static_cast<unsigned int>(mode) <= static_cast<unsigned int>(InterpMode::Hold);
}

void validate_curve_impl(const CurveLUT& curve, std::string_view path, IssueList& issues) {
    if (!curve.all_finite()) {
        add_issue(issues, path, "curve samples must be finite");
    }
}

void validate_prop_value_impl(const PropValue& value, std::string_view path, IssueList& issues) {
    std::visit(
        [&](const auto& alternative) {
            using Alternative = std::decay_t<decltype(alternative)>;
            (void)alternative;
            if constexpr (std::is_same_v<Alternative, double>) {
                if (!is_finite_value(alternative)) {
                    add_issue(issues, path, "number must be finite");
                }
            } else if constexpr (std::is_same_v<Alternative, glm::dvec2>
                                 || std::is_same_v<Alternative, glm::dvec3>
                                 || std::is_same_v<Alternative, glm::dvec4>) {
                if (!is_finite_value(alternative)) {
                    add_issue(issues, path, "vector components must be finite");
                }
            } else if constexpr (std::is_same_v<Alternative, CurveLUT>) {
                validate_curve_impl(alternative, path, issues);
            }
            // bool and std::string carry no numeric invariants.
        },
        value);
}

void validate_tangent_impl(const Tangent& tangent, std::string_view path, IssueList& issues) {
    if (!std::isfinite(tangent.influence)) {
        add_issue(issues, join_path(path, "influence"), "influence must be finite");
    } else if (tangent.influence < kMinTangentInfluence
               || tangent.influence > kMaxTangentInfluence) {
        add_issue(issues, join_path(path, "influence"), "influence must be within [0.01, 1]");
    }
    if (!std::isfinite(tangent.speed)) {
        add_issue(issues, join_path(path, "speed"), "speed must be finite");
    }
}

void validate_keyframe_impl(const Keyframe& keyframe, std::string_view path, IssueList& issues) {
    validate_prop_value_impl(keyframe.value, join_path(path, "value"), issues);
    if (!is_known(keyframe.in_interp)) {
        add_issue(issues, join_path(path, "in_interp"), "unknown interpolation mode");
    }
    if (!is_known(keyframe.out_interp)) {
        add_issue(issues, join_path(path, "out_interp"), "unknown interpolation mode");
    }
    validate_tangent_impl(keyframe.in_tangent, join_path(path, "in_tangent"), issues);
    validate_tangent_impl(keyframe.out_tangent, join_path(path, "out_tangent"), issues);
    if (!is_finite_value(keyframe.spatial_in)) {
        add_issue(issues, join_path(path, "spatial_in"), "vector components must be finite");
    }
    if (!is_finite_value(keyframe.spatial_out)) {
        add_issue(issues, join_path(path, "spatial_out"), "vector components must be finite");
    }
}

void validate_animated_property_impl(
    const AnimatedProperty& property,
    std::string_view path,
    IssueList& issues) {
    if (!is_valid_entity_id(property.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }
    if (property.match_name.empty()) {
        add_issue(issues, join_path(path, "match_name"), "match name must not be empty");
    }
    validate_prop_value_impl(property.base_value, join_path(path, "base_value"), issues);

    for (std::size_t index = 0; index < property.keyframes.size(); ++index) {
        const std::string keyframe_path = index_path(path, "keyframes", index);
        validate_keyframe_impl(property.keyframes[index], keyframe_path, issues);
        if (index > 0 && property.keyframes[index].time <= property.keyframes[index - 1].time) {
            add_issue(
                issues,
                keyframe_path,
                "keyframe times must be strictly ascending and unique");
        }
    }
}

void validate_vertices_impl(
    const std::vector<MaskVertex>& vertices,
    std::string_view path,
    IssueList& issues) {
    for (std::size_t index = 0; index < vertices.size(); ++index) {
        const MaskVertex& vertex = vertices[index];
        const std::string vertex_path = index_path(path, "vertices", index);
        if (!is_finite_value(vertex.position)) {
            add_issue(issues, join_path(vertex_path, "position"), "vector components must be finite");
        }
        if (!is_finite_value(vertex.in_tangent)) {
            add_issue(issues, join_path(vertex_path, "in_tangent"), "vector components must be finite");
        }
        if (!is_finite_value(vertex.out_tangent)) {
            add_issue(issues, join_path(vertex_path, "out_tangent"), "vector components must be finite");
        }
    }
}

void validate_mask_impl(const MaskPath& mask, std::string_view path, IssueList& issues) {
    if (!is_valid_entity_id(mask.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }
    validate_vertices_impl(mask.vertices, path, issues);

    for (std::size_t index = 0; index < mask.shape_keyframes.size(); ++index) {
        const MaskShapeKeyframe& keyframe = mask.shape_keyframes[index];
        const std::string keyframe_path = index_path(path, "shape_keyframes", index);
        validate_vertices_impl(keyframe.vertices, keyframe_path, issues);
        if (index > 0 && keyframe.time <= mask.shape_keyframes[index - 1].time) {
            add_issue(
                issues,
                keyframe_path,
                "shape keyframe times must be strictly ascending and unique");
        }
    }

    validate_animated_property_impl(mask.feather, join_path(path, "feather"), issues);
    validate_animated_property_impl(mask.expansion, join_path(path, "expansion"), issues);
    validate_animated_property_impl(mask.opacity, join_path(path, "opacity"), issues);
}

void validate_parameter_list_impl(
    const std::vector<AnimatedProperty>& parameters,
    std::string_view path,
    IssueList& issues) {
    for (std::size_t index = 0; index < parameters.size(); ++index) {
        validate_animated_property_impl(
            parameters[index],
            index_path(path, "parameters", index),
            issues);
    }
}

void validate_effect_impl(const EffectInstance& effect, std::string_view path, IssueList& issues) {
    if (!is_valid_entity_id(effect.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }
    if (effect.match_name.empty()) {
        add_issue(issues, join_path(path, "match_name"), "match name must not be empty");
    }
    validate_parameter_list_impl(effect.parameters, path, issues);
}

void validate_modifier_impl(const Modifier3D& modifier, std::string_view path, IssueList& issues) {
    if (!is_valid_entity_id(modifier.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }
    if (modifier.match_name.empty()) {
        add_issue(issues, join_path(path, "match_name"), "match name must not be empty");
    }
    validate_parameter_list_impl(modifier.parameters, path, issues);
}

void validate_layer_transform_impl(
    const LayerTransform& transform,
    std::string_view path,
    IssueList& issues) {
    validate_animated_property_impl(transform.anchor_point, join_path(path, "anchor_point"), issues);
    validate_animated_property_impl(transform.position, join_path(path, "position"), issues);
    validate_animated_property_impl(transform.scale, join_path(path, "scale"), issues);
    validate_animated_property_impl(transform.orientation, join_path(path, "orientation"), issues);
    validate_animated_property_impl(transform.rotation_x, join_path(path, "rotation_x"), issues);
    validate_animated_property_impl(transform.rotation_y, join_path(path, "rotation_y"), issues);
    validate_animated_property_impl(transform.rotation_z, join_path(path, "rotation_z"), issues);
}

struct ScopedId {
    EntityId id{};
    std::string path;
    std::size_t container{0};
};

void collect_animated_property_ids(
    const AnimatedProperty& property,
    std::string_view path,
    std::size_t container,
    std::vector<ScopedId>& out) {
    out.push_back(ScopedId{property.id, std::string{path}, container});
}

void collect_layer_ids(
    const LayerState& layer,
    std::string_view path,
    std::size_t container,
    std::vector<ScopedId>& out) {
    out.push_back(ScopedId{layer.id, std::string{path}, container});

    const std::string transform_path = join_path(path, "transform");
    collect_animated_property_ids(layer.transform.anchor_point, join_path(transform_path, "anchor_point"), container, out);
    collect_animated_property_ids(layer.transform.position, join_path(transform_path, "position"), container, out);
    collect_animated_property_ids(layer.transform.scale, join_path(transform_path, "scale"), container, out);
    collect_animated_property_ids(layer.transform.orientation, join_path(transform_path, "orientation"), container, out);
    collect_animated_property_ids(layer.transform.rotation_x, join_path(transform_path, "rotation_x"), container, out);
    collect_animated_property_ids(layer.transform.rotation_y, join_path(transform_path, "rotation_y"), container, out);
    collect_animated_property_ids(layer.transform.rotation_z, join_path(transform_path, "rotation_z"), container, out);
    collect_animated_property_ids(layer.opacity, join_path(path, "opacity"), container, out);

    for (std::size_t index = 0; index < layer.masks.size(); ++index) {
        const MaskPath& mask = layer.masks[index];
        const std::string mask_path = index_path(path, "masks", index);
        out.push_back(ScopedId{mask.id, mask_path, container});
        collect_animated_property_ids(mask.feather, join_path(mask_path, "feather"), container, out);
        collect_animated_property_ids(mask.expansion, join_path(mask_path, "expansion"), container, out);
        collect_animated_property_ids(mask.opacity, join_path(mask_path, "opacity"), container, out);
    }

    for (std::size_t index = 0; index < layer.effects.size(); ++index) {
        const EffectInstance& effect = layer.effects[index];
        const std::string effect_path = index_path(path, "effects", index);
        out.push_back(ScopedId{effect.id, effect_path, container});
        for (std::size_t parameter = 0; parameter < effect.parameters.size(); ++parameter) {
            collect_animated_property_ids(
                effect.parameters[parameter],
                index_path(effect_path, "parameters", parameter),
                container,
                out);
        }
    }

    for (std::size_t index = 0; index < layer.modifiers.size(); ++index) {
        const Modifier3D& modifier = layer.modifiers[index];
        const std::string modifier_path = index_path(path, "modifiers", index);
        out.push_back(ScopedId{modifier.id, modifier_path, container});
        for (std::size_t parameter = 0; parameter < modifier.parameters.size(); ++parameter) {
            collect_animated_property_ids(
                modifier.parameters[parameter],
                index_path(modifier_path, "parameters", parameter),
                container,
                out);
        }
    }
}

/// Reports duplicate ids in traversal order. With cross_container_only, ids
/// repeated inside the same container are skipped because the owner overload
/// already reported them.
void check_duplicate_ids(
    const std::vector<ScopedId>& entries,
    bool cross_container_only,
    IssueList& issues) {
    std::unordered_map<EntityId, std::size_t> first_index;
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const ScopedId& entry = entries[index];
        if (!is_valid_entity_id(entry.id)) {
            continue;
        }
        const auto inserted = first_index.emplace(entry.id, index);
        if (inserted.second) {
            continue;
        }
        const ScopedId& first = entries[inserted.first->second];
        if (cross_container_only && first.container == entry.container) {
            continue;
        }
        add_issue(
            issues,
            entry.path,
            "duplicate entity id (also used at " + first.path + ")");
    }
}

void validate_layer_impl(const LayerState& layer, std::string_view path, IssueList& issues) {
    if (!is_valid_entity_id(layer.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }
    if (!is_known(layer.kind)) {
        add_issue(issues, join_path(path, "kind"), "unknown layer kind");
    }
    if (!is_known(layer.mode)) {
        add_issue(issues, join_path(path, "mode"), "unknown track matte mode");
    }
    if (!is_known(layer.blend)) {
        add_issue(issues, join_path(path, "blend"), "unknown blend mode");
    }
    if (!std::isfinite(layer.time_stretch) || layer.time_stretch == 0.0) {
        add_issue(issues, join_path(path, "time_stretch"), "time stretch must be finite and nonzero");
    }

    validate_layer_transform_impl(layer.transform, join_path(path, "transform"), issues);
    validate_animated_property_impl(layer.opacity, join_path(path, "opacity"), issues);

    for (std::size_t index = 0; index < layer.masks.size(); ++index) {
        validate_mask_impl(layer.masks[index], index_path(path, "masks", index), issues);
    }
    for (std::size_t index = 0; index < layer.effects.size(); ++index) {
        validate_effect_impl(layer.effects[index], index_path(path, "effects", index), issues);
    }
    for (std::size_t index = 0; index < layer.modifiers.size(); ++index) {
        validate_modifier_impl(layer.modifiers[index], index_path(path, "modifiers", index), issues);
    }

    std::vector<ScopedId> entries;
    collect_layer_ids(layer, path, 0, entries);
    check_duplicate_ids(entries, false, issues);
}

/// Detects cycles in a functional graph (each node has at most one target).
/// Reports each cycle once, at its lowest node index, in traversal order.
void check_reference_cycles(
    const std::vector<std::size_t>& next_index,
    std::string_view root,
    std::string_view container,
    std::string_view field,
    std::string_view message,
    IssueList& issues) {
    const std::size_t count = next_index.size();
    std::vector<std::uint8_t> reported(count, 0);
    std::vector<std::uint8_t> on_chain(count, 0);
    std::vector<std::size_t> chain;
    chain.reserve(count);

    for (std::size_t start = 0; start < count; ++start) {
        std::fill(on_chain.begin(), on_chain.end(), std::uint8_t{0});
        chain.clear();

        std::size_t current = start;
        on_chain[current] = 1;
        chain.push_back(current);

        std::size_t cycle_begin = count;
        for (;;) {
            const std::size_t next = next_index[current];
            if (next >= count) {
                break;
            }
            if (on_chain[next] != 0) {
                for (std::size_t position = 0; position < chain.size(); ++position) {
                    if (chain[position] == next) {
                        cycle_begin = position;
                        break;
                    }
                }
                break;
            }
            on_chain[next] = 1;
            chain.push_back(next);
            current = next;
        }

        if (cycle_begin >= count) {
            continue;
        }

        std::size_t smallest = chain[cycle_begin];
        for (std::size_t position = cycle_begin + 1; position < chain.size(); ++position) {
            smallest = std::min(smallest, chain[position]);
        }
        if (reported[smallest] != 0) {
            continue;
        }
        reported[smallest] = 1;

        std::string issue_path = index_path(root, container, smallest);
        if (!field.empty()) {
            issue_path = join_path(issue_path, field);
        }
        add_issue(issues, issue_path, std::string{message});
    }
}

void validate_comp_impl(const CompState& comp, std::string_view path, IssueList& issues) {
    if (!is_valid_entity_id(comp.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }
    if (comp.width <= 0) {
        add_issue(issues, join_path(path, "width"), "width must be positive");
    }
    if (comp.height <= 0) {
        add_issue(issues, join_path(path, "height"), "height must be positive");
    }
    if (!std::isfinite(comp.pixel_aspect_ratio) || comp.pixel_aspect_ratio <= 0.0) {
        add_issue(
            issues,
            join_path(path, "pixel_aspect_ratio"),
            "pixel aspect ratio must be finite and positive");
    }
    if (!comp.frame_rate.is_valid()) {
        add_issue(issues, join_path(path, "frame_rate"), "frame rate must be a positive rational");
    }
    if (comp.duration < 0) {
        add_issue(issues, join_path(path, "duration"), "duration must not be negative");
    }
    if (!is_finite_value(comp.background_color)) {
        add_issue(
            issues,
            join_path(path, "background_color"),
            "vector components must be finite");
    }
    if (comp.work_area_start < 0) {
        add_issue(issues, join_path(path, "work_area_start"), "work area start must not be negative");
    }
    if (comp.work_area_end < comp.work_area_start) {
        add_issue(
            issues,
            join_path(path, "work_area_end"),
            "work area end must not precede its start");
    }
    if (comp.work_area_end > comp.duration) {
        add_issue(
            issues,
            join_path(path, "work_area_end"),
            "work area end must not exceed the comp duration");
    }

    for (std::size_t index = 0; index < comp.layers.size(); ++index) {
        validate_layer_impl(comp.layers[index], index_path(path, "layers", index), issues);
    }

    const std::size_t layer_count = comp.layers.size();

    std::vector<ScopedId> entries;
    for (std::size_t index = 0; index < layer_count; ++index) {
        collect_layer_ids(comp.layers[index], index_path(path, "layers", index), index, entries);
    }
    entries.push_back(ScopedId{comp.id, std::string{path}, layer_count});
    check_duplicate_ids(entries, true, issues);

    std::unordered_map<EntityId, std::size_t> index_by_id;
    for (std::size_t index = 0; index < layer_count; ++index) {
        const EntityId id = comp.layers[index].id;
        if (is_valid_entity_id(id)) {
            index_by_id.emplace(id, index);
        }
    }

    std::vector<std::size_t> parent_next(layer_count, layer_count);
    std::vector<std::size_t> matte_next(layer_count, layer_count);
    for (std::size_t index = 0; index < layer_count; ++index) {
        const LayerState& layer = comp.layers[index];
        const std::string layer_path = index_path(path, "layers", index);

        if (is_valid_entity_id(layer.parent_id)) {
            const auto target = index_by_id.find(layer.parent_id);
            if (target == index_by_id.end()) {
                add_issue(issues, join_path(layer_path, "parent_id"), "parent layer not found in comp");
            } else {
                parent_next[index] = target->second;
            }
        }

        if (is_valid_entity_id(layer.track_matte_layer_id)) {
            const auto target = index_by_id.find(layer.track_matte_layer_id);
            if (target == index_by_id.end()) {
                add_issue(
                    issues,
                    join_path(layer_path, "track_matte_layer_id"),
                    "track matte layer not found in comp");
            } else {
                matte_next[index] = target->second;
            }
        }
    }

    check_reference_cycles(
        parent_next,
        path,
        "layers",
        "parent_id",
        "parent cycle detected",
        issues);
    check_reference_cycles(
        matte_next,
        path,
        "layers",
        "track_matte_layer_id",
        "track matte cycle detected",
        issues);
}

void validate_asset_impl(const Asset& asset, std::string_view path, IssueList& issues) {
    if (!is_valid_entity_id(asset.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }
    if (!is_known(asset.kind)) {
        add_issue(issues, join_path(path, "kind"), "unknown asset kind");
    }
    if (asset.width < 0) {
        add_issue(issues, join_path(path, "width"), "width must not be negative");
    }
    if (asset.height < 0) {
        add_issue(issues, join_path(path, "height"), "height must not be negative");
    }
    if (!asset.frame_rate.is_valid()) {
        add_issue(issues, join_path(path, "frame_rate"), "frame rate must be a positive rational");
    }
    if (asset.duration < 0) {
        add_issue(issues, join_path(path, "duration"), "duration must not be negative");
    }
    if (!is_finite_value(asset.color)) {
        add_issue(issues, join_path(path, "color"), "vector components must be finite");
    }
}

void validate_source_references(
    const ProjectState& project,
    std::string_view path,
    IssueList& issues) {
    std::unordered_map<EntityId, std::size_t> asset_by_id;
    for (std::size_t index = 0; index < project.assets.size(); ++index) {
        const EntityId id = project.assets[index].id;
        if (is_valid_entity_id(id)) {
            asset_by_id.emplace(id, index);
        }
    }

    std::unordered_map<EntityId, std::size_t> comp_by_id;
    for (std::size_t index = 0; index < project.comps.size(); ++index) {
        const EntityId id = project.comps[index].id;
        if (is_valid_entity_id(id)) {
            comp_by_id.emplace(id, index);
        }
    }

    for (std::size_t comp_index = 0; comp_index < project.comps.size(); ++comp_index) {
        const CompState& comp = project.comps[comp_index];
        const std::string comp_path = index_path(path, "comps", comp_index);

        for (std::size_t layer_index = 0; layer_index < comp.layers.size(); ++layer_index) {
            const LayerState& layer = comp.layers[layer_index];
            const std::string layer_path = index_path(comp_path, "layers", layer_index);
            const std::string source_path = join_path(layer_path, "source_id");

            switch (layer.kind) {
            case LayerKind::Footage: {
                if (!is_valid_entity_id(layer.source_id)) {
                    add_issue(issues, source_path, "footage layer requires a footage asset source");
                    break;
                }
                const auto asset = asset_by_id.find(layer.source_id);
                if (asset == asset_by_id.end()) {
                    add_issue(issues, source_path, "source asset not found");
                } else if (project.assets[asset->second].kind != AssetKind::Footage) {
                    add_issue(issues, source_path, "footage layer must reference a footage asset");
                }
                break;
            }
            case LayerKind::Solid: {
                if (!is_valid_entity_id(layer.source_id)) {
                    add_issue(issues, source_path, "solid layer requires a solid asset source");
                    break;
                }
                const auto asset = asset_by_id.find(layer.source_id);
                if (asset == asset_by_id.end()) {
                    add_issue(issues, source_path, "source asset not found");
                } else if (project.assets[asset->second].kind != AssetKind::Solid) {
                    add_issue(issues, source_path, "solid layer must reference a solid asset");
                }
                break;
            }
            case LayerKind::Precomp: {
                if (!is_valid_entity_id(layer.source_id)) {
                    add_issue(issues, source_path, "precomp layer requires a comp source");
                    break;
                }
                if (comp_by_id.find(layer.source_id) == comp_by_id.end()) {
                    add_issue(issues, source_path, "precomp source comp not found");
                }
                break;
            }
            case LayerKind::Adjustment:
            case LayerKind::Null:
            case LayerKind::Text:
            case LayerKind::Shape:
            case LayerKind::Camera3D:
            case LayerKind::Light3D:
            case LayerKind::Mesh3D:
            case LayerKind::ParticleSystem3D:
                if (is_valid_entity_id(layer.source_id)) {
                    add_issue(issues, source_path, "layer kind does not accept a source");
                }
                break;
            }
        }
    }
}

void validate_precomp_cycles(const ProjectState& project, std::string_view path, IssueList& issues) {
    std::unordered_map<EntityId, std::size_t> comp_by_id;
    for (std::size_t index = 0; index < project.comps.size(); ++index) {
        const EntityId id = project.comps[index].id;
        if (is_valid_entity_id(id)) {
            comp_by_id.emplace(id, index);
        }
    }

    const std::size_t count = project.comps.size();
    std::vector<std::vector<std::size_t>> edges(count);
    for (std::size_t index = 0; index < count; ++index) {
        for (const LayerState& layer : project.comps[index].layers) {
            if (layer.kind != LayerKind::Precomp) {
                continue;
            }
            const auto target = comp_by_id.find(layer.source_id);
            if (target != comp_by_id.end()) {
                edges[index].push_back(target->second);
            }
        }
    }

    std::vector<std::uint8_t> state(count, 0);
    std::vector<std::uint8_t> reported(count, 0);
    std::function<void(std::size_t)> visit = [&](std::size_t node) {
        state[node] = 1;
        for (const std::size_t target : edges[node]) {
            if (state[target] == 1) {
                if (reported[node] == 0) {
                    reported[node] = 1;
                    add_issue(issues, index_path(path, "comps", node), "precomp cycle detected");
                }
            } else if (state[target] == 0) {
                visit(target);
            }
        }
        state[node] = 2;
    };

    for (std::size_t index = 0; index < count; ++index) {
        if (state[index] == 0) {
            visit(index);
        }
    }
}

void validate_project_impl(const ProjectState& project, std::string_view path, IssueList& issues) {
    if (project.schema_version != ProjectState::kSchemaVersion) {
        add_issue(
            issues,
            join_path(path, "schema_version"),
            "unsupported schema version (expected " + std::to_string(ProjectState::kSchemaVersion) + ")");
    }
    if (!is_valid_entity_id(project.id)) {
        add_issue(issues, join_path(path, "id"), "entity id must be nonzero");
    }

    for (std::size_t index = 0; index < project.assets.size(); ++index) {
        validate_asset_impl(project.assets[index], index_path(path, "assets", index), issues);
    }
    for (std::size_t index = 0; index < project.comps.size(); ++index) {
        validate_comp_impl(project.comps[index], index_path(path, "comps", index), issues);
    }

    std::vector<ScopedId> entries;
    entries.push_back(ScopedId{project.id, join_path(path, "id"), 0});
    for (std::size_t index = 0; index < project.assets.size(); ++index) {
        entries.push_back(ScopedId{project.assets[index].id, index_path(path, "assets", index), index + 1});
    }
    for (std::size_t comp_index = 0; comp_index < project.comps.size(); ++comp_index) {
        const CompState& comp = project.comps[comp_index];
        const std::string comp_path = index_path(path, "comps", comp_index);
        const std::size_t container = project.assets.size() + comp_index + 1;
        entries.push_back(ScopedId{comp.id, comp_path, container});
        for (std::size_t layer_index = 0; layer_index < comp.layers.size(); ++layer_index) {
            collect_layer_ids(
                comp.layers[layer_index],
                index_path(comp_path, "layers", layer_index),
                container,
                entries);
        }
    }
    check_duplicate_ids(entries, true, issues);

    validate_source_references(project, path, issues);
    validate_precomp_cycles(project, path, issues);
}

} // namespace

std::vector<ValidationIssue> validate(const RationalFps& fps, std::string_view path) {
    IssueList issues;
    if (!fps.is_valid()) {
        add_issue(issues, path, "frame rate must be a positive rational");
    }
    return issues;
}

std::vector<ValidationIssue> validate(const CurveLUT& curve, std::string_view path) {
    IssueList issues;
    validate_curve_impl(curve, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const PropValue& value, std::string_view path) {
    IssueList issues;
    validate_prop_value_impl(value, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const Keyframe& keyframe, std::string_view path) {
    IssueList issues;
    validate_keyframe_impl(keyframe, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const AnimatedProperty& property, std::string_view path) {
    IssueList issues;
    validate_animated_property_impl(property, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const MaskPath& mask, std::string_view path) {
    IssueList issues;
    validate_mask_impl(mask, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const EffectInstance& effect, std::string_view path) {
    IssueList issues;
    validate_effect_impl(effect, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const Modifier3D& modifier, std::string_view path) {
    IssueList issues;
    validate_modifier_impl(modifier, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const LayerState& layer, std::string_view path) {
    IssueList issues;
    validate_layer_impl(layer, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const CompState& comp, std::string_view path) {
    IssueList issues;
    validate_comp_impl(comp, path, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const ProjectState& project, std::string_view path) {
    IssueList issues;
    validate_project_impl(project, path, issues);
    return issues;
}

bool is_valid(const ProjectState& project) {
    return validate(project).empty();
}

} // namespace lunar
