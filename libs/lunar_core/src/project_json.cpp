#include "lunar/core/project_json.hpp"

#include "lunar/core/validate.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace lunar {
namespace {

using Json = ProjectJson;

[[noreturn]] void fail(std::string_view path, const std::string& message) {
    throw std::invalid_argument(std::string(path) + ": " + message);
}

[[nodiscard]] std::string child_path(std::string_view parent, std::string_view field) {
    std::string result(parent);
    if (!result.empty()) {
        result.push_back('.');
    }
    result.append(field);
    return result;
}

void require_object(const nlohmann::json& value, std::string_view path) {
    if (!value.is_object()) {
        fail(path, "expected object");
    }
}

[[nodiscard]] const nlohmann::json& field(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    require_object(object, path);
    const auto found = object.find(name);
    if (found == object.end()) {
        fail(child_path(path, name), "missing required field");
    }
    return *found;
}

[[nodiscard]] std::string read_string(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    if (!value.is_string()) {
        fail(child_path(path, name), "expected string");
    }
    return value.get<std::string>();
}

[[nodiscard]] bool read_bool(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    if (!value.is_boolean()) {
        fail(child_path(path, name), "expected boolean");
    }
    return value.get<bool>();
}

[[nodiscard]] std::int64_t read_signed(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    if (value.is_number_unsigned()) {
        const auto unsigned_value = value.get<std::uint64_t>();
        if (unsigned_value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            fail(value_path, "integer exceeds int64 range");
        }
        return static_cast<std::int64_t>(unsigned_value);
    }
    if (value.is_number_integer()) {
        return value.get<std::int64_t>();
    }
    fail(value_path, "expected integer");
}

[[nodiscard]] std::uint64_t read_unsigned(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    if (value.is_number_unsigned()) {
        return value.get<std::uint64_t>();
    }
    if (value.is_number_integer()) {
        const auto signed_value = value.get<std::int64_t>();
        if (signed_value < 0) {
            fail(value_path, "expected unsigned integer");
        }
        return static_cast<std::uint64_t>(signed_value);
    }
    fail(value_path, "expected unsigned integer");
}

[[nodiscard]] std::int32_t read_i32(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto value = read_signed(object, name, path);
    if (value < std::numeric_limits<std::int32_t>::min()
        || value > std::numeric_limits<std::int32_t>::max()) {
        fail(child_path(path, name), "integer exceeds int32 range");
    }
    return static_cast<std::int32_t>(value);
}

[[nodiscard]] double read_double(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    if (!value.is_number()) {
        fail(child_path(path, name), "expected number");
    }
    return value.get<double>();
}

[[nodiscard]] const nlohmann::json& read_array(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    if (!value.is_array()) {
        fail(child_path(path, name), "expected array");
    }
    return value;
}

[[nodiscard]] double read_array_number(
    const nlohmann::json& array,
    std::size_t index,
    std::string_view path) {
    if (!array[index].is_number()) {
        fail(child_path(path, std::to_string(index)), "expected number");
    }
    return array[index].get<double>();
}

template <typename Enum, std::size_t N>
[[nodiscard]] Json enum_to_json(
    Enum value,
    const std::array<std::string_view, N>& names,
    std::string_view path) {
    const auto index = static_cast<std::size_t>(value);
    if (index >= names.size()) {
        fail(path, "unknown enum value");
    }
    return Json(std::string(names[index]));
}

template <typename Enum, std::size_t N>
[[nodiscard]] Enum enum_from_json(
    const nlohmann::json& object,
    std::string_view name,
    const std::array<std::string_view, N>& names,
    std::string_view path) {
    const auto text = read_string(object, name, path);
    for (std::size_t index = 0; index < names.size(); ++index) {
        if (text == names[index]) {
            return static_cast<Enum>(index);
        }
    }
    fail(child_path(path, name), "unknown enum string '" + text + "'");
}

constexpr std::array<std::string_view, 11> kLayerKinds{
    "footage", "solid", "adjustment", "null", "text", "shape", "precomp",
    "camera_3d", "light_3d", "mesh_3d", "particle_system_3d",
};
constexpr std::array<std::string_view, 2> kLayerQualities{"best", "draft"};
constexpr std::array<std::string_view, 15> kBlendModes{
    "normal", "add", "multiply", "screen", "overlay", "soft_light", "hard_light",
    "difference", "exclusion", "color_dodge", "linear_dodge", "darken", "lighten",
    "silhouette_alpha", "stencil_alpha",
};
constexpr std::array<std::string_view, 5> kTrackMatteModes{
    "none", "alpha", "alpha_inverted", "luma", "luma_inverted",
};
constexpr std::array<std::string_view, 3> kAssetKinds{"footage", "solid", "audio"};
constexpr std::array<std::string_view, 3> kInterpModes{"linear", "bezier", "hold"};

[[nodiscard]] Json vec2_to_json(const glm::dvec2& value) {
    return Json::array({value.x, value.y});
}

[[nodiscard]] Json vec3_to_json(const glm::dvec3& value) {
    return Json::array({value.x, value.y, value.z});
}

[[nodiscard]] Json vec4_to_json(const glm::dvec4& value) {
    return Json::array({value.x, value.y, value.z, value.w});
}

[[nodiscard]] glm::dvec2 vec2_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& array = read_array(object, name, path);
    if (array.size() != 2) {
        fail(child_path(path, name), "expected 2 components");
    }
    return glm::dvec2{
        read_array_number(array, 0, child_path(path, name)),
        read_array_number(array, 1, child_path(path, name)),
    };
}

