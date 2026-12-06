#include "FilterDropDown.h"

#include <windowsx.h>

#include <algorithm>

#include "FavoriteList.h"
#include "IndicatorDrawing.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFilterList";
constexpr COLORREF kMatchBackground = RGB(255, 230, 120);  // Listenfilter-Treffer.
constexpr int kGripSize = 14;
constexpr int kVisibleRowsDefault = 12;

int TextWidth(HDC dc, const std::wstring& text, std::size_t length) {
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(std::min(length, text.size())), &size);
    return static_cast<int>(size.cx);
}

// Text in `rect` (mit "..." gekuerzt), Fundstellen hinterlegt.
void DrawMarkedText(HDC dc, RECT rect, const std::wstring& text,
                    const std::vector<std::pair<std::size_t, std::size_t>>& spans, COLORREF textColor) {
    SetTextColor(dc, textColor);
    for (const auto& [start, length] : spans) {
        const int left = static_cast<int>(rect.left) + TextWidth(dc, text, start);
        const int right =
            std::min(static_cast<int>(rect.right), static_cast<int>(rect.left) + TextWidth(dc, text, start + length));
        if (left < right) {
            FillSolid(dc, RECT{left, rect.top + 2, right, rect.bottom - 2}, kMatchBackground);
        }
    }
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

}  // namespace

FilterDropDown::~FilterDropDown() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

bool FilterDropDown::Create(HINSTANCE instance, HWND owner, HFONT font, HIMAGELIST images, int iconSize,
                            Glyphs glyphs, Callbacks callbacks) {
    font_ = font;
    images_ = images;
    iconSize_ = iconSize;
    glyphs_ = glyphs;
    callbacks_ = std::move(callbacks);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = &FilterDropDown::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    // Nie aktiv (WS_EX_NOACTIVATE, WM_MOUSEACTIVATE): der Fokus bleibt in
    // der Eingabezeile.
    CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClassName, L"",
                    WS_POPUP | WS_BORDER | WS_VSCROLL, 0, 0, 0, 0, owner, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, font_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    rowHeight_ = std::max(static_cast<int>(metrics.tmHeight), iconSize_) + 6;

    // Ein Tooltip, dessen Bereich der Zeile unter der Maus folgt
    // (TTS_ALWAYSTIP: die Liste wird nie aktiv).
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                           CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance,
                           nullptr);
    SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, GetSystemMetrics(SM_CXSCREEN) / 2);
    TOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    tool.uId = 1;
    tool.lpszText = LPSTR_TEXTCALLBACKW;
    SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    return true;
}

void FilterDropDown::TrackTip(int index) {
    if (!tip_ || index == tipRow_) {
        return;
    }
    tipRow_ = index;
    SendMessageW(tip_, TTM_POP, 0, 0);
    TOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    tool.uId = 1;
    if (index >= 0) {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int top = (index - first_) * rowHeight_;
        tool.rect = RECT{0, top, client.right, top + rowHeight_};
    }
    SendMessageW(tip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tool));
}

std::wstring FilterDropDown::TipText() const {
    if (tipRow_ < 0 || tipRow_ >= static_cast<int>(rows_.size())) {
        return {};
    }
    const FilterListRow& row = rows_[static_cast<std::size_t>(tipRow_)];
    const FilterGroup* group = GroupOf(row);
    return group ? FilterListTipText(*group, row.kind == FilterListRow::Kind::Favorite) : std::wstring();
}

