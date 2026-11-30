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

TEST_CASE("Inspect accepts input and output in either order", "[cli]") {
    const auto first = parse({"--inspect", "input.aep", "--out", "output.lunarproj"});
    REQUIRE(first.action == lunar::cli::Action::Inspect);
    REQUIRE(first.error.empty());
    REQUIRE(first.input_path == "input.aep");
    REQUIRE(first.output_path == "output.lunarproj");

    const auto second = parse({"--out", "output.lunarproj", "--inspect", "input.aep"});
    REQUIRE(second.action == lunar::cli::Action::Inspect);
    REQUIRE(second.error.empty());
    REQUIRE(second.input_path == "input.aep");
    REQUIRE(second.output_path == "output.lunarproj");
}

TEST_CASE("Inspect rejects missing duplicate and unknown arguments", "[cli]") {
    REQUIRE(parse({"--inspect"}).error == "--inspect requires a value");
    REQUIRE(parse({"--inspect", "input.aep"}).error == "--out is required");
    REQUIRE(parse({"--out", "output.lunarproj"}).error == "--inspect is required");
    REQUIRE(parse({"--inspect", "a", "--inspect", "b", "--out", "c"}).error
            == "duplicate option '--inspect'");
    REQUIRE(parse({"--inspect", "a", "--out", "b", "extra"}).error
            == "unexpected argument 'extra'");
}

TEST_CASE("Render-frame accepts input, frame, and output in any order", "[cli]") {
    const auto options = parse({
        "--render-frame", "scene.lunarproj",
        "--frame", "12",
        "--out", "frame.png",
    });

    REQUIRE(options.error.empty());
    REQUIRE(options.action == lunar::cli::Action::RenderFrame);
    REQUIRE(options.input_path == "scene.lunarproj");
    REQUIRE(options.output_path == "frame.png");
    REQUIRE(options.frame == 12);
}

TEST_CASE("Render-frame rejects missing duplicate and invalid arguments", "[cli]") {
    REQUIRE(parse({"--render-frame", "scene.lunarproj"}).error == "--frame is required");
    REQUIRE(parse({"--frame", "0", "--out", "frame.png"}).error == "--render-frame is required");
    REQUIRE(parse({"--render-frame", "a", "--frame", "0"}).error == "--out is required");
    REQUIRE(parse({"--render-frame", "a", "--frame", "x", "--out", "b"}).error
            == "--frame requires an integer");
    REQUIRE(parse({"--render-frame", "a", "--render-frame", "b", "--frame", "0", "--out", "c"}).error
            == "duplicate option '--render-frame'");
    REQUIRE(parse({"--render-frame", "a", "--frame", "0", "--out", "b", "extra"}).error
            == "unexpected argument 'extra'");
}

TEST_CASE("Golden-test action is recognized", "[cli]") {
    const auto options = parse({"--run-golden-tests"});

    REQUIRE(options.error.empty());
    REQUIRE(options.action == lunar::cli::Action::RunGoldenTests);
}

TEST_CASE("An empty argument is rejected", "[cli]") {
    const auto options = parse({""});

    REQUIRE(options.error == "unexpected argument ''");
}
