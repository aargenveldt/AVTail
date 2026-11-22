#include "HighlightRulesDialog.h"

#include <algorithm>
#include <cwchar>

#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailHighlightRulesDialog";
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kIdApply = 3;  // OK = 1, Cancel = 2.
// Anfangsgroesse des Dialogs - eine Konfigurationsoption (Rueckmeldung zu
// Phase 10, docs/ToDo.md): "Minimal" = die Mindestgroesse des Controls,
// "Optimiert" = die Mindestgroesse plus kExtraWidth x kExtraHeight (bei
// 96 dpi). Standard: Minimal.
enum class InitialSize { Minimal, Optimized };
constexpr InitialSize kInitialSize = InitialSize::Minimal;
constexpr int kExtraWidth = 160;
constexpr int kExtraHeight = 60;

int Scale(HWND hwnd, int px) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return MulDiv(px, dpi, 96);
}

}  // namespace

HighlightRulesDialog::~HighlightRulesDialog() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

void HighlightRulesDialog::Show(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont, FilterLibrary* history,
                                std::vector<HighlightRuleEntry> entries, Callbacks callbacks) {
    if (hwnd_) {
        if (IsIconic(hwnd_)) {
            ShowWindow(hwnd_, SW_RESTORE);
        }
        SetForegroundWindow(hwnd_);
        return;
    }
    instance_ = instance;
    owner_ = owner;
    uiFont_ = uiFont;
    callbacks_ = std::move(callbacks);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &HighlightRulesDialog::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(kExStyle, kClassName, LoadStr(IDS_HL_TITLE).c_str(), kStyle, 0, 0, 100, 100, owner, nullptr,
                    instance, this);
    if (!hwnd_) {
        return;
    }
    // Ohne Icon in der Titelzeile (wie ein Dialog).
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, 0);

    editor_ = std::make_unique<HighlightRulesEditor>();
    editor_->Create(hwnd_, instance_, uiFont, inputFont, history);
    editor_->SetRules(std::move(entries));
    editor_->SetChangedCallback([this]() {
        if (callbacks_.preview) {
            callbacks_.preview(editor_->List().Rules());
        }
    });
    auto button = [this](UINT textId, int id, DWORD style) {
        HWND hwnd = CreateWindowExW(0, WC_BUTTONW, LoadStr(textId).c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,
                                    0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_,
                                    nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    ok_ = button(IDS_HL_OK, IDOK, BS_DEFPUSHBUTTON);
    apply_ = button(IDS_HL_DIALOG_APPLY, kIdApply, BS_PUSHBUTTON);
    cancel_ = button(IDS_HL_CANCEL, IDCANCEL, BS_PUSHBUTTON);
    TEXTMETRICW metrics{};
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    buttonWidth_ = Scale(hwnd_, 80);
    buttonHeight_ = metrics.tmHeight + Scale(hwnd_, 10);

    // Standardgroesse, mittig ueber dem Hauptfenster.
    const SIZE client = MinClientSize();
    const bool optimized = kInitialSize == InitialSize::Optimized;
    RECT frame{0, 0, client.cx + (optimized ? Scale(hwnd_, kExtraWidth) : 0),
               client.cy + (optimized ? Scale(hwnd_, kExtraHeight) : 0)};
    AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    RECT ownerRect{};
    GetWindowRect(owner, &ownerRect);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
    const int x = std::clamp(static_cast<int>((ownerRect.left + ownerRect.right - width) / 2),
                             static_cast<int>(work.left), std::max(static_cast<int>(work.left),
                                                                   static_cast<int>(work.right) - width));
    const int y = std::clamp(static_cast<int>((ownerRect.top + ownerRect.bottom - height) / 2),
                             static_cast<int>(work.top), std::max(static_cast<int>(work.top),
                                                                  static_cast<int>(work.bottom) - height));
    SetWindowPos(hwnd_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();
    // Wie DialogBox: Tastatur-Hinweise (unterstrichene Mnemonics, Fokusrahmen)
    // nach der letzten Eingabe - per Tastatur geoeffnet sofort sichtbar.
    SendMessageW(hwnd_, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    ShowWindow(hwnd_, SW_SHOW);
    editor_->FocusInput();
}

SIZE HighlightRulesDialog::MinClientSize() {
    const SIZE editor = editor_->MinSize();
    const int margin = Scale(hwnd_, kMargin);
    return SIZE{std::max(static_cast<LONG>(editor.cx), static_cast<LONG>(3 * buttonWidth_ + 4 * margin)),
                editor.cy + buttonHeight_ + margin};
}

void HighlightRulesDialog::Layout() {
    if (!editor_) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int margin = Scale(hwnd_, kMargin);
    const int buttonsTop = client.bottom - margin - buttonHeight_;
    editor_->SetBounds(0, 0, client.right, std::max(0, buttonsTop));
    // OK, Apply und Cancel mittig unter dem Control.
    const int left = (client.right - 3 * buttonWidth_ - 2 * margin) / 2;
    const HWND buttons[3] = {ok_, apply_, cancel_};
    for (int i = 0; i < 3; ++i) {
        SetWindowPos(buttons[i], nullptr, left + i * (buttonWidth_ + margin), buttonsTop, buttonWidth_, buttonHeight_,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    // Alles neu zeichnen, auch die Kind-Fenster: die flachen Toolbars und
    // das Eingabe-Control zeichnen ihren Hintergrund nicht selbst, beim
    // Verschieben blieben sonst Reste alter Rahmen stehen (Rueckmeldung zu
    // Phase 10).
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

bool HighlightRulesDialog::PreTranslateMessage(MSG& msg) {
    if (!hwnd_ || (msg.hwnd != hwnd_ && !IsChild(hwnd_, msg.hwnd))) {
        return false;
    }
    if (editor_ && editor_->HandleKey(msg)) {
        return true;
    }
    return IsDialogMessageW(hwnd_, &msg) != FALSE;
}

bool HighlightRulesDialog::ResolveUnappliedEdits() {
    // Nicht uebernommene Eingaben: nachfragen (Rueckfrage 5).
    if (!editor_->HasUnappliedEdits()) {
        return true;
    }
    const bool hasCurrent = editor_->List().Current() >= 0;
    const int answer = MessageBoxW(hwnd_, LoadStr(hasCurrent ? IDS_HL_UNAPPLIED : IDS_HL_UNADDED).c_str(),
                                   LoadStr(IDS_HL_TITLE).c_str(), MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDCANCEL) {
        return false;
    }
    // Ungueltiger Ausdruck: zurueck zum Dialog.
    return answer != IDYES || editor_->ApplyOrAdd();
}

void HighlightRulesDialog::OnOk() {
    if (!ResolveUnappliedEdits()) {
        return;
    }
    if (callbacks_.commit) {
        callbacks_.commit(editor_->List().Entries());
    }
    Close();
}

void HighlightRulesDialog::OnApply() {
    // Wie OK, aber der Dialog bleibt offen ([12] Phase 10A).
    if (!ResolveUnappliedEdits()) {
        return;
    }
    if (callbacks_.commit) {
        callbacks_.commit(editor_->List().Entries());
    }
    editor_->MarkApplied();
}

void HighlightRulesDialog::SetConfigSetName(const std::wstring& name) {
    if (!hwnd_) {
        return;
    }
    wchar_t title[512]{};
    swprintf_s(title, LoadStr(IDS_CS_DIALOG_TITLE).c_str(), LoadStr(IDS_HL_TITLE).c_str(), name.c_str());
    SetWindowTextW(hwnd_, title);
}

void HighlightRulesDialog::SwitchConfigSet(const std::wstring& previousName, std::vector<HighlightRuleEntry> entries) {
    if (!hwnd_ || !editor_) {
        return;
    }
    const int changes = editor_->List().CountChanges();
    if (changes > 0) {
        wchar_t text[1024]{};
        swprintf_s(text, LoadStr(IDS_HL_SET_SWITCH).c_str(), previousName.c_str(), changes, previousName.c_str());
        if (MessageBoxW(hwnd_, text, LoadStr(IDS_HL_TITLE).c_str(), MB_YESNO | MB_ICONQUESTION) == IDYES) {
            if (callbacks_.commit) {
                callbacks_.commit(editor_->List().Entries());
            }
        } else if (callbacks_.revert) {
            callbacks_.revert();
        }
    }
    editor_->SetRules(std::move(entries));
}

void HighlightRulesDialog::OnCancel() {
    // [12]: ab zwei veraenderten, hinzugefuegten oder geloeschten Regeln mit
    // Rueckfrage, die die Rueckkehr zum Dialog erlaubt.
    const int changes = editor_->List().CountChanges();
    if (changes >= 2) {
        wchar_t text[512]{};
        swprintf_s(text, LoadStr(IDS_HL_CANCEL_CONFIRM).c_str(), changes);
        if (MessageBoxW(hwnd_, text, LoadStr(IDS_HL_TITLE).c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) !=
            IDYES) {
            return;
        }
    }
    if (changes > 0 && callbacks_.revert) {
        callbacks_.revert();
    }
    Close();
}

bool HighlightRulesDialog::CloseForConfigSets() {
    if (!hwnd_ || !editor_) {
        return true;
    }
    const int changes = editor_->List().CountChanges();
    if (changes > 0 || editor_->HasUnappliedEdits()) {
        wchar_t text[1024]{};
        swprintf_s(text, LoadStr(IDS_CS_CLOSE_HIGHLIGHT).c_str(), changes);
        const int answer = MessageBoxW(hwnd_, text, LoadStr(IDS_HL_TITLE).c_str(), MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer == IDCANCEL) {
            return false;
        }
        if (answer == IDYES) {
            if (!ResolveUnappliedEdits()) {
                return false;
            }
            if (callbacks_.commit) {
                callbacks_.commit(editor_->List().Entries());
            }
        } else if (changes > 0 && callbacks_.revert) {
            callbacks_.revert();
        }
    }
    Close();
    return true;
}

void HighlightRulesDialog::Close() {
    // Den Fokus vor dem Zerstoeren an das Hauptfenster - sonst landet er
    // irgendwo.
    if (owner_) {
        SetActiveWindow(owner_);
    }
    HWND hwnd = hwnd_;
    hwnd_ = nullptr;
    DestroyWindow(hwnd);
}

LRESULT CALLBACK HighlightRulesDialog::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<HighlightRulesDialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<HighlightRulesDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        if (self->hwnd_ == hwnd) {
            self->hwnd_ = nullptr;
        }
        // Die Kind-Fenster sind mit dem Dialog verschwunden.
        self->editor_.reset();
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT HighlightRulesDialog::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            Layout();
            return 0;
        case WM_GETMINMAXINFO: {
            if (!editor_) {
                break;
            }
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            const SIZE client = MinClientSize();
            RECT frame{0, 0, client.cx, client.cy};
            AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
            info->ptMinTrackSize.x = frame.right - frame.left;
            info->ptMinTrackSize.y = frame.bottom - frame.top;
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK) {
                OnOk();
                return 0;
            }
            if (LOWORD(wParam) == IDCANCEL) {
                OnCancel();
                return 0;
            }
            if (LOWORD(wParam) == kIdApply) {
                OnApply();
                return 0;
            }
            break;
        case WM_CLOSE:
            OnCancel();
            return 0;
        case DM_GETDEFID:
            return MAKELRESULT(IDOK, DC_HASDEFID);
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace avtail
