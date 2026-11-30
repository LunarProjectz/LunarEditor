#include "lunar/io_aep/importer.hpp"

#include "lunar/core/validate.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lunar::io_aep {
namespace {

[[nodiscard]] std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && (text.front() == '\0' || text.front() == ' ' || text.front() == '\t'
                             || text.front() == '\r' || text.front() == '\n')) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == '\0' || text.back() == ' ' || text.back() == '\t'
                             || text.back() == '\r' || text.back() == '\n')) {
        text.remove_suffix(1);
    }
    return text;
}

[[nodiscard]] const AepAttribute* find_attribute(
    const AepNode& node,
    std::string_view name) noexcept {
    for (const auto& attribute : node.attributes) {
        if (attribute.name == name) {
            return &attribute;
        }
    }
    return nullptr;
}

[[nodiscard]] std::optional<std::string> attribute_value(
    const AepNode& node,
    std::initializer_list<std::string_view> names) {
    for (const auto name : names) {
        if (const auto* attribute = find_attribute(node, name); attribute != nullptr) {
            return std::string(trim(attribute->value));
        }
    }
    return std::nullopt;
}

[[nodiscard]] const AepNode* find_first_recursive(
    const AepNode& node,
    std::initializer_list<std::string_view> kinds) {
    for (const auto kind : kinds) {
        if (node.kind == kind) {
            return &node;
        }
    }
    for (const auto& child : node.children) {
        if (const auto* match = find_first_recursive(child, kinds); match != nullptr) {
            return match;
        }
    }
    return nullptr;
}

[[nodiscard]] std::optional<std::int32_t> positive_dimension(
    const AepNode& node,
    std::string_view name) {
    const auto value = attribute_value(node, {name});
    if (!value.has_value()) {
        return std::nullopt;
    }
    std::int32_t result = 0;
    const auto parsed = std::from_chars(value->data(), value->data() + value->size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value->data() + value->size() || result <= 0) {
        return std::nullopt;
    }
    return result;
}

