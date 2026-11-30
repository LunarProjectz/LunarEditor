#include "lunar/io_aep/importer.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lunar::io_aep {
namespace {

constexpr TimeTicks kDefaultCompDuration = 10 * kTicksPerSecond;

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

[[nodiscard]] bool is_comp(const AepNode& node) noexcept {
    return node.kind == "Comp" || node.kind == "comp";
}

[[nodiscard]] bool is_layer(const AepNode& node) noexcept {
    return node.kind == "Layr" || node.kind == "layer";
}

void collect_comps(const AepNode& node, std::vector<const AepNode*>& comps) {
    if (is_comp(node)) {
        comps.push_back(&node);
    }
    for (const auto& child : node.children) {
        collect_comps(child, comps);
    }
}

void collect_layers(const AepNode& scope, std::vector<const AepNode*>& layers) {
    for (const auto& child : scope.children) {
        if (is_comp(child)) {
            continue;
        }
        if (is_layer(child)) {
            layers.push_back(&child);
        }
        collect_layers(child, layers);
    }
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
        std::size_t consumed = 0;
        const double value = std::stod(std::string(text), &consumed);
        if (consumed != text.size() || !std::isfinite(value) || value < 0.0005 || value > 10'000.0) {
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

[[nodiscard]] TimeTicks comp_duration(const AepNode& node) {
    if (const auto value = attribute_value(node, {"durationTicks"})) {
        TimeTicks ticks = 0;
        const auto* end = value->data() + value->size();
        const auto parsed = std::from_chars(value->data(), end, ticks);
        if (parsed.ec == std::errc{} && parsed.ptr == end && ticks > 0) {
            return ticks;
        }
    }
    if (const auto value = attribute_value(node, {"duration"})) {
        try {
            std::size_t consumed = 0;
            const long double seconds = std::stold(*value, &consumed);
            const long double ticks = std::round(seconds * kTicksPerSecond);
            // An exclusive power-of-two bound also works when long double is binary64.
            if (consumed == value->size() && ticks >= 1
                && ticks < std::ldexp(1.0L, std::numeric_limits<TimeTicks>::digits)) {
                return static_cast<TimeTicks>(ticks);
            }
        } catch (const std::exception&) {
            // Unusable metadata gets the same duration as absent metadata.
        }
    }
    return kDefaultCompDuration;
}

void collect_effects(
    const AepNode& node,
    AepFormat format,
    std::vector<EffectInstance>& effects) {
    std::string name;
    if (format == AepFormat::BinaryRifx && node.kind == "pjef") {
        const std::string raw(node.data.begin(), node.data.end());
        name = trim(raw);
    } else if (format == AepFormat::Xml && (node.kind == "pjef" || node.kind == "effect")) {
        name = attribute_value(node, {"matchName", "match_name", "ae_match_name"}).value_or("");
        if (name.empty()) {
            name = trim(node.text);
        }
    }
    if (!name.empty()) {
        EffectInstance effect;
        effect.match_name = std::move(name);
        effects.push_back(std::move(effect));
    }

    for (const auto& child : node.children) {
        if (format == AepFormat::Xml && (is_comp(child) || is_layer(child))) {
            continue;
        }
        collect_effects(child, format, effects);
    }
}

[[nodiscard]] CompState make_comp(const AepNode* node, ImportReport& report) {
    CompState comp;
    comp.name = "Comp 1";
    comp.duration = node ? comp_duration(*node) : kDefaultCompDuration;
    comp.work_area_end = comp.duration;
    if (!node) {
        report.warnings.push_back("No composition metadata found; created a default 1920x1080 24 fps comp.");
        return comp;
    }
    if (const auto name = attribute_value(*node, {"name"}); name && !name->empty()) {
        comp.name = *name;
    }
    if (const auto width = positive_dimension(*node, "width")) {
        comp.width = *width;
    } else {
        report.warnings.push_back("Composition width missing or invalid; using 1920.");
    }
    if (const auto height = positive_dimension(*node, "height")) {
        comp.height = *height;
    } else {
        report.warnings.push_back("Composition height missing or invalid; using 1080.");
    }
    if (const auto frame_rate = frame_rate_from_node(*node)) {
        comp.frame_rate = *frame_rate;
    } else {
        report.warnings.push_back("Composition frame rate missing or invalid; using 24 fps.");
    }
    return comp;
}

void add_layer(
    CompState& comp,
    const AepNode* node,
    const std::vector<EffectInstance>& effects,
    EffectTranslationOptions options,
    ImportReport& report) {
    auto& layer = comp.layers.emplace_back();
    layer.name = "Imported Effects";
    layer.kind = LayerKind::Adjustment;
    layer.out_point = comp.duration;
    if (node) {
        if (const auto name = attribute_value(*node, {"name"}); name && !name->empty()) {
            layer.name = *name;
        }
    }
    if (!effects.empty()) {
        auto translated = translate_effects(layer, effects, options);
        report.entries.insert(report.entries.end(),
            std::make_move_iterator(translated.entries.begin()),
            std::make_move_iterator(translated.entries.end()));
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

    std::vector<const AepNode*> comps;
    collect_comps(document.root, comps);
    if (document.format == AepFormat::BinaryRifx) {
        result.report.warnings.push_back(
            "Binary AE layer/transform/keyframe semantics are not decoded; imported discoverable effects only.");
        auto comp = make_comp(comps.empty() ? nullptr : comps.front(), result.report);
        std::vector<EffectInstance> effects;
        collect_effects(document.root, document.format, effects);
        add_layer(comp, nullptr, effects, options.effect_options, result.report);
        result.project.comps.push_back(std::move(comp));
        return result;
    }

    result.report.warnings.push_back(
        "XML import is limited to explicit composition and layer metadata and effect elements.");
    if (comps.empty()) {
        comps.push_back(nullptr);
    }
    for (const auto* comp_node : comps) {
        auto comp = make_comp(comp_node, result.report);
        const auto& scope = comp_node ? *comp_node : document.root;
        std::vector<const AepNode*> layers;
        if (is_layer(scope)) {
            layers.push_back(&scope);
        }
        collect_layers(scope, layers);

        std::vector<EffectInstance> comp_effects;
        if (!is_layer(scope)) {
            collect_effects(scope, document.format, comp_effects);
        }
        for (const auto* layer_node : layers) {
            std::vector<EffectInstance> layer_effects;
            collect_effects(*layer_node, document.format, layer_effects);
            // Legacy XML fixtures place a sole layer's effects alongside it.
            if (layers.size() == 1 && layer_effects.empty()) {
                layer_effects.swap(comp_effects);
            }
            add_layer(comp, layer_node, layer_effects, options.effect_options, result.report);
        }
        if (layers.empty() || !comp_effects.empty()) {
            add_layer(comp, nullptr, comp_effects, options.effect_options, result.report);
        }
        result.project.comps.push_back(std::move(comp));
    }
    return result;
}

} // namespace lunar::io_aep
