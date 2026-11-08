#pragma once

#include <windows.h>

#include <functional>
#include <vector>

#include "FilterLibrary.h"
#include "HighlightRuleList.h"
#include "HighlightRulesEditor.h"

namespace avtail {

// Dialog zur Definition der Highlighting-Regeln ([12] GUI (in Phasen).md,
// Phase 10; docs/Decisions.md #34): oben das HighlightRulesEditor-Control,
// darunter mittig OK und Cancel.
//
// Nicht modal, aber bezogen auf AVTail immer im Vordergrund (ein vom
// Hauptfenster besessenes Fenster). In der Groesse veraenderbar, nicht
// kleiner als das Control es zulaesst; die Groesse wird nicht gespeichert.
//
// Jede Aenderung der Liste geht sofort als Vorschau an die Anzeige
// (`preview`). OK uebernimmt die Liste (`commit`), Cancel/Schliessen verwirft
// sie (`revert`) - ab zwei veraenderten, hinzugefuegten oder geloeschten
// Regeln mit Rueckfrage.
class HighlightRulesDialog {
public:
    struct Callbacks {
        std::function<void(const std::vector<HighlightRule>& rules)> preview;
        std::function<void(const std::vector<HighlightRuleEntry>& entries)> commit;
        std::function<void()> revert;
    };

    HighlightRulesDialog() = default;
    ~HighlightRulesDialog();

    HighlightRulesDialog(const HighlightRulesDialog&) = delete;
    HighlightRulesDialog& operator=(const HighlightRulesDialog&) = delete;

    // Oeffnet den Dialog mit `entries` - ist er schon offen, kommt er nur
    // nach vorn.
    void Show(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont, FilterLibrary* history,
              std::vector<HighlightRuleEntry> entries, Callbacks callbacks);
    bool IsOpen() const { return hwnd_ != nullptr; }
    HWND Handle() const { return hwnd_; }

    // Tastatur fuer den Dialog (Tab, Mnemonics, Enter/Esc, Hotkeys des
    // Controls) - aus der Nachrichtenschleife; true, wenn verarbeitet.
    bool PreTranslateMessage(MSG& msg);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void Layout();
    SIZE MinClientSize();
    void OnOk();
    void OnCancel();
    void Close();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HFONT uiFont_ = nullptr;
    HWND ok_ = nullptr;
    HWND cancel_ = nullptr;
    std::unique_ptr<HighlightRulesEditor> editor_;
    Callbacks callbacks_;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
};

}  // namespace avtail
