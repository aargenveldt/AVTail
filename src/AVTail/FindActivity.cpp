#include "FindActivity.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>

#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFindActivity";
constexpr UINT_PTR kDelayTimerId = 1;
constexpr UINT_PTR kSpinTimerId = 2;
constexpr UINT kSpinMs = 100;
constexpr int kSpinnerDots = 8;
constexpr int kCancelId = 1;
// Fuer die Breite: die laengste zu erwartende Anzeige.
constexpr wchar_t kWidestNumber[] = L"+999,999,999,999";

}  // namespace

FindActivity::~FindActivity() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

bool FindActivity::Create(HWND parent, HINSTANCE instance, HFONT font) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &FindActivity::StaticWndProc;
        wc.hInstance = instance;
        wc.lpszClassName = kClassName;
        wc.hCursor = LoadCursorW(nullptr, IDC_APPSTARTING);
        RegisterClassExW(&wc);
        registered = true;
    }
    font_ = font;
    CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_CLIPCHILDREN | WS_BORDER, 0, 0, 0, 0, parent, nullptr, instance,
                    this);
    if (!hwnd_) {
        return false;
    }
    HDC dc = GetDC(hwnd_);
    dpi_ = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    cancel_ = CreateWindowExW(0, WC_BUTTONW, LoadStr(IDS_HL_CANCEL).c_str(), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                              0, 0, 10, 10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCancelId)), instance,
                              nullptr);
    SendMessageW(cancel_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                           CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance,
                           nullptr);
    const std::wstring tip = LoadStr(IDS_FIND_CANCEL_TIP);
    TOOLINFOW info{};
    info.cbSize = sizeof(info);
    info.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
    info.hwnd = hwnd_;
    info.uId = reinterpret_cast<UINT_PTR>(cancel_);
    info.lpszText = const_cast<wchar_t*>(tip.c_str());
    SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    return true;
}

void FindActivity::Start(const RECT& area, DWORD delayMs, TextProvider text, CancelCallback cancel) {
    if (!hwnd_) {
        return;
    }
    Stop();
    textProvider_ = std::move(text);
    cancelCallback_ = std::move(cancel);
    area_ = area;
    active_ = true;
    shown_ = false;
    frame_ = 0;
    sinceText_ = 0;
    SetTimer(hwnd_, kDelayTimerId, std::max<DWORD>(delayMs, 1), nullptr);
}

void FindActivity::Stop() {
    if (!hwnd_) {
        return;
    }
    KillTimer(hwnd_, kDelayTimerId);
    KillTimer(hwnd_, kSpinTimerId);
    active_ = false;
    shown_ = false;
    textProvider_ = nullptr;
    cancelCallback_ = nullptr;
    ShowWindow(hwnd_, SW_HIDE);
}

void FindActivity::Reposition(const RECT& area) {
    area_ = area;
    if (shown_) {
        Layout();
    }
}

SIZE FindActivity::Measure() const {
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, font_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    const std::wstring widest = FormatStr(IDS_FIND_PROGRESS_RELATIVE_HITS, kWidestNumber);
    SIZE text{};
    GetTextExtentPoint32W(dc, widest.c_str(), static_cast<int>(widest.size()), &text);
    const std::wstring cancel = LoadStr(IDS_HL_CANCEL);
    SIZE button{};
    GetTextExtentPoint32W(dc, cancel.c_str(), static_cast<int>(cancel.size()), &button);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    const int height = static_cast<int>(metrics.tmHeight) + Scale(14);
    const int spinner = height - Scale(8);
    const int buttonWidth = std::max<int>(Scale(70), button.cx + Scale(20));
    return SIZE{Scale(6) + spinner + Scale(8) + text.cx + Scale(10) + buttonWidth + Scale(4), height};
}

