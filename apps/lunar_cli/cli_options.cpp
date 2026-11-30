#include "cli_options.hpp"

#include "lunar/core/project_json.hpp"
#include "lunar/io_aep/aep_ast.hpp"
#include "lunar/io_aep/importer.hpp"
#include "lunar/io_aep/import_report.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace lunar::cli {
namespace {

[[nodiscard]] Options parse_inspect(std::span<const std::string_view> arguments) {
    Options options;
    bool saw_input = false;
    bool saw_output = false;

    for (std::size_t index = 0; index < arguments.size();) {
        const auto argument = arguments[index];
        if (argument == "--inspect" || argument == "--out") {
            const bool is_input = argument == "--inspect";
            bool& seen = is_input ? saw_input : saw_output;
            if (seen) {
                options.error = "duplicate option '" + std::string(argument) + "'";
                return options;
            }
            if (index + 1 >= arguments.size()
                || arguments[index + 1].empty()
                || arguments[index + 1] == "--inspect"
                || arguments[index + 1] == "--out") {
                options.error = std::string(argument) + " requires a value";
                return options;
            }
            seen = true;
            if (is_input) {
                options.input_path = arguments[index + 1];
            } else {
                options.output_path = arguments[index + 1];
            }
            index += 2;
            continue;
        }

        if (argument.starts_with('-')) {
            options.error = "unknown option '" + std::string(argument) + "'";
        } else {
            options.error = "unexpected argument '" + std::string(argument) + "'";
        }
        return options;
    }

    if (!saw_input) {
        options.error = "--inspect is required";
    } else if (!saw_output) {
        options.error = "--out is required";
    } else {
        options.action = Action::Inspect;
    }
    return options;
}

void write_text(const std::filesystem::path& path, const std::string& text) {
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("unable to open output file: " + path.string());
    }
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!output) {
        throw std::runtime_error("unable to write output file: " + path.string());
    }
}

} // namespace

Options parse(std::span<const std::string_view> arguments) {
    if (arguments.empty()) {
        return {};
    }

    for (const auto argument : arguments) {
        if (argument == "--inspect" || argument == "--out") {
            return parse_inspect(arguments);
        }
    }

    Options options;
    if (arguments.size() != 1) {
        options.error = "expected at most one option";
        return options;
    }

    const auto argument = arguments.front();
    if (argument == "-h" || argument == "--help") {
        return options;
    }
    if (argument == "--version") {
        options.action = Action::Version;
        return options;
    }
    if (argument.starts_with('-')) {
        options.error = "unknown option '" + std::string(argument) + "'";
    } else {
        options.error = "unexpected argument '" + std::string(argument) + "'";
    }
    return options;
}

std::string_view version() noexcept {
    return LUNAR_VERSION;
}

int run(
    std::span<const std::string_view> arguments,
    std::ostream& output,
    std::ostream& error) {
    const auto options = parse(arguments);
    if (!options.error.empty()) {
        error << "lunar_cli: error: " << options.error << '\n' << usage();
        return kUsageError;
    }

    if (options.action == Action::Version) {
        output << "lunar_cli " << version() << '\n';
        return kSuccess;
    }
    if (options.action == Action::Help) {
        output << usage();
        return kSuccess;
    }

    try {
        const auto document = lunar::io_aep::parse_aep_file(options.input_path);
        const auto imported = lunar::io_aep::import_aep_document(
            document,
            options.input_path);
        const auto project_text = lunar::serialize_project(imported.project);
        const auto report_text = lunar::io_aep::serialize_import_report(imported.report);
        const std::filesystem::path output_path(options.output_path);
        const std::filesystem::path report_path(output_path.string() + ".import-report.json");
        write_text(output_path, project_text);
        write_text(report_path, report_text);
        output << "Imported " << options.input_path << " -> " << options.output_path
               << " (" << imported.report.entries.size() << " effects, "
               << imported.report.warnings.size() << " warnings)\n";
        return kSuccess;
    } catch (const std::exception& exception) {
        error << "lunar_cli: error: " << exception.what() << '\n';
        return kRuntimeError;
    }
}

} // namespace lunar::cli
