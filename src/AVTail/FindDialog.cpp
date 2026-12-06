#include "FindDialog.h"

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <memory>
#include <string>

#include "FilterProgram.h"
#include "SearchInput.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFindDialog";
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;

enum : int {
    kIdForwardCurrent = 100,
    kIdBackwardCurrent,
    kIdForwardStart,
    kIdBackwardEnd,
    kIdStatus,
};

// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 10;
constexpr int kGap = 8;
constexpr int kWidth = 560;
const COLORREF kErrorColor = RGB(192, 0, 0);

void Place(HWND hwnd, int x, int y, int width, int height) {
    SetWindowPos(hwnd, nullptr, x, y, std::max(0, width), std::max(0, height), SWP_NOZORDER | SWP_NOACTIVATE);
}

class Dialog {
public:
    explicit Dialog(const FindDialogParams& params) : params_(params) {
        if (params.library) {
            library_.favorites = SingleExpressionGroups(params.library->favorites);
            library_.history.SetCapacity(params.library->history.Capacity());
            library_.history.SetEntries(SingleExpressionGroups(params.library->history.Entries()));
            library_.favoritesCollapsed = params.library->favoritesCollapsed;
            library_.listSize = params.library->listSize;
        }
    }

    std::optional<FindDialogResult> Run();

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    int Scale(int px) const { return MulDiv(px, dpi_, 96); }
    HWND Control(const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0);
    bool Create();
    int Arrange(bool apply);
    bool PreTranslate(MSG& msg);
    void UpdateStatus();
    std::optional<std::wstring> Problem() const;
    FindOrigin SelectedOrigin() const;
    void OnFind();

    FindDialogParams params_;
    FilterLibrary library_;
    HWND hwnd_ = nullptr;
    bool running_ = false;
    std::optional<FindDialogResult> result_;
    int dpi_ = 96;
    int textHeight_ = 16;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;

    std::unique_ptr<SearchInput> input_;
    HWND status_ = nullptr;
    HWND origins_[4] = {};
    HWND find_ = nullptr;
    HWND cancel_ = nullptr;
    std::wstring statusText_;
    bool statusError_ = false;
};

HWND Dialog::Control(const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle) {
    HWND hwnd = CreateWindowExW(exStyle, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), params_.instance, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(params_.uiFont), FALSE);
    return hwnd;
}