[[nodiscard]] glm::dvec3 vec3_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& array = read_array(object, name, path);
    if (array.size() != 3) {
        fail(child_path(path, name), "expected 3 components");
    }
    return glm::dvec3{
        read_array_number(array, 0, child_path(path, name)),
        read_array_number(array, 1, child_path(path, name)),
        read_array_number(array, 2, child_path(path, name)),
    };
}

[[nodiscard]] glm::dvec4 vec4_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& array = read_array(object, name, path);
    if (array.size() != 4) {
        fail(child_path(path, name), "expected 4 components");
    }
    return glm::dvec4{
        read_array_number(array, 0, child_path(path, name)),
        read_array_number(array, 1, child_path(path, name)),
        read_array_number(array, 2, child_path(path, name)),
        read_array_number(array, 3, child_path(path, name)),
    };
}

[[nodiscard]] Json rational_to_json(const RationalFps& value) {
    return Json{{"numerator", value.numerator}, {"denominator", value.denominator}};
}

[[nodiscard]] RationalFps rational_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    require_object(value, child_path(path, name));
    const auto numerator = read_unsigned(value, "numerator", child_path(path, name));
    const auto denominator = read_unsigned(value, "denominator", child_path(path, name));
    if (numerator > std::numeric_limits<std::uint32_t>::max()
        || denominator > std::numeric_limits<std::uint32_t>::max()) {
        fail(child_path(path, name), "rational component exceeds uint32 range");
    }
    return RationalFps{
        static_cast<std::uint32_t>(numerator),
        static_cast<std::uint32_t>(denominator),
    };
}

[[nodiscard]] Json tangent_to_json(const Tangent& value) {
    return Json{{"influence", value.influence}, {"speed", value.speed}};
}

[[nodiscard]] Tangent tangent_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    require_object(value, child_path(path, name));
    return Tangent{
        read_double(value, "influence", child_path(path, name)),
        read_double(value, "speed", child_path(path, name)),
    };
}

[[nodiscard]] Json curve_to_json(const CurveLUT& value) {
    Json samples = Json::array();
    samples.get_ref<Json::array_t&>().reserve(value.samples.size());
    for (const float sample : value.samples) {
        samples.push_back(sample);
    }
    return samples;
}

