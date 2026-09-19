#pragma once

#include <stdexcept>

#include "Options.h"

namespace tdg {

class CommandLineError : public std::runtime_error {
public:
    explicit CommandLineError(const std::string& message) : std::runtime_error(message) {}
};

enum class ParseOutcome {
    Options,     // `options` is populated and validated
    NoArguments, // process was started with no arguments at all
    HelpRequested,
};

struct ParseResult {
    ParseOutcome outcome = ParseOutcome::NoArguments;
    Options options;
};

// Parses the process's raw command line (GetCommandLineW()) according to the
// TestDataGenerator syntax: first argument is the target file path, every
// later argument starts with an identifier (-x / --xxxx / /x). Throws
// CommandLineError with an English message describing the problem.
ParseResult ParseCommandLine();

} // namespace tdg
