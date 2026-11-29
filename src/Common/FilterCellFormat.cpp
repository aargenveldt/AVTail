#include "FilterCellFormat.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>

namespace avtail {

namespace {

// UTC-Zeitstempel des Eintrags in Ortszeit - mit der Sommerzeitregel des
// jeweiligen Datums (nicht der aktuellen, wie FileTimeToLocalFileTime).
bool ToLocal(const FilterResultEntry& entry, SYSTEMTIME& local, long& offsetMinutes) {
    if (entry.timeUtc == 0) {
        return false;
    }
    FILETIME utc{};
    utc.dwLowDateTime = static_cast<DWORD>(entry.timeUtc & 0xFFFFFFFFu);
    utc.dwHighDateTime = static_cast<DWORD>(entry.timeUtc >> 32);
    SYSTEMTIME utcTime{};
    if (!FileTimeToSystemTime(&utc, &utcTime) || !SystemTimeToTzSpecificLocalTime(nullptr, &utcTime, &local)) {
        return false;
    }
    FILETIME localFile{};
    offsetMinutes = 0;
    if (SystemTimeToFileTime(&local, &localFile)) {
        const auto value = [](const FILETIME& time) {
            return static_cast<long long>((static_cast<unsigned long long>(time.dwHighDateTime) << 32) |
                                          time.dwLowDateTime);
        };
        // Beide ohne die abgeschnittenen Millisekunden-Bruchteile - auf
        // Minuten gerundet.
        const long long diff = value(localFile) - static_cast<long long>(entry.timeUtc);
        offsetMinutes = static_cast<long>((diff + (diff >= 0 ? 300'000'000LL : -300'000'000LL)) / 600'000'000LL);
    }
    return true;
}

}  // namespace

std::wstring FormatFilterLineNumber(const FilterResultEntry& entry) {
    if (entry.lineOverflow) {
        return L">4G";
    }
    if (entry.lineNumber == 0) {
        return {};
    }
    return (entry.lineRelative ? L"+" : L"") + std::to_wstring(entry.lineNumber);
}

std::wstring FormatFilterTime(const FilterResultEntry& entry, bool timeOnly, bool tenths) {
    SYSTEMTIME local{};
    long offset = 0;
    if (!ToLocal(entry, local, offset)) {
        return {};
    }
    wchar_t buffer[64];
    if (timeOnly) {
        swprintf_s(buffer, L"%02u:%02u:%02u", local.wHour, local.wMinute, local.wSecond);
    } else {
        swprintf_s(buffer, L"%04u-%02u-%02u %02u:%02u:%02u", local.wYear, local.wMonth, local.wDay, local.wHour,
                   local.wMinute, local.wSecond);
    }
    std::wstring text = buffer;
    if (tenths) {
        text += L"." + std::to_wstring(local.wMilliseconds / 100);
    }
    return text;
}

std::wstring FormatFilterTimeIso(const FilterResultEntry& entry, bool tenths) {
    SYSTEMTIME local{};
    long offset = 0;
    if (!ToLocal(entry, local, offset)) {
        return {};
    }
    wchar_t buffer[64];
    swprintf_s(buffer, L"%04u-%02u-%02uT%02u:%02u:%02u", local.wYear, local.wMonth, local.wDay, local.wHour,
               local.wMinute, local.wSecond);
    std::wstring text = buffer;
    if (tenths) {
        text += L"." + std::to_wstring(local.wMilliseconds / 100);
    }
    const long absolute = std::labs(offset);
    swprintf_s(buffer, L"%c%02ld:%02ld", offset < 0 ? L'-' : L'+', absolute / 60, absolute % 60);
    return text + buffer;
}

}  // namespace avtail
