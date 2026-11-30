#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include "lunar/core/entity_id.hpp"
#include "lunar/core/keyframe.hpp"
#include "lunar/core/time.hpp"

namespace lunar {

enum class LayerKind {
    Footage,
    Solid,
    Adjustment,
    Null,
    Text,
    Shape,
    Precomp,
    Camera3D,
    Light3D,
    Mesh3D,
    ParticleSystem3D,
};

enum class BlendMode {
    Normal,
    Add,
    Multiply,
    Screen,
    Overlay,
    SoftLight,
    HardLight,
    Difference,
    Exclusion,
    ColorDodge,
    LinearDodge,
    Darken,
    Lighten,
    SilhouetteAlpha,
    StencilAlpha,
};

enum class TrackMatteMode {
    None,
    Alpha,
    AlphaInverted,
    Luma,
    LumaInverted,
};

enum class AssetKind {
    Footage,
    Solid,
    Audio,
};

/// One point on a mask path, with AE-style in/out tangents.
struct MaskVertex {
    glm::dvec2 position{0.0};
    glm::dvec2 in_tangent{0.0};
    glm::dvec2 out_tangent{0.0};
    bool corner{false};

    [[nodiscard]] friend constexpr bool operator==(const MaskVertex&, const MaskVertex&) = default;
};

/// Animated shape of a mask. Stored strictly ascending by time.
struct MaskShapeKeyframe {
    TimeTicks time{0};
    std::vector<MaskVertex> vertices;
    bool closed{true};

    [[nodiscard]] friend bool operator==(const MaskShapeKeyframe&, const MaskShapeKeyframe&) = default;
};

struct MaskPath {
    EntityId id{next_entity_id()};
    std::string name;
    bool inverted{false};
    std::vector<MaskVertex> vertices;
    std::vector<MaskShapeKeyframe> shape_keyframes;
    AnimatedProperty feather{make_animated_property("lunar.mask.feather", make_number(0.0))};
    AnimatedProperty expansion{make_animated_property("lunar.mask.expansion", make_number(0.0))};
    AnimatedProperty opacity{make_animated_property("lunar.mask.opacity", make_number(100.0))};

    [[nodiscard]] friend bool operator==(const MaskPath&, const MaskPath&) = default;
};

struct EffectInstance {
    EntityId id{next_entity_id()};
    std::string match_name;
    std::string name;
    bool enabled{true};
    std::vector<AnimatedProperty> parameters;

    [[nodiscard]] friend bool operator==(const EffectInstance&, const EffectInstance&) = default;
};

/// Ownership shell for a 3D modifier; evaluation lands in Milestone 7.
struct Modifier3D {
    EntityId id{next_entity_id()};
    std::string match_name;
    std::string name;
    bool enabled{true};
    std::vector<AnimatedProperty> parameters;

    [[nodiscard]] friend bool operator==(const Modifier3D&, const Modifier3D&) = default;
};

struct LayerTransform {
    AnimatedProperty anchor_point{make_animated_property("lunar.transform.anchor_point", make_vec3(glm::dvec3{0.0}))};
    AnimatedProperty position{make_animated_property("lunar.transform.position", make_vec3(glm::dvec3{0.0}))};
    AnimatedProperty scale{make_animated_property("lunar.transform.scale", make_vec3(glm::dvec3{100.0}))};
    AnimatedProperty orientation{make_animated_property("lunar.transform.orientation", make_vec3(glm::dvec3{0.0}))};
    AnimatedProperty rotation_x{make_animated_property("lunar.transform.rotation_x", make_number(0.0))};
    AnimatedProperty rotation_y{make_animated_property("lunar.transform.rotation_y", make_number(0.0))};
    AnimatedProperty rotation_z{make_animated_property("lunar.transform.rotation_z", make_number(0.0))};
    bool auto_orient{false};

    [[nodiscard]] friend bool operator==(const LayerTransform&, const LayerTransform&) = default;
};

enum class LayerQuality { Best, Draft };

struct LayerState {
    EntityId id{next_entity_id()};
    std::string name;
    LayerKind kind{LayerKind::Footage};
    EntityId source_id{kInvalidEntityId};
    EntityId parent_id{kInvalidEntityId};
    EntityId track_matte_layer_id{kInvalidEntityId};
    TrackMatteMode mode{TrackMatteMode::None};
    BlendMode blend{BlendMode::Normal};
    bool enabled{true};
    bool effects_enabled{true};
    bool motion_blur{false};
    bool frame_blend{false};
    bool collapse_transformations{false};
    bool three_d{false};
    bool solo{false};
    bool locked{false};
    bool shy{false};
    LayerQuality quality{LayerQuality::Best};
    double time_stretch{1.0};
    TimeTicks in_point{0};
    TimeTicks out_point{0};
    TimeTicks start_time{0};
    LayerTransform transform{};
    AnimatedProperty opacity{make_animated_property("lunar.layer.opacity", make_number(100.0))};
    std::vector<MaskPath> masks;
    std::vector<EffectInstance> effects;
    std::vector<Modifier3D> modifiers;

    [[nodiscard]] friend bool operator==(const LayerState&, const LayerState&) = default;
};

struct CompState {
    EntityId id{next_entity_id()};
    std::string name;
    std::int32_t width{1920};
    std::int32_t height{1080};
    double pixel_aspect_ratio{1.0};
    RationalFps frame_rate{};
    TimeTicks duration{0};
    glm::dvec4 background_color{0.0, 0.0, 0.0, 1.0};
    TimeTicks work_area_start{0};
    TimeTicks work_area_end{0};
    /// Top-first draw order, matching the AE timeline.
    std::vector<LayerState> layers;

    [[nodiscard]] friend bool operator==(const CompState&, const CompState&) = default;
};

} // namespace lunar
