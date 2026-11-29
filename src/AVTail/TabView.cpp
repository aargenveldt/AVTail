#include "TabView.h"

#include <windowsx.h>

#include <algorithm>

#include "RecentFileList.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kPlaceholderClass[] = L"AVTailEmptyView";

}  // namespace

TabView::~TabView() {
    // Die Tabs zuerst (sie joinen ihre Hintergrund-Threads).
    tabs_.clear();
    if (placeholder_ && IsWindow(placeholder_)) {
        DestroyWindow(placeholder_);
    }
}

bool TabView::Create(HWND parent, HINSTANCE instance, HFONT font, HFONT boldFont) {
    font_ = font;
    if (!strip_.Create(parent, instance, font, boldFont)) {
        return false;
    }
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &TabView::PlaceholderProc;
        wc.hInstance = instance;
        wc.lpszClassName = kPlaceholderClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        RegisterClassExW(&wc);
        registered = true;
    }
    placeholder_ = CreateWindowExW(0, kPlaceholderClass, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr,
                                   instance, this);
    return placeholder_ != nullptr;
}

FileTab* TabView::Tab(int index) const {
    return index >= 0 && index < Count() ? tabs_[static_cast<std::size_t>(index)].get() : nullptr;
}

int TabView::IndexOf(const FileTab* tab) const {
    for (int i = 0; i < Count(); ++i) {
        if (tabs_[static_cast<std::size_t>(i)].get() == tab) {
            return i;
        }
    }
    return -1;
}

int TabView::FindTab(const std::wstring& path) const {
    for (int i = 0; i < Count(); ++i) {
        if (SamePath(tabs_[static_cast<std::size_t>(i)]->Path(), path)) {
            return i;
        }
    }
    return -1;
}

int TabView::InsertTab(int index, std::unique_ptr<FileTab> tab) {
    index = std::clamp(index, 0, Count());
    const std::wstring tooltip = tab->Path();
    tabs_.insert(tabs_.begin() + index, std::move(tab));
    if (active_ >= index) {
        ++active_;
    }
    strip_.InsertItem(index, std::wstring(), tooltip);
    strip_.SetActive(active_);
    if (shown_) {
        tabs_[static_cast<std::size_t>(index)]->SetBounds(content_);
    }
    return index;
}

std::unique_ptr<FileTab> TabView::RemoveTab(int index) {
    if (index < 0 || index >= Count()) {
        return nullptr;
    }
    std::unique_ptr<FileTab> tab = std::move(tabs_[static_cast<std::size_t>(index)]);
    tabs_.erase(tabs_.begin() + index);
    strip_.RemoveItem(index);
    if (active_ == index) {
        active_ = -1;
    } else if (active_ > index) {
        --active_;
    }
    tab->Show(false);
    return tab;
}

void TabView::MoveTab(int from, int to) {
    const int count = Count();
    if (from < 0 || from >= count || to < 0 || to >= count || from == to) {
        return;
    }
    std::unique_ptr<FileTab> moved = std::move(tabs_[static_cast<std::size_t>(from)]);
    tabs_.erase(tabs_.begin() + from);
    tabs_.insert(tabs_.begin() + to, std::move(moved));
    if (active_ == from) {
        active_ = to;
    } else if (from < active_ && to >= active_) {
        --active_;
    } else if (from > active_ && to <= active_) {
        ++active_;
    }
    strip_.SetActive(active_);
}

void TabView::Activate(int index) {
    if (index < 0 || index >= Count()) {
        index = -1;
    }
    if (active_ >= 0 && active_ != index && active_ < Count()) {
        tabs_[static_cast<std::size_t>(active_)]->Show(false);
    }
    active_ = index;
    if (index >= 0 && shown_) {
        tabs_[static_cast<std::size_t>(index)]->SetBounds(content_);
        tabs_[static_cast<std::size_t>(index)]->Show(true);
    }
    // Rollt einen nicht sichtbaren Reiter in die Leiste.
    strip_.SetActive(active_);
}

void TabView::Layout(const RECT* strip, const RECT& content, bool placeholder) {
    shown_ = true;
    content_ = content;
    if (strip) {
        strip_.SetBounds(*strip);
        ShowWindow(strip_.Handle(), SW_SHOWNA);
    } else {
        ShowWindow(strip_.Handle(), SW_HIDE);
    }
    // Nur der sichtbare Tab - die anderen bekommen die Groesse beim
    // Aktivieren (das Ziehen des Ansichtstrenners bleibt so fluessig).
    if (FileTab* active = ActiveTab()) {
        active->SetBounds(content);
        active->Show(true);
    }
    if (placeholder_) {
        if (placeholder && tabs_.empty()) {
            SetWindowPos(placeholder_, nullptr, content.left, content.top, content.right - content.left,
                         content.bottom - content.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            InvalidateRect(placeholder_, nullptr, FALSE);
        } else {
            ShowWindow(placeholder_, SW_HIDE);
        }
    }
}

void TabView::Hide() {
    shown_ = false;
    ShowWindow(strip_.Handle(), SW_HIDE);
    if (placeholder_) {
        ShowWindow(placeholder_, SW_HIDE);
    }
    for (const std::unique_ptr<FileTab>& tab : tabs_) {
        tab->Show(false);
    }
}

bool TabView::Owns(HWND window) const {
    if (!window) {
        return false;
    }
    if (window == strip_.Handle() || window == placeholder_) {
        return true;
    }
    for (const std::unique_ptr<FileTab>& tab : tabs_) {
        if (tab->Handle() && (window == tab->Handle() || IsChild(tab->Handle(), window))) {
            return true;
        }
    }
    return false;
}

LRESULT CALLBACK TabView::PlaceholderProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
    }
    auto* self = reinterpret_cast<TabView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            if (self) {
                self->placeholder_ = nullptr;
            }
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            if (self) {
                self->PaintPlaceholder(dc);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            // Der Platzhalter nimmt den Tastaturfokus: so bleibt die leere
            // Ansicht fokussiert (Ctrl+O oeffnet dort).
            SetFocus(hwnd);
            return 0;
        case WM_RBUTTONUP:
            if (self && self->placeholderMenu_) {
                POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ClientToScreen(hwnd, &point);
                self->placeholderMenu_(point);
            }
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void TabView::PaintPlaceholder(HDC dc) {
    RECT client{};
    GetClientRect(placeholder_, &client);
    HBRUSH background = GetSysColorBrush(COLOR_APPWORKSPACE);
    FillRect(dc, &client, background);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    // Bei dunklem Arbeitsflaechen-Hintergrund (Hochkontrast) heller Text.
    const COLORREF back = GetSysColor(COLOR_APPWORKSPACE);
    if (GetRValue(back) + GetGValue(back) + GetBValue(back) < 3 * 96) {
        SetTextColor(dc, GetSysColor(COLOR_HIGHLIGHTTEXT));
    }
    HGDIOBJ oldFont = SelectObject(dc, font_ ? font_ : GetStockObject(DEFAULT_GUI_FONT));
    const std::wstring text = LoadStr(IDS_VIEW_EMPTY_HINT);
    RECT rect = client;
    InflateRect(&rect, -8, -8);
    RECT measure = rect;
    DrawTextW(dc, text.c_str(), -1, &measure, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    const int height = measure.bottom - measure.top;
    rect.top = std::max(rect.top, (client.top + client.bottom - height) / 2);
    DrawTextW(dc, text.c_str(), -1, &rect, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

}  // namespace avtail
