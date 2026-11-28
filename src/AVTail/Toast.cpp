#include "Toast.h"

#include <algorithm>

#include "Strings.h"
#include "AppSettings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailToast";
constexpr UINT_PTR kTimerId = 1;
constexpr int kTickMs = 50;
constexpr int kFadeMs = 500;
// Nach dem Verlassen mit der Maus bleibt mindestens so viel Zeit.
constexpr int kAfterHoverMs = 2000;

int Dpi(HWND hwnd) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return dpi;
}

int Scale(HWND hwnd, int px) { return MulDiv(px, Dpi(hwnd), 96); }

bool RegisterToastClass(HINSTANCE instance) {
    static bool registered = false;
    if (registered) {
        return true;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = DefWindowProcW;  // ersetzt in Show() (GWLP_WNDPROC ueber StaticWndProc).
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.lpszClassName = kClassName;
    registered = RegisterClassExW(&wc) != 0;
    return registered;
}

}  // namespace

Toast::~Toast() { Close(); }

void Toast::Show(HWND owner, HINSTANCE instance, HFONT font, HFONT boldFont, const std::wstring& title,
                 const std::vector<std::wstring>& lines) {
    Close();
    if (!owner || !RegisterToastClass(instance)) {
        return;
    }
    owner_ = owner;
    font_ = font;
    boldFont_ = boldFont;
    title_ = title;
    lines_.assign(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(std::min(lines.size(), kMaxLines)));
    if (lines.size() > kMaxLines) {
        wchar_t more[128]{};
        swprintf_s(more, LoadStr(IDS_TOAST_MORE).c_str(), static_cast<int>(lines.size() - kMaxLines));
        lines_.push_back(more);
    }

    // WS_EX_NOACTIVATE + SW_SHOWNOACTIVATE: der Toast nimmt nie den Fokus.
    // Besitzer = Hauptfenster: liegt ueber ihm und verschwindet mit ihm.
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kClassName, L"", WS_POPUP, 0, 0, 1,
                            1, owner, nullptr, instance, nullptr);
    if (!hwnd_) {
        return;
    }
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    SetWindowLongPtrW(hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&Toast::StaticWndProc));
    // Fenstertext = der ganze Hinweis (Bildschirmleser, GUI-Tests).
    std::wstring text = title_;
    for (const std::wstring& line : lines_) {
        text += L"\n" + line;
    }
    SetWindowTextW(hwnd_, text.c_str());

    SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
    size_ = Measure();
    remainingMs_ = CurrentSettings().toastVisibleMs;  // [14] Advanced.
    hovered_ = false;
    Reposition();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetTimer(hwnd_, kTimerId, kTickMs, nullptr);
}

void Toast::Reposition() {
    if (!hwnd_ || !owner_) {
        return;
    }
    RECT client{};
    GetClientRect(owner_, &client);
    POINT corner{client.right, client.bottom};
    ClientToScreen(owner_, &corner);
    const int margin = Scale(owner_, 12);
    SetWindowPos(hwnd_, nullptr, corner.x - size_.cx - margin, corner.y - size_.cy - margin, size_.cx, size_.cy,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void Toast::Close() {
    if (hwnd_) {
        KillTimer(hwnd_, kTimerId);
        HWND hwnd = hwnd_;
        hwnd_ = nullptr;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
    }
}

SIZE Toast::Measure() {
    HDC dc = GetDC(hwnd_);
    const int padding = Scale(hwnd_, 10);
    const int maxWidth = Scale(hwnd_, 520);
    int width = 0;
    int height = 0;
    auto measure = [&](HFONT font, const std::wstring& text) {
        HGDIOBJ old = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
        RECT rect{0, 0, maxWidth, 0};
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect,
                  DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);
        width = std::max(width, static_cast<int>(rect.right));
        height += rect.bottom;
    };
    measure(boldFont_, title_);
    height += Scale(hwnd_, 4);
    for (const std::wstring& line : lines_) {
        measure(font_, line);
    }
    ReleaseDC(hwnd_, dc);
    width = std::min(width, maxWidth);
    return SIZE{width + 2 * padding, height + 2 * padding};
}

void Toast::Paint() {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd_, &ps);
    RECT client{};
    GetClientRect(hwnd_, &client);
    HBRUSH background = GetSysColorBrush(COLOR_INFOBK);
    FillRect(dc, &client, background);
    HBRUSH border = GetSysColorBrush(COLOR_WINDOWFRAME);
    FrameRect(dc, &client, border);

    const int padding = Scale(hwnd_, 10);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_INFOTEXT));
    RECT line{padding, padding, client.right - padding, client.bottom - padding};
    auto draw = [&](HFONT font, const std::wstring& text, UINT extra) {
        HGDIOBJ old = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
        RECT measure = line;
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &measure,
                  DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &line, DT_SINGLELINE | DT_NOPREFIX | extra);
        line.top += measure.bottom - measure.top;
        SelectObject(dc, old);
    };
    draw(boldFont_, title_, DT_END_ELLIPSIS);
    line.top += Scale(hwnd_, 4);
    for (const std::wstring& text : lines_) {
        // Pfade kuerzt DT_PATH_ELLIPSIS in der Mitte.
        draw(font_, text, DT_PATH_ELLIPSIS);
    }
    EndPaint(hwnd_, &ps);
}

void Toast::Tick() {
    POINT cursor{};
    GetCursorPos(&cursor);
    RECT window{};
    GetWindowRect(hwnd_, &window);
    const bool hovered = PtInRect(&window, cursor) != FALSE;
    if (hovered) {
        // Steht still (und wird wieder ganz sichtbar).
        hovered_ = true;
        SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
        return;
    }
    if (hovered_) {
        hovered_ = false;
        remainingMs_ = std::max(remainingMs_, kAfterHoverMs);
    }
    remainingMs_ -= kTickMs;
    if (remainingMs_ <= 0) {
        Close();
        return;
    }
    if (remainingMs_ < kFadeMs) {
        SetLayeredWindowAttributes(hwnd_, 0, static_cast<BYTE>(255 * remainingMs_ / kFadeMs), LWA_ALPHA);
    }
}

LRESULT CALLBACK Toast::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<Toast*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT Toast::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT:
            Paint();
            return 0;
        case WM_TIMER:
            if (wParam == kTimerId) {
                Tick();
            }
            return 0;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_LBUTTONUP:
            Close();
            return 0;
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
