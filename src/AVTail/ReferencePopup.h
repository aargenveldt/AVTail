#pragma once

#include <windows.h>

#include <string>

namespace avtail {

// Klappfeld des Symbols in der Spalte "Ref" ([12] GUI (in Phasen).md, Phase
// 14; docs/Decisions.md #43): unter dem Symbol ein kleines Fenster mit einer
// Beschriftung, einem Textfeld (nur lesen; der Text ist markiert, Strg+C
// kopiert ihn) und einem Button ("Break Reference(s)").
//
// Laeuft modal mit eigener Nachrichtenschleife: es schliesst sich mit Esc,
// sobald es den Fokus verliert (Klick daneben) und nach dem Button. Tab
// wechselt zwischen Textfeld und Button.
class ReferencePopup {
public:
    // `anchor`: Rechteck des Symbols (Bildschirm). true = Button betaetigt.
    static bool Run(HINSTANCE instance, HWND owner, HFONT uiFont, const RECT& anchor, const std::wstring& label,
                    const std::wstring& text, const std::wstring& buttonText);
};

}  // namespace avtail
