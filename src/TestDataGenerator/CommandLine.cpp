#include "CommandLine.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <vector>

#include "Encoding.h"

namespace tdg {

namespace {

enum class ParamKind { Pattern, Overwrite, Force, Size, Append, CycleTime, LineEnd, InitialLineNumber, Help, Unknown };

ParamKind IdentifyShort(wchar_t c) {
    switch (c) {
    case L'p': return ParamKind::Pattern;
    case L'o': return ParamKind::Overwrite;
    case L'f': return ParamKind::Force;
    case L's': return ParamKind::Size;
    case L'a': return ParamKind::Append;
    case L'c': return ParamKind::CycleTime;
    case L'l': return ParamKind::LineEnd;
    case L'i': return ParamKind::InitialLineNumber;
    case L'h':
    case L'?': return ParamKind::Help;
    default: return ParamKind::Unknown;
    }
}

ParamKind IdentifyLong(const std::wstring& word) {
    if (word == L"pattern") return ParamKind::Pattern;
    if (word == L"overwrite") return ParamKind::Overwrite;
    if (word == L"force") return ParamKind::Force;
    if (word == L"size") return ParamKind::Size;
    if (word == L"append") return ParamKind::Append;
    if (word == L"cycletime") return ParamKind::CycleTime;
    if (word == L"lineend") return ParamKind::LineEnd;
    if (word == L"initallinenumber") return ParamKind::InitialLineNumber;
    if (word == L"help") return ParamKind::Help;
    return ParamKind::Unknown;
}

bool IsSwitch(ParamKind kind) {
    return kind == ParamKind::Overwrite || kind == ParamKind::Force || kind == ParamKind::Append ||
           kind == ParamKind::Help;
}

std::wstring ToUpper(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        out += static_cast<wchar_t>(towupper(c));
    }
    return out;
}

std::wstring ToLower(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        out += static_cast<wchar_t>(towlower(c));
    }
    return out;
}

void SkipWhitespace(const std::wstring& s, size_t& pos) {
    while (pos < s.size() && iswspace(s[pos])) {
        ++pos;
    }
}

// Reads a token starting at `pos`, honoring the value-quoting rules (quotes
// are optional; a doubled "" inside a quoted section is a literal quote).
// Stops (without consuming) at end-of-string, at unquoted whitespace, or at
// an unquoted occurrence of `extraStop` (unless `extraStop` is L'\0').
std::wstring ReadToken(const std::wstring& s, size_t& pos, wchar_t extraStop) {
    std::wstring out;
    bool inQuotes = false;
    while (pos < s.size()) {
        const wchar_t c = s[pos];
        if (!inQuotes && iswspace(c)) {
            break;
        }
        if (!inQuotes && extraStop != L'\0' && c == extraStop) {
            break;
        }
        if (c == L'"') {
            if (inQuotes && pos + 1 < s.size() && s[pos + 1] == L'"') {
                out += L'"';
                pos += 2;
                continue;
            }
            inQuotes = !inQuotes;
            ++pos;
            continue;
        }
        out += c;
        ++pos;
    }
    return out;
}

// Skips the program-name token at the start of GetCommandLineW()'s text,
// using the (simpler, non-escaping) rule Windows itself uses for argv[0]:
// quoted up to the next '"', otherwise up to the first whitespace.
size_t SkipProgramName(const std::wstring& s) {
    size_t pos = 0;
    if (pos < s.size() && s[pos] == L'"') {
        ++pos;
        while (pos < s.size() && s[pos] != L'"') {
            ++pos;
        }
        if (pos < s.size()) {
            ++pos; // closing quote
        }
    } else {
        while (pos < s.size() && !iswspace(s[pos])) {
            ++pos;
        }
    }
    return pos;
}

long long ParseSignedInt(const std::wstring& text, const char* what) {
    const bool negative = !text.empty() && text[0] == L'-';
    const std::wstring digits = negative ? text.substr(1) : text;
    if (digits.empty() || !std::all_of(digits.begin(), digits.end(), [](wchar_t c) { return iswdigit(c) != 0; })) {
        throw CommandLineError(std::string("invalid ") + what + " '" + WideToAnsi(text) + "': expected an integer");
    }
    return std::wcstoll(text.c_str(), nullptr, 10);
}

