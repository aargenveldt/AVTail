#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <string>
#include <vector>

#include "CheckListView.h"
#include "FilterInputModel.h"
#include "GutterSymbols.h"

namespace avtail {

// Elementliste des Gruppendialogs ([20] "Bearbeitungsdialog fuer
// Filtergruppen"). Je Element von links nach rechts:
// - bei einer Scoped group das Rollensymbol (Trigger, allgemeines Element,
//   Terminator - wie im Gutter); das Symbol des letzten Elements (ab zwei
//   Elementen) ist ein Umschalter "Terminator / allgemeines Element",
// - die Optionssymbole wie in der Favoritenliste,
// - der Suchtext/-ausdruck (Monospace; allgemeine Elemente einer Scoped
//   group eingerueckt),
// - die Beschreibung des Elements.
class GroupElementListView : public CheckListView {
public:
    GroupElementListView() = default;
    ~GroupElementListView() override;

    bool Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont);
    // Das Rollensymbol des letzten Elements wurde angeklickt.
    void SetTerminatorToggleCallback(std::function<void()> callback) { toggleTerminator_ = std::move(callback); }

    // `shape`: Typ, Anzahl, Terminator - bestimmt die Rollen.
    void SetEntries(const std::vector<FilterEntry>& entries, const GroupShape& shape, int current,
                    std::vector<bool> marked);

protected:
    void OnCreated() override;
    int RowCount() const override { return static_cast<int>(entries_.size()); }
    std::vector<HeaderColumn> Columns(int rowsRight) const override;
    void PaintRow(HDC dc, const RECT& rect, int row, bool selected, bool focused) override;
    std::wstring CellTip(int row, int x, int top, int bottom, RECT& part) override;
    std::wstring EmptyHint() const override;
    void OnSplitterDrag(int splitter, int x) override;
    void OnSplitterReset(int splitter) override;
    void OnCellClicked(int row, int x) override;

private:
    struct Edges {
        int role = 0;
        int symbols = 0;
        int pattern = 0;
        int description = 0;
        int right = 0;
    };
    Edges ColumnEdges(int rowsRight) const;
    int DefaultWidth() const;
    bool IsToggleRow(int row) const;

    HFONT patternFont_ = nullptr;
    HIMAGELIST images_ = nullptr;
    GutterNumberFont numberFont_;
    int descriptionWidth_ = 0;
    int roleWidth_ = 0;
    int minColumn_ = 30;
    int minPattern_ = 60;
    std::vector<FilterEntry> entries_;
    GroupShape shape_;
    std::function<void()> toggleTerminator_;
};

}  // namespace avtail
