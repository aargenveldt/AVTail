#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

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
class FavoritesDialog {
public:
    struct Callbacks {
        std::function<void(const std::vector<FilterGroup>& favorites)> commit;
    };

    FavoritesDialog() = default;
    ~FavoritesDialog();

    FavoritesDialog(const FavoritesDialog&) = delete;
    FavoritesDialog& operator=(const FavoritesDialog&) = delete;

    // Oeffnet den Dialog mit `favorites` - ist er schon offen, kommt er nur
    // nach vorn. `history`: Verlauf fuer die Eingabe (ohne Favoriten).
    void Show(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont, FilterLibrary* history,
              std::vector<FilterGroup> favorites, Callbacks callbacks);
    bool IsOpen() const { return hwnd_ != nullptr; }
    // Der Titel nennt den bearbeiteten Konfigurationssatz (Phase 13).
    void SetConfigSetName(const std::wstring& name);
    HWND Handle() const { return hwnd_; }

    // Tastatur fuer den Dialog (Tab, Mnemonics, Enter/Esc, Hotkeys des
    // Controls) - aus der Nachrichtenschleife; true, wenn verarbeitet.
    bool PreTranslateMessage(MSG& msg);

    // Strg+D der Filteransicht hat `group` gespeichert: erscheint auch im
    // offenen Dialog als letzter Eintrag (Rueckmeldung zu Phase 11).
    void AppendSavedFavorite(const FilterGroup& group) {
        if (editor_) {
            editor_->AppendSavedFavorite(group);
        }
    }

    // Der Konfigurationssatz wechselt, waehrend der Dialog offen ist ([12]
    // Phase 11, wie Phase 10A): liegen Aenderungen vor, fragt ein modaler
    // Dialog (Name von `previousName`, Anzahl der geaenderten Favoriten), ob
    // sie in den bisherigen Satz uebernommen (`commit`) oder verworfen
    // werden; danach zeigt der Dialog `favorites`, die des neuen Satzes.
    // Vorbereitet - es gibt bisher nur "[default]".
    void SwitchConfigSet(const std::wstring& previousName, std::vector<FilterGroup> favorites);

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
    std::unique_ptr<FavoritesEditor> editor_;
    Callbacks callbacks_;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
};

}  // namespace avtail
