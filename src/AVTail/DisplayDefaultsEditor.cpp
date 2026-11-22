#include "DisplayDefaultsEditor.h"

#include <commdlg.h>

#include <commctrl.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>

#include "HighlightRuleList.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailDisplayDefaultsEditor";

enum : int {
    kIdNote = 100,
    kIdCheckFirst = 110,  // + Row
    kIdFont = 120,
    kIdSize,
    kIdDecorationFirst = 130,  // + 0..5
    kIdForeground = 140,
    kIdForegroundPick,
    kIdBackground,
    kIdBackgroundPick,
    kIdEncoding = 150,
};

// Die Auszeichnungen in der Reihenfolge der Checkboxen.
constexpr Decoration kDecorations[6] = {Decoration::Bold,          Decoration::Italic,
                                        Decoration::Underline,     Decoration::Strikethrough,
                                        Decoration::DoubleStrikethrough, Decoration::LetterSpaced};
constexpr UINT kDecorationTexts[6] = {IDS_CS_BOLD,   IDS_CS_ITALIC,        IDS_CS_UNDERLINE,
                                      IDS_CS_STRIKE, IDS_CS_DOUBLE_STRIKE, IDS_CS_LETTER_SPACED};
constexpr UINT kRowTexts[] = {IDS_CS_FONT,       IDS_CS_SIZE,       IDS_CS_DECORATION,
                              IDS_CS_FOREGROUND, IDS_CS_BACKGROUND, IDS_CS_ENCODING};

// Kodierungen der Auswahl (wie die Symbolleiste).
constexpr EncodingChoice::Kind kEncodingKinds[] = {
    EncodingChoice::Kind::Auto,    EncodingChoice::Kind::Ascii,   EncodingChoice::Kind::Ansi,
    EncodingChoice::Kind::Utf8,    EncodingChoice::Kind::Utf16LE, EncodingChoice::Kind::Utf16BE,
};
constexpr int kFontSizes[] = {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72};
constexpr int kMinFontSize = 4;
constexpr int kMaxFontSize = 99;

// Farbauswahl: "Custom", dann die benannten Farben.
constexpr int kColorCustom = 0;
constexpr int kColorNamed = 1;

// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 6;

int TextWidth(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    RECT rect{};
    DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(rect.right);
}

int TextHeight(HWND hwnd, HFONT font) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(metrics.tmHeight);
}

int Dpi(HWND hwnd) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return dpi;
}

void Place(HWND hwnd, int x, int y, int width, int height) {
    SetWindowPos(hwnd, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

std::wstring WindowText(HWND hwnd) {
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(hwnd)) + 1, L'\0');
    GetWindowTextW(hwnd, text.data(), static_cast<int>(text.size()));
    text.resize(wcslen(text.c_str()));
    return text;
}

std::optional<int> ParseSize(const std::wstring& text) {
    if (text.empty() || text.size() > 3) {
        return std::nullopt;
    }
    int value = 0;
    for (wchar_t ch : text) {
        if (!iswdigit(ch)) {
            return std::nullopt;
        }
        value = value * 10 + (ch - L'0');
    }
    if (value < kMinFontSize || value > kMaxFontSize) {
        return std::nullopt;
    }
    return value;
}

std::optional<EncodingChoice> ParseEncoding(const std::wstring& text) {
    std::optional<EncodingChoice> choice = ParseEncodingChoice(text);
    if (choice && choice->kind == EncodingChoice::Kind::CodePage && !IsValidCodePage(choice->codePage)) {
        return std::nullopt;
    }
    return choice;
}

}  // namespace

DisplayDefaultsEditor::~DisplayDefaultsEditor() = default;

