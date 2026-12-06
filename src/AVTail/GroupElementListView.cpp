#include "GroupElementListView.h"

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
    kImgIgnoreCase,
    kImgWholeWord,
    kImgInvert,
};
constexpr int kSymbolSlots = 4;  // Modus, Ignore Case, Whole word, Invert.

enum : int {
    kSplitDescription,  // linker Rand der Beschreibung.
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

GroupElementListView::~GroupElementListView() {
    if (images_) {
        ImageList_Destroy(images_);
    }
}

bool GroupElementListView::Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont) {
    patternFont_ = patternFont;
    return CheckListView::Create(parent, instance, id, uiFont);
}

void GroupElementListView::OnCreated() {
    images_ = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 5, 0);
    const COLORREF glyph = RGB(30, 30, 30);
    auto add = [this](HBITMAP bitmap) {
        ImageList_Add(images_, bitmap, nullptr);
        DeleteObject(bitmap);
    };
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L".*"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"Aaa"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"Ab"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphWholeWord(d, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"!"); }));
    standardRowHeight_ = std::max({iconSize_, FontHeight(hwnd_, uiFont_), FontHeight(hwnd_, patternFont_)}) + 6;
    minColumn_ = Scale(30);
    minPattern_ = Scale(60);
    descriptionWidth_ = DefaultWidth();
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    const std::wstring caption = LoadStr(IDS_GD_COL_ROLE);
    SIZE extent{};
    GetTextExtentPoint32W(dc, caption.c_str(), static_cast<int>(caption.size()), &extent);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    roleWidth_ = std::max(iconSize_ + Scale(10), static_cast<int>(extent.cx) + Scale(12));
}

int GroupElementListView::DefaultWidth() const {
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    SIZE extent{};
    GetTextExtentPoint32W(dc, L"WWWWWWWWWW", 10, &extent);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return static_cast<int>(extent.cx) + Scale(12);
}

void GroupElementListView::SetEntries(const std::vector<FilterEntry>& entries, const GroupShape& shape, int current,
                                      std::vector<bool> marked) {
    entries_ = entries;
    shape_ = shape;
    SetRows(current, std::move(marked));
    InvalidateRect(hwnd_, nullptr, FALSE);  // Rollen koennen sich ohne neue Zeilen aendern.
}

GroupElementListView::Edges GroupElementListView::ColumnEdges(int rowsRight) const {
    Edges edges;
    edges.role = ContentLeft() + 2;
    edges.symbols = ContentLeft() + roleWidth_;
    edges.pattern = edges.symbols + kSymbolSlots * (iconSize_ + 4) + 2;
    edges.right = rowsRight;
    const int available = std::max(0, rowsRight - edges.pattern - minPattern_);
    const int description = std::min(descriptionWidth_, std::max(minColumn_, available));
    edges.description = std::max(edges.pattern + minPattern_, rowsRight - description);
    return edges;
}

std::vector<CheckListView::HeaderColumn> GroupElementListView::Columns(int rowsRight) const {
    const Edges e = ColumnEdges(rowsRight);
    return {HeaderColumn{IDS_GD_COL_ROLE, ContentLeft(), e.symbols},
            HeaderColumn{IDS_HL_COL_OPTIONS, e.symbols, e.pattern},
            HeaderColumn{IDS_HL_COL_PATTERN, e.pattern, e.description, kSplitDescription},
            HeaderColumn{IDS_FV_COL_DESCRIPTION, e.description, e.right}};
}

void GroupElementListView::OnSplitterDrag(int splitter, int x) {
    if (splitter != kSplitDescription) {
        return;
    }
    const Edges e = ColumnEdges(RowsRight());
    descriptionWidth_ = std::clamp(e.right - x, minColumn_, std::max(minColumn_, e.right - e.pattern - minPattern_));
    Relayout();
}

void GroupElementListView::OnSplitterReset(int /*splitter*/) {
    descriptionWidth_ = DefaultWidth();
    Relayout();
}

std::wstring GroupElementListView::EmptyHint() const { return LoadStr(IDS_GD_EMPTY_LIST); }

bool GroupElementListView::IsToggleRow(int row) const {
    return shape_.IsScoped() && row >= 1 && row + 1 == static_cast<int>(entries_.size());
}

