#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ConfigSet.h"
#include "FavoritesEditor.h"
#include "FilterInputModel.h"
#include "FilterLibrary.h"

namespace avtail {

// Dialog zur Bearbeitung der Suchtext/-ausdruck Favoriten ([12] GUI (in
// Phasen).md, Phase 11; docs/Decisions.md #41): oben das FavoritesEditor-
// Control, darunter mittig OK, Apply und Cancel.
//
// Nicht modal, aber bezogen auf AVTail immer im Vordergrund (ein vom
// Hauptfenster besessenes Fenster). In der Groesse veraenderbar, nicht
// kleiner als das Control es zulaesst; die Groesse wird nicht gespeichert.
//
// OK uebernimmt die Liste (`commit`), Apply ebenso, der Dialog bleibt dann
// offen. Cancel/Schliessen verwirft die Aenderungen - schon ab einem
// veraenderten, hinzugefuegten oder geloeschten Favoriten mit Rueckfrage,
// die die Rueckkehr zum Dialog erlaubt (Rueckfrage zu Phase 11).
//
// Phase 14 (Referenzen): wie HighlightRulesDialog eine Arbeitskopie aller
// Saetze; OK/Apply und Cancel gelten fuer alle.
class FavoritesDialog {
public:
    struct Callbacks {
        // Alle Saetze im gespeicherten Stand (beim Oeffnen, nach dem
        // Wechsel des Satzes).
        std::function<std::vector<ConfigSet>()> sets;
        // Alle Saetze im Stand des Dialogs, die Kopien der Referenzen frisch.
        std::function<void(const std::vector<ConfigSet>& sets)> commit;
    };

    FavoritesDialog() = default;
    ~FavoritesDialog();

    FavoritesDialog(const FavoritesDialog&) = delete;
    FavoritesDialog& operator=(const FavoritesDialog&) = delete;

    // Oeffnet den Dialog mit den Favoriten des Satzes `setId` - ist er schon
    // offen, kommt er nur nach vorn. `history`: Verlauf fuer die Eingabe
    // (ohne Favoriten).
    void Show(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont, FilterLibrary* history,
              const std::wstring& setId, Callbacks callbacks);
    bool IsOpen() const { return hwnd_ != nullptr; }
    // Der Titel nennt den bearbeiteten Konfigurationssatz (Phase 13).
    void SetConfigSetName(const std::wstring& name);
    HWND Handle() const { return hwnd_; }

    // Tastatur fuer den Dialog (Tab, Mnemonics, Enter/Esc, Hotkeys des
    // Controls) - aus der Nachrichtenschleife; true, wenn verarbeitet.
    bool PreTranslateMessage(MSG& msg);

    // Strg+D der Filteransicht hat `group` im Satz `setId` gespeichert:
    // erscheint auch im offenen Dialog als letzter Eintrag (Rueckmeldung zu
    // Phase 11) - ist es ein anderer Satz, in dessen Arbeitskopie.
    void AppendSavedFavorite(const std::wstring& setId, const FilterGroup& group);

    // Der Konfigurationssatz wechselt, waehrend der Dialog offen ist ([12]
    // Phase 11, wie Phase 10A): liegen Aenderungen vor, fragt ein modaler
    // Dialog (Name von `previousName`, Anzahl der geaenderten Favoriten), ob
    // sie in den bisherigen Satz uebernommen (`commit`) oder verworfen
    // werden; danach zeigt der Dialog die Favoriten des Satzes `setId`.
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
    // Arbeitskopie aus `callbacks_.sets`, der Editor mit den Favoriten von
    // `setId`.
    void Load(const std::wstring& setId);
    // Veraenderte, hinzugefuegte und geloeschte Favoriten aller Saetze.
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
    std::unique_ptr<FavoritesEditor> editor_;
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
