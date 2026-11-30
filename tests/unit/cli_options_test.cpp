#include <catch2/catch_test_macros.hpp>

#include "cli_options.hpp"

#include <initializer_list>
#include <span>
#include <string_view>

namespace {

[[nodiscard]] lunar::cli::Options parse(std::initializer_list<std::string_view> arguments) {
    return lunar::cli::parse(std::span<const std::string_view>(arguments.begin(), arguments.size()));
}

} // namespace

TEST_CASE("No arguments select help", "[cli]") {
    const auto options = parse({});

    REQUIRE(options.action == lunar::cli::Action::Help);
    REQUIRE(options.error.empty());
}

TEST_CASE("Both help aliases select help", "[cli]") {
    for (const auto alias : {"-h", "--help"}) {
        CAPTURE(alias);
        const auto options = parse({alias});

        REQUIRE(options.action == lunar::cli::Action::Help);
        REQUIRE(options.error.empty());
    }
}

TEST_CASE("Version option reports the project version", "[cli]") {
    const auto options = parse({"--version"});

    REQUIRE(options.action == lunar::cli::Action::Version);
    REQUIRE(options.error.empty());
    REQUIRE(lunar::cli::version() == LUNAR_EXPECTED_VERSION);
}

TEST_CASE("Unknown options are rejected", "[cli]") {
    const auto options = parse({"--definitely-not-a-flag"});

    REQUIRE(options.error == "unknown option '--definitely-not-a-flag'");
}

TEST_CASE("Positional arguments are rejected", "[cli]") {
    const auto options = parse({"scene.lunarproj"});

    REQUIRE(options.error == "unexpected argument 'scene.lunarproj'");
}

TEST_CASE("Multiple options are rejected", "[cli]") {
    const auto options = parse({"--help", "--version"});

    REQUIRE(options.error == "expected at most one option");
}

TEST_CASE("A bare dash is rejected", "[cli]") {
    const auto options = parse({"-"});

    REQUIRE(options.error == "unknown option '-'");
}

TEST_CASE("An empty argument is rejected", "[cli]") {
    const auto options = parse({""});

    REQUIRE(options.error == "unexpected argument ''");
}