bool Dialog::Create() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &Dialog::StaticWndProc;
        wc.hInstance = params_.instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    const std::wstring title = LoadStr(params_.filterView ? IDS_FD_TITLE_FILTER : IDS_FD_TITLE_MAIN);
    CreateWindowExW(kExStyle, kClassName, title.c_str(), kStyle, 0, 0, 100, 100, params_.owner, nullptr,
                    params_.instance, this);
    if (!hwnd_) {
        return false;
    }
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, 0);

    HDC dc = GetDC(hwnd_);
    dpi_ = GetDeviceCaps(dc, LOGPIXELSY);
    HGDIOBJ old = SelectObject(dc, params_.uiFont);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    textHeight_ = metrics.tmHeight;
    int widest = 0;
    for (UINT id : {IDS_FD_FIND, IDS_HL_CANCEL}) {
        RECT rect{};
        const std::wstring text = LoadStr(id);
        DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE);
        widest = std::max(widest, static_cast<int>(rect.right));
    }
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    buttonWidth_ = std::max(Scale(75), widest + Scale(24));
    buttonHeight_ = textHeight_ + Scale(10);

    // Reihenfolge = Tab-Reihenfolge.
    input_ = std::make_unique<SearchInput>();
    SearchInput::Config config;
    config.inputTipId = IDS_FD_INPUT_TIP;
    config.listTipId = IDS_FV_HISTORY_TIP;
    config.labelId = IDS_FV_INPUT_LABEL;
    input_->Create(hwnd_, params_.instance, params_.uiFont, params_.inputFont, config);
    input_->SetLibrary(&library_);
    FilterGroup initial;
    initial.entries.push_back(params_.initial);
    input_->LoadGroup(initial);
    input_->SetEventCallback([this](SearchInput::Event event) {
        if (event == SearchInput::Event::Submit) {
            OnFind();
            return;
        }
        UpdateStatus();
    });
    status_ = Control(WC_STATICW, L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, kIdStatus);
    const UINT originTexts[4] = {IDS_FD_FORWARD_CURRENT, IDS_FD_BACKWARD_CURRENT, IDS_FD_FORWARD_START,
                                 IDS_FD_BACKWARD_END};
    for (int i = 0; i < 4; ++i) {
        origins_[i] = Control(WC_BUTTONW, LoadStr(originTexts[i]),
                              BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP | WS_TABSTOP : 0), kIdForwardCurrent + i);
    }
    find_ = Control(WC_BUTTONW, LoadStr(IDS_FD_FIND), WS_TABSTOP | WS_GROUP | BS_DEFPUSHBUTTON, IDOK);
    cancel_ = Control(WC_BUTTONW, LoadStr(IDS_HL_CANCEL), WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);

    // Ausgangspunkt: ohne aktuelle Zeile nur Anfang bzw. Ende ([22]).
    FindOrigin origin = params_.origin;
    if (!params_.hasCurrentLine) {
        EnableWindow(origins_[0], FALSE);
        EnableWindow(origins_[1], FALSE);
        if (origin == FindOrigin::ForwardFromCurrent) {
            origin = FindOrigin::ForwardFromStart;
        } else if (origin == FindOrigin::BackwardFromCurrent) {
            origin = FindOrigin::BackwardFromEnd;
        }
    }
    Button_SetCheck(origins_[static_cast<int>(origin)], BST_CHECKED);
    if (!params_.hasCurrentLine) {
        // Die Tab-Gruppe beginnt am ersten bedienbaren Radiobutton.
        SetWindowLongPtrW(origins_[0], GWL_STYLE, GetWindowLongPtrW(origins_[0], GWL_STYLE) & ~(WS_GROUP | WS_TABSTOP));
        SetWindowLongPtrW(origins_[2], GWL_STYLE, GetWindowLongPtrW(origins_[2], GWL_STYLE) | WS_GROUP | WS_TABSTOP);
    }

    const int height = Arrange(false);
    RECT frame{0, 0, Scale(kWidth), height};
    AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
    const int width = frame.right - frame.left;
    const int frameHeight = frame.bottom - frame.top;
    // Mittig ueber der Ansicht, im Arbeitsbereich ihres Monitors.
    const RECT& view = params_.centerOn;
    int x = (view.left + view.right - width) / 2;
    int y = (view.top + view.bottom - frameHeight) / 2;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromRect(&view, MONITOR_DEFAULTTONEAREST), &monitor)) {
        x = std::clamp(x, static_cast<int>(monitor.rcWork.left),
                       std::max(static_cast<int>(monitor.rcWork.left), static_cast<int>(monitor.rcWork.right) - width));
        y = std::clamp(y, static_cast<int>(monitor.rcWork.top),
                       std::max(static_cast<int>(monitor.rcWork.top), static_cast<int>(monitor.rcWork.bottom) - frameHeight));
    }
    SetWindowPos(hwnd_, nullptr, x, y, width, frameHeight, SWP_NOZORDER | SWP_NOACTIVATE);
    Arrange(true);
    UpdateStatus();
    SendMessageW(hwnd_, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    return true;
}

int Dialog::Arrange(bool apply) {
    const int margin = Scale(kMargin);
    const int gap = Scale(kGap);
    const int inner = Scale(kWidth) - 2 * margin;
    const int radioHeight = textHeight_ + Scale(4);
    int y = margin;
    if (apply) {
        input_->SetBounds(margin, y, inner, true);
    }
    y += input_->Height(true) + Scale(2);
    if (apply) {
        Place(status_, margin, y, inner, textHeight_);
    }
    y += textHeight_ + gap;
    const int column = (inner - gap) / 2;
    if (apply) {
        Place(origins_[0], margin, y, column, radioHeight);
        Place(origins_[2], margin + column + gap, y, column, radioHeight);
        Place(origins_[1], margin, y + radioHeight + Scale(2), column, radioHeight);
        Place(origins_[3], margin + column + gap, y + radioHeight + Scale(2), column, radioHeight);
    }
    y += 2 * radioHeight + Scale(2) + gap + Scale(4);
    if (apply) {
        Place(cancel_, margin + inner - buttonWidth_, y, buttonWidth_, buttonHeight_);
        Place(find_, margin + inner - 2 * buttonWidth_ - gap, y, buttonWidth_, buttonHeight_);
    }
    y += buttonHeight_ + margin;
    return y;
}