void FindActivity::Layout() {
    const SIZE size = Measure();
    const int margin = Scale(8);
    const int width = std::min<int>(size.cx, std::max<int>(area_.right - area_.left - 2 * margin, Scale(120)));
    const int x = std::max<int>(area_.left + margin, area_.right - margin - width - GetSystemMetrics(SM_CXVSCROLL));
    const int y = area_.top + margin;
    SetWindowPos(hwnd_, HWND_TOP, x, y, width, size.cy, SWP_NOACTIVATE);
    RECT client{};
    GetClientRect(hwnd_, &client);
    const std::wstring cancel = LoadStr(IDS_HL_CANCEL);
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, font_);
    SIZE button{};
    GetTextExtentPoint32W(dc, cancel.c_str(), static_cast<int>(cancel.size()), &button);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    const int buttonWidth = std::max<int>(Scale(70), button.cx + Scale(20));
    const int buttonHeight = client.bottom - Scale(6);
    SetWindowPos(cancel_, nullptr, client.right - Scale(3) - buttonWidth, Scale(3), buttonWidth, buttonHeight,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void FindActivity::RefreshText() {
    if (!textProvider_) {
        return;
    }
    std::wstring text = textProvider_();
    if (text != text_) {
        text_ = std::move(text);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void FindActivity::Paint(HDC target) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, std::max<LONG>(client.right, 1), std::max<LONG>(client.bottom, 1));
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    FillRect(dc, &client, GetSysColorBrush(COLOR_INFOBK));

    // Spinner: Punkte im Kreis, der vorderste dunkel, die folgenden heller.
    const int size = client.bottom - Scale(8);
    const int cx = Scale(6) + size / 2;
    const int cy = client.bottom / 2;
    const double radius = size / 2.0 - Scale(2);
    const int dot = std::max(2, Scale(3));
    const COLORREF ink = GetSysColor(COLOR_INFOTEXT);
    const COLORREF paper = GetSysColor(COLOR_INFOBK);
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    for (int i = 0; i < kSpinnerDots; ++i) {
        const int age = (frame_ - i + kSpinnerDots) % kSpinnerDots;  // 0 = vorderster Punkt.
        const int percent = 100 - age * 100 / kSpinnerDots;
        auto mix = [percent](int a, int b) { return (a * percent + b * (100 - percent)) / 100; };
        const COLORREF color = RGB(mix(GetRValue(ink), GetRValue(paper)), mix(GetGValue(ink), GetGValue(paper)),
                                   mix(GetBValue(ink), GetBValue(paper)));
        HBRUSH brush = CreateSolidBrush(color);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        const double angle = 2.0 * 3.14159265358979 * i / kSpinnerDots;
        const int x = cx + static_cast<int>(std::lround(radius * std::sin(angle)));
        const int y = cy - static_cast<int>(std::lround(radius * std::cos(angle)));
        Ellipse(dc, x - dot, y - dot, x + dot + 1, y + dot + 1);
        SelectObject(dc, oldBrush);
        DeleteObject(brush);
    }
    SelectObject(dc, oldPen);

    RECT textRect = client;
    textRect.left = Scale(6) + size + Scale(8);
    RECT button{};
    GetWindowRect(cancel_, &button);
    MapWindowPoints(nullptr, hwnd_, reinterpret_cast<POINT*>(&button), 2);
    textRect.right = button.left - Scale(6);
    HGDIOBJ oldFont = SelectObject(dc, font_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    DrawTextW(dc, text_.c_str(), -1, &textRect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, oldFont);

    BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

LRESULT CALLBACK FindActivity::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* created = reinterpret_cast<FindActivity*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        created->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<FindActivity*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT FindActivity::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_TIMER:
            if (wParam == kDelayTimerId) {
                KillTimer(hwnd_, kDelayTimerId);
                if (active_) {
                    shown_ = true;
                    RefreshText();
                    Layout();
                    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
                    SetTimer(hwnd_, kSpinTimerId, kSpinMs, nullptr);
                }
            } else if (wParam == kSpinTimerId) {
                frame_ = (frame_ + 1) % kSpinnerDots;
                sinceText_ += static_cast<int>(kSpinMs);
                if (sinceText_ >= static_cast<int>(kTextRefreshMs)) {
                    sinceText_ = 0;
                    RefreshText();
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) == kCancelId && HIWORD(wParam) == BN_CLICKED && cancelCallback_) {
                const CancelCallback callback = cancelCallback_;
                callback();
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            Paint(dc);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace avtail
