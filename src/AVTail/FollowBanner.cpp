#include "FollowBanner.h"

#include <algorithm>

#include "AppSettings.h"
#include "DisplayText.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFollowBanner";

bool HighContrast() {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

// `percent` von `a`, der Rest von `b`.
COLORREF Mix(COLORREF a, COLORREF b, int percent) {
    auto channel = [percent](int x, int y) { return (x * percent + y * (100 - percent)) / 100; };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
               channel(GetBValue(a), GetBValue(b)));
}

}  // namespace

FollowBanner::~FollowBanner() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

bool FollowBanner::Create(HWND parent, HINSTANCE instance, HFONT font) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &FollowBanner::StaticWndProc;
        wc.hInstance = instance;
        wc.lpszClassName = kClassName;
        wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        RegisterClassExW(&wc);
        registered = true;
    }
    font_ = font;
    CreateWindowExW(0, kClassName, L"", WS_CHILD, 0, 0, 0, 0, parent, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, font_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    height_ = static_cast<int>(metrics.tmHeight) + 6;
    return true;
}

void FollowBanner::SetNewBytes(std::int64_t bytes) {
    bytes = std::max<std::int64_t>(0, bytes);
    if (bytes != newBytes_) {
        newBytes_ = bytes;
        InvalidateRect(hwnd_, nullptr, TRUE);
    }
}

LRESULT CALLBACK FollowBanner::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* created = reinterpret_cast<FollowBanner*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        created->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<FollowBanner*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT FollowBanner::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            Paint(dc);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
            pressed_ = true;
            SetCapture(hwnd_);
            return 0;
        case WM_LBUTTONUP: {
            const bool wasPressed = pressed_;
            pressed_ = false;
            ReleaseCapture();
            RECT client{};
            GetClientRect(hwnd_, &client);
            const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            if (wasPressed && PtInRect(&client, point) && clicked_) {
                clicked_();
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            pressed_ = false;
            return 0;
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

void FollowBanner::Paint(HDC target) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const bool contrast = HighContrast();
    const COLORREF window = GetSysColor(COLOR_WINDOW);
    const COLORREF fill = contrast ? GetSysColor(COLOR_INFOBK) : Mix(CurrentSettings().pausedColor, window, 45);
    const COLORREF text = contrast ? GetSysColor(COLOR_INFOTEXT) : RGB(0, 0, 0);
    const COLORREF line = contrast ? GetSysColor(COLOR_WINDOWFRAME) : Mix(CurrentSettings().pausedColor, RGB(0, 0, 0), 70);

    HBRUSH brush = CreateSolidBrush(fill);
    FillRect(target, &client, brush);
    DeleteObject(brush);
    RECT top{client.left, client.top, client.right, client.top + 1};
    brush = CreateSolidBrush(line);
    FillRect(target, &top, brush);
    DeleteObject(brush);

    std::wstring message = LoadStr(IDS_FOLLOW_BANNER);
    if (newBytes_ > 0) {
        message += L"   " + FormatStr(IDS_FOLLOW_BANNER_NEW_DATA, FormatFileSize(newBytes_));
    }
    RECT textRect = client;
    textRect.left += std::max(4, height_ / 3);
    SetBkMode(target, TRANSPARENT);
    SetTextColor(target, text);
    HGDIOBJ oldFont = SelectObject(target, font_);
    DrawTextW(target, message.c_str(), -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(target, oldFont);
}

}  // namespace avtail
