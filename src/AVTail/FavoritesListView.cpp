#include "FavoritesListView.h"

#include <algorithm>
#include <cwchar>

#include "GlyphDrawing.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

enum : int {
    kImgRegex,
    kImgText,
    kImgGroup,
    kImgIgnoreCase,
    kImgWholeWord,
    kImgInvert,
    kImgScopedGroup,  // [20]
};
constexpr int kSymbolSlots = 4;  // Modus bzw. Gruppe, Ignore Case, Whole word, Invert.

enum : int {
    kSplitName,         // rechter Rand des Namens.
    kSplitDescription,  // linker Rand der Beschreibung (= rechter Rand des Suchtexts).
};

int FontHeight(HWND hwnd, HFONT font) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(metrics.tmHeight);
}

void DrawCell(HDC dc, HFONT font, const std::wstring& text, RECT rect, COLORREF color) {
    if (rect.right <= rect.left || text.empty()) {
        return;
    }
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

}  // namespace

FavoritesListView::~FavoritesListView() {
    if (images_) {
        ImageList_Destroy(images_);
    }
}

bool FavoritesListView::Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont) {
    patternFont_ = patternFont;
    return CheckListView::Create(parent, instance, id, uiFont);
}

void FavoritesListView::OnCreated() {
    images_ = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 6, 0);
    const COLORREF glyph = RGB(30, 30, 30);
    auto add = [this](HBITMAP bitmap) {
        ImageList_Add(images_, bitmap, nullptr);
        DeleteObject(bitmap);
    };
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L".*"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"Aaa"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"{\x2261"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"Ab"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphWholeWord(d, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"!"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"{\x2699"); }));
    standardRowHeight_ = std::max({iconSize_, FontHeight(hwnd_, uiFont_), FontHeight(hwnd_, patternFont_)}) + 6;
    minColumn_ = Scale(30);
    minPattern_ = Scale(60);
    nameWidth_ = DefaultWidth();
    descriptionWidth_ = DefaultWidth();
}

int FavoritesListView::DefaultWidth() const {
    // [12]: "Schmale Ausgabe (6x W; Proportionalschrift)".
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    SIZE extent{};
    GetTextExtentPoint32W(dc, L"WWWWWW", 6, &extent);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return static_cast<int>(extent.cx) + Scale(12);
}

void FavoritesListView::SetEntries(const std::vector<FilterGroup>& entries, int current, std::vector<bool> marked) {
    entries_ = entries;
    SetRows(current, std::move(marked));
}

FavoritesListView::Edges FavoritesListView::ColumnEdges(int rowsRight) const {
    Edges edges;
    edges.symbols = ContentLeft() + 4;
    edges.name = edges.symbols + kSymbolSlots * (iconSize_ + 4) + 2;
    edges.right = rowsRight;
    // Der Suchtext behaelt seine Mindestbreite: erst die Beschreibung, dann
    // der Name geben nach (jeweils bis zu ihrer Mindestbreite).
    const int available = std::max(0, rowsRight - edges.name - minPattern_);
    int description = std::min(descriptionWidth_, std::max(minColumn_, available - nameWidth_));
    int name = std::min(nameWidth_, std::max(minColumn_, available - description));
    edges.pattern = edges.name + name;
    edges.description = std::max(edges.pattern + minPattern_, rowsRight - description);
    return edges;
}

std::vector<CheckListView::HeaderColumn> FavoritesListView::Columns(int rowsRight) const {
    const Edges e = ColumnEdges(rowsRight);
    return {HeaderColumn{IDS_HL_COL_OPTIONS, ContentLeft(), e.name},
            HeaderColumn{IDS_FV_COL_NAME, e.name, e.pattern, kSplitName},
            HeaderColumn{IDS_HL_COL_PATTERN, e.pattern, e.description, kSplitDescription},
            HeaderColumn{IDS_FV_COL_DESCRIPTION, e.description, e.right}};
}

void FavoritesListView::OnSplitterDrag(int splitter, int x) {
    const Edges e = ColumnEdges(RowsRight());
    if (splitter == kSplitName) {
        nameWidth_ = std::clamp(x - e.name, minColumn_,
                                std::max(minColumn_, e.description - minPattern_ - e.name));
    } else if (splitter == kSplitDescription) {
        descriptionWidth_ = std::clamp(e.right - x, minColumn_,
                                       std::max(minColumn_, e.right - e.pattern - minPattern_));
    }
    Relayout();
}

void FavoritesListView::OnSplitterReset(int splitter) {
    (splitter == kSplitName ? nameWidth_ : descriptionWidth_) = DefaultWidth();
    Relayout();
}

