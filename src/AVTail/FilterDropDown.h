#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <string>
#include <vector>

#include "FilterInputModel.h"
#include "FilterLibrary.h"

namespace avtail {

// Ausklappliste der Eingabezeile der Filteransicht ([12] GUI (in Phasen).md,
// Phase 9, "Liste der Suchtexte/-ausdruecke"; docs/Decisions.md #33): die
// Favoriten (mit einklappbarer Kopfzeile) und die zuletzt verwendeten
// Filterausdruecke. Ein Popup, das nie aktiv wird - der Fokus bleibt in der
// Eingabezeile, die die Tasten weiterreicht (wie bei einer Combobox).
//
// Je Eintrag vier stellungsgebundene Symbole (Regex/Text bzw. Gruppe, Ignore
// Case, Whole word, Invert), der Bezeichner und der Suchtext (mit "...",
// wenn zu lang); Fundstellen des Listenfilters hervorgehoben. Groesse ueber
// den Anfasser unten rechts, fuer die laufende Sitzung gemerkt. Tooltip je
// Eintrag ([12] Phase 11): der komplette Suchtext/-ausdruck, bei einem
// Favoriten mit Name/Beschreibung darueber "Name: Beschreibung".
class FilterDropDown {
public:
    // Indizes der Symbole in der Image-Liste des Panels.
    struct Glyphs {
        int regex = -1;
        int text = -1;
        int group = -1;
        int scopedGroup = -1;  // [20]
        int ignoreCase = -1;
        int wholeWord = -1;
        int invert = -1;
        int favorite = -1;
    };
    struct Callbacks {
        std::function<void(const FilterGroup& group, bool favorite)> select;
        std::function<void()> favoritesToggled;
    };

    FilterDropDown() = default;
    ~FilterDropDown();

    FilterDropDown(const FilterDropDown&) = delete;
    FilterDropDown& operator=(const FilterDropDown&) = delete;

    bool Create(HINSTANCE instance, HWND owner, HFONT font, HIMAGELIST images, int iconSize, Glyphs glyphs,
                Callbacks callbacks);

    // Unter (bzw. ueber) `anchor` (Bildschirmkoordinaten) oeffnen.
    void Show(const RECT& anchor, FilterLibrary& library, const std::wstring& filter);
    void Hide();
    bool IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }
    // Listenfilter (leer = alle).
    void SetFilter(const std::wstring& filter);
    // Inhalt neu aufbauen (z.B. Favoriten eingeklappt).
    void Rebuild();

    // Tasten aus der Eingabezeile: Cursor hoch/runter, Seite hoch/runter
    // waehlen; true, wenn verarbeitet.
    bool HandleNavigationKey(WPARAM key);
    // Den hervorgehobenen Eintrag uebernehmen; false, wenn keiner.
    bool SelectHighlighted();
    bool HasHighlight() const { return highlighted_ >= 0; }

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void Paint(HDC dc);
    void PaintRow(HDC dc, const RECT& rect, const FilterListRow& row, bool highlighted);
    int RowAt(int y) const;
    bool IsSelectable(int index) const;
    void EnsureVisible(int index);
    void UpdateScrollBar();
    void Activate(int index);
    RECT GripRect() const;
    const FilterGroup* GroupOf(const FilterListRow& row) const;
    // Tooltip: Bereich der Zeile `index` (-1 = keiner), Text auf Anfrage.
    void TrackTip(int index);
    std::wstring TipText() const;

    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    HIMAGELIST images_ = nullptr;
    int iconSize_ = 16;
    Glyphs glyphs_;
    Callbacks callbacks_;
    FilterLibrary* library_ = nullptr;
    std::wstring filter_;
    std::vector<FilterListRow> rows_;
    int rowHeight_ = 18;
    int first_ = 0;          // oberste sichtbare Zeile.
    int highlighted_ = -1;
    bool resizing_ = false;
    POINT resizeStart_{};
    SIZE sizeAtStart_{};
    HWND tip_ = nullptr;
    int tipRow_ = -1;
    std::wstring tipText_;  // muss bis zur Anzeige bestehen.
};

}  // namespace avtail
