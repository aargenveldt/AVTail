#include "FilterColumnHeader.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

#include "FilterResultView.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

const wchar_t kClassName[] = L"AVTailFilterColumnHeader";
// Greifbereich eines Trenners links und rechts.
constexpr int kDividerGripPx = 3;

enum MenuId : UINT {
    kMenuLine = 1,
    kMenuTime,
    kMenuGroups,
    kMenuTextOnly,
    kMenuToggleWidth,
    kMenuAllOptimal,
    kMenuAllMinimal,
};

}  // namespace

FilterColumnHeader::FilterColumnHeader(FilterResultView& view) : view_(view) {}

FilterColumnHeader::~FilterColumnHeader() {
    if (hwnd_) {
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        DestroyWindow(hwnd_);
    }
}

bool FilterColumnHeader::Create(HWND parent, HINSTANCE instance, HFONT uiFont) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        registered = RegisterClassExW(&wc) != 0;
    }
    uiFont_ = uiFont;
    hwnd_ = CreateWindowExW(0, kClassName, nullptr, WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr,
                            instance, this);
    if (!hwnd_) {
        return false;
    }
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_ ? static_cast<HGDIOBJ>(uiFont_) : GetStockObject(DEFAULT_GUI_FONT));
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    heightPx_ = static_cast<int>(metrics.tmHeight) + 6;

    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, instance, nullptr);
    if (tip_) {
        TTTOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.hwnd = hwnd_;
        tool.uId = 1;
        tool.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
        SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, 600);
        if (uiFont_) {
            SendMessageW(tip_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        }
    }
    return true;
}

void FilterColumnHeader::Refresh() {
    if (hwnd_) {
        tipItem_ = -2;
        if (tip_) {
            SendMessageW(tip_, TTM_POP, 0, 0);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

LRESULT CALLBACK FilterColumnHeader::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<FilterColumnHeader*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<FilterColumnHeader*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        self->tip_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

int FilterColumnHeader::ViewOffsetX() const {
    // Die Ansicht hat einen Client-Rand (WS_EX_CLIENTEDGE) - ihre
    // Client-Koordinaten liegen gegenueber dem Kopf versetzt.
    POINT origin{0, 0};
    if (hwnd_ && view_.Handle()) {
        MapWindowPoints(view_.Handle(), hwnd_, &origin, 1);
    }
    return origin.x;
}

std::vector<FilterResultView::HeaderItem> FilterColumnHeader::Items() const {
    std::vector<FilterResultView::HeaderItem> items = view_.HeaderItems();
    const int dx = ViewOffsetX();
    for (auto& item : items) {
        item.left += dx;
    }
    return items;
}

int FilterColumnHeader::ContentLeft() const {
    return view_.ContentLeftPx() + ViewOffsetX();
}

int FilterColumnHeader::DividerAt(int x) const {
    const auto items = Items();
    if (x < ContentLeft()) {
        return -1;
    }
    // Von rechts nach links: bei sehr schmalen Spalten gewinnt die rechte,
    // damit eine auf Minimum gezogene Spalte wieder greifbar bleibt.
    for (int i = static_cast<int>(items.size()) - 1; i >= 0; --i) {
        const auto& item = items[static_cast<std::size_t>(i)];
        const int edge = item.left + item.width;
        if (item.resizable && x >= edge - kDividerGripPx && x <= edge + kDividerGripPx &&
            edge > ContentLeft()) {
            return i;
        }
    }
    return -1;
}

int FilterColumnHeader::ItemAt(int x) const {
    if (x < ContentLeft()) {
        return -1;
    }
    const auto items = Items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (x >= items[i].left && x < items[i].left + items[i].width) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void FilterColumnHeader::OnPaint() {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd_, &ps);
    RECT client;
    GetClientRect(hwnd_, &client);
    const int width = client.right;
    const int height = client.bottom;
    // Doppelt gepuffert - der Kopf wird beim Ziehen eines Trenners laufend
    // neu gezeichnet.
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, std::max(1, width), std::max(1, height));
    HGDIOBJ oldBitmap = SelectObject(memory, bitmap);
    FillRect(memory, &client, GetSysColorBrush(COLOR_BTNFACE));
    HGDIOBJ oldFont = SelectObject(memory, uiFont_ ? static_cast<HGDIOBJ>(uiFont_) : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(memory, TRANSPARENT);
    SetTextColor(memory, GetSysColor(COLOR_BTNTEXT));
    HPEN pen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW));
    HGDIOBJ oldPen = SelectObject(memory, pen);

    const int contentLeft = ContentLeft();
    IntersectClipRect(memory, contentLeft, 0, width, height);
    for (const auto& item : Items()) {
        if (item.left + item.width <= contentLeft || item.left >= width) {
            continue;
        }
        RECT text{item.left + 4, 0, item.left + item.width - 4, height - 1};
        DrawTextW(memory, item.title.c_str(), static_cast<int>(item.title.size()), &text,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (item.resizable) {
            const int edge = item.left + item.width - 1;
            MoveToEx(memory, edge, 2, nullptr);
            LineTo(memory, edge, height - 3);
        }
    }
    SelectClipRgn(memory, nullptr);
    MoveToEx(memory, 0, height - 1, nullptr);
    LineTo(memory, width, height - 1);

    BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
    SelectObject(memory, oldPen);
    DeleteObject(pen);
    SelectObject(memory, oldFont);
    SelectObject(memory, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(hwnd_, &ps);
}

void FilterColumnHeader::UpdateTip(int x) {
    if (!tip_) {
        return;
    }
    const int item = dragItem_ >= 0 ? -1 : ItemAt(x);
    if (item == tipItem_) {
        return;
    }
    tipItem_ = item;
    SendMessageW(tip_, TTM_POP, 0, 0);
    TTTOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    tool.uId = 1;
    tipText_.clear();
    if (item >= 0) {
        const auto items = Items();
        const auto& header = items[static_cast<std::size_t>(item)];
        tipText_ = header.tooltip.empty() ? header.title : header.tooltip;
        RECT client;
        GetClientRect(hwnd_, &client);
        tool.rect = RECT{std::max(header.left, ContentLeft()), 0,
                         std::min<LONG>(header.left + header.width, client.right), client.bottom};
    }
    SendMessageW(tip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tool));
}

void FilterColumnHeader::ShowContextMenu(POINT screen) {
    POINT client = screen;
    ScreenToClient(hwnd_, &client);
    const int item = ItemAt(client.x);
    const auto items = Items();
    const bool overColumn = item >= 0 && items[static_cast<std::size_t>(item)].resizable;
    const FilterResultView::ColumnOptions options = view_.GetColumnOptions();

    HMENU menu = CreatePopupMenu();
    auto add = [menu](UINT id, UINT text, bool checked, bool enabled = true) {
        AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : 0) | (enabled ? 0 : MF_GRAYED), id,
                    LoadStr(text).c_str());
    };
    add(kMenuLine, IDS_FC_LINE, options.showLine);
    add(kMenuTime, IDS_FC_TIME, options.showTime);
    add(kMenuGroups, IDS_FC_GROUPS, options.showGroups);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(kMenuTextOnly, IDS_FC_TEXT_ONLY, options.textOnly);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (overColumn) {
        add(kMenuToggleWidth,
            view_.ToggleMinimizes(static_cast<std::size_t>(item)) ? IDS_FC_MINIMIZE : IDS_FC_OPTIMAL, false);
    }
    add(kMenuAllOptimal, IDS_FC_ALL_OPTIMAL, false, view_.HasVisibleColumns());
    add(kMenuAllMinimal, IDS_FC_ALL_MINIMAL, false, view_.HasVisibleColumns());
    const UINT command = static_cast<UINT>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr));
    DestroyMenu(menu);

    FilterResultView::ColumnOptions changed = options;
    switch (command) {
        case kMenuLine: changed.showLine = !changed.showLine; break;
        case kMenuTime: changed.showTime = !changed.showTime; break;
        case kMenuGroups: changed.showGroups = !changed.showGroups; break;
        case kMenuTextOnly: changed.textOnly = !changed.textOnly; break;
        case kMenuToggleWidth: view_.ToggleColumnWidth(static_cast<std::size_t>(item)); return;
        case kMenuAllOptimal: view_.SetAllColumnsOptimal(); return;
        case kMenuAllMinimal: view_.SetAllColumnsMinimal(); return;
        default: return;
    }
    view_.SetColumnOptions(changed);
}

