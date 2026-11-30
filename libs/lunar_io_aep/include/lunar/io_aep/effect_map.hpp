#pragma once

#include <array>
#include <string_view>

namespace lunar::io_aep {

enum class EffectRoute {
    Native,
    Ml,
    Scene3D,
};

struct EffectMapping {
    std::string_view ae_match_name;
    std::string_view native_node_id;
    std::string_view display_name;
    EffectRoute route;
};

inline constexpr std::array<EffectMapping, 28> kEffectMappings{{
    {"ADBE Brightness & Contrast 2", "fx.fused.brightness_contrast", "Brightness & Contrast", EffectRoute::Native},
    {"ADBE CurvesCustom", "fx.fused.curves", "Curves", EffectRoute::Native},
    {"ADBE HUE SATURATION", "fx.fused.hue_sat", "Hue/Saturation", EffectRoute::Native},
    {"ADBE Change Color", "fx.fused.change_color", "Change Color", EffectRoute::Native},
    {"ADBE Fill", "fx.fused.fill", "Fill", EffectRoute::Native},
    {"ADBE Invert", "fx.fused.invert", "Invert", EffectRoute::Native},
    {"S_TriTone", "fx.fused.tritone", "TriTone", EffectRoute::Native},
    {"ADBE Tile", "fx.motion_tile", "Motion Tile", EffectRoute::Native},
    {"PEDG", "fx.deep_glow", "Deep Glow", EffectRoute::Native},
    {"PEDG2", "fx.deep_glow", "Deep Glow", EffectRoute::Native},
    {"ADBE Glo2", "fx.deep_glow", "Deep Glow", EffectRoute::Native},
    {"S_BlurMoCurves", "fx.blur_mocurves", "BlurMoCurves", EffectRoute::Native},
    {"S_EdgeRays", "fx.edge_rays", "Edge Rays", EffectRoute::Native},
    {"ADBE Sharpen", "fx.unsharp_mask", "Unsharp Mask", EffectRoute::Native},
    {"ADBE Unsharp Mask2", "fx.unsharp_mask", "Unsharp Mask", EffectRoute::Native},
    {"ADBE Turbulent Displace", "fx.uv_displace", "Turbulent Displace", EffectRoute::Native},
    {"BCC Ripple Dissolve", "fx.ripple_dissolve", "Ripple Dissolve", EffectRoute::Native},
    {"ADBE Drop Shadow", "fx.drop_shadow", "Drop Shadow", EffectRoute::Native},
    {"S_DropShadow", "fx.drop_shadow", "Drop Shadow", EffectRoute::Native},
    {"ADBE Bevel Alpha", "fx.bevel_alpha", "Bevel Alpha", EffectRoute::Native},
    {"BCC4LED", "fx.stylize_led", "LED", EffectRoute::Native},
    {"S_JpegDamage", "fx.stylize_jpeg", "JPEG Damage", EffectRoute::Native},
    {"S_TextureFolded", "fx.stylize_folded", "Texture Folded", EffectRoute::Native},
    {"S_JitterFrames", "dag.time_jitter", "Time Jitter", EffectRoute::Native},
    {"Twixtor 45 Lite", "ml.optical_flow_retime", "Optical Flow Retime", EffectRoute::Ml},
    {"Smart Motion Blur 3.x", "ml.optical_flow_mblur", "Optical Flow Motion Blur", EffectRoute::Ml},
    {"ADBE Samurai", "ml.ai_roto", "AI Roto", EffectRoute::Ml},
    {"VIDEOCOPILOT 3DArray", "scene3d.replicator_group", "3D Array", EffectRoute::Scene3D},
}};

[[nodiscard]] const EffectMapping* find_effect_mapping(std::string_view ae_match_name) noexcept;
[[nodiscard]] std::string_view effect_route_name(EffectRoute route) noexcept;

} // namespace lunar::io_aep
