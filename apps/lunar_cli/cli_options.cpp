#include "cli_options.hpp"

namespace lunar::cli {

Options parse(std::span<const std::string_view> arguments) {
    if (arguments.empty()) {
        return {};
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
    } else {
        output << usage();
    }
    return kSuccess;
}

} // namespace lunar::cli
