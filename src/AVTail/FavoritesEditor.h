#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "FavoriteList.h"
#include "FavoritesListView.h"
#include "ReferenceEditing.h"
#include "resource.h"
#include "FilterLibrary.h"
#include "SearchInput.h"

namespace avtail {

// Control zur Bearbeitung der Suchtext/-ausdruck Favoriten ([12] GUI (in
// Phasen).md, Phase 11 "Aufbau des Controls zur Bearbeitung der Favoriten";
// docs/Decisions.md #41) - eigenstaendig, damit es spaeter auch der
// Bearbeitungsdialog der Konfigurationssaetze nutzen kann. Von oben nach
// unten:
// - die Liste der Favoriten (FavoritesListView, waechst mit dem Control),
// - die Buttonleiste Add, Update, Delete, Clear, Move up, Move down (gleich
//   breit, mittig; die Luecken wachsen von 8 Pixeln bis auf eine halbe
//   Buttonbreite) - sie bestimmt die Mindestbreite,
// - die Eingabe des Suchtexts/-ausdrucks (SearchInput mit dem Filter-
//   Verlauf, ohne Favoriten; Beschriftung links, Optionen rechtsbuendig
//   darueber), darunter die Statuszeile der laufenden Syntaxpruefung,
// - Name und Beschreibung (Beschriftung darueber; der Name anfangs 20x "W"
//   breit, zusaetzliche Breite im Verhaeltnis 1:3).
//
// Eine Gruppe mit mehreren Eintraegen steht grau und "Nur lesen" in der
// Eingabe; Update uebernimmt Name und Beschreibung und behaelt die
// Eintraege (Rueckfrage zu Phase 11).
class FavoritesEditor {
public:
    FavoritesEditor() = default;
    ~FavoritesEditor();

    FavoritesEditor(const FavoritesEditor&) = delete;
    FavoritesEditor& operator=(const FavoritesEditor&) = delete;

    // `uiFont`/`inputFont` gehoeren dem Aufrufer; `history`: Verlauf der
    // Filter-Eingabe (Favoriten bleiben leer).
    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont, FilterLibrary* history);
    // Nach jeder Aenderung der Liste (auch nach SetFavorites() und dem
    // Wechsel des aktuellen Eintrags) - fuer den Dialog der
    // Konfigurationssaetze (Phase 13).
    void SetChangedCallback(std::function<void()> callback) { changed_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    // Mindestgroesse: Breite aus der Buttonleiste, Hoehe aus dem Bedarf und
    // zehn Eintraegen der Liste.
    SIZE MinSize();
    void SetBounds(int x, int y, int width, int height);

    // Neuer Ausgangsstand (Dialog geoeffnet, Konfigurationssatz gewechselt).
    void SetFavorites(std::vector<FilterGroup> favorites);
    const FavoriteList& List() const { return list_; }
    // Die Liste wurde uebernommen (Apply des Dialogs).
    void MarkApplied() { list_.Rebase(); }

    // Ausserhalb des Dialogs hinzugefuegt und schon gespeichert (Strg+D der
    // Filteransicht): als letzter Eintrag anhaengen, ohne als Aenderung zu
    // zaehlen. Steht er (oder ein inhaltsgleicher) schon in der Liste,
    // passiert nichts.
    void AppendSavedFavorite(const FilterGroup& group);

    // Bearbeitungsstand, der noch nicht per Update/Add in der Liste steht.
    bool HasUnappliedEdits() const;
    // Update (mit aktuellem Eintrag) bzw. Add; false bei ungueltigem oder
    // doppeltem Eintrag.
    bool ApplyOrAdd();

    // Hotkeys (Alt+R/T/C/W/I fuer die Optionen, Alt+Down fuer den Verlauf,
    // Enter in Name/Beschreibung). true, wenn verarbeitet.
    bool HandleKey(const MSG& msg);

    // [12] Phase 14: Referenzen auf Favoriten anderer Saetze (Spalte "Ref",
    // Klappfeld, Rueckfragen, "Add References...") - ohne Kontext gesperrt.
    void SetReferenceContext(ReferenceContext context);
    // Alle Saetze des Kontexts, der eigene mit der Liste des Editors, die
    // Kopien der Referenzen frisch.
    std::vector<ConfigSet> Workspace() const { return references_.Workspace(list_); }
    void FocusInput() { input_->Focus(); }

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    // Ordnet alles fuer `width` x `height` an (apply = false: nur rechnen)
    // und liefert die Hoehe ohne die Liste.
    int Arrange(int width, int height, bool apply);
    void OnCommand(int id, int code);
    void UpdateButtons();
    void UpdateStatus();
    void RefreshList();

    void LoadEntry(const FilterGroup& group);
    FilterGroup BuildGroup() const;
    bool Validate();
    // Doppelter Favorit: Hinweis, der vorhandene wird aktuell; true = doppelt.
    bool RejectDuplicate(const FilterGroup& group, const std::wstring& exceptId);
    void SelectEntry(int index);

    bool Add();
    bool Apply();
    void Delete();
    void Clear();
    void Move(bool up);
    void AddReferences();
    // [20] "Edit group...": der Gruppendialog fuer den aktuellen Eintrag
    // bzw. die Eingabe; OK uebernimmt das Ergebnis per Update bzw. Add.
    void EditGroup();
    void ShowReferencePopup(int row, const RECT& cell);
    void UpdateReferenceMark();

    std::wstring EditText(HWND edit) const;

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    FilterLibrary* history_ = nullptr;
    std::function<void()> changed_;
    FavoriteList list_;

    // Add, Update, Edit group..., Delete, Clear, Move up, Move down, Add
    // References.
    static constexpr int kButtonCount = 8;
    FavoritesListView listView_;
    HWND buttons_[kButtonCount] = {};
    ReferenceEditing<FilterGroup, FavoriteList> references_{IDS_FV_TITLE};
    std::unique_ptr<SearchInput> input_;
    HWND status_ = nullptr;
    bool statusError_ = false;
    std::wstring statusText_;
    HWND nameLabel_ = nullptr;
    HWND nameEdit_ = nullptr;
    HWND descriptionLabel_ = nullptr;
    HWND descriptionEdit_ = nullptr;
    HWND tip_ = nullptr;  // Statuszeile, Name, Beschreibung.
    std::wstring tipText_;

    int iconSize_ = 16;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
    int editHeight_ = 22;
    int nameBaseWidth_ = 200;  // 20x "W".
    bool updating_ = false;
};

}  // namespace avtail