bool DisplayDefaultsEditor::Create(HWND parent, HINSTANCE instance, HFONT uiFont) {
    instance_ = instance;
    uiFont_ = uiFont;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &DisplayDefaultsEditor::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(WS_EX_CONTROLPARENT, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0,
                    parent, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    CreateControls();
    Load(DisplayDefaults{}, false);
    return true;
}

void DisplayDefaultsEditor::CreateControls() {
    auto create = [this](const wchar_t* cls, const std::wstring& text, DWORD style, int id) {
        HWND hwnd = CreateWindowExW(0, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 300, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    const DWORD listStyle = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
    const DWORD editStyle = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL;
    // Reihenfolge = Tab-Reihenfolge.
    note_ = create(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, kIdNote);
    auto check = [&](Row row) {
        checks_[row] = create(WC_BUTTONW, LoadStr(kRowTexts[row]), WS_TABSTOP | BS_AUTOCHECKBOX, kIdCheckFirst + row);
    };
    check(kRowFont);
    fontCombo_ = create(WC_COMBOBOXW, L"", listStyle, kIdFont);
    fontList_.Fill(fontCombo_, uiFont_);
    SendMessageW(fontCombo_, CB_SETMINVISIBLE, 20, 0);
    check(kRowSize);
    sizeCombo_ = create(WC_COMBOBOXW, L"", editStyle, kIdSize);
    for (int size : kFontSizes) {
        SendMessageW(sizeCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(std::to_wstring(size).c_str()));
    }
    SendMessageW(sizeCombo_, CB_SETMINVISIBLE, static_cast<WPARAM>(std::size(kFontSizes)), 0);
    check(kRowDecoration);
    for (int i = 0; i < 6; ++i) {
        decorations_[i] = create(WC_BUTTONW, LoadStr(kDecorationTexts[i]), WS_TABSTOP | BS_AUTOCHECKBOX,
                                 kIdDecorationFirst + i);
    }
    for (int pass = 0; pass < 2; ++pass) {
        const bool fg = pass == 0;
        check(fg ? kRowForeground : kRowBackground);
        HWND combo = create(WC_COMBOBOXW, L"", listStyle, fg ? kIdForeground : kIdBackground);
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_HL_COLOR_CUSTOM).c_str()));
        for (const NamedColor& color : NamedHighlightColors()) {
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(color.name));
        }
        SendMessageW(combo, CB_SETMINVISIBLE, 24, 0);
        colorCombos_[pass] = combo;
        colorPicks_[pass] = create(WC_BUTTONW, LoadStr(IDS_CS_PICK_COLOR), WS_TABSTOP | BS_PUSHBUTTON,
                                   fg ? kIdForegroundPick : kIdBackgroundPick);
    }
    check(kRowEncoding);
    encodingCombo_ = create(WC_COMBOBOXW, L"", editStyle, kIdEncoding);
    for (EncodingChoice::Kind kind : kEncodingKinds) {
        SendMessageW(encodingCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(EncodingChoiceLabel(EncodingChoice{kind, 0}).c_str()));
    }

    textHeight_ = TextHeight(hwnd_, uiFont_);
    RECT rect{};
    GetWindowRect(encodingCombo_, &rect);
    comboHeight_ = rect.bottom - rect.top;
    const int dpi = Dpi(hwnd_);
    checkWidth_ = 0;
    for (UINT id : kRowTexts) {
        checkWidth_ = std::max(checkWidth_, TextWidth(hwnd_, uiFont_, LoadStr(id)));
    }
    checkWidth_ += MulDiv(24, dpi, 96);
}

SIZE DisplayDefaultsEditor::MinSize() {
    const int dpi = Dpi(hwnd_);
    int decorationsWidth = 0;
    for (int i = 0; i < 3; ++i) {
        decorationsWidth += std::max(TextWidth(hwnd_, uiFont_, LoadStr(kDecorationTexts[i])),
                                     TextWidth(hwnd_, uiFont_, LoadStr(kDecorationTexts[i + 3]))) +
                            MulDiv(24 + kGap, dpi, 96);
    }
    const int controlWidth = std::max(decorationsWidth, TextWidth(hwnd_, uiFont_, std::wstring(28, L'x')));
    const int width = 2 * MulDiv(kMargin, dpi, 96) + checkWidth_ + MulDiv(kGap, dpi, 96) + controlWidth;
    return SIZE{width, Arrange(width, false)};
}

void DisplayDefaultsEditor::SetBounds(int x, int y, int width, int height) {
    Place(hwnd_, x, y, width, height);
    Arrange(width, true);
}

