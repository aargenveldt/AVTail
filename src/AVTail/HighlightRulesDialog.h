#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "FilterLibrary.h"
#include "HighlightRuleList.h"
#include "HighlightRulesEditor.h"

namespace avtail {

// Dialog zur Definition der Highlighting-Regeln ([12] GUI (in Phasen).md,
// Phase 10; docs/Decisions.md #34): oben das HighlightRulesEditor-Control,
// darunter mittig OK, Apply und Cancel.
//
// Nicht modal, aber bezogen auf AVTail immer im Vordergrund (ein vom
// Hauptfenster besessenes Fenster). In der Groesse veraenderbar, nicht
// kleiner als das Control es zulaesst; die Groesse wird nicht gespeichert.
//
// Jede Aenderung der Liste geht sofort als Vorschau an die Anzeige
// (`preview`). OK uebernimmt die Liste (`commit`), Cancel/Schliessen verwirft
// sie (`revert`) - ab zwei veraenderten, hinzugefuegten oder geloeschten
// Regeln mit Rueckfrage. Apply uebernimmt wie OK, der Dialog bleibt offen
// ([12] Phase 10A); Cancel verwirft danach nur noch, was seitdem geaendert
// wurde.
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
    // Der Titel nennt den bearbeiteten Konfigurationssatz (Phase 13).
    void SetConfigSetName(const std::wstring& name);
    HWND Handle() const { return hwnd_; }

    // Tastatur fuer den Dialog (Tab, Mnemonics, Enter/Esc, Hotkeys des
    // Controls) - aus der Nachrichtenschleife; true, wenn verarbeitet.
    bool PreTranslateMessage(MSG& msg);

    // Der Konfigurationssatz der Hauptansicht wechselt, waehrend der Dialog
    // offen ist ([12] Phase 10A): liegen Aenderungen vor, fragt ein modaler
    // Dialog (Name von `previousName`, Anzahl der geaenderten Regeln), ob sie
    // in den bisherigen Satz uebernommen (`commit`) oder verworfen (`revert`)
    // werden; danach zeigt der Dialog `entries`, die Regeln des neuen Satzes.
    // Der Aufrufer muss das vor dem Umschalten seiner eigenen Regeln tun -
    // `commit` gilt noch dem bisherigen Satz.
    void SwitchConfigSet(const std::wstring& previousName, std::vector<HighlightRuleEntry> entries);

    // Vor dem Oeffnen des Dialogs der Konfigurationssaetze (Phase 13):
    // liegen Aenderungen vor, fragt ein modaler Dialog, ob sie uebernommen
    // (Ja) oder verworfen (Nein) werden, dann schliesst sich der Dialog.
    // false = Abbrechen (der Dialog bleibt offen).
    bool CloseForConfigSets();

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void Layout();
    SIZE MinClientSize();
    // Nicht uebernommene Eingaben: nachfragen und ggf. uebernehmen; false =
    // zurueck zum Dialog.
    bool ResolveUnappliedEdits();
    void OnOk();
    void OnApply();
    void OnCancel();
    void Close();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HFONT uiFont_ = nullptr;
    HWND ok_ = nullptr;
    HWND apply_ = nullptr;
    HWND cancel_ = nullptr;
    std::unique_ptr<HighlightRulesEditor> editor_;
    Callbacks callbacks_;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
};

}  // namespace avtail
