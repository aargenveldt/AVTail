#pragma once

#include <string>

#include "Options.h"

namespace tdg {

struct CommandFileResult {
    Options options;            // fields the file specified, layered onto Options{} defaults
    bool hasFilePath = false;   // true if the file's first non-comment line gave a bare target path
    bool helpRequested = false; // true if the file itself contained -h/-?/--help
};

// Parses the text that followed the '@' marker on the command line - the
// command file's path, optionally followed by ",<encoding>" - then reads and
// parses that file's directives (one per line, "//" line comments, blank and
// comment-only lines ignored). Throws CommandLineError on any problem: the
// file can't be opened, a line is malformed, '@' appears inside the file, or
// a bare path line appears anywhere but the first non-comment line.
CommandFileResult LoadCommandFile(const std::wstring& atValue);

} // namespace tdg