[[nodiscard]] CurveLUT curve_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& array = read_array(object, name, path);
    if (array.size() != CurveLUT::kSampleCount) {
        fail(child_path(path, name), "curve must contain 256 samples");
    }
    CurveLUT result;
    for (std::size_t index = 0; index < array.size(); ++index) {
        if (!array[index].is_number()) {
            fail(child_path(path, name), "curve samples must be numbers");
        }
        result.samples[index] = array[index].get<float>();
    }
    return result;
}

[[nodiscard]] Json prop_value_to_json(const PropValue& value) {
    Json result;
    std::visit(
        [&](const auto& alternative) {
            using Alternative = std::decay_t<decltype(alternative)>;
            if constexpr (std::is_same_v<Alternative, double>) {
                result = Json{{"type", "number"}, {"value", alternative}};
            } else if constexpr (std::is_same_v<Alternative, glm::dvec2>) {
                result = Json{{"type", "vec2"}, {"value", vec2_to_json(alternative)}};
            } else if constexpr (std::is_same_v<Alternative, glm::dvec3>) {
                result = Json{{"type", "vec3"}, {"value", vec3_to_json(alternative)}};
            } else if constexpr (std::is_same_v<Alternative, glm::dvec4>) {
                result = Json{{"type", "vec4"}, {"value", vec4_to_json(alternative)}};
            } else if constexpr (std::is_same_v<Alternative, bool>) {
                result = Json{{"type", "bool"}, {"value", alternative}};
            } else if constexpr (std::is_same_v<Alternative, std::string>) {
                result = Json{{"type", "text"}, {"value", alternative}};
            } else if constexpr (std::is_same_v<Alternative, CurveLUT>) {
                result = Json{{"type", "curve"}, {"value", curve_to_json(alternative)}};
            }
        },
        value);
    return result;
}

[[nodiscard]] PropValue prop_value_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    const auto type = read_string(value, "type", value_path);
    const auto& payload = field(value, "value", value_path);

    if (type == "number") {
        if (!payload.is_number()) {
            fail(value_path, "number payload must be numeric");
        }
        return make_number(payload.get<double>());
    }
    if (type == "vec2") {
        return make_vec2(vec2_from_json(value, "value", value_path));
    }
    if (type == "vec3") {
        return make_vec3(vec3_from_json(value, "value", value_path));
    }
    if (type == "vec4") {
        return make_vec4(vec4_from_json(value, "value", value_path));
    }
    if (type == "bool") {
        if (!payload.is_boolean()) {
            fail(value_path, "bool payload must be boolean");
        }
        return make_bool(payload.get<bool>());
    }
    if (type == "text") {
        if (!payload.is_string()) {
            fail(value_path, "text payload must be a string");
        }
        return make_text(payload.get<std::string>());
    }
    if (type == "curve") {
        return make_curve(curve_from_json(value, "value", value_path));
    }
    fail(value_path, "unknown property value type '" + type + "'");
}

[[nodiscard]] Json keyframe_to_json(const Keyframe& value) {
    return Json{
        {"time", value.time},
        {"value", prop_value_to_json(value.value)},
        {"in_interp", enum_to_json(value.in_interp, kInterpModes, "keyframe.in_interp")},
        {"out_interp", enum_to_json(value.out_interp, kInterpModes, "keyframe.out_interp")},
        {"in_tangent", tangent_to_json(value.in_tangent)},
        {"out_tangent", tangent_to_json(value.out_tangent)},
        {"spatial_in", vec3_to_json(value.spatial_in)},
        {"spatial_out", vec3_to_json(value.spatial_out)},
        {"roving", value.roving},
    };
}

