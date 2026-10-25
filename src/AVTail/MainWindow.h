#pragma once

#include <windows.h>

#include <commctrl.h>

#include <memory>
#include <string>
#include <vector>

#include "FileTab.h"
#include "Highlighting.h"
#include "MainToolbar.h"
#include "RecentFileList.h"

namespace avtail {

// Das Hauptfenster ([12] GUI (in Phasen).md, Phase 1; docs/Decisions.md
// #24): Titelzeile, Hauptmenue, Tab-Leiste und je geoeffneter Datei ein
// FileTab.
//
// Die Tab-Leiste ist ein natives Tab-Control (WC_TABCONTROL), das nur die
// Reiter zeichnet. Die Inhalte der Tabs sind NICHT seine Kinder, sondern
// Geschwister ueber ihm (FileTab-Container, Kinder des Hauptfensters) -
// jeweils auf die Anzeigeflaeche des Tab-Controls gelegt, nur der aktive ist
// sichtbar. tabs_ und die Reiter des Controls haben dieselbe Reihenfolge.
//
// Alle Methoden nur auf dem UI-Thread aufrufen.
class MainWindow {
public:
    // `highlightRules`: siehe highlightRules_.
    explicit MainWindow(std::shared_ptr<CompiledHighlightRules> highlightRules);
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
    static LRESULT CALLBACK TabControlSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                                   UINT_PTR id, DWORD_PTR refData);

    void CreateTabControl();
    void LayoutChildren();
    RECT TabContentRect() const;
    void DrawTab(const DRAWITEMSTRUCT& item);
    void RefreshTabIndicators();

    // Rollen der Reiterzeile bei sehr vielen Tabs ([12] GUI, Phase 3;
    // docs/Decisions.md #26) - siehe Kommentar an LayoutChildren().
    static LRESULT CALLBACK UpDownSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                               DWORD_PTR refData);
    void SuppressNativeUpDown();
    RECT TabItemRect(int index) const;
    int FirstVisibleTab() const;
    void ScrollTabsTo(int firstIndex);
    void ScrollTabs(int delta);
    void ScrollActiveTabToCenter();
    void UpdateTabScrollButtons();
    void DrawScrollButton(const DRAWITEMSTRUCT& item);

    void OnCommand(int id);
    void ExecuteCloseCommand(int id, int index);
    // `clientPoint`: Klickposition in Client-Koordinaten des Tab-Controls.
    void ShowTabContextMenu(POINT clientPoint);
    void OnInitMenuPopup(HMENU menu);
    void ShowOpenDialog();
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
    HWND tabControl_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT uiBoldFont_ = nullptr;  // aktiver Reiter.
    HACCEL accelerators_ = nullptr;
    MainToolbar toolbar_;

    // Reiter-Anzeigen rechts neben dem Namen (siehe DrawTab()). Die
    // Image-Liste enthaelt nur ein leeres Bild genau dieser Breite - das
    // Tab-Control rechnet sie in jede Reiterbreite ein und reserviert so den
    // Platz, den wir beim Owner-Draw selbst fuellen.
    HIMAGELIST indicatorSpacer_ = nullptr;
    int indicatorGapPx_ = 0;       // [12]: "Platzbedarf fuer einen Grossbuchstaben W".
    int filterSymbolWidthPx_ = 0;
    int meterWidthPx_ = 0;

    // Roll-Buttons rechts neben den Reitern: links / aktiven Tab zeigen /
    // rechts. Nur sichtbar, wenn nicht alle Reiter Platz haben.
    HWND scrollButtons_[3] = {};
    int scrollButtonSizePx_ = 0;

    // Text des gerade angezeigten Reiter-Tooltips (vollstaendiger Pfad) -
    // muss ueber TTN_GETDISPINFOW hinaus gueltig bleiben.
    std::wstring tooltipText_;

    std::vector<std::unique_ptr<FileTab>> tabs_;
    int activeIndex_ = -1;

    // "Open Recent Files": die gespeicherte Liste und - beim letzten
    // Aufklappen des File-Menues ermittelt - die davon angezeigten (noch
    // existierenden) Eintraege; ID_FILE_RECENT_FIRST + i waehlt
    // recentShown_[i].
    RecentFileList recentFiles_;
    std::vector<std::wstring> recentShown_;

    // Text-Highlighting ([10]): von allen Tabs gemeinsam genutzt (nur auf
    // dem UI-Thread, siehe FileTab::Open()). Eigene Regelsaetze je Datei
    // folgen in einer spaeteren Phase.
    std::shared_ptr<CompiledHighlightRules> highlightRules_;
};

}  // namespace avtail
