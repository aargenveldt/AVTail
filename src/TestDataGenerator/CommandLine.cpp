#include "CommandLine.h"

#include <windows.h>

#include <cwctype>
#include <vector>

#include "CommandFile.h"
#include "Encoding.h"
#include "ParamDispatch.h"

namespace tdg {

namespace {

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

namespace {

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

struct AtReferenceExtraction {
    bool found = false;
    std::wstring atValue;
};

// Finds the (at most one) '@' command-file reference among `tokens`, in any
// of its accepted forms - bare "@...", "-@..." or "/@...", with the value
// glued directly on, introduced by '=', or given as the following token -
// and removes the matched token(s) from `tokens`. Unlike every other
// parameter, '@' has no long form and can appear at any position, even
// before the file path.
AtReferenceExtraction ExtractAtReference(std::vector<std::wstring>& tokens) {
    AtReferenceExtraction result;
    for (size_t i = 0; i < tokens.size();) {
        const std::wstring& token = tokens[i];
        size_t pos = 0;
        if (!token.empty() && (token[0] == L'-' || token[0] == L'/')) {
            pos = 1;
        }
        if (pos >= token.size() || token[pos] != L'@') {
            ++i;
            continue;
        }
        if (result.found) {
            throw CommandLineError("multiple '@' command-file references are not supported");
        }
        result.found = true;
        ++pos;

        std::wstring inlineValue = token.substr(pos);
        if (!inlineValue.empty() && inlineValue[0] == L'=') {
            inlineValue.erase(0, 1);
        }
        const size_t trimStart = inlineValue.find_first_not_of(L" \t");
        inlineValue = (trimStart == std::wstring::npos) ? std::wstring() : inlineValue.substr(trimStart);

        size_t consumedCount = 1;
        if (inlineValue.empty()) {
            if (i + 1 >= tokens.size()) {
                throw CommandLineError("parameter '@' requires a value");
            }
            inlineValue = tokens[i + 1];
            consumedCount = 2;
        }

        result.atValue = inlineValue;
        tokens.erase(tokens.begin() + static_cast<std::ptrdiff_t>(i),
                     tokens.begin() + static_cast<std::ptrdiff_t>(i + consumedCount));
        // Don't advance i - keep scanning from here so a second '@' (now
        // shifted into this position, if present) is still found and
        // rejected above.
    }
    return result;
}

} // namespace

ParseResult ParseCommandLine() {
    const std::wstring commandLine = GetCommandLineW();
    const size_t argsStart = SkipProgramName(commandLine);
    std::vector<std::wstring> tokens = Tokenize(commandLine.substr(argsStart));

    if (tokens.empty()) {
        return ParseResult{ParseOutcome::NoArguments, {}};
    }

    const AtReferenceExtraction atRef = ExtractAtReference(tokens);

    Options options;
    bool havePath = false;
    bool sawPositionalCliToken = false;

    if (atRef.found) {
        const CommandFileResult fileResult = LoadCommandFile(atRef.atValue);
        if (fileResult.helpRequested) {
            return ParseResult{ParseOutcome::HelpRequested, {}};
        }
        options = fileResult.options;
        havePath = fileResult.hasFilePath;
    }

    size_t i = 0;
    while (i < tokens.size()) {
        const std::wstring& token = tokens[i];
        const IdentifierSplit split = SplitIdentifier(token);

        if (!split.isLong && !split.isShort) {
            // The command line's own path, if given, always overrides a
            // command file's - but only one such bare argument is allowed.
            if (sawPositionalCliToken) {
                throw CommandLineError("unexpected extra argument '" + WideToAnsi(token) + "'");
            }
            options.filePath = token;
            sawPositionalCliToken = true;
            havePath = true;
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

        if (!havePath) {
            throw CommandLineError("the target file path must be the first argument");
        }

        ++i;

        if (IsSwitch(kind)) {
            if (split.hasInlineValue) {
                throw CommandLineError("parameter '" + WideToAnsi(split.identifier) + "' does not take a value");
            }
            ApplySwitch(kind, options);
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

        ApplyValueDirective(kind, value, options);
    }

    if (!havePath) {
        throw CommandLineError("missing required target file path");
    }

    return ParseResult{ParseOutcome::Options, options};
}

} // namespace tdg
