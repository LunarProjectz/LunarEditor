#include "cli_options.hpp"

#include "golden_runner.hpp"
#include "png_io.hpp"

#include "lunar/core/project_json.hpp"
#include "lunar/core/time.hpp"
#include "lunar/gpu/device.hpp"
#include "lunar/gpu/render_executor.hpp"
#include "lunar/gpu/render_graph.hpp"
#include "lunar/gpu/texture_pool.hpp"
#include "lunar/io_aep/aep_ast.hpp"
#include "lunar/io_aep/importer.hpp"
#include "lunar/io_aep/import_report.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#ifndef LUNAR_SHADER_DIR
#define LUNAR_SHADER_DIR "shaders"
#endif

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

[[nodiscard]] Options parse_render_frame(std::span<const std::string_view> arguments) {
    Options options;
    bool saw_input = false;
    bool saw_output = false;
    bool saw_frame = false;

    for (std::size_t index = 0; index < arguments.size();) {
        const auto argument = arguments[index];
        if (argument == "--render-frame" || argument == "--frame" || argument == "--out") {
            bool& seen = argument == "--render-frame"
                ? saw_input
                : (argument == "--frame" ? saw_frame : saw_output);
            if (seen) {
                options.error = "duplicate option '" + std::string(argument) + "'";
                return options;
            }
            if (index + 1 >= arguments.size()
                || arguments[index + 1].empty()
                || arguments[index + 1] == "--render-frame"
                || arguments[index + 1] == "--frame"
                || arguments[index + 1] == "--out") {
                options.error = std::string(argument) + " requires a value";
                return options;
            }
            const std::string_view value = arguments[index + 1];
            if (argument == "--render-frame") {
                options.input_path = value;
            } else if (argument == "--out") {
                options.output_path = value;
            } else {
                std::int64_t frame = 0;
                const auto result = std::from_chars(
                    value.data(),
                    value.data() + value.size(),
                    frame);
                if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) {
                    options.error = "--frame requires an integer";
                    return options;
                }
                options.frame = frame;
            }
            seen = true;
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
        options.error = "--render-frame is required";
    } else if (!saw_frame) {
        options.error = "--frame is required";
    } else if (!saw_output) {
        options.error = "--out is required";
    } else {
        options.action = Action::RenderFrame;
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

[[nodiscard]] std::string read_text(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("unable to open input file: " + path.string());
    }
    return std::string(
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>());
}

int run_inspect(const Options& options, std::ostream& output, std::ostream& error) {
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

int run_render_frame(const Options& options, std::ostream& output, std::ostream& error) {
    try {
        const lunar::ProjectState project =
            lunar::deserialize_project(read_text(options.input_path));
        if (project.comps.empty()) {
            throw std::runtime_error("project has no comps");
        }
        const lunar::CompState& comp = project.comps.front();
        if (comp.width <= 0 || comp.height <= 0) {
            throw std::runtime_error("comp dimensions must be positive");
        }
        if (!comp.frame_rate.is_valid()) {
            throw std::runtime_error("comp frame rate is invalid");
        }
        const auto ticks = lunar::try_ticks_from_frame(options.frame, comp.frame_rate);
        if (!ticks.has_value()) {
            throw std::runtime_error("frame index is outside the TimeTicks range");
        }

        auto device = lunar::gpu::GpuDevice::create_headless();
        lunar::gpu::TexturePool textures(
            device->device(),
            512ULL * 1024ULL * 1024ULL);
        const std::filesystem::path shader_directory = [] {
            if (const char* environment = std::getenv("LUNAR_SHADER_DIR");
                environment != nullptr && environment[0] != '\0') {
                return std::filesystem::path(environment);
            }
            return std::filesystem::path(LUNAR_SHADER_DIR);
        }();
        auto executor = lunar::gpu::RenderExecutor::create(
            *device,
            textures,
            shader_directory);

        lunar::gpu::RenderConfig config;
        config.width = static_cast<std::uint32_t>(comp.width);
        config.height = static_cast<std::uint32_t>(comp.height);
        config.precision = lunar::gpu::Precision::Half;
        config.include_display_transform = true;
        const lunar::gpu::RenderGraph graph = lunar::gpu::compile_render_graph(
            comp,
            *ticks,
            config,
            lunar::gpu::RenderContext{&project, nullptr});
        const lunar::gpu::RenderReadback frame = executor->render(graph);
        write_png(
            options.output_path,
            frame.width,
            frame.height,
            frame.to_rgba8());
        output << "Rendered " << comp.name << " frame " << options.frame
               << " -> " << options.output_path << '\n';
        return kSuccess;
    } catch (const std::exception& exception) {
        error << "lunar_cli: error: " << exception.what() << '\n';
        return kRuntimeError;
    }
}

} // namespace

Options parse(std::span<const std::string_view> arguments) {
    if (arguments.empty()) {
        return {};
    }

    bool has_render = false;
    bool has_inspect = false;
    for (const auto argument : arguments) {
        if (argument == "--render-frame" || argument == "--frame") {
            has_render = true;
        }
        if (argument == "--inspect" || argument == "--out") {
            has_inspect = true;
        }
    }
    if (has_render) {
        return parse_render_frame(arguments);
    }
    if (has_inspect) {
        return parse_inspect(arguments);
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
    if (argument == "--run-golden-tests") {
        options.action = Action::RunGoldenTests;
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

    switch (options.action) {
    case Action::Version:
        output << "lunar_cli " << version() << '\n';
        return kSuccess;
    case Action::Help:
        output << usage();
        return kSuccess;
    case Action::Inspect:
        return run_inspect(options, output, error);
    case Action::RenderFrame:
        return run_render_frame(options, output, error);
    case Action::RunGoldenTests:
        return run_golden_tests(output, error);
    }
    return kSuccess;
}

} // namespace lunar::cli