void GroupElementListView::PaintRow(HDC dc, const RECT& rect, int row, bool selected, bool focused) {
    const FilterEntry& entry = entries_[static_cast<std::size_t>(row)];
    const Edges e = ColumnEdges(static_cast<int>(rect.right));
    FillRowBackground(dc, RECT{rect.left, rect.top, rect.right, rect.bottom - 1}, row, selected, focused);
    const RECT line{rect.left, rect.bottom - 1, rect.right, rect.bottom};
    FillRect(dc, &line, GetSysColorBrush(COLOR_3DLIGHT));

    // Rolle wie im Gutter ([20]).
    const int centerY = (rect.top + rect.bottom) / 2;
    const int height = std::max(6, iconSize_ - 4);
    const GutterSymbol symbol = SymbolForElement(shape_, row);
    const int roleCenter = (e.role + e.symbols) / 2;
    PaintGutterSymbol(dc, symbol, roleCenter, centerY, iconSize_ + 2, height,
                      numberFont_.Get(uiFont_, height));
    if (IsToggleRow(row)) {
        // Umschalter: ein schmaler Rahmen wie ein flacher Button.
        RECT frame{roleCenter - iconSize_ / 2 - 3, rect.top + 1, roleCenter + iconSize_ / 2 + 4, rect.bottom - 2};
        FrameRect(dc, &frame, GetSysColorBrush(COLOR_BTNSHADOW));
    }

    const bool regex = entry.mode == SearchMode::Regex;
    const int symbols[kSymbolSlots] = {
        regex ? kImgRegex : kImgText,
        entry.caseInsensitive ? kImgIgnoreCase : -1,
        !regex && entry.wholeWord ? kImgWholeWord : -1,
        entry.invert ? kImgInvert : -1,
    };
    const int iconTop = rect.top + (rect.bottom - rect.top - iconSize_) / 2;
    for (int i = 0; i < kSymbolSlots; ++i) {
        if (symbols[i] >= 0) {
            ImageList_Draw(images_, symbols[i], dc, e.symbols + i * (iconSize_ + 4), iconTop, ILD_TRANSPARENT);
        }
    }
    const COLORREF text = GetSysColor(selected && focused ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
    // Allgemeine Elemente einer Scoped group eingerueckt ([20]).
    const int indent = symbol.kind == GutterSymbolKind::Circle || symbol.kind == GutterSymbolKind::Number
                           ? (shape_.IsScoped() ? Scale(16) : 0)
                           : 0;
    DrawCell(dc, patternFont_, entry.text,
             RECT{e.pattern + 4 + indent, rect.top, e.description - 4, rect.bottom - 1}, text);
    DrawCell(dc, uiFont_, entry.description, RECT{e.description + 4, rect.top, e.right - 4, rect.bottom - 1}, text);
}

std::wstring GroupElementListView::CellTip(int row, int x, int top, int bottom, RECT& part) {
    const FilterEntry& entry = entries_[static_cast<std::size_t>(row)];
    const Edges e = ColumnEdges(RowsRight());
    if (x >= e.role && x < e.symbols) {
        part = RECT{e.role, top, e.symbols, bottom};
        std::wstring tip = RoleLabel(shape_, row);
        if (IsToggleRow(row)) {
            tip += L"\n" + LoadStr(IDS_GD_TIP_TOGGLE);
        }
        return tip;
    }
    if (x >= e.symbols && x < e.pattern) {
        const int slot = std::min(kSymbolSlots - 1, (x - e.symbols) / (iconSize_ + 4));
        const int left = e.symbols + slot * (iconSize_ + 4);
        part = RECT{left, top, left + iconSize_ + 4, bottom};
        const bool regex = entry.mode == SearchMode::Regex;
        UINT id = 0;
        switch (slot) {
            case 0: id = regex ? IDS_HL_TIP_REGEX : IDS_HL_TIP_TEXT; break;
            case 1: id = entry.caseInsensitive ? IDS_HL_TIP_IGNORE_CASE : IDS_HL_TIP_MATCH_CASE; break;
            case 2:
                id = regex ? IDS_HL_TIP_WHOLE_WORD_NA
                           : entry.wholeWord ? IDS_HL_TIP_WHOLE_WORD : IDS_HL_TIP_NOT_WHOLE_WORD;
                break;
            case 3: id = entry.invert ? IDS_FV_TIP_INVERT : IDS_HL_TIP_NOT_INVERT; break;
            default: break;
        }
        return id ? LoadStr(id) : std::wstring();
    }
    if (x >= e.pattern && x < e.description) {
        part = RECT{e.pattern, top, e.description, bottom};
        return entry.text;
    }
    if (x >= e.description && x < e.right) {
        part = RECT{e.description, top, e.right, bottom};
        return entry.description;
    }
    return {};
}

void GroupElementListView::OnCellClicked(int row, int x) {
    const Edges e = ColumnEdges(RowsRight());
    if (x >= e.role && x < e.symbols && IsToggleRow(row) && toggleTerminator_) {
        toggleTerminator_();
    }
}

}  // namespace avtail