int DisplayDefaultsEditor::Arrange(int width, bool apply) {
    const int dpi = Dpi(hwnd_);
    const int margin = MulDiv(kMargin, dpi, 96);
    const int gap = MulDiv(kGap, dpi, 96);
    const int checkHeight = textHeight_ + MulDiv(4, dpi, 96);
    const int rowHeight = std::max(comboHeight_, checkHeight);
    auto place = [apply](HWND hwnd, int x, int y, int w, int h) {
        if (apply) {
            Place(hwnd, x, y, w, h);
        }
    };
    const int controlX = margin + checkWidth_ + gap;
    const int controlWidth = std::max(40, width - controlX - margin);
    const int fontWidth = std::min(controlWidth, TextWidth(hwnd_, uiFont_, std::wstring(28, L'x')));
    const int smallWidth = TextWidth(hwnd_, uiFont_, std::wstring(6, L'x')) + GetSystemMetrics(SM_CXVSCROLL);
    const int colorWidth = std::min(controlWidth, TextWidth(hwnd_, uiFont_, std::wstring(20, L'x')));
    const int pickWidth = TextWidth(hwnd_, uiFont_, LoadStr(IDS_CS_PICK_COLOR)) + MulDiv(20, dpi, 96);
    const int encodingWidth = std::min(controlWidth, TextWidth(hwnd_, uiFont_, std::wstring(18, L'x')));
    const int checkOffset = (rowHeight - checkHeight) / 2;

    int y = margin;
    place(note_, margin, y, width - 2 * margin, 2 * textHeight_);
    y += 2 * textHeight_ + gap;
    auto row = [&](Row r, HWND control, int controlW) {
        place(checks_[r], margin, y + checkOffset, checkWidth_, checkHeight);
        if (control) {
            place(control, controlX, y, controlW, MulDiv(300, dpi, 96));
        }
    };
    row(kRowFont, fontCombo_, fontWidth);
    y += rowHeight + gap;
    row(kRowSize, sizeCombo_, smallWidth);
    y += rowHeight + gap;
    row(kRowDecoration, nullptr, 0);
    // Zwei Zeilen zu je drei Checkboxen, spaltenweise ausgerichtet.
    int x = controlX;
    for (int column = 0; column < 3; ++column) {
        const int columnWidth = std::max(TextWidth(hwnd_, uiFont_, LoadStr(kDecorationTexts[column])),
                                         TextWidth(hwnd_, uiFont_, LoadStr(kDecorationTexts[column + 3]))) +
                                MulDiv(24, dpi, 96);
        place(decorations_[column], x, y + checkOffset, columnWidth, checkHeight);
        place(decorations_[column + 3], x, y + checkOffset + checkHeight + MulDiv(2, dpi, 96), columnWidth,
              checkHeight);
        x += columnWidth + gap;
    }
    y += checkOffset + 2 * checkHeight + MulDiv(2, dpi, 96) + gap;
    for (int pass = 0; pass < 2; ++pass) {
        row(pass == 0 ? kRowForeground : kRowBackground, colorCombos_[pass], colorWidth);
        place(colorPicks_[pass], controlX + colorWidth + gap, y, pickWidth, comboHeight_);
        y += rowHeight + gap;
    }
    row(kRowEncoding, encodingCombo_, encodingWidth);
    y += rowHeight + margin;
    return y;
}

void DisplayDefaultsEditor::Load(const DisplayDefaults& display, bool isDefault) {
    updating_ = true;
    isDefault_ = isDefault;
    shown_ = isDefault ? DisplayDefaults{} : display;
    custom_[0] = shown_.foreground;
    custom_[1] = shown_.background;
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowFont, shown_.fontFace ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowSize, shown_.fontPointSize ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowDecoration, shown_.decoration ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowForeground, shown_.foreground ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowBackground, shown_.background ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowEncoding, shown_.encoding ? BST_CHECKED : BST_UNCHECKED);
    ShowFontFace(shown_.fontFace);
    ShowSize(shown_.fontPointSize);
    ShowDecoration(shown_.decoration.value_or(Decoration::None));
    ShowColor(true, shown_.foreground);
    ShowColor(false, shown_.background);
    ShowEncoding(shown_.encoding);
    SetWindowTextW(note_, LoadStr(isDefault ? IDS_CS_DISPLAY_DEFAULT_NOTE : IDS_CS_DISPLAY_HINT).c_str());
    updating_ = false;
    UpdateStates();
}

