#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "FileTab.h"
#include "Highlighting.h"

namespace avtail {

// Das Hauptfenster ([12] GUI (in Phasen).md, Phase 1; docs/Decisions.md
// #24): Titelzeile, Tab-Leiste und je geoeffneter Datei ein FileTab.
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

    // Oeffnet `path` in einem neuen Tab am Ende und aktiviert ihn. Meldet
    // einen Fehler selbst (MessageBox) und liefert dann false.
    bool OpenFile(const std::wstring& path);

    // Der Tab, auf den sich Tastatur-/Menuebefehle beziehen - nullptr, wenn
    // keine Datei geoeffnet ist.
    FileTab* ActiveTab() const;

    // Fuer den Nachrichtenloop: verarbeitet Tasten, die unabhaengig vom
    // fokussierten Kind-Fenster gelten (F5..F9). true = verbraucht.
    bool PreTranslateMessage(const MSG& msg);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateTabControl();
    void LayoutChildren();
    RECT TabContentRect() const;
    void ActivateTab(int index);
    void CloseTab(int index);
    void UpdateTabLabel(int index);
    void UpdateWindowTitle();
    void OnTabChanged(FileTab& tab);
    int IndexOf(const FileTab& tab) const;

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND tabControl_ = nullptr;
    HFONT uiFont_ = nullptr;

    std::vector<std::unique_ptr<FileTab>> tabs_;
    int activeIndex_ = -1;

    // Text-Highlighting ([10]): von allen Tabs gemeinsam genutzt (nur auf
    // dem UI-Thread, siehe FileTab::Open()). Eigene Regelsaetze je Datei
    // folgen in einer spaeteren Phase.
    std::shared_ptr<CompiledHighlightRules> highlightRules_;
};

}  // namespace avtail
