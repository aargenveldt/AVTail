#pragma once

#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>

namespace avtail {

// Edit -> Goto Line ([12] GUI (in Phasen).md, Phase 7; docs/Decisions.md
// #31): modaler Dialog mit einem Eingabefeld fuer eine relative Zeilenzahl
// (positiv: Richtung Dateiende, negativ: Richtung Dateianfang, 0: zur
// aktuellen Zeile), der Checkbox "Select range" und OK/Cancel. Die Vorlage
// IDD_GOTO_LINE liegt in resources/AVTail.rc.
struct GotoLineRequest {
    std::int64_t delta = 0;
    bool selectRange = false;
    // Ctrl beim Bestaetigen gehalten (Ctrl+Enter bzw. OK mit Ctrl): die
    // bestehende Auswahl erweitern statt sie zu ersetzen ([12]).
    bool extendSelection = false;
};

// Der Stand des Dialogs ueber Aufrufe hinweg: die letzte Eingabe steht beim
// naechsten Aufruf wieder im Feld - markiert, so dass neue Eingabe sie
// ersetzt und Enter um denselben Wert weiterspringt ([12] Ergaenzung).
struct GotoLineMemory {
    std::wstring input;
    bool selectRange = false;
};

// Zentriert ueber `centerOn` (Bildschirmkoordinaten - die Ansicht, auf die
// sich der Sprung bezieht). Leer bei Cancel/ESC/Schliessen.
std::optional<GotoLineRequest> ShowGotoLineDialog(HINSTANCE instance, HWND owner, const RECT& centerOn,
                                                   GotoLineMemory& memory);

// Liest eine Ganzzahl mit optionalem Vorzeichen (Leerraum davor/danach
// erlaubt); leer bei allem anderen oder Ueberlauf.
std::optional<std::int64_t> ParseLineDelta(const std::wstring& text);

}  // namespace avtail