[[nodiscard]] Keyframe keyframe_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    Keyframe result;
    result.time = read_signed(value, "time", value_path);
    result.value = prop_value_from_json(value, "value", value_path);
    result.in_interp = enum_from_json<InterpMode>(value, "in_interp", kInterpModes, value_path);
    result.out_interp = enum_from_json<InterpMode>(value, "out_interp", kInterpModes, value_path);
    result.in_tangent = tangent_from_json(value, "in_tangent", value_path);
    result.out_tangent = tangent_from_json(value, "out_tangent", value_path);
    result.spatial_in = vec3_from_json(value, "spatial_in", value_path);
    result.spatial_out = vec3_from_json(value, "spatial_out", value_path);
    result.roving = read_bool(value, "roving", value_path);
    return result;
}

template <typename T, typename Serializer>
[[nodiscard]] Json vector_to_json(const std::vector<T>& values, Serializer serializer) {
    Json result = Json::array();
    result.get_ref<Json::array_t&>().reserve(values.size());
    for (const auto& value : values) {
        result.push_back(serializer(value));
    }
    return result;
}

template <typename T, typename Parser>
[[nodiscard]] std::vector<T> vector_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path,
    Parser parser) {
    const auto& array = read_array(object, name, path);
    std::vector<T> result;
    result.reserve(array.size());
    for (std::size_t index = 0; index < array.size(); ++index) {
        Json item_object;
        item_object["item"] = array[index];
        const auto item_path = child_path(child_path(path, name), std::to_string(index));
        result.push_back(parser(item_object, "item", item_path));
    }
    return result;
}

[[nodiscard]] Json animated_property_to_json(const AnimatedProperty& value) {
    return Json{
        {"id", value.id},
        {"match_name", value.match_name},
        {"base_value", prop_value_to_json(value.base_value)},
        {"keyframes", vector_to_json(value.keyframes, keyframe_to_json)},
        {"expression_js", value.expression_js},
        {"expression_enabled", value.expression_enabled},
    };
}

[[nodiscard]] AnimatedProperty animated_property_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    AnimatedProperty result;
    result.id = read_unsigned(value, "id", value_path);
    result.match_name = read_string(value, "match_name", value_path);
    result.base_value = prop_value_from_json(value, "base_value", value_path);
    result.keyframes = vector_from_json<Keyframe>(
        value,
        "keyframes",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return keyframe_from_json(item, "item", item_path);
        });
    result.expression_js = read_string(value, "expression_js", value_path);
    result.expression_enabled = read_bool(value, "expression_enabled", value_path);
    return result;
}

[[nodiscard]] Json mask_vertex_to_json(const MaskVertex& value) {
    return Json{
        {"position", vec2_to_json(value.position)},
        {"in_tangent", vec2_to_json(value.in_tangent)},
        {"out_tangent", vec2_to_json(value.out_tangent)},
        {"corner", value.corner},
    };
}

[[nodiscard]] MaskVertex mask_vertex_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    return MaskVertex{
        vec2_from_json(value, "position", value_path),
        vec2_from_json(value, "in_tangent", value_path),
        vec2_from_json(value, "out_tangent", value_path),
        read_bool(value, "corner", value_path),
    };
}

[[nodiscard]] Json mask_shape_to_json(const MaskShapeKeyframe& value) {
    return Json{
        {"time", value.time},
        {"vertices", vector_to_json(value.vertices, mask_vertex_to_json)},
        {"closed", value.closed},
    };
}

[[nodiscard]] MaskShapeKeyframe mask_shape_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    MaskShapeKeyframe result;
    result.time = read_signed(value, "time", value_path);
    result.vertices = vector_from_json<MaskVertex>(
        value,
        "vertices",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return mask_vertex_from_json(item, "item", item_path);
        });
    result.closed = read_bool(value, "closed", value_path);
    return result;
}

[[nodiscard]] Json mask_to_json(const MaskPath& value) {
    return Json{
        {"id", value.id},
        {"name", value.name},
        {"inverted", value.inverted},
        {"vertices", vector_to_json(value.vertices, mask_vertex_to_json)},
        {"shape_keyframes", vector_to_json(value.shape_keyframes, mask_shape_to_json)},
        {"feather", animated_property_to_json(value.feather)},
        {"expansion", animated_property_to_json(value.expansion)},
        {"opacity", animated_property_to_json(value.opacity)},
    };
}

