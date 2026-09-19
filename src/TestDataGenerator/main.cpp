#include <windows.h>

#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

#include "CommandLine.h"
#include "Console.h"
#include "Encoding.h"
#include "Options.h"
#include "Pattern.h"

using namespace tdg;

namespace {

std::string LineEndingBytes(LineEnding le) {
    switch (le) {
    case LineEnding::CRLF: return "\r\n";
    case LineEnding::LF: return "\n";
    case LineEnding::CR: return "\r";
    }
    return "\r\n";
}

bool NeedsLeadingLineBreakBeforeAppend(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size == 0) {
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    in.seekg(-1, std::ios::end);
    char last = 0;
    in.read(&last, 1);
    return last != '\n' && last != '\r';
}

// Writes lines until `targetSizeBytes` is reached or exceeded. The very line
// that crosses the target is sized (via its last {text} placeholder, if any)
// to land as close to it as possible without going below that placeholder's
// minimum length.
void GenerateToTargetSize(std::ofstream& out, const CompiledPattern& pattern, GenerationState& state,
                           uint64_t targetSizeBytes, const std::string& eol) {
    if (targetSizeBytes == 0) {
        return;
    }
    uint64_t written = 0;
    while (true) {
        RenderedLine skeleton = RenderLineSkeleton(pattern, state);
        const uint64_t overhead = static_cast<uint64_t>(RenderedLineLength(skeleton)) + eol.size();
        const uint64_t remaining = (written < targetSizeBytes) ? (targetSizeBytes - written) : 0;

        long long forcedLastTextLen = -1;
        bool isFinalLine = false;
        if (pattern.hasTextSegment) {
            const Segment& lastText = pattern.segments[pattern.lastTextSegmentIndex];
            const long long neededTextLen = static_cast<long long>(remaining) - static_cast<long long>(overhead);
            if (neededTextLen <= static_cast<long long>(lastText.textFormat.maxLen)) {
                forcedLastTextLen = std::max<long long>(neededTextLen, static_cast<long long>(lastText.textFormat.minLen));
                isFinalLine = true;
            }
        }
        FillTextPlaceholders(pattern, skeleton, state.rng, forcedLastTextLen);

        const std::string line = Concat(skeleton);
        out << line << eol;
        written += line.size() + eol.size();

        if (isFinalLine || (!pattern.hasTextSegment && written >= targetSizeBytes)) {
            break;
        }
    }
}

void AppendLoop(std::ofstream& out, const CompiledPattern& pattern, GenerationState& state,
                 const CycleTimeRange& cycleTime, const std::string& eol) {
    std::uniform_int_distribution<int> waitDist(cycleTime.minMs, cycleTime.maxMs);
    while (true) {
        RenderedLine skeleton = RenderLineSkeleton(pattern, state);
        FillTextPlaceholders(pattern, skeleton, state.rng, -1);
        out << Concat(skeleton) << eol;
        out.flush();

        if (WaitForCycleOrKeyPress(waitDist(state.rng))) {
            break;
        }
    }
}

} // namespace

