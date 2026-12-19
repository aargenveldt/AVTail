#include "DisplayDefaultsEditor.h"

#include <commdlg.h>

#include <commctrl.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>

#include "AppSettings.h"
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
    kIdEncoding = 150,
    kIdControlChars,  // [24]
    kIdReplacement,
    kIdFormatChars,
    kIdTabArrows,
    kIdLineEnds,
};

// Die Auszeichnungen in der Reihenfolge der Checkboxen.
constexpr Decoration kDecorations[6] = {Decoration::Bold,          Decoration::Italic,
                                        Decoration::Underline,     Decoration::Strikethrough,
                                        Decoration::DoubleStrikethrough, Decoration::LetterSpaced};
constexpr UINT kDecorationTexts[6] = {IDS_CS_BOLD,   IDS_CS_ITALIC,        IDS_CS_UNDERLINE,
                                      IDS_CS_STRIKE, IDS_CS_DOUBLE_STRIKE, IDS_CS_LETTER_SPACED};
constexpr UINT kRowTexts[] = {IDS_CS_FONT,          IDS_CS_SIZE,        IDS_CS_DECORATION,  IDS_CS_FOREGROUND,
                              IDS_CS_BACKGROUND,    IDS_CS_ENCODING,    IDS_CS_CONTROL_CHARS, IDS_CS_REPLACEMENT,
                              IDS_CS_FORMAT_CHARS,  IDS_CS_TAB_ARROWS,  IDS_CS_LINE_ENDS};
// [24] Eintraege der Modus-Auswahl in der Reihenfolge von specialchars::Mode.
constexpr UINT kModeTexts[] = {IDS_OPT_CONTROL_CHARS_C0, IDS_OPT_CONTROL_CHARS_C1, IDS_OPT_CONTROL_CHARS_C2};

// Kodierungen der Auswahl (wie die Symbolleiste).
constexpr EncodingChoice::Kind kEncodingKinds[] = {
    EncodingChoice::Kind::Auto,    EncodingChoice::Kind::Ascii,   EncodingChoice::Kind::Ansi,
    EncodingChoice::Kind::Utf8,    EncodingChoice::Kind::Utf16LE, EncodingChoice::Kind::Utf16BE,
};
constexpr int kFontSizes[] = {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72};
constexpr int kMinFontSize = 4;
constexpr int kMaxFontSize = 99;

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
    fontList_.Fill(fontCombo_, uiFont_, {}, true);
    SendMessageW(fontCombo_, CB_SETMINVISIBLE, 20, 0);
    check(kRowSize);
    sizeCombo_ = create(WC_COMBOBOXW, L"", editStyle, kIdSize);
    SendMessageW(sizeCombo_, WM_SETREDRAW, FALSE, 0);  // sonst teuer je Eintrag (Abschnitt 42).
    for (int size : kFontSizes) {
        SendMessageW(sizeCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(std::to_wstring(size).c_str()));
    }
    SendMessageW(sizeCombo_, WM_SETREDRAW, TRUE, 0);
    SendMessageW(sizeCombo_, CB_SETMINVISIBLE, static_cast<WPARAM>(std::size(kFontSizes)), 0);
    check(kRowDecoration);
    for (int i = 0; i < 6; ++i) {
        decorations_[i] = create(WC_BUTTONW, LoadStr(kDecorationTexts[i]), WS_TABSTOP | BS_AUTOCHECKBOX,
                                 kIdDecorationFirst + i);
    }
    for (int pass = 0; pass < 2; ++pass) {
        const bool fg = pass == 0;
        check(fg ? kRowForeground : kRowBackground);
        // Dieselbe Farbauswahl wie im Highlighting-Editor, ohne "Default"
        // (nicht aktiviert = Standard des Programms).
        ColorChooser::Options options;
        options.standard = fg ? TextViewBase::kDefaultTextColor : TextViewBase::kDefaultBackgroundColor;
        options.tipId = fg ? IDS_CS_FG_TIP : IDS_CS_BG_TIP;
        colors_[pass].Create(hwnd_, instance_, uiFont_, options);
        colors_[pass].SetChangedCallback([this] { NotifyChanged(); });
    }
    check(kRowEncoding);
    encodingCombo_ = create(WC_COMBOBOXW, L"", editStyle, kIdEncoding);
    SendMessageW(encodingCombo_, WM_SETREDRAW, FALSE, 0);
    for (EncodingChoice::Kind kind : kEncodingKinds) {
        SendMessageW(encodingCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(EncodingChoiceLabel(EncodingChoice{kind, 0}).c_str()));
    }
    SendMessageW(encodingCombo_, WM_SETREDRAW, TRUE, 0);
    // [24] Sonderzeichen.
    const DWORD plainList = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST;
    check(kRowControlChars);
    controlCharsCombo_ = create(WC_COMBOBOXW, L"", plainList, kIdControlChars);
    for (UINT text : kModeTexts) {
        SendMessageW(controlCharsCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(text).c_str()));
    }
    check(kRowReplacement);
    replacementEdit_ = create(WC_EDITW, L"", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, kIdReplacement);
    SendMessageW(replacementEdit_, EM_SETLIMITTEXT, 2, 0);  // ein Codepunkt, auch ein Ersatzpaar.
    auto shownHidden = [&](Row row, int id) {
        check(row);
        HWND combo = create(WC_COMBOBOXW, L"", plainList, id);
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_CS_SHOWN).c_str()));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_CS_HIDDEN).c_str()));
        return combo;
    };
    formatCharsCombo_ = shownHidden(kRowFormatChars, kIdFormatChars);
    tabArrowsCombo_ = shownHidden(kRowTabArrows, kIdTabArrows);
    lineEndsCombo_ = shownHidden(kRowLineEnds, kIdLineEnds);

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
    const int rowHeight = std::max({comboHeight_, checkHeight, colors_[0].Height()});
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
        row(pass == 0 ? kRowForeground : kRowBackground, nullptr, 0);
        if (apply) {
            colors_[pass].SetBounds(controlX, y + (rowHeight - colors_[pass].Height()) / 2, colorWidth);
        }
        y += rowHeight + gap;
    }
    row(kRowEncoding, encodingCombo_, encodingWidth);
    y += rowHeight + gap;
    // [24]
    row(kRowControlChars, controlCharsCombo_, colorWidth);
    y += rowHeight + gap;
    row(kRowReplacement, nullptr, 0);
    place(replacementEdit_, controlX, y + (rowHeight - comboHeight_) / 2, smallWidth, comboHeight_);
    y += rowHeight + gap;
    row(kRowFormatChars, formatCharsCombo_, colorWidth);
    y += rowHeight + gap;
    row(kRowTabArrows, tabArrowsCombo_, colorWidth);
    y += rowHeight + gap;
    row(kRowLineEnds, lineEndsCombo_, colorWidth);
    y += rowHeight + margin;
    return y;
}