[[nodiscard]] MaskPath mask_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    MaskPath result;
    result.id = read_unsigned(value, "id", value_path);
    result.name = read_string(value, "name", value_path);
    result.inverted = read_bool(value, "inverted", value_path);
    result.vertices = vector_from_json<MaskVertex>(
        value,
        "vertices",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return mask_vertex_from_json(item, "item", item_path);
        });
    result.shape_keyframes = vector_from_json<MaskShapeKeyframe>(
        value,
        "shape_keyframes",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return mask_shape_from_json(item, "item", item_path);
        });
    result.feather = animated_property_from_json(value, "feather", value_path);
    result.expansion = animated_property_from_json(value, "expansion", value_path);
    result.opacity = animated_property_from_json(value, "opacity", value_path);
    return result;
}

[[nodiscard]] Json effect_to_json(const EffectInstance& value) {
    return Json{
        {"id", value.id},
        {"match_name", value.match_name},
        {"name", value.name},
        {"enabled", value.enabled},
        {"parameters", vector_to_json(value.parameters, animated_property_to_json)},
    };
}

[[nodiscard]] EffectInstance effect_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    EffectInstance result;
    result.id = read_unsigned(value, "id", value_path);
    result.match_name = read_string(value, "match_name", value_path);
    result.name = read_string(value, "name", value_path);
    result.enabled = read_bool(value, "enabled", value_path);
    result.parameters = vector_from_json<AnimatedProperty>(
        value,
        "parameters",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return animated_property_from_json(item, "item", item_path);
        });
    return result;
}

[[nodiscard]] Json modifier_to_json(const Modifier3D& value) {
    return Json{
        {"id", value.id},
        {"match_name", value.match_name},
        {"name", value.name},
        {"enabled", value.enabled},
        {"parameters", vector_to_json(value.parameters, animated_property_to_json)},
    };
}

[[nodiscard]] Modifier3D modifier_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    Modifier3D result;
    result.id = read_unsigned(value, "id", value_path);
    result.match_name = read_string(value, "match_name", value_path);
    result.name = read_string(value, "name", value_path);
    result.enabled = read_bool(value, "enabled", value_path);
    result.parameters = vector_from_json<AnimatedProperty>(
        value,
        "parameters",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return animated_property_from_json(item, "item", item_path);
        });
    return result;
}

[[nodiscard]] Json transform_to_json(const LayerTransform& value) {
    return Json{
        {"anchor_point", animated_property_to_json(value.anchor_point)},
        {"position", animated_property_to_json(value.position)},
        {"scale", animated_property_to_json(value.scale)},
        {"orientation", animated_property_to_json(value.orientation)},
        {"rotation_x", animated_property_to_json(value.rotation_x)},
        {"rotation_y", animated_property_to_json(value.rotation_y)},
        {"rotation_z", animated_property_to_json(value.rotation_z)},
        {"auto_orient", value.auto_orient},
    };
}

[[nodiscard]] LayerTransform transform_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    LayerTransform result;
    result.anchor_point = animated_property_from_json(value, "anchor_point", value_path);
    result.position = animated_property_from_json(value, "position", value_path);
    result.scale = animated_property_from_json(value, "scale", value_path);
    result.orientation = animated_property_from_json(value, "orientation", value_path);
    result.rotation_x = animated_property_from_json(value, "rotation_x", value_path);
    result.rotation_y = animated_property_from_json(value, "rotation_y", value_path);
    result.rotation_z = animated_property_from_json(value, "rotation_z", value_path);
    result.auto_orient = read_bool(value, "auto_orient", value_path);
    return result;
}

