#include "ReferencePopup.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <vector>

#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailReferencePopup";
constexpr int kIdText = 100;
constexpr int kIdButton = 101;

struct State {
    bool running = true;
    bool pressed = false;
};

LRESULT CALLBACK PopupProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
            break;
        case WM_ACTIVATE:
            // Klick daneben: das Klappfeld schliesst sich.
            if (LOWORD(wParam) == WA_INACTIVE && state) {
                state->running = false;
            }
            break;
        case WM_COMMAND:
            if (!state) {
                break;
            }
            if (LOWORD(wParam) == kIdButton && HIWORD(wParam) == BN_CLICKED) {
                state->pressed = true;
                state->running = false;
                return 0;
            }
            if (LOWORD(wParam) == IDCANCEL) {
                state->running = false;
                return 0;
            }
            return 0;  // IDOK (Enter im Textfeld) tut nichts.
        case WM_CLOSE:
            if (state) {
                state->running = false;
            }
            return 0;
        case WM_CTLCOLORSTATIC: {
            // Das Textfeld (nur lesen) weiss wie ein Eingabefeld.
            if (GetDlgCtrlID(reinterpret_cast<HWND>(lParam)) == kIdText) {
                HDC dc = reinterpret_cast<HDC>(wParam);
                SetBkColor(dc, GetSysColor(COLOR_WINDOW));
                SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
            }
            break;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// Textfeld: eigenes Kontextmenue nur mit Copy und Select All - das des
// Edit-Controls bot im Nur-Lesen-Modus lauter deaktivierte Punkte und die
// Unicode-Steuerzeichen (Rueckmeldung zu Phase 14). Strg+A markiert alles.
LRESULT CALLBACK TextSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    switch (msg) {
        case WM_CONTEXTMENU: {
            constexpr UINT kCmdCopy = 1;
            constexpr UINT kCmdSelectAll = 2;
            DWORD start = 0;
            DWORD end = 0;
            SendMessageW(hwnd, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING | (start == end ? MF_GRAYED : 0), kCmdCopy,
                        LoadStr(IDS_FP_MENU_COPY).c_str());
            AppendMenuW(menu, MF_STRING | (GetWindowTextLengthW(hwnd) == 0 ? MF_GRAYED : 0), kCmdSelectAll,
                        LoadStr(IDS_FP_MENU_SELECT_ALL).c_str());
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (lParam == -1) {  // per Tastatur (Umschalt+F10, Kontextmenue-Taste).
                RECT rect{};
                GetWindowRect(hwnd, &rect);
                point = POINT{rect.left + 8, rect.top + 8};
            }
            SetFocus(hwnd);
            const UINT command = static_cast<UINT>(
                TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, hwnd, nullptr));
            DestroyMenu(menu);
            if (command == kCmdCopy) {
                SendMessageW(hwnd, WM_COPY, 0, 0);
            } else if (command == kCmdSelectAll) {
                SendMessageW(hwnd, EM_SETSEL, 0, -1);
            }
            return 0;
        }
        case WM_CHAR:
            if (wParam == 1) {  // Strg+A
                SendMessageW(hwnd, EM_SETSEL, 0, -1);
                return 0;
            }
            break;
        case WM_NCDESTROY:
            RemoveWindowSubclass(hwnd, &TextSubclassProc, id);
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

SIZE TextExtent(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    RECT box{0, 0, 0, 0};
    DrawTextW(dc, text.empty() ? L" " : text.c_str(), -1, &box, DT_CALCRECT | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return SIZE{box.right - box.left, box.bottom - box.top};
}

}  // namespace

bool ReferencePopup::Run(HINSTANCE instance, HWND owner, HFONT uiFont, const RECT& anchor, const std::wstring& label,
                         const std::wstring& text, const std::wstring& buttonText) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = &PopupProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    State state;
    HWND popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT, kClassName, L"", WS_POPUP | WS_BORDER, 0, 0,
                                 10, 10, owner, nullptr, instance, &state);
    if (!popup) {
        return false;
    }
    HDC screen = GetDC(popup);
    const int dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(popup, screen);
    auto scale = [dpi](int px) { return MulDiv(px, dpi, 96); };
    auto control = [&](const wchar_t* className, const std::wstring& caption, DWORD style, int id, DWORD exStyle) {
        HWND hwnd = CreateWindowExW(exStyle, className, caption.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                                    popup, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), FALSE);
        return hwnd;
    };
    // Zeilen im Textfeld: "\n" -> "\r\n".
    std::wstring editText;
    for (wchar_t ch : text) {
        if (ch == L'\n') {
            editText += L'\r';
        }
        editText += ch;
    }
    HWND caption = control(WC_STATICW, label, SS_LEFT | SS_NOPREFIX, -1, 0);
    HWND edit = control(WC_EDITW, editText,
                        WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL |
                            (std::count(text.begin(), text.end(), L'\n') >= 8 ? WS_VSCROLL : 0),
                        kIdText, WS_EX_CLIENTEDGE);
    HWND button = control(WC_BUTTONW, buttonText, WS_TABSTOP | BS_PUSHBUTTON, kIdButton, 0);
    SetWindowSubclass(edit, &TextSubclassProc, 1, 0);

    const int margin = scale(6);
    const int gap = scale(4);
    const SIZE labelSize = TextExtent(popup, uiFont, label);
    const SIZE textSize = TextExtent(popup, uiFont, text);
    const SIZE lineSize = TextExtent(popup, uiFont, L"X");
    const SIZE buttonText_ = TextExtent(popup, uiFont, buttonText);
    const int lines = std::clamp(static_cast<int>(std::count(text.begin(), text.end(), L'\n')) + 1, 1, 8);
    const int editHeight = lines * lineSize.cy + scale(8);
    const int buttonWidth = std::max(scale(75), static_cast<int>(buttonText_.cx) + scale(24));
    const int buttonHeight = lineSize.cy + scale(10);
    const int inner = std::clamp(std::max({static_cast<int>(textSize.cx) + scale(30), static_cast<int>(labelSize.cx),
                                           buttonWidth, scale(200)}),
                                 scale(200), scale(480));
    MoveWindow(caption, margin, margin, inner, labelSize.cy, FALSE);
    int y = margin + labelSize.cy + gap;
    MoveWindow(edit, margin, y, inner, editHeight, FALSE);
    y += editHeight + gap + scale(2);
    MoveWindow(button, margin + inner - buttonWidth, y, buttonWidth, buttonHeight, FALSE);
    y += buttonHeight + margin;
    const int border = 2 * GetSystemMetrics(SM_CXBORDER);
    const int width = inner + 2 * margin + border;
    const int height = y + border;

    // Unter dem Symbol, linksbuendig; ohne Platz darueber - im Monitor.
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
    int x = std::clamp(static_cast<int>(anchor.left), static_cast<int>(work.left),
                       std::max(static_cast<int>(work.left), static_cast<int>(work.right) - width));
    int top = anchor.bottom;
    if (top + height > work.bottom && anchor.top - height >= work.top) {
        top = anchor.top - height;
    }
    SetWindowPos(popup, HWND_TOP, x, top, width, height, SWP_SHOWWINDOW);
    SendMessageW(popup, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    SetFocus(edit);
    SendMessageW(edit, EM_SETSEL, 0, -1);  // Strg+C kopiert sofort.

    MSG msg{};
    while (state.running) {
        const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result == 0) {
            PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        if (result == -1) {
            break;
        }
        if (!IsDialogMessageW(popup, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    const bool stillActive = GetActiveWindow() == popup;
    SetWindowLongPtrW(popup, GWLP_USERDATA, 0);
    if (stillActive) {
        SetActiveWindow(owner);  // Esc/Button: zurueck zum Dialog.
    }
    DestroyWindow(popup);
    return state.pressed;
}

}  // namespace avtail
