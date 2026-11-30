#include "lunar/io_aep/translator.hpp"

#include "lunar/io_aep/effect_map.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace lunar::io_aep {
namespace {

[[nodiscard]] EffectInstance remap_effect_ids(const EffectInstance& source) {
    EffectInstance result = source;
    result.id = next_entity_id();
    for (auto& parameter : result.parameters) {
        parameter.id = next_entity_id();
    }
    return result;
}

[[nodiscard]] LayerState* find_layer(ProjectState& project, EntityId layer_id) {
    for (auto& comp : project.comps) {
        for (auto& layer : comp.layers) {
            if (layer.id == layer_id) {
                return &layer;
            }
        }
    }
    return nullptr;
}

} // namespace

ImportReport translate_effects(
    ProjectState& project,
    EntityId layer_id,
    std::span<const EffectInstance> effects,
    EffectTranslationOptions options) {
    LayerState* layer = find_layer(project, layer_id);
    if (layer == nullptr) {
        throw std::invalid_argument("effect translation: target layer not found");
    }

    return translate_effects(*layer, effects, options);
}

ImportReport translate_effects(
    LayerState& layer,
    std::span<const EffectInstance> effects,
    EffectTranslationOptions options) {
    ImportReport report;
    report.entries.reserve(effects.size());
    for (const auto& source : effects) {
        const EffectMapping* mapping = find_effect_mapping(source.match_name);
        EffectInstance translated = remap_effect_ids(source);
        ImportReportEntry report_entry;
        report_entry.ae_match_name = source.match_name;

        if (mapping != nullptr) {
            translated.match_name = std::string(mapping->native_node_id);
            translated.name = std::string(mapping->display_name);
            report_entry.native_node_id = std::string(mapping->native_node_id);
            report_entry.message = "mapped to " + report_entry.native_node_id;
            switch (mapping->route) {
            case EffectRoute::Native:
                report_entry.status = ImportStatus::TranslatedNative;
                break;
            case EffectRoute::Ml:
                report_entry.status = ImportStatus::RoutedMl;
                break;
            case EffectRoute::Scene3D:
                report_entry.status = ImportStatus::RoutedScene3D;
                break;
            }
            layer.effects.push_back(std::move(translated));
        } else {
            report_entry.status = ImportStatus::Unsupported;
            if (options.preserve_unsupported) {
                report_entry.message = "no V1 mapping; preserved for plugin worker";
                layer.effects.push_back(std::move(translated));
            } else {
                report_entry.message = "no V1 mapping; skipped";
            }
        }
        report.entries.push_back(std::move(report_entry));
    }
    return report;
}

} // namespace lunar::io_aep
