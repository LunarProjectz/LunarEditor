#include "lunar/io_aep/import_report.hpp"

#include <array>
#include <stdexcept>
#include <string_view>

namespace lunar::io_aep {
namespace {

constexpr std::array<std::string_view, 4> kStatusNames{
    "translated_native", "routed_ml", "routed_scene3d", "unsupported",
};

[[noreturn]] void fail(const std::string& message) {
    throw std::invalid_argument("import report: " + message);
}

[[nodiscard]] std::string read_string(
    const nlohmann::json& object,
    std::string_view key) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string()) {
        fail("missing or invalid string field '" + std::string(key) + "'");
    }
    return found->get<std::string>();
}

[[nodiscard]] ImportStatus status_from_name(std::string_view name) {
    for (std::size_t index = 0; index < kStatusNames.size(); ++index) {
        if (kStatusNames[index] == name) {
            return static_cast<ImportStatus>(index);
        }
    }
    fail("unknown status '" + std::string(name) + "'");
}

[[nodiscard]] std::string_view status_name(ImportStatus status) {
    const auto index = static_cast<std::size_t>(status);
    if (index >= kStatusNames.size()) {
        fail("unknown status value");
    }
    return kStatusNames[index];
}

} // namespace

nlohmann::json import_report_to_json(const ImportReport& report) {
    auto entries = nlohmann::json::array();
    for (const auto& entry : report.entries) {
        entries.push_back({
            {"ae_match_name", entry.ae_match_name},
            {"native_node_id", entry.native_node_id},
            {"status", status_name(entry.status)},
            {"message", entry.message},
        });
    }
    auto warnings = nlohmann::json::array();
    for (const auto& warning : report.warnings) {
        warnings.push_back(warning);
    }
    return {
        {"schema_version", report.schema_version},
        {"entries", std::move(entries)},
        {"warnings", std::move(warnings)},
    };
}

ImportReport import_report_from_json(const nlohmann::json& json) {
    if (!json.is_object() || !json.contains("schema_version") || !json.at("schema_version").is_number_integer()) {
        fail("missing or invalid schema_version");
    }
    if (json.at("schema_version").get<std::int32_t>() != 1 || !json.contains("entries") || !json.at("entries").is_array()) {
        fail("unsupported schema or invalid entries");
    }

    ImportReport report;
    for (const auto& entry : json.at("entries")) {
        if (!entry.is_object()) {
            fail("entry must be an object");
        }
        report.entries.push_back(ImportReportEntry{
            read_string(entry, "ae_match_name"),
            read_string(entry, "native_node_id"),
            status_from_name(read_string(entry, "status")),
            read_string(entry, "message"),
        });
    }
    if (json.contains("warnings")) {
        if (!json.at("warnings").is_array()) {
            fail("warnings must be an array");
        }
        for (const auto& warning : json.at("warnings")) {
            if (!warning.is_string()) {
                fail("warning must be a string");
            }
            report.warnings.push_back(warning.get<std::string>());
        }
    }
    return report;
}

std::string serialize_import_report(const ImportReport& report) {
    return import_report_to_json(report).dump(2) + '\n';
}

} // namespace lunar::io_aep