DisplayDefaults DisplayDefaultsEditor::Get() const {
    if (isDefault_) {
        return DisplayDefaults{};
    }
    auto checked = [this](Row row) { return IsDlgButtonChecked(hwnd_, kIdCheckFirst + row) == BST_CHECKED; };
    DisplayDefaults display;
    if (checked(kRowFont)) {
        display.fontFace = shown_.fontFace.value_or(TextViewBase::DefaultFontFace());
    }
    if (checked(kRowSize)) {
        display.fontPointSize = shown_.fontPointSize.value_or(TextViewBase::kDefaultFontPointSize);
    }
    if (checked(kRowDecoration)) {
        Decoration decoration = Decoration::None;
        for (int i = 0; i < 6; ++i) {
            if (IsDlgButtonChecked(hwnd_, kIdDecorationFirst + i) == BST_CHECKED) {
                decoration = decoration | kDecorations[i];
            }
        }
        display.decoration = decoration;
    }
    for (int pass = 0; pass < 2; ++pass) {
        if (checked(pass == 0 ? kRowForeground : kRowBackground)) {
            const int index = static_cast<int>(SendMessageW(colorCombos_[pass], CB_GETCURSEL, 0, 0));
            (pass == 0 ? display.foreground : display.background) = ColorOfItem(index, pass == 0);
        }
    }
    if (checked(kRowEncoding)) {
        display.encoding = shown_.encoding.value_or(EncodingChoice{});
    }
    return display;
}

void DisplayDefaultsEditor::ShowFontFace(const std::optional<std::wstring>& face) {
    const std::wstring shown = face ? *face : TextViewBase::DefaultFontFace();
    LRESULT index =
        SendMessageW(fontCombo_, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(shown.c_str()));
    if (index == CB_ERR && !shown.empty()) {
        index = SendMessageW(fontCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(shown.c_str()));
    }
    SendMessageW(fontCombo_, CB_SETCURSEL, index == CB_ERR ? 0 : static_cast<WPARAM>(index), 0);
}

