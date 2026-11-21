#pragma once

#include <windows.h>

#include <commctrl.h>

#include <string>
#include <vector>

#include "CheckListView.h"
#include "FilterInputModel.h"

namespace avtail {

// Liste der Favoriten im Favoriten-Dialog ([12] GUI (in Phasen).md, Phase
// 11 "Aufbau der Liste fuer Suchtext/-ausdruck Favoriten"; docs/Decisions.md
// #41). Kopf, Checkboxen, Rollbalken und Tooltips kommen aus
// CheckListView; je Eintrag von links nach rechts:
// - vier stellungsgebundene Symbole wie in der Ausklappliste der
//   Filteransicht (Regex/Text bzw. Gruppe, Ignore Case, Whole word, Invert),
// - der Name (Proportionalschrift, Standardbreite 6x "W"),
// - der Suchtext/-ausdruck (Monospace, fuellt den Platz; bei einer Gruppe
//   "[x] " + der erste),
// - der Anriss der Beschreibung (Proportionalschrift, Standardbreite 6x
//   "W").
// Name und Beschreibung sind per Trenner im Kopf verstellbar (die Mitte
// fuellt den Rest; Doppelklick = Standardbreite) - nur fuer die Sitzung des
// Dialogs. Tooltips: der Zustand des Symbols, der volle Name, Ausdruck bzw.
// die volle Beschreibung.
class FavoritesListView : public CheckListView {
public:
    FavoritesListView() = default;
    ~FavoritesListView() override;

    // `uiFont`/`patternFont` gehoeren dem Aufrufer.
    bool Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont);

    void SetEntries(const std::vector<FilterGroup>& entries, int current, std::vector<bool> marked);

protected:
    void OnCreated() override;
    int RowCount() const override { return static_cast<int>(entries_.size()); }
    std::vector<HeaderColumn> Columns(int rowsRight) const override;
    void PaintRow(HDC dc, const RECT& rect, int row, bool selected, bool focused) override;
    std::wstring CellTip(int row, int x, int top, int bottom, RECT& part) override;
    std::wstring EmptyHint() const override;
    void OnSplitterDrag(int splitter, int x) override;
    void OnSplitterReset(int splitter) override;

private:
    // Spaltenkanten bei Zeilen bis `rowsRight` (die gewuenschten Breiten,
    // soweit Platz ist - der Suchtext behaelt seine Mindestbreite).
    struct Edges {
        int symbols = 0;
        int name = 0;
        int pattern = 0;
        int description = 0;
        int right = 0;
    };
    Edges ColumnEdges(int rowsRight) const;
    int DefaultWidth() const;

    HFONT patternFont_ = nullptr;
    HIMAGELIST images_ = nullptr;
    int nameWidth_ = 0;         // 0 = noch nicht berechnet.
    int descriptionWidth_ = 0;
    int minColumn_ = 30;
    int minPattern_ = 60;
    std::vector<FilterGroup> entries_;
};

}  // namespace avtail
