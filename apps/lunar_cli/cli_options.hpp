#pragma once

#include <cstdint>
#include <ostream>
#include <span>
#include <string>
#include <string_view>

namespace lunar::cli {

enum class Action {
    Help,
    Version,
    Inspect,
    RenderFrame,
    RunGoldenTests,
};

struct Options {
    Action action{Action::Help};
    std::string error;
    std::string input_path;
    std::string output_path;
    std::int64_t frame{0};
};

[[nodiscard]] Options parse(std::span<const std::string_view> arguments);
[[nodiscard]] std::string_view version() noexcept;

constexpr int kSuccess = 0;
constexpr int kRuntimeError = 1;
constexpr int kUsageError = 2;

[[nodiscard]] constexpr std::string_view usage() noexcept {
    return "LunarEditor headless CLI\n\n"
           "Usage:\n"
           "  lunar_cli -h, --help\n"
           "  lunar_cli --version\n"
           "  lunar_cli --inspect <file.aep|file.aepx> --out <file.lunarproj>\n"
           "  lunar_cli --render-frame <file.lunarproj> --frame <N> --out <file.png>\n"
           "  lunar_cli --run-golden-tests\n"
           "Exit codes: 0 success, 1 runtime error, 2 usage error\n";
}

[[nodiscard]] int run(
    std::span<const std::string_view> arguments,
    std::ostream& output,
    std::ostream& error);

} // namespace lunar::cli
