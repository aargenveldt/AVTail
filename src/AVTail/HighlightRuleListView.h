#pragma once

#include <windows.h>

#include <commctrl.h>

#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "CheckListView.h"
#include "HighlightRuleList.h"

namespace avtail {

// Liste der Highlighting-Regeln im Highlighting-Dialog ([12] GUI (in
// Phasen).md, Phase 10 "Aufbau der Liste fuer Highlighting Regeln", Phase
// 10A; docs/Decisions.md #34, #40). Kopf, Checkboxen, Rollbalken und
// Tooltips kommen aus CheckListView; je Eintrag:
// - links stellungsgebundene Symbole: Regex/Text, Ignore Case, Whole word,
//   Invert, match only/whole line, Always (Leerraum, wo eine Option nicht
//   gilt - die Symbole rechts davon ruecken nicht auf),
// - mittig der Suchtext/-ausdruck (fuellt den Platz, "..." wenn zu lang),
// - rechts ein Demotext aus drei Worten im Stil der Regel (bei "match only"
//   nur das mittlere Wort).
// Variable Zeilenhoehe: ein Eintrag ist so hoch wie sein Demotext, mindestens
// die Standardhoehe (Rueckfrage 7).
class HighlightRuleListView : public CheckListView {
public:
    HighlightRuleListView() = default;
    ~HighlightRuleListView() override;

    // `uiFont`/`patternFont` gehoeren dem Aufrufer.
    bool Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont);

    // Inhalt, aktueller Eintrag (-1 = keiner) und Markierungen (je Eintrag);
    // haelt den aktuellen Eintrag sichtbar.
    void SetEntries(const std::vector<HighlightRuleEntry>& entries, int current, std::vector<bool> marked);

protected:
    void OnCreated() override;
    int RowCount() const override { return static_cast<int>(entries_.size()); }
    int ComputeRowHeight(int row) override;
    std::vector<HeaderColumn> Columns(int rowsRight) const override;
    void PaintRow(HDC dc, const RECT& rect, int row, bool selected, bool focused) override;
    std::wstring CellTip(int row, int x, int top, int bottom, RECT& part) override;
    std::wstring EmptyHint() const override;

private:
    void BuildImages();
    void PaintDemo(HDC dc, const RECT& rect, const HighlightRule& rule);
    HFONT DemoFont(const HighlightStyle& style);
    int SymbolsLeft() const;
    // Linke Kante der Spalte des Suchtexts/-ausdrucks.
    int PatternLeft() const;
    // Linke Kante des Demotexts bei Zeilen bis `rowsRight`.
    int DemoLeft(int rowsRight) const;

    HFONT patternFont_ = nullptr;
    HIMAGELIST images_ = nullptr;
    int demoWidth_ = 120;
    int baseDemoPoints_ = 10;
    std::vector<HighlightRuleEntry> entries_;

    // Schriften des Demotexts: Familie, Hoehe (Pixel), fett, kursiv,
    // unterstrichen, durchgestrichen.
    using FontKey = std::tuple<std::wstring, int, bool, bool, bool, bool>;
    std::map<FontKey, HFONT> demoFonts_;
};

}  // namespace avtail
