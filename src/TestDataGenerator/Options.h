#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "FileEncoding.h"

namespace tdg {

enum class LineEnding { CRLF, LF, CR };

struct CycleTimeRange {
    int minMs = 1000;
    int maxMs = 1000;
};

// Parsed and validated command-line options. See CommandLine.h for parsing.
struct Options {
    std::wstring filePath;
    std::wstring pattern = L"{timestamp} - {llevel} [{thread:5}] - {text:20-200}";
    bool overwrite = false;
    bool force = false; // skip the overwrite confirmation prompt, assuming "yes"
    uint64_t targetSizeBytes = 1024ull * 1024ull; // 1.0 MiB, see --size
    bool append = false;
    CycleTimeRange cycleTime;
    LineEnding lineEnding = LineEnding::CRLF;
    bool hasInitialLineNumber = false;
    long long initialLineNumber = 1; // -i/--initallinenumber
    std::optional<FileEncodingSpec> encoding; // -e/--encoding; nullopt = DefaultOutputEncoding() at runtime
    bool help = false;
};

} // namespace tdg