void DisplayDefaultsEditor::Load(const DisplayDefaults& display, bool isDefault) {
    updating_ = true;
    isDefault_ = isDefault;
    shown_ = isDefault ? DisplayDefaults{} : display;
    colors_[0].SetCustom(shown_.foreground);
    colors_[1].SetCustom(shown_.background);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowFont, shown_.fontFace ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowSize, shown_.fontPointSize ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowDecoration, shown_.decoration ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowForeground, shown_.foreground ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowBackground, shown_.background ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowEncoding, shown_.encoding ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowControlChars, shown_.controlChars ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowReplacement,
                   shown_.controlCharReplacement ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowFormatChars,
                   shown_.showUnicodeFormatChars ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowTabArrows, shown_.showTabArrows ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdCheckFirst + kRowLineEnds, shown_.showLineEnds ? BST_CHECKED : BST_UNCHECKED);
    ShowSpecialChars();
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
            (pass == 0 ? display.foreground : display.background) = colors_[pass].Get();
        }
    }
    if (checked(kRowEncoding)) {
        display.encoding = shown_.encoding.value_or(EncodingChoice{});
    }
    // [24] Nicht aktiviert: der Wert der Optionen (wie angezeigt).
    const AppSettings& settings = CurrentSettings();
    if (checked(kRowControlChars)) {
        display.controlChars = shown_.controlChars.value_or(static_cast<specialchars::Mode>(settings.controlCharMode));
    }
    if (checked(kRowReplacement)) {
        display.controlCharReplacement = shown_.controlCharReplacement.value_or(settings.controlCharReplacement);
    }
    if (checked(kRowFormatChars)) {
        display.showUnicodeFormatChars = shown_.showUnicodeFormatChars.value_or(settings.showUnicodeFormatChars);
    }
    if (checked(kRowTabArrows)) {
        display.showTabArrows = shown_.showTabArrows.value_or(settings.showTabArrows);
    }
    if (checked(kRowLineEnds)) {
        display.showLineEnds = shown_.showLineEnds.value_or(settings.showLineEnds);
    }
    return display;
}

