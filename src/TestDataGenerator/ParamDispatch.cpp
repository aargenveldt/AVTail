#include "ParamDispatch.h"

#include <algorithm>
#include <cmath>
#include <cwctype>

#include "Encoding.h"
#include "FileEncoding.h"

namespace tdg {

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
    case L'e': return ParamKind::Encoding;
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
    if (word == L"encoding") return ParamKind::Encoding;
    if (word == L"help") return ParamKind::Help;
    return ParamKind::Unknown;
}

bool IsSwitch(ParamKind kind) {
    return kind == ParamKind::Overwrite || kind == ParamKind::Force || kind == ParamKind::Append ||
           kind == ParamKind::Help;
}

std::wstring ToUpperAscii(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        out += static_cast<wchar_t>(towupper(c));
    }
    return out;
}

std::wstring ToLowerAscii(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        out += static_cast<wchar_t>(towlower(c));
    }
    return out;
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
    const std::wstring unitPart = ToUpperAscii(text.substr(i));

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

namespace {

int ParseSingleCycleTimeMs(const std::wstring& text) {
    if (text.empty()) {
        throw CommandLineError("invalid --cycletime value: empty");
    }
    const std::wstring lower = ToLowerAscii(text);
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

} // namespace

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
    const std::wstring upper = ToUpperAscii(text);
    if (upper == L"CRLF") return LineEnding::CRLF;
    if (upper == L"LF") return LineEnding::LF;
    if (upper == L"CR") return LineEnding::CR;
    throw CommandLineError("invalid --lineend value '" + WideToAnsi(text) + "': expected LF, CR or CRLF");
}

void ApplySwitch(ParamKind kind, Options& options) {
    switch (kind) {
    case ParamKind::Overwrite: options.overwrite = true; break;
    case ParamKind::Force: options.force = true; break;
    case ParamKind::Append: options.append = true; break;
    default: break; // Help: handled by callers before reaching here
    }
}

void ApplyValueDirective(ParamKind kind, const std::wstring& value, Options& options) {
    switch (kind) {
    case ParamKind::Pattern: options.pattern = value; break;
    case ParamKind::Size: options.targetSizeBytes = ParseSize(value); break;
    case ParamKind::CycleTime: options.cycleTime = ParseCycleTime(value); break;
    case ParamKind::LineEnd: options.lineEnding = ParseLineEnding(value); break;
    case ParamKind::InitialLineNumber:
        options.hasInitialLineNumber = true;
        options.initialLineNumber = ParseSignedInt(value, "--initallinenumber value");
        break;
    case ParamKind::Encoding: options.encoding = ParseOutputEncoding(value); break;
    default: break;
    }
}

} // namespace tdg
