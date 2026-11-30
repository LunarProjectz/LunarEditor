#include <catch2/catch_test_macros.hpp>

#include "cli_options.hpp"

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <sstream>
#include <span>
#include <string>
#include <string_view>

namespace {

struct RunResult {
    int exit_code;
    std::string output;
    std::string error;
};

[[nodiscard]] RunResult run(std::initializer_list<std::string_view> arguments) {
    std::ostringstream output;
    std::ostringstream error;
    const auto exit_code = lunar::cli::run(
        std::span<const std::string_view>(arguments.begin(), arguments.size()),
        output,
        error);
    return {exit_code, output.str(), error.str()};
}

} // namespace

TEST_CASE("Help action writes usage to stdout", "[cli][run]") {
    const auto result = run({"--help"});

    REQUIRE(result.exit_code == lunar::cli::kSuccess);
    REQUIRE(result.output == lunar::cli::usage());
    REQUIRE(result.error.empty());
}

TEST_CASE("Short help action writes usage to stdout", "[cli][run]") {
    const auto result = run({"-h"});

    REQUIRE(result.exit_code == lunar::cli::kSuccess);
    REQUIRE(result.output == lunar::cli::usage());
    REQUIRE(result.error.empty());
}

TEST_CASE("No arguments display help successfully", "[cli][run]") {
    const auto result = run({});

    REQUIRE(result.exit_code == lunar::cli::kSuccess);
    REQUIRE(result.output == lunar::cli::usage());
    REQUIRE(result.error.empty());
}

TEST_CASE("Version action writes one version line", "[cli][run]") {
    const auto result = run({"--version"});

    REQUIRE(result.exit_code == lunar::cli::kSuccess);
    REQUIRE(result.output == "lunar_cli " + std::string(lunar::cli::version()) + "\n");
    REQUIRE(result.error.empty());
}

TEST_CASE("Unknown options return the usage exit code", "[cli][run]") {
    const auto result = run({"--nope"});

    REQUIRE(result.exit_code == lunar::cli::kUsageError);
    REQUIRE(result.output.empty());
    REQUIRE(result.error.find("lunar_cli: error: unknown option '--nope'") != std::string::npos);
    REQUIRE(result.error.find("Usage:") != std::string::npos);
}

TEST_CASE("Positional arguments return the usage exit code", "[cli][run]") {
    const auto result = run({"scene.lunarproj"});

    REQUIRE(result.exit_code == lunar::cli::kUsageError);
    REQUIRE(result.output.empty());
    REQUIRE(result.error.find("unexpected argument 'scene.lunarproj'") != std::string::npos);
}

TEST_CASE("Inspect writes a Lunar project and Import Report", "[cli][run]") {
    const auto input = std::filesystem::path(LUNAR_PROJECT_SOURCE_DIR) / "tests/fixtures/synthetic.aepx";
    const auto output = std::filesystem::temp_directory_path() / "lunar_cli_inspect_test.lunarproj";
    const auto report = std::filesystem::path(output.string() + ".import-report.json");
    std::filesystem::remove(output);
    std::filesystem::remove(report);

    const auto result = run({"--inspect", input.string(), "--out", output.string()});
    REQUIRE(result.exit_code == lunar::cli::kSuccess);
    REQUIRE(result.error.empty());
    REQUIRE(std::filesystem::exists(output));
    REQUIRE(std::filesystem::exists(report));

    std::ifstream project_file(output);
    const std::string project_text((std::istreambuf_iterator<char>(project_file)), {});
    REQUIRE(project_text.find("\"schema_version\": 1") != std::string::npos);
    REQUIRE(project_text.find("fx.fused.fill") != std::string::npos);

    std::ifstream report_file(report);
    const std::string report_text((std::istreambuf_iterator<char>(report_file)), {});
    REQUIRE(report_text.find("translated_native") != std::string::npos);

    std::filesystem::remove(output);
    std::filesystem::remove(report);
}

TEST_CASE("Inspect runtime failures return the runtime exit code", "[cli][run]") {
    const auto missing = std::filesystem::temp_directory_path() / "lunar_cli_missing_input_20261129.aep";
    const auto output = std::filesystem::temp_directory_path() / "lunar_cli_missing_output.lunarproj";
    REQUIRE_FALSE(std::filesystem::exists(missing));

    const auto result = run({"--inspect", missing.string(), "--out", output.string()});
    REQUIRE(result.exit_code == lunar::cli::kRuntimeError);
    REQUIRE(result.output.empty());
    REQUIRE(result.error.find("lunar_cli: error:") != std::string::npos);
}

TEST_CASE("Multiple actions return the usage exit code", "[cli][run]") {
    const auto result = run({"--help", "--version"});

    REQUIRE(result.exit_code == lunar::cli::kUsageError);
    REQUIRE(result.output.empty());
    REQUIRE(result.error.find("expected at most one option") != std::string::npos);
}