LRESULT FilterColumnHeader::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (tip_ && (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_RBUTTONDOWN ||
                 msg == WM_RBUTTONUP)) {
        MSG relay{hwnd_, msg, wParam, lParam, 0, {}};
        SendMessageW(tip_, TTM_RELAYEVENT, 0, reinterpret_cast<LPARAM>(&relay));
    }
    switch (msg) {
        case WM_PAINT:
            OnPaint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                POINT point;
                GetCursorPos(&point);
                ScreenToClient(hwnd_, &point);
                if (dragItem_ >= 0 || DividerAt(point.x) >= 0) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
            }
            break;
        case WM_LBUTTONDOWN: {
            const int x = GET_X_LPARAM(lParam);
            const int divider = DividerAt(x);
            if (divider >= 0) {
                const auto items = Items();
                dragItem_ = divider;
                dragStartX_ = x;
                dragStartWidth_ = items[static_cast<std::size_t>(divider)].width;
                SetCapture(hwnd_);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            const int x = GET_X_LPARAM(lParam);
            if (dragItem_ >= 0) {
                view_.SetColumnWidthPx(static_cast<std::size_t>(dragItem_), dragStartWidth_ + x - dragStartX_);
                UpdateWindow(hwnd_);
            }
            UpdateTip(x);
            return 0;
        }
        case WM_LBUTTONUP:
            if (dragItem_ >= 0) {
                dragItem_ = -1;
                ReleaseCapture();
            }
            return 0;
        case WM_CAPTURECHANGED:
            dragItem_ = -1;
            return 0;
        case WM_LBUTTONDBLCLK: {
            const int divider = DividerAt(GET_X_LPARAM(lParam));
            if (divider >= 0) {
                view_.ToggleColumnWidth(static_cast<std::size_t>(divider));
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            POINT screen{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ClientToScreen(hwnd_, &screen);
            ShowContextMenu(screen);
            return 0;
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (tip_ && header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                info->lpszText = tipText_.empty() ? nullptr : tipText_.data();
                info->szText[0] = L'\0';
                return 0;
            }
            break;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace avtail