void DisplayDefaultsEditor::ShowSize(std::optional<int> size) {
    const std::wstring shown = std::to_wstring(size.value_or(TextViewBase::kDefaultFontPointSize));
    const LRESULT index =
        SendMessageW(sizeCombo_, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(shown.c_str()));
    SendMessageW(sizeCombo_, CB_SETCURSEL, index == CB_ERR ? static_cast<WPARAM>(-1) : static_cast<WPARAM>(index), 0);
    SetWindowTextW(sizeCombo_, shown.c_str());
    SendMessageW(sizeCombo_, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
}

void DisplayDefaultsEditor::ShowDecoration(Decoration decoration) {
    for (int i = 0; i < 6; ++i) {
        CheckDlgButton(hwnd_, kIdDecorationFirst + i, HasDecoration(decoration, kDecorations[i]) ? BST_CHECKED
                                                                                                 : BST_UNCHECKED);
    }
}

void DisplayDefaultsEditor::ShowColor(bool foreground, std::optional<COLORREF> color) {
    const int pass = foreground ? 0 : 1;
    const COLORREF value =
        color.value_or(foreground ? TextViewBase::kDefaultTextColor : TextViewBase::kDefaultBackgroundColor);
    int index = kColorCustom;
    if (const int named = FindNamedColor(value); named >= 0) {
        index = kColorNamed + named;
    } else {
        custom_[pass] = value;
    }
    SendMessageW(colorCombos_[pass], CB_SETCURSEL, static_cast<WPARAM>(index), 0);
}

void DisplayDefaultsEditor::ShowEncoding(const std::optional<EncodingChoice>& encoding) {
    const EncodingChoice choice = encoding.value_or(EncodingChoice{});
    SendMessageW(encodingCombo_, CB_SETCURSEL, static_cast<WPARAM>(-1), 0);
    for (int i = 0; i < static_cast<int>(std::size(kEncodingKinds)); ++i) {
        if (choice.kind == kEncodingKinds[i]) {
            SendMessageW(encodingCombo_, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
        }
    }
    SetWindowTextW(encodingCombo_, EncodingChoiceLabel(choice).c_str());
    SendMessageW(encodingCombo_, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
}

COLORREF DisplayDefaultsEditor::ColorOfItem(int index, bool foreground) const {
    const COLORREF standard = foreground ? TextViewBase::kDefaultTextColor : TextViewBase::kDefaultBackgroundColor;
    if (index == kColorCustom) {
        return custom_[foreground ? 0 : 1].value_or(standard);
    }
    const std::vector<NamedColor>& colors = NamedHighlightColors();
    const std::size_t named = static_cast<std::size_t>(index - kColorNamed);
    return index >= kColorNamed && named < colors.size() ? colors[named].color : standard;
}

void DisplayDefaultsEditor::UpdateStates() {
    auto enable = [](HWND hwnd, bool on) { EnableWindow(hwnd, on ? TRUE : FALSE); };
    auto checked = [this](Row row) { return IsDlgButtonChecked(hwnd_, kIdCheckFirst + row) == BST_CHECKED; };
    const bool editable = !isDefault_;
    for (HWND check : checks_) {
        enable(check, editable);
    }
    enable(fontCombo_, editable && checked(kRowFont));
    enable(sizeCombo_, editable && checked(kRowSize));
    for (HWND decoration : decorations_) {
        enable(decoration, editable && checked(kRowDecoration));
    }
    for (int pass = 0; pass < 2; ++pass) {
        const bool on = editable && checked(pass == 0 ? kRowForeground : kRowBackground);
        enable(colorCombos_[pass], on);
        enable(colorPicks_[pass], on);
    }
    enable(encodingCombo_, editable && checked(kRowEncoding));
}

void DisplayDefaultsEditor::NotifyChanged() {
    if (!updating_ && changed_) {
        changed_();
    }
}

void DisplayDefaultsEditor::CommitSize() {
    if (const std::optional<int> size = ParseSize(WindowText(sizeCombo_))) {
        shown_.fontPointSize = *size;
        NotifyChanged();
    }
}

void DisplayDefaultsEditor::CommitEncoding() {
    if (const std::optional<EncodingChoice> choice = ParseEncoding(WindowText(encodingCombo_))) {
        shown_.encoding = *choice;
        NotifyChanged();
    }
}

void DisplayDefaultsEditor::PickColor(bool foreground) {
    static COLORREF customColors[16] = {};
    const int pass = foreground ? 0 : 1;
    CHOOSECOLORW choose{};
    choose.lStructSize = sizeof(choose);
    choose.hwndOwner = GetAncestor(hwnd_, GA_ROOT);
    choose.rgbResult = ColorOfItem(static_cast<int>(SendMessageW(colorCombos_[pass], CB_GETCURSEL, 0, 0)), foreground);
    choose.lpCustColors = customColors;
    choose.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&choose)) {
        return;
    }
    custom_[pass] = choose.rgbResult;
    SendMessageW(colorCombos_[pass], CB_SETCURSEL, kColorCustom, 0);
    InvalidateRect(colorCombos_[pass], nullptr, TRUE);
    NotifyChanged();
}

void DisplayDefaultsEditor::OnCommand(int id, int code) {
    if (updating_) {
        return;
    }
    if (id >= kIdCheckFirst && id < kIdCheckFirst + kRowCount) {
        if (code != BN_CLICKED) {
            return;
        }
        // Abgewaehlt: wieder der Standard des Programms.
        const Row row = static_cast<Row>(id - kIdCheckFirst);
        if (IsDlgButtonChecked(hwnd_, id) != BST_CHECKED) {
            updating_ = true;
            switch (row) {
                case kRowFont: shown_.fontFace.reset(); ShowFontFace(std::nullopt); break;
                case kRowSize: shown_.fontPointSize.reset(); ShowSize(std::nullopt); break;
                case kRowDecoration: ShowDecoration(Decoration::None); break;
                case kRowForeground: ShowColor(true, std::nullopt); break;
                case kRowBackground: ShowColor(false, std::nullopt); break;
                case kRowEncoding: shown_.encoding.reset(); ShowEncoding(std::nullopt); break;
                default: break;
            }
            updating_ = false;
        }
        UpdateStates();
        NotifyChanged();
        return;
    }
    if (id >= kIdDecorationFirst && id < kIdDecorationFirst + 6) {
        if (code == BN_CLICKED) {
            NotifyChanged();
        }
        return;
    }
    switch (id) {
        case kIdFont:
            if (code == CBN_SELCHANGE) {
                const int index = static_cast<int>(SendMessageW(fontCombo_, CB_GETCURSEL, 0, 0));
                if (index == fontList_.SeparatorIndex()) {
                    updating_ = true;
                    ShowFontFace(shown_.fontFace);  // Trennzeile ist nicht waehlbar.
                    updating_ = false;
                    return;
                }
                shown_.fontFace = ComboItemText(fontCombo_, index);
                NotifyChanged();
            }
            return;
        case kIdSize:
            if (code == CBN_SELCHANGE) {
                const int index = static_cast<int>(SendMessageW(sizeCombo_, CB_GETCURSEL, 0, 0));
                if (index >= 0) {
                    shown_.fontPointSize = kFontSizes[index];
                    NotifyChanged();
                }
            } else if (code == CBN_EDITCHANGE) {
                CommitSize();
            } else if (code == CBN_KILLFOCUS) {
                // Ungueltige Eingabe: der bisherige Wert erscheint wieder.
                updating_ = true;
                ShowSize(shown_.fontPointSize);
                updating_ = false;
            }
            return;
        case kIdEncoding:
            if (code == CBN_SELCHANGE) {
                const int index = static_cast<int>(SendMessageW(encodingCombo_, CB_GETCURSEL, 0, 0));
                if (index >= 0) {
                    shown_.encoding = EncodingChoice{kEncodingKinds[index], 0};
                    NotifyChanged();
                }
            } else if (code == CBN_EDITCHANGE) {
                CommitEncoding();
            } else if (code == CBN_KILLFOCUS) {
                updating_ = true;
                ShowEncoding(shown_.encoding);
                updating_ = false;
            }
            return;
        case kIdForeground:
        case kIdBackground:
            if (code == CBN_SELCHANGE) {
                NotifyChanged();
            }
            return;
        case kIdForegroundPick:
        case kIdBackgroundPick:
            if (code == BN_CLICKED) {
                PickColor(id == kIdForegroundPick);
            }
            return;
        default:
            return;
    }
}

void DisplayDefaultsEditor::DrawColorItem(const DRAWITEMSTRUCT& item, bool foreground) {
    if (item.itemID == static_cast<UINT>(-1)) {
        return;
    }
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected && !disabled ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    // Wie im Highlighting-Dialog: umrandetes Kaestchen mit der Farbe, rechts
    // der Name.
    const int box = rect.bottom - rect.top - 4;
    RECT swatch{rect.left + 3, rect.top + 2, rect.left + 3 + box * 3 / 2, rect.bottom - 2};
    HBRUSH brush = CreateSolidBrush(ColorOfItem(static_cast<int>(item.itemID), foreground));
    FillRect(dc, &swatch, brush);
    DeleteObject(brush);
    FrameRect(dc, &swatch, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    RECT text{swatch.right + 5, rect.top, rect.right - 2, rect.bottom};
    const std::wstring name = ComboItemText(item.hwndItem, static_cast<int>(item.itemID));
    DrawTextW(dc, name.c_str(), -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (item.itemState & ODS_FOCUS) {
        DrawFocusRect(dc, &item.rcItem);
    }
}

LRESULT CALLBACK DisplayDefaultsEditor::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<DisplayDefaultsEditor*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<DisplayDefaultsEditor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT DisplayDefaultsEditor::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            OnCommand(LOWORD(wParam), HIWORD(wParam));
            return 0;
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (item->CtlID == kIdFont) {
                fontList_.Measure(*item, fontCombo_);
            } else {
                item->itemHeight =
                    static_cast<UINT>(TextHeight(hwnd_, uiFont_) + (item->itemID == static_cast<UINT>(-1) ? 2 : 4));
            }
            return TRUE;
        }
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->CtlID == kIdFont) {
                fontList_.Draw(*item);
            } else if (item->CtlID == kIdForeground || item->CtlID == kIdBackground) {
                DrawColorItem(*item, item->CtlID == kIdForeground);
            }
            return TRUE;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            if (reinterpret_cast<HWND>(lParam) == note_) {
                SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
            }
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
