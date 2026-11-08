#pragma once

#include <windows.h>

#include <optional>
#include <string>

#include "Highlighting.h"

namespace avtail {

// Auswahldialog fuer Schriftoptionen einer Highlighting-Regel ([12] GUI,
// Phase 10): unterstrichen, durchgestrichen, doppelt durchgestrichen,
// gesperrt sowie Schriftart und -groesse. Vorgaben sind die aktuellen
// Einstellungen; "Defaults" stellt die Standardwerte ein (nichts angehakt,
// Schrift und Groesse "(Default)" = die der Anzeige). Modal, Vorlage
// IDD_FONT_OPTIONS in resources/AVTail.rc.
struct FontOptions {
    // Nur Underline, Strikethrough, DoubleStrikethrough, LetterSpaced -
    // fett/kursiv stehen im Bearbeitungsbereich selbst.
    Decoration decoration = Decoration::None;
    std::optional<std::wstring> face;      // leer = Standard der Anzeige.
    std::optional<FontSizeSpec> size;      // leer = Standard der Anzeige.
};

// true bei OK (dann ist `options` aktualisiert).
bool ShowFontOptionsDialog(HINSTANCE instance, HWND owner, FontOptions& options);

}  // namespace avtail
