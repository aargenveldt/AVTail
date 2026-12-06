#include "CheckListView.h"

#include <uxtheme.h>
#include <vsstyle.h>
#include <windowsx.h>

#include <algorithm>
#include <cwchar>

#include "GlyphDrawing.h"
#include "IndicatorDrawing.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailCheckList";
constexpr COLORREF kInactiveSelection = RGB(204, 228, 247);

int FontHeight(HWND hwnd, HFONT font) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(metrics.tmHeight);
}

}  // namespace

CheckListView::~CheckListView() {
    if (referenceImages_) {
        ImageList_Destroy(referenceImages_);
    }
}

void CheckListView::EnableReferenceColumn() {
    if (refColumn_ > 0 || !hwnd_) {
        return;
    }
    // Symbol, kleiner Abstand, Dreieck nach unten (Klappfeld).
    refColumn_ = iconSize_ + Scale(18);
    referenceImages_ = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 2, 0);
    if (referenceImages_) {
        for (const auto& [color, draw] : {std::pair<COLORREF, GlyphDraw>{ReferenceGlyphColor(), DrawGlyphReference},
                                          std::pair<COLORREF, GlyphDraw>{ReferencedGlyphColor(), DrawGlyphReferenced}}) {
            HBITMAP bitmap = RenderGlyphSmooth(iconSize_, color, draw);
            ImageList_Add(referenceImages_, bitmap, nullptr);
            DeleteObject(bitmap);
        }
    }
    Relayout();
}

void CheckListView::SetReferenceMarks(std::vector<ReferenceMark> marks) {
    references_ = std::move(marks);
    tipHit_ = Hit{};
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void CheckListView::SetReferencePressed(int index) {
    pressedReference_ = index;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

CheckListView::ReferenceKind CheckListView::ReferenceOf(int row) const {
    if (refColumn_ == 0 || row < 0 || row >= static_cast<int>(references_.size())) {
        return ReferenceKind::None;
    }
    return references_[static_cast<std::size_t>(row)].kind;
}

bool CheckListView::Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont) {
    instance_ = instance;
    uiFont_ = uiFont;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &CheckListView::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(WS_EX_CLIENTEDGE, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN, 0, 0, 0, 0,
                    parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, this);
    if (!hwnd_) {
        return false;
    }
    HDC screen = GetDC(hwnd_);
    dpi_ = GetDeviceCaps(screen, LOGPIXELSY);
    iconSize_ = dpi_ <= 108 ? 16 : dpi_ <= 132 ? 20 : dpi_ <= 168 ? 24 : 32;
    // Checkboxen in der Groesse des Themes (ohne Theme 13 Pixel bei 96 dpi).
    checkSize_ = Scale(13);
    if (HTHEME theme = OpenThemeData(hwnd_, L"BUTTON")) {
        SIZE part{};
        if (SUCCEEDED(GetThemePartSize(theme, screen, BP_CHECKBOX, CBS_UNCHECKEDNORMAL, nullptr, TS_DRAW, &part))) {
            checkSize_ = static_cast<int>(part.cy);
        }
        CloseThemeData(theme);
    }
    ReleaseDC(hwnd_, screen);
    checkColumn_ = checkSize_ + Scale(10);
    headerHeight_ = std::max(checkSize_, FontHeight(hwnd_, uiFont_)) + Scale(8);
    standardRowHeight_ = std::max(iconSize_, FontHeight(hwnd_, uiFont_)) + 6;
    // Rollbalken als eigenes Control unter dem Kopf - so bleibt der Kopf
    // ueber die volle Breite stehen (wie bei einer Listenansicht).
    scroll_ = CreateWindowExW(0, WC_SCROLLBARW, nullptr, WS_CHILD | WS_VISIBLE | SBS_VERT, 0, 0, 0, 0, hwnd_, nullptr,
                              instance_, nullptr);
    // Tooltips je Abschnitt: ein Tool, dessen Rechteck dem Abschnitt unter
    // der Maus folgt (UpdateTip).
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, instance_, nullptr);
    if (tip_) {
        TTTOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.hwnd = hwnd_;
        tool.uId = 1;
        tool.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
        SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, Scale(400));
        SendMessageW(tip_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    }
    OnCreated();
    UpdateScrollBar();
    return true;
}