uint64_t ParseSize(const std::wstring& text) {
    size_t i = 0;
    bool sawDot = false;
    while (i < text.size() && (iswdigit(text[i]) || (text[i] == L'.' && !sawDot))) {
        if (text[i] == L'.') {
            sawDot = true;
        }
        ++i;
    }
    if (i == 0) {
        throw CommandLineError("invalid --size value '" + WideToAnsi(text) + "': expected a number");
    }
    const std::wstring numberPart = text.substr(0, i);
    const std::wstring unitPart = ToUpper(text.substr(i));

    double multiplier = 1.0;
    if (unitPart.empty() || unitPart == L"B") {
        multiplier = 1.0;
    } else if (unitPart == L"KB") {
        multiplier = 1024.0;
    } else if (unitPart == L"MB") {
        multiplier = 1024.0 * 1024.0;
    } else if (unitPart == L"GB") {
        multiplier = 1024.0 * 1024.0 * 1024.0;
    } else {
        throw CommandLineError("invalid --size unit '" + WideToAnsi(unitPart) + "': expected KB, MB or GB");
    }

    const double value = std::wcstod(numberPart.c_str(), nullptr);
    const double bytes = value * multiplier;
    if (bytes < 0.0) {
        throw CommandLineError("--size must not be negative");
    }
    return static_cast<uint64_t>(bytes);
}

int ParseSingleCycleTimeMs(const std::wstring& text) {
    if (text.empty()) {
        throw CommandLineError("invalid --cycletime value: empty");
    }
    const std::wstring lower = ToLower(text);
    std::wstring numberPart;
    double multiplierToMs;
    if (lower.size() >= 2 && lower.compare(lower.size() - 2, 2, L"ms") == 0) {
        numberPart = text.substr(0, text.size() - 2);
        multiplierToMs = 1.0;
    } else if (!lower.empty() && lower.back() == L's') {
        numberPart = text.substr(0, text.size() - 1);
        multiplierToMs = 1000.0;
    } else {
        numberPart = text;
        multiplierToMs = 1000.0;
    }
    if (numberPart.empty()) {
        throw CommandLineError("invalid --cycletime value '" + WideToAnsi(text) + "': expected a number");
    }
    const double value = std::wcstod(numberPart.c_str(), nullptr);
    const double ms = value * multiplierToMs;
    if (ms < 0.0) {
        throw CommandLineError("--cycletime must not be negative");
    }
    return static_cast<int>(std::lround(ms));
}

CycleTimeRange ParseCycleTime(const std::wstring& text) {
    const size_t comma = text.find(L',');
    const std::wstring first = (comma == std::wstring::npos) ? text : text.substr(0, comma);
    const std::wstring second = (comma == std::wstring::npos) ? text : text.substr(comma + 1);
    int a = ParseSingleCycleTimeMs(first);
    int b = ParseSingleCycleTimeMs(second);
    if (a > b) {
        std::swap(a, b);
    }
    return CycleTimeRange{a, b};
}

LineEnding ParseLineEnding(const std::wstring& text) {
    const std::wstring upper = ToUpper(text);
    if (upper == L"CRLF") return LineEnding::CRLF;
    if (upper == L"LF") return LineEnding::LF;
    if (upper == L"CR") return LineEnding::CR;
    throw CommandLineError("invalid --lineend value '" + WideToAnsi(text) + "': expected LF, CR or CRLF");
}

} // namespace

// Splits an already-resolved (quote-unescaped) argument into its identifier
// and, if present as "...=value" (also already unescaped), inline value.
// Marker/`=` detection only has to look at plain characters here because
// quote removal already happened in Tokenize() - this is what lets a shell
// that wraps a WHOLE "--flag=value" argument in outer quotes (common when
// the value contains spaces) still be recognized correctly.
struct IdentifierSplit {
    bool isLong = false;
    bool isShort = false;
    std::wstring identifier;
    bool hasInlineValue = false;
    std::wstring inlineValue;
};

