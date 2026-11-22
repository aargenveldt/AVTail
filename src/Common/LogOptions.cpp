#include "LogOptions.h"

#include <windows.h>

#include <cmath>
#include <cwchar>
#include <cwctype>

namespace avtail::log {

namespace {

std::wstring TrimmedUpper(const std::wstring& text) {
    const std::size_t first = text.find_first_not_of(L" \t");
    if (first == std::wstring::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(L" \t");
    std::wstring result = text.substr(first, last - first + 1);
    CharUpperBuffW(result.data(), static_cast<DWORD>(result.size()));
    return result;
}

}  // namespace

std::optional<Level> ParseLevel(const std::wstring& text) {
    struct Name {
        const wchar_t* shortName;
        const wchar_t* longName;
        Level level;
    };
    static const Name kNames[] = {
        {L"ERR", L"ERROR", Level::Err}, {L"WRN", L"WARNING", Level::Wrn}, {L"INF", L"INFO", Level::Inf},
        {L"DBG", L"DEBUG", Level::Dbg}, {L"TRC", L"TRACE", Level::Trc},   {L"VBS", L"VERBOSE", Level::Vbs},
    };
    const std::wstring upper = TrimmedUpper(text);
    for (const Name& name : kNames) {
        if (upper == name.shortName || upper == name.longName) {
            return name.level;
        }
    }
    return std::nullopt;
}

const wchar_t* LevelName(Level level) {
    switch (level) {
        case Level::Err: return L"Err";
        case Level::Wrn: return L"Wrn";
        case Level::Inf: return L"Inf";
        case Level::Dbg: return L"Dbg";
        case Level::Trc: return L"Trc";
        case Level::Vbs: return L"Vbs";
    }
    return L"?";
}

std::optional<std::uint64_t> ParseByteSize(const std::wstring& text) {
    const std::wstring upper = TrimmedUpper(text);
    // Zahl: nur Ziffern, Punkt, Exponent und Vorzeichen - wcstod liesse
    // sonst auch "inf", "nan" oder Hexadezimales zu.
    std::size_t numberEnd = 0;
    while (numberEnd < upper.size()) {
        const wchar_t ch = upper[numberEnd];
        const bool exponentSign = (ch == L'+' || ch == L'-') && numberEnd > 0 && upper[numberEnd - 1] == L'E';
        if (std::iswdigit(ch) || ch == L'.' || ch == L'E' || exponentSign) {
            ++numberEnd;
        } else {
            break;
        }
    }
    const std::wstring number = upper.substr(0, numberEnd);
    std::wstring unit = upper.substr(numberEnd);
    const std::size_t unitStart = unit.find_first_not_of(L" \t");
    unit = unitStart == std::wstring::npos ? std::wstring() : unit.substr(unitStart);
    if (number.empty() || (!std::iswdigit(number[0]) && number[0] != L'.')) {
        return std::nullopt;
    }

    wchar_t* end = nullptr;
    const double value = std::wcstod(number.c_str(), &end);
    if (end != number.c_str() + number.size() || !std::isfinite(value) || value <= 0) {
        return std::nullopt;
    }

    double factor = 1;
    if (unit.empty() || unit == L"B") {
        factor = 1;
    } else if (unit == L"KB") {
        factor = 1024.0;
    } else if (unit == L"MB") {
        factor = 1024.0 * 1024;
    } else if (unit == L"GB") {
        factor = 1024.0 * 1024 * 1024;
    } else {
        return std::nullopt;
    }
    const double bytes = std::ceil(value * factor);
    constexpr double kLimit = 1024.0 * 1024 * 1024 * 1024 * 1024;  // 1 PiB.
    if (!(bytes >= 1) || bytes > kLimit) {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(bytes);
}

std::optional<int> ParseGenerations(const std::wstring& text) {
    const std::wstring trimmed = TrimmedUpper(text);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (const wchar_t ch : trimmed) {
        if (!std::iswdigit(ch)) {
            return std::nullopt;
        }
        if (value <= kMaxGenerations) {
            value = value * 10 + static_cast<std::uint64_t>(ch - L'0');
        }
    }
    return ClampGenerations(value);
}

int ClampGenerations(std::uint64_t value) {
    return value > static_cast<std::uint64_t>(kMaxGenerations) ? kMaxGenerations : static_cast<int>(value);
}

}  // namespace avtail::log
