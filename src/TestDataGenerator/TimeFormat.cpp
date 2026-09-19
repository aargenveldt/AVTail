#include "TimeFormat.h"

#include <cwctype>

namespace tdg {

namespace {

constexpr long long kTicksPerSecond = 10'000'000LL;

ULARGE_INTEGER ToUInt64(const FILETIME& ft) {
    ULARGE_INTEGER value;
    value.LowPart = ft.dwLowDateTime;
    value.HighPart = ft.dwHighDateTime;
    return value;
}

PreciseTime MakePreciseTime(const FILETIME& utcFileTime, const FILETIME& targetFileTime) {
    PreciseTime result;
    FileTimeToSystemTime(&targetFileTime, &result.calendar);
    result.ticks100ns = static_cast<long long>(ToUInt64(targetFileTime).QuadPart % kTicksPerSecond);

    const long long utcTicks = static_cast<long long>(ToUInt64(utcFileTime).QuadPart);
    const long long targetTicks = static_cast<long long>(ToUInt64(targetFileTime).QuadPart);
    result.utcOffsetMinutes = static_cast<int>((targetTicks - utcTicks) / (kTicksPerSecond * 60));
    return result;
}

// Appends `value` as a decimal number, zero-padded to `width` digits.
void AppendPadded(std::wstring& out, long value, int width) {
    std::wstring digits = std::to_wstring(value);
    if (static_cast<int>(digits.size()) < width) {
        digits.insert(0, static_cast<size_t>(width) - digits.size(), L'0');
    }
    out += digits;
}

void AppendUtcOffset(std::wstring& out, int offsetMinutes) {
    if (offsetMinutes == 0) {
        out += L'Z';
        return;
    }
    out += (offsetMinutes < 0) ? L'-' : L'+';
    const int absMinutes = offsetMinutes < 0 ? -offsetMinutes : offsetMinutes;
    AppendPadded(out, absMinutes / 60, 2);
    if (absMinutes % 60 != 0) {
        out += L':';
        AppendPadded(out, absMinutes % 60, 2);
    }
}

} // namespace

PreciseTime CurrentLocalTime() {
    FILETIME utcFileTime{};
    GetSystemTimePreciseAsFileTime(&utcFileTime);
    FILETIME localFileTime{};
    FileTimeToLocalFileTime(&utcFileTime, &localFileTime);
    return MakePreciseTime(utcFileTime, localFileTime);
}

PreciseTime CurrentUtcTime() {
    FILETIME utcFileTime{};
    GetSystemTimePreciseAsFileTime(&utcFileTime);
    return MakePreciseTime(utcFileTime, utcFileTime);
}

std::wstring FormatDateTime(const PreciseTime& t, const std::wstring& format) {
    std::wstring out;
    out.reserve(format.size() + 16);

    size_t i = 0;
    while (i < format.size()) {
        const wchar_t c = format[i];
        size_t runLength = 1;
        while (i + runLength < format.size() && format[i + runLength] == c) {
            ++runLength;
        }

        switch (c) {
        case L'y':
            if (runLength >= 4) {
                AppendPadded(out, t.calendar.wYear, 4);
                i += 4;
                continue;
            }
            if (runLength == 2) {
                AppendPadded(out, t.calendar.wYear % 100, 2);
                i += 2;
                continue;
            }
            break;
        case L'M':
            if (runLength >= 2) {
                AppendPadded(out, t.calendar.wMonth, 2);
                i += 2;
                continue;
            }
            out += std::to_wstring(t.calendar.wMonth);
            i += 1;
            continue;
        case L'd':
            if (runLength >= 2) {
                AppendPadded(out, t.calendar.wDay, 2);
                i += 2;
                continue;
            }
            out += std::to_wstring(t.calendar.wDay);
            i += 1;
            continue;
        case L'H':
            if (runLength >= 2) {
                AppendPadded(out, t.calendar.wHour, 2);
                i += 2;
                continue;
            }
            out += std::to_wstring(t.calendar.wHour);
            i += 1;
            continue;
        case L'm':
            if (runLength >= 2) {
                AppendPadded(out, t.calendar.wMinute, 2);
                i += 2;
                continue;
            }
            out += std::to_wstring(t.calendar.wMinute);
            i += 1;
            continue;
        case L's':
            if (runLength >= 2) {
                AppendPadded(out, t.calendar.wSecond, 2);
                i += 2;
                continue;
            }
            out += std::to_wstring(t.calendar.wSecond);
            i += 1;
            continue;
        case L'f': {
            const int digits = static_cast<int>(runLength <= 7 ? runLength : 7);
            // t.ticks100ns is the 100ns remainder within the second (7 digits max).
            std::wstring fraction = std::to_wstring(t.ticks100ns);
            fraction.insert(0, 7 - fraction.size(), L'0');
            out += fraction.substr(0, static_cast<size_t>(digits));
            i += runLength;
            continue;
        }
        case L'K':
            AppendUtcOffset(out, t.utcOffsetMinutes);
            i += 1;
            continue;
        default:
            break;
        }

        // Not a recognized token (or an unsupported run length): copy the run
        // through as literal text.
        out.append(runLength, c);
        i += runLength;
    }

    return out;
}

} // namespace tdg
