#pragma once

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <functional>

namespace avtail {

// Fortschritt einer Dateisuche ([13]: "Die Suche laeuft mit Wartecursor und
// laesst sich ab einer spuerbaren Dauer abbrechen").
struct SearchState {
    std::atomic<bool> cancel{false};
    std::atomic<std::size_t> directories{0};
    std::atomic<std::size_t> files{0};
};

// Fuehrt `work` in einem eigenen Thread aus. Sofort Wartecursor; dauert es
// laenger als kDelayMs, erscheint ein Dialog mit Zaehler und "Cancel" (das
// Hauptfenster ist dann gesperrt). Kehrt zurueck, wenn `work` fertig ist.
// false = abgebrochen.
bool RunSearchWithProgress(HWND owner, HINSTANCE instance, const std::function<void(SearchState&)>& work);

inline constexpr DWORD kSearchProgressDelayMs = 1000;

}  // namespace avtail
