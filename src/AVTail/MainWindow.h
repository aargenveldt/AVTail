#pragma once

#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>

#include <memory>
#include <string>
#include <vector>

#include "FileTab.h"
#include "FilterLibrary.h"
#include "FavoritesDialog.h"
#include "HighlightRuleList.h"
#include "HighlightRulesDialog.h"
#include "Highlighting.h"
#include "MainToolbar.h"
#include "RecentFileList.h"
#include "TabStrip.h"

namespace avtail {

// Das Hauptfenster ([12] GUI (in Phasen).md, Phase 1; docs/Decisions.md
// #24): Titelzeile, Hauptmenue, Symbolleiste (Phase 4), Tab-Leiste und je
// geoeffneter Datei ein FileTab.
//
// Die Tab-Leiste ist seit Phase 5 eine eigene Reiterleiste (TabStrip, #28) -
// oben, unten, links oder rechts. Die Inhalte der Tabs (FileTab-Container,
// Kinder des Hauptfensters) liegen auf der restlichen Flaeche, nur der aktive
// ist sichtbar. tabs_ und die Reiter der Leiste haben dieselbe Reihenfolge.
//
// Alle Methoden nur auf dem UI-Thread aufrufen.
class MainWindow {
public:
    MainWindow();
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool Create(HINSTANCE instance, int showCommand);
    HWND Handle() const { return hwnd_; }

    // Oeffnet `path` in einem neuen Tab am Ende und aktiviert ihn. Ist die
    // Datei schon in einem Tab offen, wird zuerst gefragt, ob eine weitere
    // Ansicht geoeffnet werden soll - "Nein" aktiviert den vorhandenen Tab.
    // Meldet einen Fehler selbst (MessageBox) und liefert dann false.
    bool OpenFile(const std::wstring& path, bool followTail);

    // Der Tab, auf den sich Tastatur-/Menuebefehle beziehen - nullptr, wenn
    // keine Datei geoeffnet ist.
    FileTab* ActiveTab() const;

    // Fuer den Nachrichtenloop: Tastenkuerzel (Accelerator-Tabelle) und
    // Tasten, die unabhaengig vom fokussierten Kind-Fenster gelten (F5..F9).
    // true = verbraucht.
    bool PreTranslateMessage(MSG& msg);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateUiFonts();
    void CreateTabStrip();
    void LayoutChildren();
    RECT TabContentRect() const;
    void SetTabPosition(TabStrip::Position position);
    // Drag & Drop (Phase 5): die Leiste hat Reiter `from` nach `to` gezogen.
    void MoveTab(int from, int to);

    void OnCommand(int id);
    void ExecuteCloseCommand(int id, int index);
    // `screen`: Klickposition in Bildschirmkoordinaten.
    void ShowTabContextMenu(int index, POINT screen);
    // [12] GUI, Phase 7: Kontextmenue der Haupt-/Trefferansicht und die
    // Befehle des Edit-Menues fuer eine Ansicht.
    void ShowViewContextMenu(FileTab& tab, FileTab::View view, POINT screen);
    void ExecuteEditCommand(int id, FileTab& tab, FileTab::View view);
    void OnInitMenuPopup(HMENU menu);
    void ShowOpenDialog();
    // Aus dem Explorer auf das Hauptfenster gezogene Dateien (WM_DROPFILES):
    // jede wie aus dem Oeffnen-Dialog oeffnen; Ordner werden uebergangen
    // (docs/Decisions.md #39).
    void OnDropFiles(HDROP drop);
    void RebuildRecentFilesMenu(HMENU fileMenu);
    void AddToRecentFiles(const std::wstring& path);

    void ActivateTab(int index);
    void CloseTab(int index);
    // Schliesst alle Tabs in [first, last) ausser `keep` (-1 = keinen
    // ausnehmen); der aktive Tab wird danach wie bei CloseTab() bestimmt.
    void CloseTabs(int first, int last, int keep);
    int FindTab(const std::wstring& path) const;
    void RenumberViews();
    void UpdateTabLabel(int index);
    void UpdateWindowTitle();
    void UpdateToolbar();
    void OnToolbarEvent(const MainToolbar::Event& event);
    void ApplyFont(FileTab& tab, const std::wstring& face, int pointSize, int spacing);
    void OnTabChanged(FileTab& tab);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    // Eingabezeile der Filteransicht: Monospace wie die Textansichten, in der
    // Groesse der Bedienelemente ([12] Phase 9).
    HFONT filterInputFont_ = nullptr;
    // Verlauf und Favoriten der Filter-Eingabe, fuer alle Tabs (Phase 9).
    FilterLibrary filterLibrary_;
    HFONT uiBoldFont_ = nullptr;  // aktiver Reiter.
    HACCEL accelerators_ = nullptr;
    // Letzte Eingabe im "Goto Line"-Dialog ([12] Phase 7).
    GotoLineMemory gotoMemory_;
    MainToolbar toolbar_;
    TabStrip tabStrip_;

    std::vector<std::unique_ptr<FileTab>> tabs_;
    int activeIndex_ = -1;

    // "Open Recent Files": die gespeicherte Liste und - beim letzten
    // Aufklappen des File-Menues ermittelt - die davon angezeigten (noch
    // existierenden) Eintraege; ID_FILE_RECENT_FIRST + i waehlt
    // recentShown_[i].
    RecentFileList recentFiles_;
    std::vector<std::wstring> recentShown_;

    // Text-Highlighting ([10]): die Regeln des Konfigurationssatzes
    // "[default]" ([12] Phase 10, aus der Registry), kompiliert von allen
    // Tabs gemeinsam genutzt (nur auf dem UI-Thread, siehe FileTab::Open()).
    // Eigene Regelsaetze je Datei folgen mit der Konfigurationsschicht.
    std::vector<HighlightRuleEntry> highlightEntries_;
    std::shared_ptr<CompiledHighlightRules> highlightRules_;
    // Uebersetzt `rules` und gibt sie an alle Tabs (auch die Live-Vorschau
    // des Highlighting-Dialogs).
    void ApplyHighlightRules(const std::vector<HighlightRule>& rules);
    // View -> Highlighting Rules..., Strg+H, Symbolleiste (Phase 10).
    void ShowHighlightDialog();
    // Der aktive Konfigurationssatz wechselt (von Hand oder mit dem Tab) -
    // [12] Phase 10A: ein offener Highlighting-Dialog fragt nach seinen
    // Aenderungen und zeigt dann `entries`, die Regeln des neuen Satzes.
    // Vorbereitet: es gibt bisher nur "[default]", der Aufruf kommt mit den
    // Konfigurationssaetzen (docs/ToDo.md).
    void OnHighlightConfigSetChanged(const std::wstring& previousName, std::vector<HighlightRuleEntry> entries);
    HighlightRulesDialog highlightDialog_;
    // Verlauf der Suchtexte/-ausdruecke des Dialogs (ohne Favoriten).
    FilterLibrary highlightHistory_;

    // Favoriten-Dialog ([12] Phase 11): View -> Filter Favorites...,
    // Strg+Umschalt+D, Favorites... der Filteransicht - auch ohne offene
    // Datei. OK/Apply schreiben filterLibrary_.favorites und die Registry.
    void ShowFavoritesDialog();
    FavoritesDialog favoritesDialog_;
    // Fuer die Eingabe des Dialogs: der Verlauf der Filter-Eingabe, ohne
    // Favoriten (Rueckfrage zu Phase 11).
    FilterLibrary favoritesHistory_;
};

}  // namespace avtail