int CheckListView::FrameHeight() const { return 2 * GetSystemMetrics(SM_CYEDGE) + headerHeight_; }

void CheckListView::SetRows(int current, std::vector<bool> marked) {
    const int count = RowCount();
    marked_ = std::move(marked);
    marked_.resize(static_cast<std::size_t>(count), false);
    // Die Abschnitte haben sich womoeglich verschoben.
    tipHit_ = Hit{};
    if (tip_) {
        SendMessageW(tip_, TTM_POP, 0, 0);
    }
    rowHeights_.assign(static_cast<std::size_t>(count), -1);
    current_ = current >= 0 && current < count ? current : -1;
    first_ = std::min(first_, std::max(0, count - 1));
    if (current_ >= 0) {
        EnsureVisible(current_);
    }
    UpdateScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void CheckListView::Relayout() {
    tipHit_ = Hit{};
    if (tip_) {
        SendMessageW(tip_, TTM_POP, 0, 0);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void CheckListView::FillRowBackground(HDC dc, const RECT& rect, int row, bool selected, bool focused) const {
    const ReferenceKind kind = ReferenceOf(row);
    if (!selected && kind != ReferenceKind::None) {
        HBRUSH brush = CreateSolidBrush(kind == ReferenceKind::Reference ? ReferenceTint() : ReferencedTint());
        FillRect(dc, &rect, brush);
        DeleteObject(brush);
        return;
    }
    if (selected && !focused) {
        // Ohne Fokus hellblau (wie der Explorer) - grau waere auf dem weissen
        // Grund kaum zu sehen.
        HBRUSH brush = CreateSolidBrush(kInactiveSelection);
        FillRect(dc, &rect, brush);
        DeleteObject(brush);
    } else {
        FillRect(dc, &rect, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    }
}

int CheckListView::RowHeight(int row) {
    auto& height = rowHeights_[static_cast<std::size_t>(row)];
    if (height < 0) {
        height = std::max(standardRowHeight_, ComputeRowHeight(row));
    }
    return height;
}

int CheckListView::VisibleRowCount(int fromRow) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    int y = headerHeight_;
    int count = 0;
    for (int i = std::max(0, fromRow); i < RowCount(); ++i) {
        y += RowHeight(i);
        if (y > client.bottom) {
            break;
        }
        ++count;
    }
    return std::max(1, count);
}

int CheckListView::RowAt(int y) {
    int top = headerHeight_;
    for (int i = first_; i < RowCount(); ++i) {
        const int height = RowHeight(i);
        if (y >= top && y < top + height) {
            return i;
        }
        top += height;
    }
    return -1;
}

void CheckListView::EnsureVisible(int index) {
    if (index < 0) {
        return;
    }
    if (index < first_) {
        first_ = index;
    } else {
        while (first_ < index && index >= first_ + VisibleRowCount(first_)) {
            ++first_;
        }
    }
}

int CheckListView::RowsRight() const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    return std::max(0, static_cast<int>(client.right) - GetSystemMetrics(SM_CXVSCROLL));
}

void CheckListView::LayoutScrollBar() {
    if (!scroll_) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = GetSystemMetrics(SM_CXVSCROLL);
    MoveWindow(scroll_, client.right - width, headerHeight_, width,
               std::max(0, static_cast<int>(client.bottom) - headerHeight_), TRUE);
}

void CheckListView::UpdateScrollBar() {
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    info.nMin = 0;
    info.nMax = std::max(0, RowCount() - 1);
    info.nPage = RowCount() == 0 ? 1 : static_cast<UINT>(VisibleRowCount(first_));
    info.nPos = first_;
    if (scroll_) {
        SetScrollInfo(scroll_, SB_CTL, &info, TRUE);
    }
}

void CheckListView::Select(int index, bool notify) {
    if (RowCount() == 0) {
        return;
    }
    index = std::clamp(index, 0, RowCount() - 1);
    current_ = index;
    EnsureVisible(index);
    UpdateScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (notify && onSelect_) {
        onSelect_(index);
    }
}

void CheckListView::Paint(HDC dc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    FillRect(dc, &client, GetSysColorBrush(COLOR_WINDOW));
    PaintHeader(dc, RECT{0, 0, client.right, headerHeight_});
    client.right = RowsRight();
    if (RowCount() == 0) {
        const std::wstring hint = EmptyHint();
        if (!hint.empty()) {
            HGDIOBJ old = SelectObject(dc, uiFont_);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
            RECT text = client;
            text.top = headerHeight_;
            InflateRect(&text, -8, -8);
            DrawTextW(dc, hint.c_str(), -1, &text, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, old);
        }
        return;
    }
    const bool focused = GetFocus() == hwnd_;
    int y = headerHeight_;
    for (int i = first_; i < RowCount() && y < client.bottom; ++i) {
        const int height = RowHeight(i);
        const RECT row{0, y, client.right, y + height};
        PaintRow(dc, row, i, i == current_, focused);
        if (refColumn_ > 0) {
            PaintReferenceCell(dc, RECT{checkColumn_, row.top, checkColumn_ + refColumn_, row.bottom - 1}, i);
        }
        // Die Checkbox-Spalte gehoert der Basis.
        DrawCheckBox(dc, (checkColumn_ - checkSize_) / 2, row.top, row.bottom - 1,
                     marked_[static_cast<std::size_t>(i)] ? 1 : 0);
        y += height;
    }
}

void CheckListView::PaintReferenceCell(HDC dc, const RECT& cell, int row) {
    const ReferenceKind kind = ReferenceOf(row);
    if (kind == ReferenceKind::None) {
        return;
    }
    // Wie ein flacher Button: Rahmen beim Ueberfahren, gedrueckt bei offenem
    // Klappfeld.
    RECT button{cell.left + Scale(2), cell.top + 1, cell.right - Scale(2), cell.bottom};
    const int height = std::min(static_cast<int>(button.bottom - button.top), iconSize_ + Scale(6));
    button.top = cell.top + (cell.bottom - cell.top - height) / 2;
    button.bottom = button.top + height;
    const bool pressed = row == pressedReference_;
    if (pressed || row == hotReference_) {
        bool drawn = false;
        if (HTHEME theme = OpenThemeData(hwnd_, L"TOOLBAR")) {
            drawn = SUCCEEDED(DrawThemeBackground(theme, dc, TP_BUTTON, pressed ? TS_PRESSED : TS_HOT, &button, nullptr));
            CloseThemeData(theme);
        }
        if (!drawn) {
            DrawEdge(dc, &button, pressed ? BDR_SUNKENOUTER : BDR_RAISEDINNER, BF_RECT);
        }
    }
    const int x = button.left + Scale(2);
    const int y = button.top + (button.bottom - button.top - iconSize_) / 2;
    if (referenceImages_) {
        ImageList_Draw(referenceImages_, kind == ReferenceKind::Reference ? 0 : 1, dc, x, y, ILD_TRANSPARENT);
    }
    const int arrowX = (x + iconSize_ + button.right) / 2;
    DrawArrow(dc, arrowX, (button.top + button.bottom) / 2, Scale(7), 3, GetSysColor(COLOR_BTNTEXT));
}

int CheckListView::RowTop(int row) {
    int top = headerHeight_;
    if (row >= first_) {
        for (int i = first_; i < row; ++i) {
            top += RowHeight(i);
        }
    } else {
        for (int i = row; i < first_; ++i) {
            top -= RowHeight(i);
        }
    }
    return top;
}

void CheckListView::FireReference(int row) {
    if (!onReference_ || ReferenceOf(row) == ReferenceKind::None) {
        return;
    }
    if (row != current_) {
        Select(row, true);
    }
    EnsureVisible(row);
    UpdateScrollBar();
    const int top = RowTop(row);
    RECT cell{checkColumn_, top, checkColumn_ + refColumn_, top + RowHeight(row)};
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&cell), 2);
    onReference_(row, cell);
}

