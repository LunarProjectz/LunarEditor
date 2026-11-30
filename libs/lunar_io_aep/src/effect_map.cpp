#include "lunar/io_aep/effect_map.hpp"

#include <string_view>

namespace lunar::io_aep {

const EffectMapping* find_effect_mapping(std::string_view ae_match_name) noexcept {
    for (const auto& mapping : kEffectMappings) {
        if (mapping.ae_match_name == ae_match_name) {
            return &mapping;
        }
    }
    return nullptr;
}

std::string_view effect_route_name(EffectRoute route) noexcept {
    switch (route) {
    case EffectRoute::Native:
        return "native";
    case EffectRoute::Ml:
        return "ml";
    case EffectRoute::Scene3D:
        return "scene3d";
    }
    return "unknown";
}

} // namespace lunar::io_aep