void DisplayDefaultsEditor::ShowFontFace(const std::optional<std::wstring>& face) {
    const std::wstring shown = face ? *face : TextViewBase::DefaultFontFace();
    if (shown.empty() || fontList_.SelectFace(shown) < 0) {
        SendMessageW(fontCombo_, CB_SETCURSEL, 0, 0);
    }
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
    // nullopt: der Standard des Programms.
    colors_[foreground ? 0 : 1].Set(color);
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

// [24] Die Sonderzeichen-Steuerelemente nach shown_; nicht gesetzt = der
// Wert der Optionen.
void DisplayDefaultsEditor::ShowSpecialChars() {
    const AppSettings& settings = CurrentSettings();
    SendMessageW(controlCharsCombo_, CB_SETCURSEL,
                 static_cast<WPARAM>(shown_.controlChars ? static_cast<int>(*shown_.controlChars)
                                                         : std::clamp(settings.controlCharMode, 0, 2)),
                 0);
    SetWindowTextW(replacementEdit_, shown_.controlCharReplacement.value_or(settings.controlCharReplacement).c_str());
    SendMessageW(formatCharsCombo_, CB_SETCURSEL,
                 shown_.showUnicodeFormatChars.value_or(settings.showUnicodeFormatChars) ? 0 : 1, 0);
    SendMessageW(tabArrowsCombo_, CB_SETCURSEL, shown_.showTabArrows.value_or(settings.showTabArrows) ? 0 : 1, 0);
    SendMessageW(lineEndsCombo_, CB_SETCURSEL, shown_.showLineEnds.value_or(settings.showLineEnds) ? 0 : 1, 0);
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
        colors_[pass].Enable(on);
    }
    enable(encodingCombo_, editable && checked(kRowEncoding));
    enable(controlCharsCombo_, editable && checked(kRowControlChars));
    enable(replacementEdit_, editable && checked(kRowReplacement));
    enable(formatCharsCombo_, editable && checked(kRowFormatChars));
    enable(tabArrowsCombo_, editable && checked(kRowTabArrows));
    enable(lineEndsCombo_, editable && checked(kRowLineEnds));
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
                case kRowControlChars: shown_.controlChars.reset(); ShowSpecialChars(); break;
                case kRowReplacement: shown_.controlCharReplacement.reset(); ShowSpecialChars(); break;
                case kRowFormatChars: shown_.showUnicodeFormatChars.reset(); ShowSpecialChars(); break;
                case kRowTabArrows: shown_.showTabArrows.reset(); ShowSpecialChars(); break;
                case kRowLineEnds: shown_.showLineEnds.reset(); ShowSpecialChars(); break;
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
            if (code == CBN_SETFOCUS || code == CBN_DROPDOWN) {
                fontList_.EnsureFilled();
            }
            if (code == CBN_SELCHANGE) {
                // Ueberschriften sind nicht waehlbar.
                const int index = fontList_.SettleSelection();
                if (index < 0) {
                    updating_ = true;
                    ShowFontFace(shown_.fontFace);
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
        case kIdControlChars:
            if (code == CBN_SELCHANGE) {
                const int index = static_cast<int>(SendMessageW(controlCharsCombo_, CB_GETCURSEL, 0, 0));
                if (index >= 0) {
                    shown_.controlChars = static_cast<specialchars::Mode>(index);
                    NotifyChanged();
                }
            }
            return;
        case kIdFormatChars:
        case kIdTabArrows:
        case kIdLineEnds:
            if (code == CBN_SELCHANGE) {
                HWND combo = id == kIdFormatChars ? formatCharsCombo_ : id == kIdTabArrows ? tabArrowsCombo_
                                                                                           : lineEndsCombo_;
                const bool shown = SendMessageW(combo, CB_GETCURSEL, 0, 0) == 0;
                (id == kIdFormatChars ? shown_.showUnicodeFormatChars
                 : id == kIdTabArrows ? shown_.showTabArrows
                                      : shown_.showLineEnds) = shown;
                NotifyChanged();
            }
            return;
        case kIdReplacement:
            if (code == EN_CHANGE) {
                const std::wstring text = WindowText(replacementEdit_);
                if (specialchars::IsValidReplacement(text)) {
                    shown_.controlCharReplacement = text;
                    NotifyChanged();
                }
            } else if (code == EN_KILLFOCUS) {
                // Ungueltige Eingabe: der bisherige Wert erscheint wieder.
                updating_ = true;
                ShowSpecialChars();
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
        default:
            return;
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