int main() {
    // _O_U16TEXT lets std::wcout render non-ASCII text correctly on a real
    // console, but a redirected/piped stream isn't a console at all -
    // switching it to U16TEXT there would emit raw UTF-16 bytes instead of
    // text, so only do it when actually attached to one. stdin is only ever
    // read narrow (see Console::PromptOverwrite), so it needs no such switch.
    if (_isatty(_fileno(stdout))) {
        _setmode(_fileno(stdout), _O_U16TEXT);
    }

    PrintBanner();

    ParseResult parseResult;
    try {
        parseResult = ParseCommandLine();
    } catch (const CommandLineError& e) {
        std::wcout << L"Error: " << AnsiToWide(e.what()) << L"\n";
        PrintTimestamped(L"End.");
        return 1;
    }

    if (parseResult.outcome == ParseOutcome::NoArguments) {
        PrintNoArgumentsHint();
        PrintTimestamped(L"End.");
        return 0;
    }
    if (parseResult.outcome == ParseOutcome::HelpRequested) {
        PrintHelp();
        PrintTimestamped(L"End.");
        return 0;
    }

    const Options& options = parseResult.options;
    const std::filesystem::path targetPath(options.filePath);

    const std::filesystem::path parentDir = targetPath.parent_path();
    if (!parentDir.empty()) {
        std::error_code ec;
        if (!std::filesystem::is_directory(parentDir, ec)) {
            std::wcout << L"Error: target directory does not exist: " << parentDir.wstring() << L"\n";
            PrintTimestamped(L"End.");
            return 1;
        }
    }

    CompiledPattern pattern;
    try {
        pattern = CompilePattern(options.pattern);
    } catch (const PatternError& e) {
        std::wcout << L"Error: invalid pattern: " << AnsiToWide(e.what()) << L"\n";
        PrintTimestamped(L"End.");
        return 1;
    }

    std::wcout << L"Target file: " << options.filePath << L"\n";

    std::error_code existsEc;
    const bool exists = std::filesystem::is_regular_file(targetPath, existsEc);

    bool willGenerate = false;
    bool proceedToAppend = false;

    if (!exists) {
        std::wcout << L"File does not exist; a new file will be generated.\n";
        willGenerate = true;
        proceedToAppend = options.append;
    } else if (options.overwrite) {
        if (options.force || PromptOverwrite(options.filePath)) {
            std::wcout << L"File exists; it will be deleted and regenerated.\n";
            willGenerate = true;
            proceedToAppend = options.append;
        } else {
            std::wcout << L"Overwrite declined; the file is left unchanged.\n";
            PrintTimestamped(L"End.");
            return 1;
        }
    } else {
        std::wcout << L"File already exists.\n";
        if (options.append) {
            proceedToAppend = true;
        } else {
            std::wcout << L"Append mode was not requested (-a/--append); nothing to do.\n";
            PrintTimestamped(L"End.");
            return 0;
        }
    }

    GenerationState state;
    state.rng.seed(std::random_device{}());
    InitializeThreadPools(pattern, state.rng);
    const std::string eol = LineEndingBytes(options.lineEnding);

    if (willGenerate) {
        // {line}'s own ",m" wins for generation; -i/--initallinenumber only
        // steps in as its substitute when the pattern didn't give one.
        state.lineNumber = pattern.hasLineStartOverride
                                ? pattern.lineStartOverride
                                : (options.hasInitialLineNumber ? options.initialLineNumber : 1);

        std::wcout << L"Target size: " << options.targetSizeBytes << L" bytes\n";
        std::wcout << L"Pattern: " << options.pattern << L"\n";
        PrintTimestamped(L"Start of generation...");
        {
            std::ofstream out(targetPath, std::ios::binary | std::ios::trunc);
            if (!out) {
                std::wcout << L"Error: could not open file for writing.\n";
                PrintTimestamped(L"End.");
                return 1;
            }
            GenerateToTargetSize(out, pattern, state, options.targetSizeBytes, eol);
        }
        PrintTimestamped(L"End of generation");
    }

    if (proceedToAppend) {
        // -i/--initallinenumber always wins for the append phase's starting
        // number when given - even overriding a natural continuation from
        // generation. Otherwise: continue where generation left off (state
        // .lineNumber already holds that "next number" after the loop
        // above), or fall back to the pattern's ",m" / the default of 1 when
        // no generation happened in this run.
        if (options.hasInitialLineNumber) {
            state.lineNumber = options.initialLineNumber;
        } else if (!willGenerate) {
            state.lineNumber = pattern.hasLineStartOverride ? pattern.lineStartOverride : 1;
        }

        std::wcout << L"Entering append mode. Cycle time: " << options.cycleTime.minMs << L"ms - "
                    << options.cycleTime.maxMs << L"ms. Press any key to stop.\n";
        std::ofstream out(targetPath, std::ios::binary | std::ios::app);
        if (!out) {
            std::wcout << L"Error: could not open file for appending.\n";
            PrintTimestamped(L"End.");
            return 1;
        }
        if (!willGenerate && NeedsLeadingLineBreakBeforeAppend(targetPath)) {
            out << eol;
        }
        AppendLoop(out, pattern, state, options.cycleTime, eol);
    }

    PrintTimestamped(L"End.");
    return 0;
}
