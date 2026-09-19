#pragma once

#include <windows.h>

#include <string>

namespace tdg {

// A point in time with sub-millisecond precision (100ns ticks) and its offset
// from UTC, ready for {date}/{time}/{timestamp}-style custom formatting.
struct PreciseTime {
    SYSTEMTIME calendar{};
    long long ticks100ns = 0; // remainder within the current second, 0..9'999'999
    int utcOffsetMinutes = 0; // this time's offset from UTC
};

PreciseTime CurrentLocalTime();
PreciseTime CurrentUtcTime();

// Formats using the custom tokens documented for {date}/{time}/{timestamp}
// (yyyy/yy, MM/M, dd/d, HH/H, mm/m, ss/s, a run of 1-7 'f' for fractional
// seconds, K for the UTC offset). Any other character is copied through as
// literal text.
std::wstring FormatDateTime(const PreciseTime& t, const std::wstring& format);

} // namespace tdg