[[nodiscard]] std::optional<RationalFps> parse_frame_rate(std::string_view text) {
    if (const auto slash = text.find('/'); slash != std::string_view::npos) {
        std::uint32_t numerator = 0;
        std::uint32_t denominator = 0;
        const auto* begin = text.data();
        const auto* middle = begin + slash;
        const auto* end = begin + text.size();
        const auto numerator_result = std::from_chars(begin, middle, numerator);
        const auto denominator_result = std::from_chars(middle + 1, end, denominator);
        if (numerator_result.ec != std::errc{} || numerator_result.ptr != middle
            || denominator_result.ec != std::errc{} || denominator_result.ptr != end
            || numerator == 0 || denominator == 0) {
            return std::nullopt;
        }
        return RationalFps{numerator, denominator};
    }

    try {
        const double value = std::stod(std::string(text));
        if (!std::isfinite(value) || value <= 0.0 || value > 10'000.0) {
            return std::nullopt;
        }
        if (std::fabs(value - 23.976) <= 0.001) {
            return RationalFps{24000, 1001};
        }
        if (std::fabs(value - 29.97) <= 0.001) {
            return RationalFps{30000, 1001};
        }
        if (std::fabs(value - 59.94) <= 0.001) {
            return RationalFps{60000, 1001};
        }
        return RationalFps{static_cast<std::uint32_t>(std::llround(value * 1000.0)), 1000};
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

[[nodiscard]] std::optional<RationalFps> frame_rate_from_node(const AepNode& node) {
    const auto value = attribute_value(node, {"frameRate", "frame_rate", "fps"});
    if (!value.has_value()) {
        return std::nullopt;
    }
    return parse_frame_rate(*value);
}

void collect_effect_names(
    const AepNode& node,
    AepFormat format,
    std::vector<std::string>& names) {
    if (format == AepFormat::BinaryRifx && node.kind == "pjef") {
        const std::string raw(node.data.begin(), node.data.end());
        const auto name = trim(raw);
        if (!name.empty()) {
            names.emplace_back(name);
        }
    } else if (format == AepFormat::Xml && (node.kind == "pjef" || node.kind == "effect")) {
        if (const auto match_name = attribute_value(node, {"matchName", "match_name", "ae_match_name"});
            match_name.has_value() && !match_name->empty()) {
            names.push_back(*match_name);
        } else {
            const auto name = trim(node.text);
            if (!name.empty()) {
                names.emplace_back(name);
            }
        }
    }

    for (const auto& child : node.children) {
        collect_effect_names(child, format, names);
    }
}

[[nodiscard]] std::string project_name_from_source(std::string_view source_name) {
    if (source_name.empty()) {
        return "Imported AE Project";
    }
    const auto stem = std::filesystem::path(std::string(source_name)).stem().string();
    return stem.empty() ? "Imported AE Project" : stem;
}

} // namespace

AepImportResult import_aep_document(
    const AepDocument& document,
    std::string_view source_name,
    AepImportOptions options) {
    AepImportResult result;
    result.project.name = options.project_name.empty()
        ? project_name_from_source(source_name)
        : options.project_name;

    if (document.format == AepFormat::BinaryRifx) {
        result.report.warnings.push_back(
            "Binary AE layer/transform/keyframe semantics are not decoded; imported discoverable effects only.");
    } else {
        result.report.warnings.push_back(
            "XML import is limited to explicit composition metadata and effect elements.");
    }

    CompState comp;
    comp.name = "Comp 1";
    if (const auto* comp_node = find_first_recursive(document.root, {"Comp", "comp"}); comp_node != nullptr) {
        if (const auto name = attribute_value(*comp_node, {"name"}); name.has_value() && !name->empty()) {
            comp.name = *name;
        }
        if (const auto width = positive_dimension(*comp_node, "width"); width.has_value()) {
            comp.width = *width;
        } else {
            result.report.warnings.push_back("Composition width missing or invalid; using 1920.");
        }
        if (const auto height = positive_dimension(*comp_node, "height"); height.has_value()) {
            comp.height = *height;
        } else {
            result.report.warnings.push_back("Composition height missing or invalid; using 1080.");
        }
        if (const auto frame_rate = frame_rate_from_node(*comp_node); frame_rate.has_value()) {
            comp.frame_rate = *frame_rate;
        } else {
            result.report.warnings.push_back("Composition frame rate missing or invalid; using 24 fps.");
        }
    } else {
        result.report.warnings.push_back("No composition metadata found; created a default 1920x1080 24 fps comp.");
    }

    LayerState layer;
    layer.name = "Imported Effects";
    layer.kind = LayerKind::Adjustment;
    if (const auto* layer_node = find_first_recursive(document.root, {"Layr", "layer"}); layer_node != nullptr) {
        if (const auto name = attribute_value(*layer_node, {"name"}); name.has_value() && !name->empty()) {
            layer.name = *name;
        }
    }
    comp.layers.push_back(std::move(layer));
    const EntityId layer_id = comp.layers.front().id;
    result.project.comps.push_back(std::move(comp));

    std::vector<std::string> effect_names;
    collect_effect_names(document.root, document.format, effect_names);
    std::vector<EffectInstance> raw_effects;
    raw_effects.reserve(effect_names.size());
    for (auto& name : effect_names) {
        EffectInstance effect;
        effect.match_name = std::move(name);
        raw_effects.push_back(std::move(effect));
    }

    ImportReport translated_report = translate_effects(
        result.project,
        layer_id,
        raw_effects,
        options.effect_options);
    translated_report.warnings.insert(
        translated_report.warnings.end(),
        result.report.warnings.begin(),
        result.report.warnings.end());
    result.report = std::move(translated_report);
    return result;
}

} // namespace lunar::io_aep