std::optional<std::wstring> Dialog::Problem() const {
    const FilterEntry entry = input_->Entry();
    if (entry.text.empty()) {
        return std::nullopt;
    }
    // Dieselbe Pruefung wie beim Filterstart (Syntax samt Makros, [20]).
    FilterGroup single;
    single.entries.push_back(entry);
    if (const auto problem = CheckFilterProgram(single.ToProgram(1, 1))) {
        return problem->message;
    }
    return std::nullopt;
}

void Dialog::UpdateStatus() {
    if (const auto problem = Problem()) {
        statusText_ = *problem;
        statusError_ = true;
    } else {
        statusText_ = params_.hasCurrentLine ? L"" : LoadStr(IDS_FD_NO_CURRENT);
        statusError_ = false;
    }
    SetWindowTextW(status_, statusText_.c_str());
    InvalidateRect(status_, nullptr, TRUE);
}

FindOrigin Dialog::SelectedOrigin() const {
    for (int i = 0; i < 4; ++i) {
        if (Button_GetCheck(origins_[i]) == BST_CHECKED) {
            return static_cast<FindOrigin>(i);
        }
    }
    return params_.hasCurrentLine ? FindOrigin::ForwardFromCurrent : FindOrigin::ForwardFromStart;
}

void Dialog::OnFind() {
    input_->CloseList();
    const FilterEntry entry = input_->Entry();
    if (entry.text.empty()) {
        statusText_ = LoadStr(IDS_FD_EMPTY);
        statusError_ = true;
        SetWindowTextW(status_, statusText_.c_str());
        input_->Flash();
        input_->Focus();
        return;
    }
    if (Problem()) {
        UpdateStatus();
        input_->Flash();
        input_->Focus();
        return;
    }
    result_ = FindDialogResult{entry, SelectedOrigin()};
    running_ = false;
}

bool Dialog::PreTranslate(MSG& msg) {
    if (!hwnd_ || (msg.hwnd != hwnd_ && !IsChild(hwnd_, msg.hwnd))) {
        return false;
    }
    if (msg.message == WM_SYSKEYDOWN && !(GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_CONTROL) & 0x8000)) {
        switch (msg.wParam) {
            case 'R': input_->ToggleOption(SearchInput::Option::Regex); return true;
            case 'T': input_->ToggleOption(SearchInput::Option::Text); return true;
            case 'C': input_->ToggleOption(SearchInput::Option::IgnoreCase); return true;
            case 'W': input_->ToggleOption(SearchInput::Option::WholeWord); return true;
            case 'I': input_->ToggleOption(SearchInput::Option::Invert); return true;
            case VK_DOWN:
                if (GetFocus() == input_->EditHandle()) {
                    input_->ToggleList();
                    return true;
                }
                break;
            default: break;
        }
    }
    return IsDialogMessageW(hwnd_, &msg) != FALSE;
}

std::optional<FindDialogResult> Dialog::Run() {
    if (!Create()) {
        return std::nullopt;
    }
    EnableWindow(params_.owner, FALSE);
    ShowWindow(hwnd_, SW_SHOW);
    input_->Focus();
    // Der vorbelegte Text ist markiert - neue Eingabe ersetzt ihn.
    SendMessageW(input_->EditHandle(), EM_SETSEL, 0, -1);
    running_ = true;
    MSG msg{};
    while (running_) {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got == 0) {
            PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        if (got == -1) {
            break;
        }
        if (!PreTranslate(msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    running_ = false;
    EnableWindow(params_.owner, TRUE);
    SetActiveWindow(params_.owner);
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    return result_;
}

LRESULT CALLBACK Dialog::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<Dialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        self->running_ = false;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT Dialog::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDOK: OnFind(); return 0;
                case IDCANCEL: running_ = false; return 0;
                default: break;
            }
            break;
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            if (reinterpret_cast<HWND>(lParam) == status_) {
                SetTextColor(dc, statusError_ ? kErrorColor : GetSysColor(COLOR_GRAYTEXT));
            }
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        case WM_CLOSE:
            running_ = false;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace

std::optional<FindDialogResult> ShowFindDialog(const FindDialogParams& params) {
    Dialog dialog(params);
    return dialog.Run();
}

}  // namespace avtail
