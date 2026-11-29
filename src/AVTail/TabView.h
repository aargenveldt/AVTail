#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "FileTab.h"
#include "TabStrip.h"

namespace avtail {

// Eine Ansicht ([17] Zweite Ansicht.md; docs/Decisions.md #48): Tab-Leiste,
// Tabs, aktiver Tab und - solange sie leer ist - ein Platzhalter mit
// Hinweistext. Das Hauptfenster haelt eine oder zwei davon nebeneinander
// und legt ihre Flaechen fest (Layout()); Kanten, Trenner und Fokus sind
// seine Sache. So bliebe auch eine Anordnung uebereinander ohne Umbau
// moeglich.
//
// Die Container der Tabs sind Kinder des Hauptfensters, nicht der Ansicht:
// ein Tab wechselt die Ansicht, indem er umgehaengt wird (RemoveTab() /
// InsertTab()) - mit seinem ganzen Zustand, ohne neues Fenster.
//
// tabs_ und die Reiter der Leiste haben dieselbe Reihenfolge. Nur auf dem
// UI-Thread benutzen.
class TabView {
public:
    TabView() = default;
    ~TabView();

    TabView(const TabView&) = delete;
    TabView& operator=(const TabView&) = delete;

    // `parent`: das Hauptfenster. Leiste und Platzhalter starten unsichtbar.
    bool Create(HWND parent, HINSTANCE instance, HFONT font, HFONT boldFont);

    TabStrip& Strip() { return strip_; }
    const TabStrip& Strip() const { return strip_; }
    HWND Placeholder() const { return placeholder_; }
    // Rechtsklick auf den Platzhalter (Bildschirmkoordinaten).
    void SetPlaceholderMenuCallback(std::function<void(POINT screen)> callback) {
        placeholderMenu_ = std::move(callback);
    }

    int Count() const { return static_cast<int>(tabs_.size()); }
    bool Empty() const { return tabs_.empty(); }
    FileTab* Tab(int index) const;
    FileTab* ActiveTab() const { return Tab(active_); }
    int ActiveIndex() const { return active_; }
    int IndexOf(const FileTab* tab) const;
    // Erster Tab mit dieser Datei (-1: keiner).
    int FindTab(const std::wstring& path) const;
    const std::vector<std::unique_ptr<FileTab>>& Tabs() const { return tabs_; }

    // Fuegt `tab` an `index` ein (geklemmt) - samt Reiter; Beschriftung
    // setzt der Aufrufer. Liefert den Index. Der aktive Tab bleibt derselbe.
    int InsertTab(int index, std::unique_ptr<FileTab> tab);
    // Nimmt den Tab samt Reiter heraus (nicht zerstoert, unsichtbar). War er
    // aktiv, ist danach keiner aktiv.
    std::unique_ptr<FileTab> RemoveTab(int index);
    // Reiter `from` wurde in der Leiste nach `to` gezogen.
    void MoveTab(int from, int to);
    // Zeigt den Tab `index` (-1: keinen) und markiert ihn in der Leiste.
    void Activate(int index);

    // Flaechen in Client-Koordinaten des Hauptfensters. `strip` null: die
    // Leiste ist ausgeblendet. `placeholder`: ohne Tabs den Hinweis zeigen.
    void Layout(const RECT* strip, const RECT& content, bool placeholder);
    // Ausblenden: Leiste, Platzhalter und Tabs unsichtbar.
    void Hide();
    // Beim Programmende: alle Tabs zerstoeren (die Reiter bleiben stehen).
    void DestroyTabs() {
        tabs_.clear();
        active_ = -1;
    }
    const RECT& ContentRect() const { return content_; }
    bool IsShown() const { return shown_; }

    // Gehoert das Fenster zur Ansicht (Leiste, Platzhalter, Tabs samt ihrer
    // Kinder)?
    bool Owns(HWND window) const;

private:
    static LRESULT CALLBACK PlaceholderProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void PaintPlaceholder(HDC dc);

    TabStrip strip_;
    HWND placeholder_ = nullptr;
    HFONT font_ = nullptr;
    std::function<void(POINT screen)> placeholderMenu_;
    std::vector<std::unique_ptr<FileTab>> tabs_;
    int active_ = -1;
    RECT content_{};
    bool shown_ = false;
};

}  // namespace avtail