IdentifierSplit SplitIdentifier(const std::wstring& token) {
    IdentifierSplit result;
    size_t markerLen = 0;
    if (token.size() >= 2 && token[0] == L'-' && token[1] == L'-') {
        result.isLong = true;
        markerLen = 2;
    } else if (!token.empty() && (token[0] == L'-' || token[0] == L'/')) {
        result.isShort = true;
        markerLen = 1;
    } else {
        return result; // not an identifier at all
    }

    const size_t equals = token.find(L'=', markerLen);
    if (equals == std::wstring::npos) {
        result.identifier = token.substr(markerLen);
    } else {
        result.identifier = token.substr(markerLen, equals - markerLen);
        result.inlineValue = token.substr(equals + 1);
        result.hasInlineValue = true;
    }
    return result;
}

// Splits the process's raw command line (minus the program name) into fully
// quote-unescaped tokens on unquoted whitespace.
std::vector<std::wstring> Tokenize(const std::wstring& commandLine) {
    std::vector<std::wstring> tokens;
    size_t pos = 0;
    while (true) {
        SkipWhitespace(commandLine, pos);
        if (pos >= commandLine.size()) {
            break;
        }
        tokens.push_back(ReadToken(commandLine, pos, L'\0'));
    }
    return tokens;
}

ParseResult ParseCommandLine() {
    const std::wstring commandLine = GetCommandLineW();
    const size_t argsStart = SkipProgramName(commandLine);
    const std::vector<std::wstring> tokens = Tokenize(commandLine.substr(argsStart));

    if (tokens.empty()) {
        return ParseResult{ParseOutcome::NoArguments, {}};
    }

    Options options;
    bool sawFilePath = false;
    size_t i = 0;

    while (i < tokens.size()) {
        const std::wstring& token = tokens[i];
        const IdentifierSplit split = SplitIdentifier(token);

        if (!split.isLong && !split.isShort) {
            // Only valid as the very first argument (the target file path).
            if (sawFilePath) {
                throw CommandLineError("unexpected extra argument '" + WideToAnsi(token) + "'");
            }
            options.filePath = token;
            sawFilePath = true;
            ++i;
            continue;
        }

        const ParamKind kind = split.isLong
                                    ? IdentifyLong(split.identifier)
                                    : (split.identifier.size() == 1 ? IdentifyShort(split.identifier[0]) : ParamKind::Unknown);
        if (kind == ParamKind::Unknown) {
            throw CommandLineError("unknown parameter '" + std::string(split.isLong ? "--" : "-") +
                                    WideToAnsi(split.identifier) + "'");
        }

        // -h/-?/--help is available regardless of position, even with no
        // file path at all.
        if (kind == ParamKind::Help) {
            return ParseResult{ParseOutcome::HelpRequested, {}};
        }

        if (!sawFilePath) {
            throw CommandLineError("the target file path must be the first argument");
        }

        ++i;

        if (IsSwitch(kind)) {
            if (split.hasInlineValue) {
                throw CommandLineError("parameter '" + WideToAnsi(split.identifier) + "' does not take a value");
            }
            switch (kind) {
            case ParamKind::Overwrite: options.overwrite = true; break;
            case ParamKind::Force: options.force = true; break;
            case ParamKind::Append: options.append = true; break;
            default: break;
            }
            continue;
        }

        std::wstring value;
        if (split.hasInlineValue) {
            value = split.inlineValue;
        } else {
            if (i >= tokens.size()) {
                throw CommandLineError("parameter '" + WideToAnsi(split.identifier) + "' requires a value");
            }
            value = tokens[i];
            ++i;
        }

        switch (kind) {
        case ParamKind::Pattern: options.pattern = value; break;
        case ParamKind::Size: options.targetSizeBytes = ParseSize(value); break;
        case ParamKind::CycleTime: options.cycleTime = ParseCycleTime(value); break;
        case ParamKind::LineEnd: options.lineEnding = ParseLineEnding(value); break;
        case ParamKind::InitialLineNumber:
            options.hasInitialLineNumber = true;
            options.initialLineNumber = ParseSignedInt(value, "--initallinenumber value");
            break;
        default: break;
        }
    }

    if (!sawFilePath) {
        throw CommandLineError("missing required target file path");
    }

    return ParseResult{ParseOutcome::Options, options};
}

} // namespace tdg
