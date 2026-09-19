#include "CommandFile.h"

#include <cwctype>
#include <optional>
#include <vector>

#include "Encoding.h"
#include "FileEncoding.h"
#include "ParamDispatch.h"

namespace tdg {

namespace {

// Unescapes optional surrounding double quotes (with "" as a literal-quote
// escape inside them), applied across the WHOLE string - unlike the
// command-line tokenizer's ReadToken, this never stops at whitespace, since
// a command-file value runs to the end of its line rather than to the next
// unquoted space.
std::wstring UnescapeQuotedValue(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    bool inQuotes = false;
    size_t i = 0;
    while (i < s.size()) {
        const wchar_t c = s[i];
        if (c == L'"') {
            if (inQuotes && i + 1 < s.size() && s[i + 1] == L'"') {
                out += L'"';
                i += 2;
                continue;
            }
            inQuotes = !inQuotes;
            ++i;
            continue;
        }
        out += c;
        ++i;
    }
    return out;
}

std::vector<std::wstring> SplitLines(const std::wstring& text) {
    std::vector<std::wstring> lines;
    size_t start = 0;
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == L'\r' || text[i] == L'\n') {
            lines.push_back(text.substr(start, i - start));
            if (text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') {
                ++i;
            }
            ++i;
            start = i;
        } else {
            ++i;
        }
    }
    lines.push_back(text.substr(start));
    return lines;
}

// Strips a "// ..." line comment (wherever "//" occurs, not quote-aware) and
// trims the remainder; blank and comment-only lines come back empty and are
// skipped by the caller, same as any other ignored line.
std::wstring StripCommentAndTrim(const std::wstring& line) {
    const size_t commentPos = line.find(L"//");
    const std::wstring content = (commentPos == std::wstring::npos) ? line : line.substr(0, commentPos);
    constexpr const wchar_t* kWhitespace = L" \t\r\n\f\v";
    const size_t first = content.find_first_not_of(kWhitespace);
    if (first == std::wstring::npos) {
        return L"";
    }
    const size_t last = content.find_last_not_of(kWhitespace);
    return content.substr(first, last - first + 1);
}

struct FileLineDirective {
    bool isPositionalPath = false;
    bool isLong = false;
    ParamKind kind = ParamKind::Unknown;
    std::wstring rawIdentifier; // for error messages
    bool hasValue = false;
    std::wstring value;
};

// Parses one already comment-stripped, trimmed, non-empty command-file line.
// Unlike a command-line token, a value (once its separator is found) runs to
// the end of the line rather than stopping at whitespace - "ein Parameter
// pro Zeile" is exactly what makes quoting unnecessary here.
FileLineDirective ParseFileLine(const std::wstring& line) {
    FileLineDirective result;

    size_t markerLen = 0;
    bool isLong = false;
    if (line.size() >= 2 && line[0] == L'-' && line[1] == L'-') {
        isLong = true;
        markerLen = 2;
    } else if (!line.empty() && (line[0] == L'-' || line[0] == L'/')) {
        markerLen = 1;
    }

    if (markerLen < line.size() && line[markerLen] == L'@') {
        throw CommandLineError("the '@' parameter is not allowed inside a command file");
    }

    if (markerLen == 0) {
        result.isPositionalPath = true;
        result.value = UnescapeQuotedValue(line);
        return result;
    }

    size_t idEnd = markerLen;
    while (idEnd < line.size() && line[idEnd] != L'=' && !iswspace(line[idEnd])) {
        ++idEnd;
    }
    result.isLong = isLong;
    result.rawIdentifier = line.substr(markerLen, idEnd - markerLen);
    result.kind = isLong ? IdentifyLong(result.rawIdentifier)
                          : (result.rawIdentifier.size() == 1 ? IdentifyShort(result.rawIdentifier[0]) : ParamKind::Unknown);

    if (idEnd < line.size() && line[idEnd] == L'=') {
        result.hasValue = true;
        result.value = UnescapeQuotedValue(line.substr(idEnd + 1));
    } else if (idEnd < line.size()) {
        size_t valueStart = idEnd;
        while (valueStart < line.size() && iswspace(line[valueStart])) {
            ++valueStart;
        }
        if (valueStart < line.size()) {
            result.hasValue = true;
            result.value = UnescapeQuotedValue(line.substr(valueStart));
        }
    }

    return result;
}

} // namespace

CommandFileResult LoadCommandFile(const std::wstring& atValue) {
    std::wstring pathText = atValue;
    std::optional<FileEncodingSpec> hint;
    {
        const size_t lastComma = atValue.rfind(L',');
        if (lastComma != std::wstring::npos) {
            FileEncodingSpec spec;
            if (TryParseFileEncoding(atValue.substr(lastComma + 1), spec)) {
                pathText = atValue.substr(0, lastComma);
                hint = spec;
            }
        }
    }
    if (pathText.empty()) {
        throw CommandLineError("'@' requires a command file path");
    }

    const std::wstring content = ReadAndDecodeTextFile(pathText, hint);

    CommandFileResult result;
    bool sawFirstContentLine = false;

    for (const std::wstring& rawLine : SplitLines(content)) {
        const std::wstring line = StripCommentAndTrim(rawLine);
        if (line.empty()) {
            continue; // blank and comment-only lines are ignored
        }

        const FileLineDirective directive = ParseFileLine(line);

        if (!sawFirstContentLine) {
            sawFirstContentLine = true;
            if (directive.isPositionalPath) {
                result.hasFilePath = true;
                result.options.filePath = directive.value;
                continue;
            }
        } else if (directive.isPositionalPath) {
            throw CommandLineError(
                "the target file path, if given in a command file, must be on its first non-comment line");
        }

        if (directive.kind == ParamKind::Unknown) {
            throw CommandLineError("unknown parameter '" + std::string(directive.isLong ? "--" : "-") +
                                    WideToAnsi(directive.rawIdentifier) + "' in command file");
        }
        if (directive.kind == ParamKind::Help) {
            result.helpRequested = true;
            continue;
        }
        if (IsSwitch(directive.kind)) {
            if (directive.hasValue) {
                throw CommandLineError("parameter '" + WideToAnsi(directive.rawIdentifier) +
                                        "' does not take a value (in command file)");
            }
            ApplySwitch(directive.kind, result.options);
            continue;
        }
        if (!directive.hasValue) {
            throw CommandLineError("parameter '" + WideToAnsi(directive.rawIdentifier) +
                                    "' requires a value (in command file)");
        }
        ApplyValueDirective(directive.kind, directive.value, result.options);
    }

    return result;
}

} // namespace tdg
