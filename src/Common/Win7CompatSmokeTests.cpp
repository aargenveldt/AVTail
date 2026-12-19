// Windows-7-Kompatibilitaet des x86-Builds (Win7Compat.cpp): die Systemzeit
// der STL (std::chrono::system_clock - im x86-Build ueber den eigenen
// Import-Eintrag von GetSystemTimePreciseAsFileTime) stimmt mit
// GetSystemTimeAsFileTime ueberein. In den anderen Builds prueft der Test
// dasselbe ohne Umweg.

#include <windows.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "SmokeTests.h"

namespace avtail {

namespace {

// 100-ns-Schritte seit 1601 (FILETIME) -> seit 1970 (system_clock unter MSVC).
constexpr std::int64_t kFileTimeToUnixEpoch = 116444736000000000LL;

std::int64_t SystemTimeTicks() {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    const std::uint64_t ticks = (static_cast<std::uint64_t>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
    return static_cast<std::int64_t>(ticks) - kFileTimeToUnixEpoch;
}

}  // namespace

bool RunWin7CompatSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"Win7Compat:");
    const std::int64_t before = SystemTimeTicks();
    const auto clock = std::chrono::system_clock::now();
    const std::int64_t after = SystemTimeTicks();
    const std::int64_t stl = std::chrono::duration_cast<std::chrono::duration<std::int64_t, std::ratio<1, 10000000>>>(
                                 clock.time_since_epoch())
                                 .count();
    // GetSystemTimeAsFileTime ist grober als die praezise Variante (bis ca.
    // 16 ms) - eine Sekunde Spielraum faengt jede Verwechslung von Epoche
    // oder Einheit, ohne auf langsamen Maschinen zu wackeln.
    constexpr std::int64_t kTolerance = 10000000;
    if (stl < before - kTolerance || stl > after + kTolerance) {
        log.push_back(L"  FAIL system_clock " + std::to_wstring(stl) + L" outside [" + std::to_wstring(before) +
                      L", " + std::to_wstring(after) + L"]");
        return false;
    }
    log.push_back(L"  ok   system_clock matches GetSystemTimeAsFileTime");
    return true;
}

}  // namespace avtail