[[nodiscard]] Json layer_to_json(const LayerState& value) {
    return Json{
        {"id", value.id},
        {"name", value.name},
        {"kind", enum_to_json(value.kind, kLayerKinds, "layer.kind")},
        {"source_id", value.source_id},
        {"parent_id", value.parent_id},
        {"track_matte_layer_id", value.track_matte_layer_id},
        {"mode", enum_to_json(value.mode, kTrackMatteModes, "layer.mode")},
        {"blend", enum_to_json(value.blend, kBlendModes, "layer.blend")},
        {"enabled", value.enabled},
        {"effects_enabled", value.effects_enabled},
        {"motion_blur", value.motion_blur},
        {"frame_blend", value.frame_blend},
        {"collapse_transformations", value.collapse_transformations},
        {"three_d", value.three_d},
        {"solo", value.solo},
        {"locked", value.locked},
        {"shy", value.shy},
        {"quality", enum_to_json(value.quality, kLayerQualities, "layer.quality")},
        {"time_stretch", value.time_stretch},
        {"in_point", value.in_point},
        {"out_point", value.out_point},
        {"start_time", value.start_time},
        {"transform", transform_to_json(value.transform)},
        {"opacity", animated_property_to_json(value.opacity)},
        {"masks", vector_to_json(value.masks, mask_to_json)},
        {"effects", vector_to_json(value.effects, effect_to_json)},
        {"modifiers", vector_to_json(value.modifiers, modifier_to_json)},
    };
}

[[nodiscard]] LayerState layer_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    LayerState result;
    result.id = read_unsigned(value, "id", value_path);
    result.name = read_string(value, "name", value_path);
    result.kind = enum_from_json<LayerKind>(value, "kind", kLayerKinds, value_path);
    result.source_id = read_unsigned(value, "source_id", value_path);
    result.parent_id = read_unsigned(value, "parent_id", value_path);
    result.track_matte_layer_id = read_unsigned(value, "track_matte_layer_id", value_path);
    result.mode = enum_from_json<TrackMatteMode>(value, "mode", kTrackMatteModes, value_path);
    result.blend = enum_from_json<BlendMode>(value, "blend", kBlendModes, value_path);
    result.enabled = read_bool(value, "enabled", value_path);
    result.effects_enabled = read_bool(value, "effects_enabled", value_path);
    result.motion_blur = read_bool(value, "motion_blur", value_path);
    result.frame_blend = read_bool(value, "frame_blend", value_path);
    result.collapse_transformations = read_bool(value, "collapse_transformations", value_path);
    result.three_d = read_bool(value, "three_d", value_path);
    result.solo = read_bool(value, "solo", value_path);
    result.locked = read_bool(value, "locked", value_path);
    result.shy = read_bool(value, "shy", value_path);
    if (value.contains("quality")) {
        result.quality = enum_from_json<LayerQuality>(value, "quality", kLayerQualities, value_path);
    }
    result.time_stretch = read_double(value, "time_stretch", value_path);
    result.in_point = read_signed(value, "in_point", value_path);
    result.out_point = read_signed(value, "out_point", value_path);
    result.start_time = read_signed(value, "start_time", value_path);
    result.transform = transform_from_json(value, "transform", value_path);
    result.opacity = animated_property_from_json(value, "opacity", value_path);
    result.masks = vector_from_json<MaskPath>(
        value,
        "masks",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return mask_from_json(item, "item", item_path);
        });
    result.effects = vector_from_json<EffectInstance>(
        value,
        "effects",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return effect_from_json(item, "item", item_path);
        });
    result.modifiers = vector_from_json<Modifier3D>(
        value,
        "modifiers",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return modifier_from_json(item, "item", item_path);
        });
    return result;
}

[[nodiscard]] Json comp_to_json(const CompState& value) {
    return Json{
        {"id", value.id},
        {"name", value.name},
        {"width", value.width},
        {"height", value.height},
        {"pixel_aspect_ratio", value.pixel_aspect_ratio},
        {"frame_rate", rational_to_json(value.frame_rate)},
        {"duration", value.duration},
        {"background_color", vec4_to_json(value.background_color)},
        {"work_area_start", value.work_area_start},
        {"work_area_end", value.work_area_end},
        {"layers", vector_to_json(value.layers, layer_to_json)},
    };
}

