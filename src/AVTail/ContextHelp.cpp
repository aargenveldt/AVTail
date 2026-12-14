#include "ContextHelp.h"

#include <commctrl.h>

#include <iterator>

#include "HelpContextTable.h"
#include "Logging.h"

namespace avtail {

namespace {

constexpr wchar_t kTopicProperty[] = L"AVTail.HelpTopic";
constexpr wchar_t kHelperClassName[] = L"AVTailContextHelp";
constexpr UINT kMsgShowPending = WM_APP + 1;
constexpr UINT kMsgStartHelpMode = WM_APP + 2;
constexpr int kToolbarCommandBase = 1000;  // MainToolbar.cpp kCmdBase

struct State {
    HINSTANCE instance = nullptr;
    HWND main = nullptr;
    HWND helper = nullptr;  // unsichtbar: Nachrichten und Maus-Capture im Hilfemodus
    HHOOK hook = nullptr;
    ShowTopicCallback show;
    std::wstring pending;
    std::wstring lastMenuTopic;
    bool helpMode = false;
};

State& S() {
    static State state;
    return state;
}

bool InMenuMode() {
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return GetGUIThreadInfo(GetCurrentThreadId(), &info) && (info.flags & GUI_INMENUMODE) != 0;
}

void PostShow(const std::wstring& topic) {
    State& s = S();
    s.pending = topic;
    if (s.helper) {
        PostMessageW(s.helper, kMsgShowPending, 0, 0);
    }
}

bool OwnProcess(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    return pid == GetCurrentProcessId();
}

void EndHelpMode() {
    State& s = S();
    if (!s.helpMode) {
        return;
    }
    s.helpMode = false;
    if (GetCapture() == s.helper) {
        ReleaseCapture();
    }
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
}

// Thema des Klicks im Hilfemodus.
std::wstring TopicAtPoint(POINT screen) {
    HWND target = WindowFromPoint(screen);
    if (!target || !OwnProcess(target)) {
        return {};
    }
    wchar_t className[64] = {};
    GetClassNameW(target, className, static_cast<int>(std::size(className)));
    // Button der Hauptsymbolleiste.
    if (_wcsicmp(className, TOOLBARCLASSNAMEW) == 0) {
        POINT client = screen;
        ScreenToClient(target, &client);
        const int index = static_cast<int>(SendMessageW(target, TB_HITTEST, 0, reinterpret_cast<LPARAM>(&client)));
        TBBUTTON button{};
        if (index >= 0 && SendMessageW(target, TB_GETBUTTON, static_cast<WPARAM>(index),
                                       reinterpret_cast<LPARAM>(&button))) {
            wchar_t parentClass[64] = {};
            GetClassNameW(GetParent(target), parentClass, static_cast<int>(std::size(parentClass)));
            if (_wcsicmp(parentClass, L"AVTailToolbarHost") == 0) {
                for (const help::ToolbarTopic& entry : help::kToolbarTopics) {
                    if (button.idCommand == kToolbarCommandBase + static_cast<int>(entry.item)) {
                        return entry.topic;
                    }
                }
            }
        }
    }
    // Menueleiste des Hauptfensters.
    State& s = S();
    if (target == s.main) {
        if (HMENU menu = GetMenu(s.main)) {
            const int item = MenuItemFromPoint(s.main, menu, screen);
            if (item >= 0 && item < static_cast<int>(std::size(help::kMenuBarTopics))) {
                return help::kMenuBarTopics[item];
            }
        }
    }
    return TopicForWindow(target);
}

LRESULT CALLBACK HelperProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    State& s = S();
    switch (msg) {
        case kMsgShowPending: {
            const std::wstring topic = s.pending;
            s.pending.clear();
            if (!topic.empty() && s.show) {
                s.show(topic);
            }
            return 0;
        }
        case kMsgStartHelpMode:
            StartHelpMode();
            return 0;
        case WM_SETCURSOR:
        case WM_MOUSEMOVE:
            if (s.helpMode) {
                SetCursor(LoadCursorW(nullptr, IDC_HELP));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN:
            if (s.helpMode) {
                POINT point{};
                const DWORD pos = GetMessagePos();
                point.x = static_cast<short>(LOWORD(pos));
                point.y = static_cast<short>(HIWORD(pos));
                EndHelpMode();
                const std::wstring topic = TopicAtPoint(point);
                AVTAIL_LOG_DBG(L"Help mode click: topic " + (topic.empty() ? std::wstring(L"(none)") : topic));
                if (!topic.empty()) {
                    PostShow(topic);
                }
                return 0;
            }
            break;
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            EndHelpMode();
            return 0;
        case WM_CAPTURECHANGED:
            if (s.helpMode && reinterpret_cast<HWND>(lParam) != hwnd) {
                s.helpMode = false;
            }
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK GetMessageHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && wParam == PM_REMOVE) {
        MSG* msg = reinterpret_cast<MSG*>(lParam);
        State& s = S();
        if (msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN) {
            if (s.helpMode && msg->wParam == VK_ESCAPE) {
                EndHelpMode();
                msg->message = WM_NULL;
            } else if (msg->wParam == VK_F1 && msg->message == WM_KEYDOWN && !InMenuMode() &&
                       (GetKeyState(VK_CONTROL) & 0x8000) == 0 && (GetKeyState(VK_MENU) & 0x8000) == 0) {
                if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) {
                    PostMessageW(s.helper, kMsgStartHelpMode, 0, 0);
                } else {
                    HWND focus = GetFocus();
                    PostShow(TopicForWindow(focus ? focus : msg->hwnd));
                }
                msg->message = WM_NULL;
            }
        } else if (msg->message == WM_KEYUP && msg->wParam == VK_F1) {
            // Nur WM_KEYUP: bei WM_CHAR ist wParam ein Zeichencode, kein
            // virtueller Tastencode - VK_F1 (0x70) ist dort 'p'.
            msg->message = WM_NULL;
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

}  // namespace

void InstallContextHelp(HINSTANCE instance, HWND mainWindow, ShowTopicCallback showTopic) {
    State& s = S();
    s.instance = instance;
    s.main = mainWindow;
    s.show = std::move(showTopic);
    if (!s.helper) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &HelperProc;
        wc.hInstance = instance;
        wc.lpszClassName = kHelperClassName;
        RegisterClassExW(&wc);
        // Unsichtbares Popup (kein Nachrichtenfenster: es braucht den
        // Maus-Capture des Hilfemodus).
        s.helper = CreateWindowExW(WS_EX_TOOLWINDOW, kHelperClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                   instance, nullptr);
    }
    if (!s.hook) {
        s.hook = SetWindowsHookExW(WH_GETMESSAGE, &GetMessageHook, nullptr, GetCurrentThreadId());
        if (!s.hook) {
            AVTAIL_LOG_WRN(L"Context help: SetWindowsHookEx failed, error " + std::to_wstring(GetLastError()));
        }
    }
}

void UninstallContextHelp() {
    State& s = S();
    if (s.hook) {
        UnhookWindowsHookEx(s.hook);
        s.hook = nullptr;
    }
    if (s.helper) {
        DestroyWindow(s.helper);
        s.helper = nullptr;
    }
    s.show = nullptr;
}

void SetHelpTopic(HWND hwnd, const wchar_t* topic) {
    if (hwnd) {
        SetPropW(hwnd, kTopicProperty, reinterpret_cast<HANDLE>(const_cast<wchar_t*>(topic)));
    }
}

std::wstring TopicForWindow(HWND hwnd) {
    HWND window = hwnd;
    for (int guard = 0; window && guard < 64; ++guard) {
        if (!OwnProcess(window)) {
            break;
        }
        if (const auto* topic = static_cast<const wchar_t*>(GetPropW(window, kTopicProperty))) {
            return topic;
        }
        wchar_t className[64] = {};
        GetClassNameW(window, className, static_cast<int>(std::size(className)));
        for (const help::ClassTopic& entry : help::kClassTopics) {
            if (_wcsicmp(className, entry.className) == 0) {
                return entry.topic;
            }
        }
        if ((GetWindowLongW(window, GWL_STYLE) & WS_CHILD) != 0) {
            window = GetParent(window);
        } else {
            window = GetWindow(window, GW_OWNER);
        }
    }
    return L"overview";
}

std::wstring TopicForCommand(int command) {
    for (const help::CommandTopic& entry : help::kCommandTopics) {
        if (command >= entry.first && command <= entry.last) {
            return entry.topic;
        }
    }
    return {};
}

void StartHelpMode() {
    State& s = S();
    if (!s.helper || s.helpMode) {
        return;
    }
    s.helpMode = true;
    SetCapture(s.helper);
    SetCursor(LoadCursorW(nullptr, IDC_HELP));
}

bool InHelpMode() {
    return S().helpMode;
}

void NoteMenuSelect(WPARAM wParam, LPARAM lParam) {
    State& s = S();
    const UINT flags = HIWORD(wParam);
    if (flags == 0xFFFF && lParam == 0) {
        return;  // Menue geschlossen
    }
    const HMENU menu = reinterpret_cast<HMENU>(lParam);
    const UINT item = LOWORD(wParam);
    if (flags & MF_POPUP) {
        if (menu == GetMenu(s.main) && item < std::size(help::kMenuBarTopics)) {
            s.lastMenuTopic = help::kMenuBarTopics[item];
        }
        return;
    }
    const std::wstring topic = TopicForCommand(static_cast<int>(item));
    if (!topic.empty()) {
        s.lastMenuTopic = topic;
    }
}

bool HandleHelpMessage(LPARAM lParam) {
    const auto* info = reinterpret_cast<const HELPINFO*>(lParam);
    if (!info) {
        return false;
    }
    State& s = S();
    std::wstring topic;
    if (info->iContextType == HELPINFO_MENUITEM) {
        topic = TopicForCommand(info->iCtrlId);
        if (topic.empty()) {
            topic = s.lastMenuTopic;
        }
    } else {
        topic = TopicForWindow(static_cast<HWND>(info->hItemHandle));
    }
    if (topic.empty()) {
        topic = L"overview";
    }
    PostShow(topic);
    return true;
}

}  // namespace avtail
