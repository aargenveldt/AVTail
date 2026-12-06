#pragma once

#include <windows.h>

#include <optional>

#include "FilterInputModel.h"
#include "FilterLibrary.h"
#include "FindText.h"

namespace avtail {

// Suchdialog von "Find Text" ([22] Find Text.md; docs/Decisions.md #52):
// modal, ueber der Ansicht, in der gesucht wird. Von oben nach unten:
// - die Eingabe (SearchInput wie in der Filteransicht: Regex|Textsearch,
//   Ignore Case, Whole word, Invert match, Liste mit Favoriten und Verlauf -
//   beide auf Eintraege mit genau einem Ausdruck gefiltert),
// - eine Statuszeile (Fehler im Ausdruck bzw. Hinweis "keine aktuelle
//   Zeile"),
// - der Ausgangspunkt: vorwaerts/rueckwaerts ab der aktuellen Zeile (nur,
//   wenn die Ansicht eine hat), vorwaerts ab dem Anfang, rueckwaerts ab dem
//   Ende,
// - Find und Cancel.
// Find (bzw. Enter in der Eingabe) prueft den Ausdruck; bei einem Fehler
// bleibt der Dialog offen.
struct FindDialogParams {
    HINSTANCE instance = nullptr;
    HWND owner = nullptr;
    HFONT uiFont = nullptr;
    HFONT inputFont = nullptr;
    const FilterLibrary* library = nullptr;  // Verlauf und Favoriten der Filter-Eingabe.
    RECT centerOn{};                          // die Ansicht (Bildschirmkoordinaten).
    bool filterView = false;                  // Titel "Find in Filter Results".
    bool hasCurrentLine = false;
    FilterEntry initial;
    FindOrigin origin = FindOrigin::ForwardFromCurrent;
};

struct FindDialogResult {
    FilterEntry entry;
    FindOrigin origin = FindOrigin::ForwardFromCurrent;
};

// nullopt = Cancel.
std::optional<FindDialogResult> ShowFindDialog(const FindDialogParams& params);

}  // namespace avtail
