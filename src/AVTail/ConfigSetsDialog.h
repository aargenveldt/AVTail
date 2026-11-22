#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "ConfigSet.h"
#include "ConfigSetGeneralEditor.h"
#include "DisplayDefaultsEditor.h"
#include "FavoritesEditor.h"
#include "FilterLibrary.h"
#include "HighlightRulesEditor.h"

namespace avtail {

// Dialog der Konfigurationssaetze ([12] GUI (in Phasen).md, Phase 13;
// docs/Decisions.md #42) - modal, Master-Detail:
//
// - links die Liste der Saetze in der Reihenfolge der Musterpruefung,
//   [default] fest oben ("*" = ungespeicherte Aenderungen, in Klammern =
//   nicht in den Auswahllisten), darunter New, Copy, Delete (bei [default]
//   Reset), Move up und Move down;
// - rechts der Titel mit dem bearbeiteten Satz und die Seiten General,
//   Highlighting, Favorites und Display - die Seite bleibt beim Wechsel des
//   Satzes stehen;
// - unten OK, Apply und Cancel fuer alle Saetze.
//
// Aenderungen an Regeln und Anzeige gehen sofort als Vorschau an die Tabs
// des Satzes (`previewRules`, `previewDisplay`); Cancel nimmt sie zurueck
// (`revert` mit den Ids der betroffenen Saetze), OK/Apply uebernehmen alle
// Saetze (`commit`).
//
// Phase 14: die Editoren der Seiten Highlighting und Favorites bearbeiten
// Referenzen zwischen den Saetzen der Liste - Aenderungen anderer Saetze
// bekommen ebenfalls "*". Die Vorschau der Regeln gilt allen Saetzen.
class ConfigSetsDialog {
public:
    struct Callbacks {
        // Alle Saetze im Stand des Dialogs, die Kopien der Referenzen frisch.
        std::function<void(const std::vector<ConfigSet>& sets)> previewRules;
        std::function<void(const std::wstring& id, const DisplayDefaults& display)> previewDisplay;
        std::function<void(const std::vector<ConfigSet>& sets)> commit;
        std::function<void(const std::set<std::wstring>& ids)> revert;
    };

    ConfigSetsDialog() = default;
    ~ConfigSetsDialog();

    ConfigSetsDialog(const ConfigSetsDialog&) = delete;
    ConfigSetsDialog& operator=(const ConfigSetsDialog&) = delete;

    // Zeigt den Dialog modal (eigene Nachrichtenschleife, `owner` gesperrt)
    // mit `sets` und `selectId` als gewaehltem Satz; kehrt nach dem
    // Schliessen zurueck.
    void Run(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont, FilterLibrary* highlightHistory,
             FilterLibrary* favoritesHistory, std::vector<ConfigSet> sets, const std::wstring& selectId,
             Callbacks callbacks);

private:
    enum Page { kPageGeneral, kPageHighlighting, kPageFavorites, kPageDisplay, kPageCount };

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    bool Create(HFONT inputFont, FilterLibrary* highlightHistory, FilterLibrary* favoritesHistory);
    bool PreTranslateMessage(MSG& msg);
    void Layout();
    SIZE MinClientSize();
    int ListColumnWidth() const;

    HWND PageWindow(int page) const;
    void ShowPage(int page);
    // Laedt den aktuellen Satz in die Seiten.
    void LoadCurrent();
    // Alle Saetze der Liste, die Kopien der Referenzen frisch.
    std::vector<ConfigSet> Workspace() const;
    // Uebernimmt die anderen Saetze aus `sets` (Phase 14: Referenzen).
    void ReplaceOthers(std::vector<ConfigSet> sets);
    // Vorschau der Regeln aller Saetze.
    void PreviewRules();
    // Uebernimmt die Eingaben der Seiten in den aktuellen Satz.
    void StoreCurrent();
    void OnPageChanged(int page);
    // Vor dem Verlassen der Seite bzw. des Satzes und vor OK/Apply:
    // nicht uebernommene Eingaben der Seite nachfragen; false = bleiben.
    bool ResolveUnappliedEdits();
    // Name und Muster des aktuellen Satzes pruefen; false = bleiben.
    bool ValidateCurrent();
    bool LeaveCurrent();
    void Select(int index);

    void RefreshList();
    // Liste (owner-draw): links drei Symbolspalten - Schloss ([default]),
    // Auge ("Show in selection lists"), Muster ("Use the pattern"; nur wenn
    // es wirkt) -, dann der Name; [default] fett mit Trennlinie,
    // ausgeblendete grau.
    void DrawListItem(const DRAWITEMSTRUCT& item);
    // Symbolspalte unter `x` (Client-Koordinaten der Liste), -1: keine.
    int IconColumnAt(int x) const;
    RECT IconCell(int item, int column) const;
    std::wstring IconTip(int item, int column) const;
    // Tooltips der Symbole: ein Werkzeug, dessen Rechteck der Zelle unter der
    // Maus folgt.
    static LRESULT CALLBACK ListSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                             DWORD_PTR data);
    void TrackListTip(int x, int y);
    void UpdateTitle();
    void UpdateButtons();
    ConfigSetGeneralEditor::Choice Choose(const std::wstring& path);

    void OnNew();
    void OnCopy();
    void OnDeleteOrReset();
    void OnMove(bool up);
    bool Commit();
    void OnOk();
    void OnCancel();
    void Close();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT titleFont_ = nullptr;
    Callbacks callbacks_;
    bool running_ = false;
    bool loading_ = false;

    ConfigSetList list_;
    int page_ = kPageGeneral;
    // Saetze mit Vorschau seit dem Oeffnen bzw. dem letzten Apply.
    std::set<std::wstring> previewed_;

    HWND listLabel_ = nullptr;
    HWND listBox_ = nullptr;
    HWND listTip_ = nullptr;
    int tipItem_ = -1;
    int tipColumn_ = -1;
    std::wstring tipText_;
    HWND newButton_ = nullptr;
    HWND copyButton_ = nullptr;
    HWND deleteButton_ = nullptr;
    HWND upButton_ = nullptr;
    HWND downButton_ = nullptr;
    HWND title_ = nullptr;
    HWND tabs_ = nullptr;
    HWND ok_ = nullptr;
    HWND apply_ = nullptr;
    HWND cancel_ = nullptr;
    std::unique_ptr<ConfigSetGeneralEditor> general_;
    std::unique_ptr<HighlightRulesEditor> highlighting_;
    std::unique_ptr<FavoritesEditor> favorites_;
    std::unique_ptr<DisplayDefaultsEditor> display_;

    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
    int textHeight_ = 16;
};

}  // namespace avtail
