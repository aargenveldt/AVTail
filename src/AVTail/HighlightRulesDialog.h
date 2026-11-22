#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ConfigSet.h"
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
//
// Phase 14 (Referenzen): der Dialog haelt eine Arbeitskopie aller Saetze -
// Break References, Ueberschreiben eines Originals und das Loeschen von
// Referenzen aendern auch andere Saetze. Vorschau, OK/Apply und Cancel
// gelten fuer alle; die Anzahl der Aenderungen zaehlt sie mit.
class HighlightRulesDialog {
public:
    struct Callbacks {
        // Alle Saetze im gespeicherten Stand (beim Oeffnen, nach dem
        // Wechsel des Satzes).
        std::function<std::vector<ConfigSet>()> sets;
        // Alle Saetze im Stand des Dialogs, die Kopien der Referenzen frisch.
        std::function<void(const std::vector<ConfigSet>& sets)> preview;
        std::function<void(const std::vector<ConfigSet>& sets)> commit;
        // Die Vorschau zuruecknehmen (gespeicherter Stand aller Saetze).
        std::function<void()> revert;
    };

    HighlightRulesDialog() = default;
    ~HighlightRulesDialog();

    HighlightRulesDialog(const HighlightRulesDialog&) = delete;
    HighlightRulesDialog& operator=(const HighlightRulesDialog&) = delete;

    // Oeffnet den Dialog mit den Regeln des Satzes `setId` - ist er schon
    // offen, kommt er nur nach vorn.
    void Show(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont, FilterLibrary* history,
              const std::wstring& setId, Callbacks callbacks);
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
    // werden; danach zeigt der Dialog die Regeln des Satzes `setId`.
    void SwitchConfigSet(const std::wstring& previousName, const std::wstring& setId);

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
    // Arbeitskopie aus `callbacks_.sets`, der Editor mit den Regeln von
    // `setId`.
    void Load(const std::wstring& setId);
    // Veraenderte, hinzugefuegte und geloeschte Regeln aller Saetze.
    int CountChanges() const;
    // OK/Apply: alle Saetze uebernehmen.
    void Commit();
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
    // Arbeitskopie aller Saetze (der eigene veraltet - seine Liste steht im
    // Editor) und ihr Stand beim Oeffnen bzw. letzten Apply.
    std::vector<ConfigSet> sets_;
    std::vector<ConfigSet> baseline_;
    std::wstring setId_;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
};

}  // namespace avtail