[[nodiscard]] CompState comp_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    CompState result;
    result.id = read_unsigned(value, "id", value_path);
    result.name = read_string(value, "name", value_path);
    result.width = read_i32(value, "width", value_path);
    result.height = read_i32(value, "height", value_path);
    result.pixel_aspect_ratio = read_double(value, "pixel_aspect_ratio", value_path);
    result.frame_rate = rational_from_json(value, "frame_rate", value_path);
    result.duration = read_signed(value, "duration", value_path);
    result.background_color = vec4_from_json(value, "background_color", value_path);
    result.work_area_start = read_signed(value, "work_area_start", value_path);
    result.work_area_end = read_signed(value, "work_area_end", value_path);
    result.layers = vector_from_json<LayerState>(
        value,
        "layers",
        value_path,
        [&](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return layer_from_json(item, "item", item_path);
        });
    return result;
}

[[nodiscard]] Json asset_to_json(const Asset& value) {
    return Json{
        {"id", value.id},
        {"name", value.name},
        {"kind", enum_to_json(value.kind, kAssetKinds, "asset.kind")},
        {"source_path", value.source_path},
        {"width", value.width},
        {"height", value.height},
        {"frame_rate", rational_to_json(value.frame_rate)},
        {"duration", value.duration},
        {"color", vec4_to_json(value.color)},
    };
}

[[nodiscard]] Asset asset_from_json(
    const nlohmann::json& object,
    std::string_view name,
    std::string_view path) {
    const auto& value = field(object, name, path);
    const auto value_path = child_path(path, name);
    require_object(value, value_path);
    Asset result;
    result.id = read_unsigned(value, "id", value_path);
    result.name = read_string(value, "name", value_path);
    result.kind = enum_from_json<AssetKind>(value, "kind", kAssetKinds, value_path);
    result.source_path = read_string(value, "source_path", value_path);
    result.width = read_i32(value, "width", value_path);
    result.height = read_i32(value, "height", value_path);
    result.frame_rate = rational_from_json(value, "frame_rate", value_path);
    result.duration = read_signed(value, "duration", value_path);
    result.color = vec4_from_json(value, "color", value_path);
    return result;
}

void ensure_valid_project(const ProjectState& project) {
    const auto issues = validate(project);
    if (!issues.empty()) {
        fail("project", issues.front().path + ": " + issues.front().message);
    }
}

} // namespace

ProjectJson project_to_json(const ProjectState& project) {
    ensure_valid_project(project);
    return ProjectJson{
        {"schema_version", project.schema_version},
        {"id", project.id},
        {"name", project.name},
        {"assets", vector_to_json(project.assets, asset_to_json)},
        {"comps", vector_to_json(project.comps, comp_to_json)},
    };
}

ProjectState project_from_json(const nlohmann::json& json) {
    require_object(json, "project");
    ProjectState project;
    project.schema_version = read_i32(json, "schema_version", "project");
    project.id = read_unsigned(json, "id", "project");
    project.name = read_string(json, "name", "project");
    project.assets = vector_from_json<Asset>(
        json,
        "assets",
        "project",
        [](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return asset_from_json(item, "item", item_path);
        });
    project.comps = vector_from_json<CompState>(
        json,
        "comps",
        "project",
        [](const nlohmann::json& item, std::string_view, std::string_view item_path) {
            return comp_from_json(item, "item", item_path);
        });
    ensure_valid_project(project);
    return project;
}

std::string serialize_project(const ProjectState& project) {
    return project_to_json(project).dump(2) + '\n';
}

ProjectState deserialize_project(std::string_view text) {
    return project_from_json(nlohmann::json::parse(text));
}

} // namespace lunar
