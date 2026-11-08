#include "FontOptionsDialog.h"

#include <commctrl.h>

#include <iterator>

#include "FontList.h"
#include "HighlightRuleList.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

struct DialogState {
    FontOptions* options = nullptr;
    FontComboSupport fonts;
    HFONT uiFont = nullptr;
};

constexpr Decoration kExtraDecorations[] = {Decoration::Underline, Decoration::Strikethrough,
                                            Decoration::DoubleStrikethrough, Decoration::LetterSpaced};
constexpr int kExtraIds[] = {IDC_FO_UNDERLINE, IDC_FO_STRIKE, IDC_FO_DOUBLE_STRIKE, IDC_FO_SPACED};

void Show(HWND dialog, const FontOptions& options) {
    for (int i = 0; i < 4; ++i) {
        CheckDlgButton(dialog, kExtraIds[i],
                       HasDecoration(options.decoration, kExtraDecorations[i]) ? BST_CHECKED : BST_UNCHECKED);
    }
    HWND face = GetDlgItem(dialog, IDC_FO_FACE);
    int faceIndex = 0;  // "(Default)".
    if (options.face) {
        const LRESULT found =
            SendMessageW(face, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(options.face->c_str()));
        if (found == CB_ERR) {
            // Nicht installiert: trotzdem anzeigen und behalten.
            faceIndex = static_cast<int>(
                SendMessageW(face, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(options.face->c_str())));
        } else {
            faceIndex = static_cast<int>(found);
        }
    }
    SendMessageW(face, CB_SETCURSEL, faceIndex, 0);
    HWND size = GetDlgItem(dialog, IDC_FO_SIZE);
    if (!options.size) {
        SendMessageW(size, CB_SETCURSEL, 0, 0);  // "(Default)".
        return;
    }
    // Eingabe erlaubt - eine Groesse ausserhalb der Liste steht nur im Feld.
    const std::wstring text = FontSizeText(*options.size);
    const LRESULT found =
        SendMessageW(size, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(text.c_str()));
    SendMessageW(size, CB_SETCURSEL, found == CB_ERR ? static_cast<WPARAM>(-1) : static_cast<WPARAM>(found), 0);
    SetWindowTextW(size, text.c_str());
    SendMessageW(size, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));  // ohne Markierung.
}

// false bei ungueltiger Groesse (dann mit Meldung, Fokus auf dem Feld).
bool Read(HWND dialog, const DialogState& state, FontOptions& options) {
    options.decoration = Decoration::None;
    for (int i = 0; i < 4; ++i) {
        if (IsDlgButtonChecked(dialog, kExtraIds[i]) == BST_CHECKED) {
            options.decoration = options.decoration | kExtraDecorations[i];
        }
    }
    HWND face = GetDlgItem(dialog, IDC_FO_FACE);
    const int faceIndex = static_cast<int>(SendMessageW(face, CB_GETCURSEL, 0, 0));
    options.face.reset();
    if (faceIndex > 0 && faceIndex != state.fonts.SeparatorIndex()) {
        options.face = ComboItemText(face, faceIndex);
    }
    HWND size = GetDlgItem(dialog, IDC_FO_SIZE);
    wchar_t buffer[64]{};
    GetWindowTextW(size, buffer, static_cast<int>(std::size(buffer)));
    const std::wstring text = buffer;
    options.size.reset();
    if (text.empty() || text == LoadStr(IDS_HL_DEFAULT_ENTRY)) {
        return true;
    }
    options.size = ParseFontSizeText(text);
    if (!options.size) {
        MessageBoxW(dialog, FormatStr(IDS_HL_INVALID_SIZE, text).c_str(), LoadStr(IDS_HL_TITLE).c_str(),
                    MB_OK | MB_ICONWARNING);
        SetFocus(size);
        SendMessageW(size, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
        return false;
    }
    return true;
}

INT_PTR CALLBACK DialogProc(HWND dialog, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG: {
            state = reinterpret_cast<DialogState*>(lParam);
            SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
            state->uiFont = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
            const std::wstring defaultEntry = LoadStr(IDS_HL_DEFAULT_ENTRY);
            HWND face = GetDlgItem(dialog, IDC_FO_FACE);
            state->fonts.Fill(face, state->uiFont, defaultEntry);
            SendMessageW(face, CB_SETMINVISIBLE, 20, 0);
            HWND size = GetDlgItem(dialog, IDC_FO_SIZE);
            SendMessageW(size, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(defaultEntry.c_str()));
            for (const std::wstring& choice : FontSizeChoices()) {
                SendMessageW(size, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice.c_str()));
            }
            SendMessageW(size, CB_SETMINVISIBLE, 20, 0);
            Show(dialog, *state->options);
            return TRUE;
        }
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (state && item->CtlID == IDC_FO_FACE) {
                state->fonts.Measure(*item, GetDlgItem(dialog, IDC_FO_FACE));
                SetWindowLongPtrW(dialog, DWLP_MSGRESULT, TRUE);
                return TRUE;
            }
            return FALSE;
        }
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (state && item->CtlID == IDC_FO_FACE) {
                state->fonts.Draw(*item);
                return TRUE;
            }
            return FALSE;
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDC_FO_DEFAULTS:
                    Show(dialog, FontOptions{});
                    return TRUE;
                case IDC_FO_FACE:
                    // Die Trennzeile ist kein Eintrag.
                    if (HIWORD(wParam) == CBN_SELCHANGE &&
                        SendMessageW(reinterpret_cast<HWND>(lParam), CB_GETCURSEL, 0, 0) ==
                            state->fonts.SeparatorIndex()) {
                        SendMessageW(reinterpret_cast<HWND>(lParam), CB_SETCURSEL, 0, 0);
                    }
                    return TRUE;
                case IDOK:
                    if (Read(dialog, *state, *state->options)) {
                        EndDialog(dialog, IDOK);
                    }
                    return TRUE;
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

bool ShowFontOptionsDialog(HINSTANCE instance, HWND owner, FontOptions& options) {
    DialogState state;
    FontOptions working = options;
    state.options = &working;
    const INT_PTR result = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_FONT_OPTIONS), owner, &DialogProc,
                                           reinterpret_cast<LPARAM>(&state));
    if (result != IDOK) {
        return false;
    }
    options = working;
    return true;
}

}  // namespace avtail
