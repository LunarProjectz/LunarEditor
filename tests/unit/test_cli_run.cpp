#include <catch2/catch_test_macros.hpp>

#include "cli_options.hpp"

#include <initializer_list>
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

TEST_CASE("Multiple actions return the usage exit code", "[cli][run]") {
    const auto result = run({"--help", "--version"});

    REQUIRE(result.exit_code == lunar::cli::kUsageError);
    REQUIRE(result.output.empty());
    REQUIRE(result.error.find("expected at most one option") != std::string::npos);
}
