#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "ConfigSet.h"

namespace avtail {

// Dialog "Add References" ([12] GUI (in Phasen).md, Phase 14 "Dialog fuer
// Add References"; docs/Decisions.md #43): oben die Wahl des Quellsatzes
// ([default] zuerst, dann alle anderen alphabetisch - auch ausgeblendete,
// ohne den eigenen), darunter dessen Highlighting-Regeln bzw. Favoriten wie
// in der Liste des Editors, mit Checkboxen zur Auswahl (Kopf: alle/keine,
// dreistufig). "Add References" uebernimmt die markierten Eintraege und
// hebt die Markierungen auf (der Dialog bleibt offen), OK uebernimmt und
// schliesst, Exit schliesst nur. Modal mit eigener Nachrichtenschleife.
class AddReferencesDialog {
public:
    enum class Kind { Rules, Favorites };
    // Markierte Eintraege (Ids in Listenreihenfolge) des Satzes `sourceSetId`.
    using AddCallback = std::function<void(const std::wstring& sourceSetId, const std::vector<std::wstring>& ids)>;

    // `sets`: alle Saetze mit frischen Kopien der Referenzen.
    static void Run(Kind kind, HINSTANCE instance, HWND owner, HFONT uiFont, HFONT patternFont,
                    std::vector<ConfigSet> sets, const std::wstring& ownSetId, AddCallback add);
};

}  // namespace avtail