void FilterDropDown::Show(const RECT& anchor, FilterLibrary& library, const std::wstring& filter) {
    library_ = &library;
    filter_ = filter;
    first_ = 0;
    highlighted_ = -1;
    Rebuild();
    // Groesse: fuer die Sitzung gemerkt, sonst so breit wie die Eingabezeile
    // und ein Dutzend Zeilen hoch.
    int width = std::max<int>(anchor.right - anchor.left, library.listSize.cx);
    int height = library.listSize.cy > 0 ? library.listSize.cy : kVisibleRowsDefault * rowHeight_ + 2;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor);
    int top = anchor.bottom;
    if (top + height > monitor.rcWork.bottom && anchor.top - height >= monitor.rcWork.top) {
        top = anchor.top - height;  // kein Platz darunter: darueber.
    }
    width = std::min<int>(width, monitor.rcWork.right - monitor.rcWork.left);
    const int left = std::clamp<int>(anchor.left, monitor.rcWork.left, monitor.rcWork.right - width);
    SetWindowPos(hwnd_, HWND_TOPMOST, left, top, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    UpdateScrollBar();
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void FilterDropDown::Hide() {
    TrackTip(-1);
    if (hwnd_) {
        ShowWindow(hwnd_, SW_HIDE);
    }
    highlighted_ = -1;
}

void FilterDropDown::SetFilter(const std::wstring& filter) {
    if (filter == filter_) {
        return;
    }
    filter_ = filter;
    first_ = 0;
    highlighted_ = -1;
    Rebuild();
}

void FilterDropDown::Rebuild() {
    if (!library_) {
        return;
    }
    rows_ = BuildFilterListRows(library_->favorites, library_->history.Entries(), library_->favoritesCollapsed,
                                filter_);
    if (highlighted_ >= static_cast<int>(rows_.size())) {
        highlighted_ = -1;
    }
    UpdateScrollBar();
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, TRUE);
    }
}

const FilterGroup* FilterDropDown::GroupOf(const FilterListRow& row) const {
    if (!library_) {
        return nullptr;
    }
    if (row.kind == FilterListRow::Kind::Favorite && row.index < library_->favorites.size()) {
        return &library_->favorites[row.index];
    }
    if (row.kind == FilterListRow::Kind::Recent && row.index < library_->history.Entries().size()) {
        return &library_->history.Entries()[row.index];
    }
    return nullptr;
}

bool FilterDropDown::IsSelectable(int index) const {
    return index >= 0 && index < static_cast<int>(rows_.size()) &&
           (rows_[static_cast<std::size_t>(index)].kind == FilterListRow::Kind::Favorite ||
            rows_[static_cast<std::size_t>(index)].kind == FilterListRow::Kind::Recent);
}

bool FilterDropDown::HandleNavigationKey(WPARAM key) {
    if (!IsVisible() || rows_.empty()) {
        return false;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int page = std::max(1, static_cast<int>(client.bottom) / rowHeight_ - 1);
    int step = 0;
    switch (key) {
        case VK_UP: step = -1; break;
        case VK_DOWN: step = 1; break;
        case VK_PRIOR: step = -page; break;
        case VK_NEXT: step = page; break;
        default: return false;
    }
    int index = highlighted_ < 0 ? (step > 0 ? -1 : static_cast<int>(rows_.size())) : highlighted_;
    const int direction = step > 0 ? 1 : -1;
    int moved = 0;
    int candidate = index;
    // Um |step| waehlbare Zeilen weiter, Kopf- und Trennzeile ueberspringen.
    while (moved < std::abs(step)) {
        candidate += direction;
        if (candidate < 0 || candidate >= static_cast<int>(rows_.size())) {
            break;
        }
        if (IsSelectable(candidate)) {
            index = candidate;
            ++moved;
        }
    }
    if (IsSelectable(index)) {
        highlighted_ = index;
        EnsureVisible(index);
        InvalidateRect(hwnd_, nullptr, TRUE);
    }
    return true;
}

bool FilterDropDown::SelectHighlighted() {
    if (!IsVisible() || !IsSelectable(highlighted_)) {
        return false;
    }
    Activate(highlighted_);
    return true;
}

void FilterDropDown::Activate(int index) {
    const FilterListRow& row = rows_[static_cast<std::size_t>(index)];
    if (row.kind == FilterListRow::Kind::FavoritesHeader) {
        if (library_) {
            library_->favoritesCollapsed = !library_->favoritesCollapsed;
        }
        Rebuild();
        if (callbacks_.favoritesToggled) {
            callbacks_.favoritesToggled();
        }
        return;
    }
    const FilterGroup* group = GroupOf(row);
    if (group && callbacks_.select) {
        const FilterGroup copy = *group;  // die Auswahl kann die Listen aendern.
        callbacks_.select(copy, row.kind == FilterListRow::Kind::Favorite);
    }
}

void FilterDropDown::EnsureVisible(int index) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int visible = std::max(1, static_cast<int>(client.bottom) / rowHeight_);
    if (index < first_) {
        first_ = index;
    } else if (index >= first_ + visible) {
        first_ = index - visible + 1;
    }
    UpdateScrollBar();
}

