#pragma once

#include <span>

#include "lunar/core/project.hpp"
#include "lunar/core/scene.hpp"
#include "lunar/io_aep/import_report.hpp"

namespace lunar::io_aep {

struct EffectTranslationOptions {
    bool preserve_unsupported{true};
};

/// Maps raw AE effects into an existing layer, assigning fresh core entity IDs
/// to copied effects and parameters. Unknown effects are preserved or skipped
/// according to options and always recorded in the returned report.
[[nodiscard]] ImportReport translate_effects(
    ProjectState& project,
    EntityId layer_id,
    std::span<const EffectInstance> effects,
    EffectTranslationOptions options = {});

[[nodiscard]] ImportReport translate_effects(
    LayerState& layer,
    std::span<const EffectInstance> effects,
    EffectTranslationOptions options = {});

} // namespace lunar::io_aep
