#pragma once

#include <span>
#include <ostream>
#include <string>
#include <string_view>

namespace lunar::cli {

enum class Action {
    Help,
    Version,
};

struct Options {
    Action action{Action::Help};
    std::string error;
};

[[nodiscard]] Options parse(std::span<const std::string_view> arguments);
[[nodiscard]] std::string_view version() noexcept;

constexpr int kSuccess = 0;
constexpr int kUsageError = 2;

[[nodiscard]] constexpr std::string_view usage() noexcept {
    return "LunarEditor headless CLI\n\n"
           "Usage: lunar_cli [-h|--help] [--version]\n"
           "Exit codes: 0 success, 2 usage error\n";
}

[[nodiscard]] int run(
    std::span<const std::string_view> arguments,
    std::ostream& output,
    std::ostream& error);

} // namespace lunar::cli