void CheckListView::SetHotReference(int row) {
    if (row == hotReference_) {
        return;
    }
    hotReference_ = row;
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (row >= 0 && !trackingLeave_) {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd_, 0};
        trackingLeave_ = TrackMouseEvent(&track) != FALSE;
    }
}

void CheckListView::PaintHeader(HDC dc, const RECT& rect) {
    std::vector<HeaderColumn> columns = Columns(RowsRight());
    if (refColumn_ > 0) {
        columns.insert(columns.begin(), HeaderColumn{IDS_REF_COL, checkColumn_, checkColumn_ + refColumn_, -1});
    }
    columns.insert(columns.begin(), HeaderColumn{0, static_cast<int>(rect.left), checkColumn_, -1});
    if (!columns.empty()) {
        columns.back().right = rect.right;  // die letzte reicht bis an den Rand.
    }
    HTHEME theme = OpenThemeData(hwnd_, L"HEADER");
    HGDIOBJ old = SelectObject(dc, uiFont_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    for (const HeaderColumn& column : columns) {
        RECT item{column.left, rect.top, std::max(column.left, column.right), rect.bottom};
        if (item.right <= item.left) {
            continue;
        }
        if (!theme || FAILED(DrawThemeBackground(theme, dc, HP_HEADERITEM, HIS_NORMAL, &item, nullptr))) {
            FillRect(dc, &item, GetSysColorBrush(COLOR_BTNFACE));
            DrawEdge(dc, &item, BDR_RAISEDINNER, BF_RECT | BF_SOFT);
        }
        if (column.captionId) {
            const std::wstring caption = LoadStr(column.captionId);
            RECT text{item.left + 6, item.top, item.right - 4, item.bottom};
            DrawTextW(dc, caption.c_str(), -1, &text,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
    }
    SelectObject(dc, old);
    if (theme) {
        CloseThemeData(theme);
    }
    // Kopf-Checkbox: an = alle markiert, aus = keiner, gemischt = einige
    // (die Anzahl zeigt ihr Tooltip).
    const int marked = static_cast<int>(std::count(marked_.begin(), marked_.end(), true));
    const int count = RowCount();
    const int state = marked == 0 ? 0 : marked == count ? 1 : 2;
    DrawCheckBox(dc, (checkColumn_ - checkSize_) / 2, rect.top, rect.bottom - 1, state);
}

void CheckListView::DrawCheckBox(HDC dc, int x, int top, int bottom, int state) {
    const int y = top + (bottom - top - checkSize_) / 2;
    RECT box{x, y, x + checkSize_, y + checkSize_};
    const bool enabled = IsWindowEnabled(hwnd_) != FALSE;
    if (HTHEME theme = OpenThemeData(hwnd_, L"BUTTON")) {
        const int themeState = state == 1   ? (enabled ? CBS_CHECKEDNORMAL : CBS_CHECKEDDISABLED)
                               : state == 2 ? (enabled ? CBS_MIXEDNORMAL : CBS_MIXEDDISABLED)
                                            : (enabled ? CBS_UNCHECKEDNORMAL : CBS_UNCHECKEDDISABLED);
        const HRESULT result = DrawThemeBackground(theme, dc, BP_CHECKBOX, themeState, &box, nullptr);
        CloseThemeData(theme);
        if (SUCCEEDED(result)) {
            return;
        }
    }
    UINT flags = DFCS_BUTTONCHECK | DFCS_FLAT;
    if (state == 1) {
        flags |= DFCS_CHECKED;
    } else if (state == 2) {
        flags = DFCS_BUTTON3STATE | DFCS_CHECKED | DFCS_FLAT;
    }
    if (!enabled) {
        flags |= DFCS_INACTIVE;
    }
    DrawFrameControl(dc, &box, DFC_BUTTON, flags);
}

int CheckListView::SplitterAt(int x, int y) const {
    if (y < 0 || y >= headerHeight_) {
        return -1;
    }
    const int grip = Scale(4);
    for (const HeaderColumn& column : Columns(RowsRight())) {
        if (column.splitter >= 0 && x >= column.right - grip && x <= column.right + grip) {
            return column.splitter;
        }
    }
    return -1;
}

CheckListView::Hit CheckListView::HitTest(int x, int y) {
    Hit hit;
    RECT client{};
    GetClientRect(hwnd_, &client);
    if (y < 0 || y >= client.bottom || x < 0 || x >= client.right || (y >= headerHeight_ && x >= RowsRight())) {
        return hit;
    }
    if (y < headerHeight_) {
        if (x < checkColumn_ && RowCount() > 0) {
            hit.part = Part::MarkAll;
            hit.rect = RECT{0, 0, checkColumn_, headerHeight_};
        } else if (refColumn_ > 0 && x >= checkColumn_ && x < checkColumn_ + refColumn_) {
            hit.part = Part::ReferenceHeader;
            hit.rect = RECT{checkColumn_, 0, checkColumn_ + refColumn_, headerHeight_};
            hit.text = LoadStr(IDS_REF_TIP_HEADER);
        }
        return hit;
    }
    const int row = RowAt(y);
    if (row < 0) {
        return hit;
    }
    int top = headerHeight_;
    for (int i = first_; i < row; ++i) {
        top += RowHeight(i);
    }
    const int bottom = top + RowHeight(row);
    if (x < checkColumn_) {
        hit.part = Part::Mark;
        hit.row = row;
        hit.rect = RECT{0, top, checkColumn_, bottom};
        hit.text = LoadStr(IDS_HL_TIP_MARK);
        return hit;
    }
    if (refColumn_ > 0 && x < checkColumn_ + refColumn_) {
        if (ReferenceOf(row) != ReferenceKind::None) {
            hit.part = Part::Reference;
            hit.row = row;
            hit.rect = RECT{checkColumn_, top, checkColumn_ + refColumn_, bottom};
            hit.text = references_[static_cast<std::size_t>(row)].tip;
        }
        return hit;
    }
    RECT part{};
    std::wstring text = CellTip(row, x, top, bottom, part);
    if (!text.empty()) {
        hit.part = Part::Cell;
        hit.row = row;
        hit.rect = part;
        hit.text = std::move(text);
    }
    return hit;
}

std::wstring CheckListView::MarkAllTip() const {
    // Mit der Anzahl der markierten Eintraege (im Kopf ist dafuer kein Platz
    // neben den Spaltenueberschriften).
    wchar_t count[128]{};
    swprintf_s(count, LoadStr(IDS_HL_MARKED_COUNT).c_str(),
               static_cast<int>(std::count(marked_.begin(), marked_.end(), true)), RowCount());
    return LoadStr(IDS_HL_TIP_MARK_ALL) + L"\n" + count;
}

void CheckListView::UpdateTip(LPARAM point) {
    if (!tip_) {
        return;
    }
    Hit hit = HitTest(GET_X_LPARAM(point), GET_Y_LPARAM(point));
    if (hit == tipHit_) {
        return;
    }
    tipHit_ = std::move(hit);
    SendMessageW(tip_, TTM_POP, 0, 0);
    TTTOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    tool.uId = 1;
    tool.rect = tipHit_.part == Part::None ? RECT{} : tipHit_.rect;
    SendMessageW(tip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tool));
}

void CheckListView::RelayToTip(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (tip_) {
        MSG relay{hwnd_, msg, wParam, lParam, 0, {}};
        SendMessageW(tip_, TTM_RELAYEVENT, 0, reinterpret_cast<LPARAM>(&relay));
    }
}

LRESULT CALLBACK CheckListView::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<CheckListView*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<CheckListView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT CheckListView::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            RECT client{};
            GetClientRect(hwnd_, &client);
            const int width = std::max(1, static_cast<int>(client.right));
            const int height = std::max(1, static_cast<int>(client.bottom));
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
            HGDIOBJ old = SelectObject(memory, bitmap);
            Paint(memory);
            BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
            SelectObject(memory, old);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            LayoutScrollBar();
            UpdateScrollBar();
            Relayout();
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_GETDLGCODE:
            return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && dragSplitter_ < 0) {
                POINT point{};
                GetCursorPos(&point);
                ScreenToClient(hwnd_, &point);
                if (SplitterAt(point.x, point.y) >= 0) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
            }
            if (dragSplitter_ >= 0) {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE:
            if (dragSplitter_ >= 0) {
                OnSplitterDrag(dragSplitter_, GET_X_LPARAM(lParam) - dragOffset_);
                return 0;
            }
            UpdateTip(lParam);
            RelayToTip(msg, wParam, lParam);
            SetHotReference(tipHit_.part == Part::Reference ? tipHit_.row : -1);
            return 0;
        case WM_MOUSELEAVE:
            trackingLeave_ = false;
            SetHotReference(-1);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            RelayToTip(msg, wParam, lParam);
            SetFocus(hwnd_);
            const int x = GET_X_LPARAM(lParam);
            const int y = GET_Y_LPARAM(lParam);
            if (y < headerHeight_) {
                if (const int splitter = SplitterAt(x, y); splitter >= 0) {
                    if (msg == WM_LBUTTONDBLCLK) {
                        OnSplitterReset(splitter);  // Standardbreite.
                        return 0;
                    }
                    for (const HeaderColumn& column : Columns(RowsRight())) {
                        if (column.splitter == splitter) {
                            dragOffset_ = x - column.right;
                        }
                    }
                    dragSplitter_ = splitter;
                    SetCapture(hwnd_);
                    return 0;
                }
                // Kopf-Checkbox.
                if (x < checkColumn_ && RowCount() > 0 && onMark_) {
                    onMark_(-1);
                }
                return 0;
            }
            const int row = RowAt(y);
            if (row >= 0) {
                if (refColumn_ > 0 && x >= checkColumn_ && x < checkColumn_ + refColumn_ &&
                    ReferenceOf(row) != ReferenceKind::None) {
                    FireReference(row);  // Klappfeld (Phase 14).
                } else if (x < checkColumn_) {
                    // Nur die Markierung - der aktuelle Eintrag bleibt.
                    if (onMark_) {
                        onMark_(row);
                    }
                } else {
                    Select(row, true);
                    OnCellClicked(row, x);
                }
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (dragSplitter_ >= 0) {
                dragSplitter_ = -1;
                ReleaseCapture();
                return 0;
            }
            RelayToTip(msg, wParam, lParam);
            return 0;
        case WM_CAPTURECHANGED:
            dragSplitter_ = -1;
            return 0;
        case WM_NOTIFY: {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                tipText_ = tipHit_.part == Part::MarkAll ? MarkAllTip() : tipHit_.text;
                info->lpszText = tipText_.empty() ? nullptr : tipText_.data();
                info->szText[0] = L'\0';
                return 0;
            }
            return 0;
        }
        case WM_SYSKEYDOWN:
            // Alt+Pfeil runter: Klappfeld der Referenz (wie bei einer
            // Combobox).
            if (wParam == VK_DOWN && current_ >= 0 && ReferenceOf(current_) != ReferenceKind::None) {
                FireReference(current_);
                return 0;
            }
            break;
        case WM_KEYDOWN: {
            if (RowCount() == 0) {
                return 0;
            }
            const int last = RowCount() - 1;
            const int page = VisibleRowCount(first_);
            switch (wParam) {
                case VK_UP: Select(current_ < 0 ? 0 : current_ - 1, true); return 0;
                case VK_DOWN: Select(current_ < 0 ? 0 : current_ + 1, true); return 0;
                case VK_PRIOR: Select(current_ < 0 ? 0 : current_ - page, true); return 0;
                case VK_NEXT: Select(current_ < 0 ? 0 : current_ + page, true); return 0;
                case VK_HOME: Select(0, true); return 0;
                case VK_END: Select(last, true); return 0;
                case VK_SPACE:
                    if (current_ >= 0 && onMark_) {
                        onMark_(current_);
                    }
                    return 0;
                case 'A':
                    if ((GetKeyState(VK_CONTROL) & 0x8000) && onMark_) {
                        onMark_(-1);
                        return 0;
                    }
                    break;
                default: break;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        }
        case WM_VSCROLL: {
            const int last = std::max(0, RowCount() - 1);
            int target = first_;
            switch (LOWORD(wParam)) {
                case SB_LINEUP: --target; break;
                case SB_LINEDOWN: ++target; break;
                case SB_PAGEUP: target -= VisibleRowCount(first_); break;
                case SB_PAGEDOWN: target += VisibleRowCount(first_); break;
                case SB_TOP: target = 0; break;
                case SB_BOTTOM: target = last; break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: {
                    SCROLLINFO info{};
                    info.cbSize = sizeof(info);
                    info.fMask = SIF_TRACKPOS;
                    GetScrollInfo(scroll_, SB_CTL, &info);
                    target = info.nTrackPos;
                    break;
                }
                default: break;
            }
            first_ = std::clamp(target, 0, last);
            tipHit_ = Hit{};
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            wheelRemainder_ += GET_WHEEL_DELTA_WPARAM(wParam);
            const int notches = wheelRemainder_ / WHEEL_DELTA;
            wheelRemainder_ %= WHEEL_DELTA;
            if (notches != 0) {
                const int last = std::max(0, RowCount() - 1);
                first_ = std::clamp(first_ - 3 * notches, 0, last);
                tipHit_ = Hit{};
                UpdateScrollBar();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace avtail
