#pragma once

#include <windows.h>

#include <vector>

#include "FilterInputModel.h"

namespace avtail {

// Programmweite Daten der Filter-Eingabe ([12] GUI, Phase 9; [A1];
// docs/Decisions.md #33) - gemeinsam fuer alle Tabs, gehoert dem
// Hauptfenster:
// - der Verlauf der letzten n Filterausdruecke (immer global, ueber alle
//   Konfigurationssaetze - Rueckfrage 4),
// - die Favoriten des Konfigurationssatzes; solange es nur "[default]" gibt,
//   genau dessen,
// - ob der Favoritenbereich der Liste eingeklappt ist (nur fuer die laufende
//   Sitzung).
struct FilterLibrary {
    // [12]: "Die Anzahl n ist eine Konfigurationsoption. Standardwert ist 50."
    static constexpr std::size_t kDefaultHistoryCapacity = 50;

    FilterHistory history{kDefaultHistoryCapacity};
    std::vector<FilterGroup> favorites;
    bool favoritesCollapsed = false;
    // Groesse der Ausklappliste (leer = Standard), nur fuer die Sitzung.
    SIZE listSize{};
};

}  // namespace avtail