void FilterDropDown::UpdateScrollBar() {
    if (!hwnd_) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int visible = std::max(1, static_cast<int>(client.bottom) / rowHeight_);
    first_ = std::clamp(first_, 0, std::max(0, static_cast<int>(rows_.size()) - visible));
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMin = 0;
    info.nMax = std::max(0, static_cast<int>(rows_.size()) - 1);
    info.nPage = static_cast<UINT>(visible);
    info.nPos = first_;
    SetScrollInfo(hwnd_, SB_VERT, &info, TRUE);
}

int FilterDropDown::RowAt(int y) const {
    const int index = first_ + y / rowHeight_;
    return index >= 0 && index < static_cast<int>(rows_.size()) ? index : -1;
}

RECT FilterDropDown::GripRect() const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    return RECT{client.right - kGripSize, client.bottom - kGripSize, client.right, client.bottom};
}

void FilterDropDown::PaintRow(HDC dc, const RECT& rect, const FilterListRow& row, bool highlighted) {
    const COLORREF background = GetSysColor(highlighted ? COLOR_HIGHLIGHT : COLOR_WINDOW);
    const COLORREF text = GetSysColor(highlighted ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
    FillSolid(dc, rect, background);
    const int iconTop = rect.top + (rect.bottom - rect.top - iconSize_) / 2;
    if (row.kind == FilterListRow::Kind::Separator) {
        // "ein einfacher durchgehender Strich".
        const int y = (rect.top + rect.bottom) / 2;
        FillSolid(dc, RECT{rect.left + 4, y, rect.right - 4, y + 1}, GetSysColor(COLOR_3DSHADOW));
        return;
    }
    if (row.kind == FilterListRow::Kind::FavoritesHeader) {
        // "★ Favorites (x) ▾" - ▾ klappt die Favoriten ein/aus.
        ImageList_Draw(images_, glyphs_.favorite, dc, rect.left + 4, iconTop, ILD_TRANSPARENT);
        const std::wstring label =
            L"Favorites (" + std::to_wstring(library_ ? library_->favorites.size() : 0) + L")";
        RECT textRect{rect.left + 8 + iconSize_, rect.top, rect.right - 24, rect.bottom};
        SetTextColor(dc, text);
        DrawTextW(dc, label.c_str(), -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SIZE extent{};
        GetTextExtentPoint32W(dc, label.c_str(), static_cast<int>(label.size()), &extent);
        const int arrowX = textRect.left + extent.cx + 12;
        const bool collapsed = library_ && library_->favoritesCollapsed;
        DrawArrow(dc, arrowX, (rect.top + rect.bottom) / 2, 9, collapsed ? 1 : 3, text);
        return;
    }
    const FilterGroup* group = GroupOf(row);
    if (!group || group->entries.empty()) {
        return;
    }
    // Vier stellungsgebundene Symbole ([12]): fehlt eines, bleibt der Platz leer.
    const FilterEntry& first = group->entries.front();
    const int column = iconSize_ + 4;
    int x = rect.left + 4;
    const int symbols[4] = {
        group->IsMulti() ? (group->IsScoped() ? glyphs_.scopedGroup : glyphs_.group) : first.mode == SearchMode::Regex ? glyphs_.regex : glyphs_.text,
        !group->IsMulti() && first.caseInsensitive ? glyphs_.ignoreCase : -1,
        !group->IsMulti() && first.mode == SearchMode::PlainText && first.wholeWord ? glyphs_.wholeWord : -1,
        !group->IsMulti() && first.invert ? glyphs_.invert : -1,
    };
    for (int symbol : symbols) {
        if (symbol >= 0) {
            ImageList_Draw(images_, symbol, dc, x, iconTop, ILD_TRANSPARENT);
        }
        x += column;
    }
    x += 4;
    // Bezeichner-Spalte nur, wenn ein Eintrag der Liste einen hat.
    int nameWidth = 0;
    for (const FilterListRow& other : rows_) {
        if (const FilterGroup* otherGroup = GroupOf(other); otherGroup && !otherGroup->name.empty()) {
            nameWidth = std::max(nameWidth, TextWidth(dc, otherGroup->name, otherGroup->name.size()) + 12);
        }
    }
    nameWidth = std::min(nameWidth, (static_cast<int>(rect.right) - x) / 3);
    if (nameWidth > 0) {
        DrawMarkedText(dc, RECT{x, rect.top, x + nameWidth - 8, rect.bottom}, group->name, row.nameSpans, text);
        x += nameWidth;
    }
    DrawMarkedText(dc, RECT{x, rect.top, rect.right - 4, rect.bottom}, group->ListText(), row.textSpans, text);
}

void FilterDropDown::Paint(HDC dc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    HGDIOBJ old = SelectObject(dc, font_);
    SetBkMode(dc, TRANSPARENT);
    int y = 0;
    for (int index = first_; index < static_cast<int>(rows_.size()) && y < client.bottom; ++index) {
        const RECT rect{0, y, client.right, y + rowHeight_};
        PaintRow(dc, rect, rows_[static_cast<std::size_t>(index)], index == highlighted_);
        y += rowHeight_;
    }
    if (y < client.bottom) {
        FillSolid(dc, RECT{0, y, client.right, client.bottom}, GetSysColor(COLOR_WINDOW));
    }
    // Anfasser zum Aendern der Groesse ([12]).
    RECT grip = GripRect();
    DrawFrameControl(dc, &grip, DFC_SCROLL, DFCS_SCROLLSIZEGRIP);
    SelectObject(dc, old);
}

LRESULT CALLBACK FilterDropDown::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<FilterDropDown*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<FilterDropDown*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT FilterDropDown::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            Paint(dc);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_MOUSEMOVE: {
            const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (resizing_) {
                POINT screen = point;
                ClientToScreen(hwnd_, &screen);
                const int width = std::max(160, static_cast<int>(sizeAtStart_.cx + screen.x - resizeStart_.x));
                const int height = std::max(3 * rowHeight_, static_cast<int>(sizeAtStart_.cy + screen.y - resizeStart_.y));
                SetWindowPos(hwnd_, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                if (library_) {
                    library_->listSize = SIZE{width, height};  // fuer die Sitzung.
                }
                return 0;
            }
            const int index = RowAt(point.y);
            if (index != highlighted_ && IsSelectable(index)) {
                highlighted_ = index;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            const RECT grip = GripRect();
            TrackTip(PtInRect(&grip, point) ? -1 : index);
            if (tip_) {
                MSG relay{hwnd_, msg, wParam, lParam, 0, {}};
                SendMessageW(tip_, TTM_RELAYEVENT, 0, reinterpret_cast<LPARAM>(&relay));
            }
            return 0;
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                tipText_ = TipText();  // leer = kein Tooltip.
                reinterpret_cast<NMTTDISPINFOW*>(lParam)->lpszText = tipText_.data();
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const RECT grip = GripRect();
            if (PtInRect(&grip, point)) {
                resizing_ = true;
                resizeStart_ = point;
                ClientToScreen(hwnd_, &resizeStart_);
                RECT window{};
                GetWindowRect(hwnd_, &window);
                sizeAtStart_ = SIZE{window.right - window.left, window.bottom - window.top};
                SetCapture(hwnd_);
                return 0;
            }
            const int index = RowAt(point.y);
            if (index >= 0 && rows_[static_cast<std::size_t>(index)].kind != FilterListRow::Kind::Separator) {
                Activate(index);
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (resizing_) {
                resizing_ = false;
                ReleaseCapture();
            }
            return 0;
        case WM_SETCURSOR: {
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(hwnd_, &point);
            const RECT grip = GripRect();
            SetCursor(LoadCursorW(nullptr, PtInRect(&grip, point) ? IDC_SIZENWSE : IDC_ARROW));
            return TRUE;
        }
        case WM_MOUSEWHEEL:
            TrackTip(-1);
            first_ -= GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA * 3;
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_VSCROLL: {
            SCROLLINFO info{};
            info.cbSize = sizeof(info);
            info.fMask = SIF_ALL;
            GetScrollInfo(hwnd_, SB_VERT, &info);
            TrackTip(-1);
            switch (LOWORD(wParam)) {
                case SB_LINEUP: --first_; break;
                case SB_LINEDOWN: ++first_; break;
                case SB_PAGEUP: first_ -= static_cast<int>(info.nPage); break;
                case SB_PAGEDOWN: first_ += static_cast<int>(info.nPage); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: first_ = info.nTrackPos; break;
                default: break;
            }
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
