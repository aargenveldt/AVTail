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
class HighlightRuleListView {
public:
    using SelectCallback = std::function<void(int index)>;

    HighlightRuleListView() = default;
    ~HighlightRuleListView();

    HighlightRuleListView(const HighlightRuleListView&) = delete;
    HighlightRuleListView& operator=(const HighlightRuleListView&) = delete;

    // `uiFont`/`patternFont` gehoeren dem Aufrufer.
    bool Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont);
    void SetSelectCallback(SelectCallback callback) { onSelect_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    // Standardhoehe eines Eintrags (fuer die Mindestgroesse: zehn Eintraege).
    int StandardRowHeight() const { return standardRowHeight_; }
    // Hoehe des Rahmens (oben + unten).
    int FrameHeight() const;

    // Inhalt und aktueller Eintrag (-1 = keiner); haelt den aktuellen
    // Eintrag sichtbar.
    void SetEntries(const std::vector<HighlightRuleEntry>& entries, int current);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void BuildImages();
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

    std::vector<HighlightRuleEntry> entries_;
    std::vector<int> rowHeights_;  // -1 = noch nicht berechnet.
    int current_ = -1;
    int first_ = 0;  // oberste sichtbare Zeile.
    int wheelRemainder_ = 0;

    // Schriften des Demotexts: Familie, Hoehe (Pixel), fett, kursiv,
    // unterstrichen, durchgestrichen.
    using FontKey = std::tuple<std::wstring, int, bool, bool, bool, bool>;
    std::map<FontKey, HFONT> demoFonts_;
};

}  // namespace avtail