std::wstring FavoritesListView::EmptyHint() const { return LoadStr(IDS_FV_EMPTY_LIST); }

void FavoritesListView::PaintRow(HDC dc, const RECT& rect, int row, bool selected, bool focused) {
    const FilterGroup& group = entries_[static_cast<std::size_t>(row)];
    const Edges e = ColumnEdges(static_cast<int>(rect.right));
    FillRowBackground(dc, RECT{rect.left, rect.top, rect.right, rect.bottom - 1}, row, selected, focused);
    const RECT line{rect.left, rect.bottom - 1, rect.right, rect.bottom};
    FillRect(dc, &line, GetSysColorBrush(COLOR_3DLIGHT));
    if (group.entries.empty()) {
        return;
    }
    // Symbole wie in der Ausklappliste: fehlt eines, bleibt der Platz leer.
    const FilterEntry& first = group.entries.front();
    const bool multi = group.IsMulti();
    const int symbols[kSymbolSlots] = {
        multi ? (group.IsScoped() ? kImgScopedGroup : kImgGroup) : first.mode == SearchMode::Regex ? kImgRegex : kImgText,
        !multi && first.caseInsensitive ? kImgIgnoreCase : -1,
        !multi && first.mode == SearchMode::PlainText && first.wholeWord ? kImgWholeWord : -1,
        !multi && first.invert ? kImgInvert : -1,
    };
    const int iconTop = rect.top + (rect.bottom - rect.top - iconSize_) / 2;
    for (int i = 0; i < kSymbolSlots; ++i) {
        if (symbols[i] >= 0) {
            ImageList_Draw(images_, symbols[i], dc, e.symbols + i * (iconSize_ + 4), iconTop, ILD_TRANSPARENT);
        }
    }
    const COLORREF text = GetSysColor(selected && focused ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
    DrawCell(dc, uiFont_, group.name, RECT{e.name + 4, rect.top, e.pattern - 4, rect.bottom - 1}, text);
    DrawCell(dc, patternFont_, group.ListText(), RECT{e.pattern + 4, rect.top, e.description - 4, rect.bottom - 1},
             text);
    DrawCell(dc, uiFont_, group.description, RECT{e.description + 4, rect.top, e.right - 4, rect.bottom - 1}, text);
}

std::wstring FavoritesListView::CellTip(int row, int x, int top, int bottom, RECT& part) {
    const FilterGroup& group = entries_[static_cast<std::size_t>(row)];
    if (group.entries.empty()) {
        return {};
    }
    const Edges e = ColumnEdges(RowsRight());
    if (x >= e.symbols && x < e.name) {
        const int slot = std::min(kSymbolSlots - 1, (x - e.symbols) / (iconSize_ + 4));
        const int left = e.symbols + slot * (iconSize_ + 4);
        part = RECT{left, top, left + iconSize_ + 4, bottom};
        const FilterEntry& first = group.entries.front();
        if (group.IsMulti()) {
            // Die Optionen gelten je Eintrag der Gruppe.
            if (slot != 0) {
                return {};
            }
            wchar_t text[128]{};
            swprintf_s(text, LoadStr(group.IsScoped() ? IDS_FV_TIP_SCOPED : IDS_FV_TIP_GROUP).c_str(),
                       static_cast<int>(group.entries.size()));
            return text;
        }
        const bool regex = first.mode == SearchMode::Regex;
        UINT id = 0;
        switch (slot) {
            case 0: id = regex ? IDS_HL_TIP_REGEX : IDS_HL_TIP_TEXT; break;
            case 1: id = first.caseInsensitive ? IDS_HL_TIP_IGNORE_CASE : IDS_HL_TIP_MATCH_CASE; break;
            case 2:
                id = regex ? IDS_HL_TIP_WHOLE_WORD_NA
                           : first.wholeWord ? IDS_HL_TIP_WHOLE_WORD : IDS_HL_TIP_NOT_WHOLE_WORD;
                break;
            case 3: id = first.invert ? IDS_FV_TIP_INVERT : IDS_HL_TIP_NOT_INVERT; break;
            default: break;
        }
        return id ? LoadStr(id) : std::wstring();
    }
    if (x >= e.name && x < e.pattern) {
        part = RECT{e.name, top, e.pattern, bottom};
        return group.name;
    }
    if (x >= e.pattern && x < e.description) {
        part = RECT{e.pattern, top, e.description, bottom};
        std::wstring all;
        for (const FilterEntry& entry : group.entries) {
            all += (all.empty() ? L"" : L"\n") + entry.text;
        }
        return all;
    }
    if (x >= e.description && x < e.right) {
        part = RECT{e.description, top, e.right, bottom};
        return group.description;
    }
    return {};
}

}  // namespace avtail
