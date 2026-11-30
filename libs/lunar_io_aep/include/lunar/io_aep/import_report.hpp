#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace lunar::io_aep {

enum class ImportStatus {
    TranslatedNative,
    RoutedMl,
    RoutedScene3D,
    Unsupported,
};

struct ImportReportEntry {
    std::string ae_match_name;
    std::string native_node_id;
    ImportStatus status{ImportStatus::Unsupported};
    std::string message;

    [[nodiscard]] friend bool operator==(const ImportReportEntry&, const ImportReportEntry&) = default;
};

struct ImportReport {
    std::int32_t schema_version{1};
    std::vector<ImportReportEntry> entries;
    std::vector<std::string> warnings;

    [[nodiscard]] friend bool operator==(const ImportReport&, const ImportReport&) = default;
};

[[nodiscard]] nlohmann::json import_report_to_json(const ImportReport& report);
[[nodiscard]] ImportReport import_report_from_json(const nlohmann::json& json);
[[nodiscard]] std::string serialize_import_report(const ImportReport& report);

} // namespace lunar::io_aep
