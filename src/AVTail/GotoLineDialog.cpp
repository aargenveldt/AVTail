#include "GotoLineDialog.h"

#include <algorithm>
#include <cwctype>
#include <limits>

#include "ContextHelp.h"
#include "resource.h"

namespace avtail {

namespace {

struct DialogState {
    RECT centerOn{};
    GotoLineMemory* memory = nullptr;
    GotoLineRequest result;
};

std::wstring EditText(HWND edit) {
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
    text.resize(static_cast<std::size_t>(GetWindowTextW(edit, text.data(), static_cast<int>(text.size()))));
    return text;
}

INT_PTR CALLBACK GotoLineDialogProc(HWND dialog, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_INITDIALOG: {
            SetHelpTopic(dialog, L"views.goto");  // [23]
            auto* state = reinterpret_cast<DialogState*>(lParam);
            SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
            // Ueber der Ansicht zentrieren, auf der Arbeitsflaeche ihres
            // Monitors gehalten.
            RECT own{};
            GetWindowRect(dialog, &own);
            const int width = own.right - own.left;
            const int height = own.bottom - own.top;
            int x = (state->centerOn.left + state->centerOn.right - width) / 2;
            int y = (state->centerOn.top + state->centerOn.bottom - height) / 2;
            MONITORINFO monitor{};
            monitor.cbSize = sizeof(monitor);
            if (GetMonitorInfoW(MonitorFromRect(&state->centerOn, MONITOR_DEFAULTTONEAREST), &monitor)) {
                x = std::max(static_cast<int>(monitor.rcWork.left),
                             std::min(x, static_cast<int>(monitor.rcWork.right) - width));
                y = std::max(static_cast<int>(monitor.rcWork.top),
                             std::min(y, static_cast<int>(monitor.rcWork.bottom) - height));
            }
            SetWindowPos(dialog, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

            HWND edit = GetDlgItem(dialog, IDC_GOTO_DELTA);
            SetWindowTextW(edit, state->memory->input.c_str());
            CheckDlgButton(dialog, IDC_GOTO_SELECT_RANGE, state->memory->selectRange ? BST_CHECKED : BST_UNCHECKED);
            // Vorige Eingabe markiert: Tippen ersetzt sie, Enter springt
            // erneut um denselben Wert.
            SetFocus(edit);
            SendMessageW(edit, EM_SETSEL, 0, -1);
            return FALSE;  // Fokus selbst gesetzt.
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDOK: {
                    auto* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
                    HWND edit = GetDlgItem(dialog, IDC_GOTO_DELTA);
                    const std::wstring text = EditText(edit);
                    const std::optional<std::int64_t> delta = ParseLineDelta(text);
                    if (!delta) {
                        // [12] Rueckfrage 7: Warnton, Eingabe bleibt zum
                        // Korrigieren markiert.
                        MessageBeep(MB_ICONWARNING);
                        SetFocus(edit);
                        SendMessageW(edit, EM_SETSEL, 0, -1);
                        return TRUE;
                    }
                    state->result.delta = *delta;
                    state->result.selectRange = IsDlgButtonChecked(dialog, IDC_GOTO_SELECT_RANGE) == BST_CHECKED;
                    state->result.extendSelection = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                    state->memory->input = text;
                    state->memory->selectRange = state->result.selectRange;
                    EndDialog(dialog, IDOK);
                    return TRUE;
                }
                case IDCANCEL:
                    EndDialog(dialog, IDCANCEL);
                    return TRUE;
                default:
                    return FALSE;
            }
        default:
            return FALSE;
    }
}

}  // namespace

std::optional<std::int64_t> ParseLineDelta(const std::wstring& text) {
    std::size_t pos = 0;
    while (pos < text.size() && std::iswspace(text[pos])) {
        ++pos;
    }
    bool negative = false;
    if (pos < text.size() && (text[pos] == L'+' || text[pos] == L'-')) {
        negative = text[pos] == L'-';
        ++pos;
    }
    const std::size_t digitsStart = pos;
    std::int64_t value = 0;
    constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
    while (pos < text.size() && text[pos] >= L'0' && text[pos] <= L'9') {
        const int digit = text[pos] - L'0';
        if (value > (kMax - digit) / 10) {
            return std::nullopt;
        }
        value = value * 10 + digit;
        ++pos;
    }
    if (pos == digitsStart) {
        return std::nullopt;
    }
    while (pos < text.size() && std::iswspace(text[pos])) {
        ++pos;
    }
    if (pos != text.size()) {
        return std::nullopt;
    }
    return negative ? -value : value;
}

std::optional<GotoLineRequest> ShowGotoLineDialog(HINSTANCE instance, HWND owner, const RECT& centerOn,
                                                   GotoLineMemory& memory) {
    DialogState state;
    state.centerOn = centerOn;
    state.memory = &memory;
    const INT_PTR result = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_GOTO_LINE), owner, GotoLineDialogProc,
                                           reinterpret_cast<LPARAM>(&state));
    if (result != IDOK) {
        return std::nullopt;
    }
    return state.result;
}

}  // namespace avtail
