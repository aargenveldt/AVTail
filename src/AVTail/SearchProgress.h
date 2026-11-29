#pragma once

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <functional>
#include <string>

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

// Allgemein ([18] Textexport): `work` im eigenen Thread, nach kDelayMs der
// Dialog mit `text()` (alle 100 ms neu) und "Cancel", das `cancel` setzt.
// false = abgebrochen.
bool RunWithProgress(HWND owner, HINSTANCE instance, std::atomic<bool>& cancel, const std::function<void()>& work,
                     const std::function<std::wstring()>& text);

inline constexpr DWORD kSearchProgressDelayMs = 1000;

}  // namespace avtail
