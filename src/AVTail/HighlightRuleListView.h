#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "HighlightRuleList.h"

namespace avtail {

// Liste der Highlighting-Regeln im Highlighting-Dialog ([12] GUI (in
// Phasen).md, Phase 10 "Aufbau der Liste fuer Highlighting Regeln";
// docs/Decisions.md #34). Selbst gezeichnet, je Eintrag:
// - links stellungsgebundene Symbole: Regex/Text, Ignore Case, Whole word,
//   Invert, match only/whole line, Always (Leerraum, wo eine Option nicht
//   gilt - die Symbole rechts davon ruecken nicht auf),
// - mittig der Suchtext/-ausdruck (fuellt den Platz, "..." wenn zu lang),
// - rechts ein Demotext aus drei Worten im Stil der Regel (bei "match only"
//   nur das mittlere Wort).
// Variable Zeilenhoehe: ein Eintrag ist so hoch wie sein Demotext, mindestens
// die Standardhoehe (Rueckfrage 7).
//
// Phase 10A: ganz links je Eintrag eine Checkbox zum Markieren (fuer Delete,
// Move up/down). Der Kopf (immer sichtbar, der Rollbalken beginnt darunter)
// traegt die Spaltenueberschriften und eine dreistufige Checkbox fuer alle
// Eintraege; wie viele markiert sind, zeigt deren Tooltip. Markieren ist vom aktuellen Eintrag getrennt: ein Klick auf die
// Checkbox aendert nur die Markierung, die Leertaste markiert den aktuellen
// Eintrag, Strg+A wirkt wie die Kopf-Checkbox. Tooltips je Abschnitt: der
// Zustand des Symbols unter der Maus bzw. der volle Suchtext/-ausdruck.
class HighlightRuleListView {
public:
    using SelectCallback = std::function<void(int index)>;
    // Markierung umschalten: `index` = Eintrag, -1 = Kopf-Checkbox.
    using MarkCallback = std::function<void(int index)>;

    HighlightRuleListView() = default;
    ~HighlightRuleListView();

    HighlightRuleListView(const HighlightRuleListView&) = delete;
    HighlightRuleListView& operator=(const HighlightRuleListView&) = delete;

    // `uiFont`/`patternFont` gehoeren dem Aufrufer.
    bool Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont);
    void SetSelectCallback(SelectCallback callback) { onSelect_ = std::move(callback); }
    void SetMarkCallback(MarkCallback callback) { onMark_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    // Standardhoehe eines Eintrags (fuer die Mindestgroesse: zehn Eintraege).
    int StandardRowHeight() const { return standardRowHeight_; }
    // Hoehe des Rahmens (oben + unten) und des Kopfbereichs.
    int FrameHeight() const;

    // Inhalt, aktueller Eintrag (-1 = keiner) und Markierungen (je Eintrag);
    // haelt den aktuellen Eintrag sichtbar.
    void SetEntries(const std::vector<HighlightRuleEntry>& entries, int current, std::vector<bool> marked);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    // Abschnitt unter der Maus (fuer die Tooltips).
    enum class Part { None, MarkAll, Mark, Symbol, Pattern };
    struct Hit {
        Part part = Part::None;
        int row = -1;
        int slot = -1;  // bei Part::Symbol.
        RECT rect{};
        bool operator==(const Hit& other) const {
            return part == other.part && row == other.row && slot == other.slot;
        }
    };

    void BuildImages();
    void PaintHeader(HDC dc, const RECT& rect);
    void DrawCheckBox(HDC dc, int x, int top, int bottom, int state);  // 0 aus, 1 an, 2 gemischt.
    int SymbolsLeft() const { return checkColumn_ + 4; }
    // Linke Kante der Spalte des Suchtexts/-ausdrucks.
    int PatternLeft() const;
    // Linke Kante des Demotexts bei Zeilen bis `rowsRight`.
    int DemoLeft(int rowsRight) const;
    // Rechte Kante der Zeilen (links vom Rollbalken).
    int RowsRight() const;
    void LayoutScrollBar();
    Hit HitTest(int x, int y);
    void UpdateTip(LPARAM point);
    std::wstring TipText(const Hit& hit) const;
    void Paint(HDC dc);
    void PaintRow(HDC dc, const RECT& rect, const HighlightRuleEntry& entry, bool selected);
    void PaintDemo(HDC dc, const RECT& rect, const HighlightRule& rule);
    HFONT DemoFont(const HighlightStyle& style);
    int RowHeight(std::size_t index);
    int RowAt(int y);
    void Select(int index, bool notify);
    void EnsureVisible(int index);
    void UpdateScrollBar();
    int VisibleRowCount(int fromRow);

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT patternFont_ = nullptr;
    HIMAGELIST images_ = nullptr;
    int iconSize_ = 16;
    int standardRowHeight_ = 20;
    int demoWidth_ = 120;
    int baseDemoPoints_ = 10;
    SelectCallback onSelect_;
    MarkCallback onMark_;
    HWND tip_ = nullptr;
    HWND scroll_ = nullptr;  // eigener Rollbalken unter dem Kopf.
    Hit tipHit_;
    std::wstring tipText_;
    int checkSize_ = 13;
    int checkColumn_ = 20;  // Breite der Spalte mit den Checkboxen.
    int headerHeight_ = 20;

    std::vector<HighlightRuleEntry> entries_;
    std::vector<int> rowHeights_;  // -1 = noch nicht berechnet.
    std::vector<bool> marked_;
    int current_ = -1;
    int first_ = 0;  // oberste sichtbare Zeile.
    int wheelRemainder_ = 0;

    // Schriften des Demotexts: Familie, Hoehe (Pixel), fett, kursiv,
    // unterstrichen, durchgestrichen.
    using FontKey = std::tuple<std::wstring, int, bool, bool, bool, bool>;
    std::map<FontKey, HFONT> demoFonts_;
};

}  // namespace avtail
