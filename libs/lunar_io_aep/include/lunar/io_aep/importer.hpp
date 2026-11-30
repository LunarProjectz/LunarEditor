#pragma once

#include <string>
#include <string_view>

#include "lunar/core/project.hpp"
#include "lunar/io_aep/aep_ast.hpp"
#include "lunar/io_aep/translator.hpp"

namespace lunar::io_aep {

struct AepImportOptions {
    std::string project_name;
    EffectTranslationOptions effect_options;
};

struct AepImportResult {
    ProjectState project;
    ImportReport report;
};

/// Converts the format-neutral AST into a valid minimal Lunar project. Explicit
/// XML metadata and discoverable effect match names are imported; undecoded AE
/// binary semantics are recorded as report warnings rather than fabricated.
[[nodiscard]] AepImportResult import_aep_document(
    const AepDocument& document,
    std::string_view source_name,
    AepImportOptions options = {});

} // namespace lunar::io_aep
