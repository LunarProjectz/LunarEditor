#pragma once

#include <ostream>

namespace lunar::cli {

/// Runs the built-in M3.4 golden scenes and returns kSuccess/kRuntimeError.
int run_golden_tests(std::ostream& output, std::ostream& error);

} // namespace lunar::cli
