#include "ConfigSetGeneralEditor.h"

#include <commctrl.h>

#include <algorithm>
#include <cwchar>

#include "Strings.h"
#include "resource.h"

namespace avtail {

std::wstring DescribePathPatternProblem(const PathPatternProblem& problem) {
    wchar_t buffer[1024]{};
    switch (problem.kind) {
        case PathPatternProblem::Kind::Regex:
            swprintf_s(buffer, LoadStr(IDS_CS_PATTERN_REGEX_ERROR).c_str(), problem.regexMessage.c_str());
            break;
        case PathPatternProblem::Kind::UnclosedClass:
            swprintf_s(buffer, LoadStr(IDS_CS_PATTERN_UNCLOSED_CLASS).c_str(), static_cast<int>(problem.offset) + 1);
            break;
        case PathPatternProblem::Kind::InvalidCharacter:
            swprintf_s(buffer, LoadStr(IDS_CS_PATTERN_INVALID_CHAR).c_str(), problem.character,
                       static_cast<int>(problem.offset) + 1);
            break;
    }
    return buffer;
}

namespace {

constexpr wchar_t kClassName[] = L"AVTailConfigSetGeneralEditor";

enum : int {
    kIdNote = 100,
    kIdNameLabel,
    kIdName,
    kIdDescriptionLabel,
    kIdDescription,
    kIdVisible,
    kIdGroup,
    kIdEnabled,
    kIdGlob,
    kIdRegex,
    kIdPatternLabel,
    kIdPattern,
    kIdStatus,
    kIdTestLabel,
    kIdTest,
    kIdResult,
};

// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 6;
constexpr int kLabelGap = 6;
constexpr int kMinEditChars = 30;
const COLORREF kErrorColor = RGB(192, 0, 0);
const COLORREF kMatchColor = RGB(0, 112, 0);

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

}  // namespace

ConfigSetGeneralEditor::~ConfigSetGeneralEditor() = default;

bool ConfigSetGeneralEditor::Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont) {
    instance_ = instance;
    uiFont_ = uiFont;
    inputFont_ = inputFont;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &ConfigSetGeneralEditor::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    // Ohne WS_CLIPCHILDREN: der Rahmen "File name pattern" zeichnet sein
    // Inneres nicht selbst - sonst bliebe dort der Hintergrund des
    // Tab-Controls stehen.
    CreateWindowExW(WS_EX_CONTROLPARENT, kClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
                    parent, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    CreateControls();
    UpdateStates();
    return true;
}

void ConfigSetGeneralEditor::CreateControls() {
    const int dpi = Dpi(hwnd_);
    auto create = [this](const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0,
                         HFONT font = nullptr) {
        HWND hwnd = CreateWindowExW(exStyle, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : uiFont_), FALSE);
        return hwnd;
    };
    // Reihenfolge = Tab-Reihenfolge.
    note_ = create(WC_STATICW, LoadStr(IDS_CS_DEFAULT_NOTE), SS_LEFT | SS_NOPREFIX, kIdNote);
    nameLabel_ = create(WC_STATICW, LoadStr(IDS_CS_NAME_LABEL), SS_LEFT, kIdNameLabel);
    name_ = create(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdName, WS_EX_CLIENTEDGE);
    descriptionLabel_ = create(WC_STATICW, LoadStr(IDS_CS_DESCRIPTION_LABEL), SS_LEFT, kIdDescriptionLabel);
    description_ = create(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdDescription, WS_EX_CLIENTEDGE);
    visible_ = create(WC_BUTTONW, LoadStr(IDS_CS_VISIBLE), WS_TABSTOP | BS_AUTOCHECKBOX, kIdVisible);
    group_ = create(WC_BUTTONW, LoadStr(IDS_CS_PATTERN_GROUP), BS_GROUPBOX, kIdGroup);
    enabled_ = create(WC_BUTTONW, LoadStr(IDS_CS_PATTERN_ENABLED), WS_TABSTOP | BS_AUTOCHECKBOX, kIdEnabled);
    glob_ = create(WC_BUTTONW, LoadStr(IDS_CS_GLOB), WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON, kIdGlob);
    regex_ = create(WC_BUTTONW, LoadStr(IDS_CS_REGEX), BS_AUTORADIOBUTTON, kIdRegex);
    patternLabel_ = create(WC_STATICW, LoadStr(IDS_CS_PATTERN_LABEL), SS_LEFT, kIdPatternLabel);
    pattern_ = create(WC_EDITW, L"", WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL, kIdPattern, WS_EX_CLIENTEDGE,
                      inputFont_);
    status_ = create(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, kIdStatus);
    testLabel_ = create(WC_STATICW, LoadStr(IDS_CS_TEST_LABEL), SS_LEFT, kIdTestLabel);
    test_ = create(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdTest, WS_EX_CLIENTEDGE, inputFont_);
    result_ = create(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, kIdResult);
    CheckRadioButton(hwnd_, kIdGlob, kIdRegex, kIdGlob);

    textHeight_ = TextHeight(hwnd_, uiFont_);
    editHeight_ = std::max(textHeight_, TextHeight(hwnd_, inputFont_)) + 2 * GetSystemMetrics(SM_CYEDGE) + 4;
    noteHeight_ = 2 * textHeight_;
    statusHeight_ = 2 * textHeight_;
    labelWidth_ = 0;
    for (UINT id : {IDS_CS_NAME_LABEL, IDS_CS_DESCRIPTION_LABEL, IDS_CS_PATTERN_LABEL, IDS_CS_TEST_LABEL}) {
        labelWidth_ = std::max(labelWidth_, TextWidth(hwnd_, uiFont_, LoadStr(id)));
    }
    labelWidth_ += MulDiv(4, dpi, 96);
}

SIZE ConfigSetGeneralEditor::MinSize() {
    const int dpi = Dpi(hwnd_);
    const int width = 2 * MulDiv(kMargin, dpi, 96) + labelWidth_ + MulDiv(kLabelGap, dpi, 96) +
                      TextWidth(hwnd_, inputFont_, std::wstring(kMinEditChars, L'x')) + 2 * MulDiv(kMargin, dpi, 96);
    return SIZE{width, Arrange(width, false)};
}

void ConfigSetGeneralEditor::SetBounds(int x, int y, int width, int height) {
    Place(hwnd_, x, y, width, height);
    Arrange(width, true);
}

int ConfigSetGeneralEditor::Arrange(int width, bool apply) {
    const int dpi = Dpi(hwnd_);
    const int margin = MulDiv(kMargin, dpi, 96);
    const int gap = MulDiv(kGap, dpi, 96);
    const int labelGap = MulDiv(kLabelGap, dpi, 96);
    const int checkHeight = textHeight_ + MulDiv(4, dpi, 96);
    auto place = [apply](HWND hwnd, int x, int y, int w, int h) {
        if (apply) {
            Place(hwnd, x, y, w, h);
        }
    };
    const int editX = margin + labelWidth_ + labelGap;
    const int labelOffset = (editHeight_ - textHeight_) / 2;
    int y = margin;
    if (isDefault_) {
        place(note_, margin, y, width - 2 * margin, noteHeight_);
        y += noteHeight_ + gap;
    }
    place(nameLabel_, margin, y + labelOffset, labelWidth_, textHeight_);
    place(name_, editX, y, std::max(20, width - editX - margin), editHeight_);
    y += editHeight_ + gap;
    place(descriptionLabel_, margin, y + labelOffset, labelWidth_, textHeight_);
    place(description_, editX, y, std::max(20, width - editX - margin), editHeight_);
    y += editHeight_ + gap;
    place(visible_, margin, y, width - 2 * margin, checkHeight);
    y += checkHeight + 2 * gap;

    // Gruppe "File name pattern": innen um `margin` eingerueckt.
    const int groupTop = y;
    const int inner = 2 * margin;
    const int innerEditX = inner + labelWidth_ + labelGap;
    const int innerRight = width - inner;
    y += textHeight_ + gap;
    place(enabled_, inner, y, innerRight - inner, checkHeight);
    y += checkHeight + gap;
    const int globWidth = TextWidth(hwnd_, uiFont_, LoadStr(IDS_CS_GLOB)) + MulDiv(24, dpi, 96);
    const int regexWidth = TextWidth(hwnd_, uiFont_, LoadStr(IDS_CS_REGEX)) + MulDiv(24, dpi, 96);
    place(glob_, innerEditX, y, globWidth, checkHeight);
    place(regex_, innerEditX + globWidth + gap, y, regexWidth, checkHeight);
    y += checkHeight + gap;
    place(patternLabel_, inner, y + labelOffset, labelWidth_, textHeight_);
    place(pattern_, innerEditX, y, std::max(20, innerRight - innerEditX), editHeight_);
    y += editHeight_ + MulDiv(2, dpi, 96);
    place(status_, innerEditX, y, std::max(20, innerRight - innerEditX), statusHeight_);
    y += statusHeight_ + gap;
    place(testLabel_, inner, y + labelOffset, labelWidth_, textHeight_);
    place(test_, innerEditX, y, std::max(20, innerRight - innerEditX), editHeight_);
    y += editHeight_ + MulDiv(2, dpi, 96);
    place(result_, innerEditX, y, std::max(20, innerRight - innerEditX), statusHeight_);
    y += statusHeight_ + margin;
    place(group_, margin, groupTop, width - 2 * margin, y - groupTop);
    if (apply) {
        // Ohne WS_CLIPCHILDREN (siehe Create()) blieben sonst Reste der
        // Beschriftungen an ihrer alten Position stehen.
        RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    return y + margin;
}

void ConfigSetGeneralEditor::Load(const ConfigSet& set) {
    updating_ = true;
    const bool layoutChanged = isDefault_ != set.IsDefault();
    isDefault_ = set.IsDefault();
    SetWindowTextW(name_, set.name.c_str());
    SetWindowTextW(description_, set.description.c_str());
    CheckDlgButton(hwnd_, kIdVisible, set.visible || isDefault_ ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdEnabled, set.patternEnabled && !isDefault_ ? BST_CHECKED : BST_UNCHECKED);
    CheckRadioButton(hwnd_, kIdGlob, kIdRegex, set.patternMode == PatternMode::Regex ? kIdRegex : kIdGlob);
    SetWindowTextW(pattern_, set.pattern.c_str());
    updating_ = false;
    ShowWindow(note_, isDefault_ ? SW_SHOWNA : SW_HIDE);
    if (layoutChanged) {
        RECT rect{};
        GetClientRect(hwnd_, &rect);
        Arrange(rect.right, true);
    }
    UpdateStates();
}

void ConfigSetGeneralEditor::Store(ConfigSet& set) const {
    std::wstring name = Text(name_);
    const std::size_t first = name.find_first_not_of(L" \t");
    const std::size_t last = name.find_last_not_of(L" \t");
    name = first == std::wstring::npos ? std::wstring() : name.substr(first, last - first + 1);
    if (!set.IsDefault()) {
        set.name = name;
        set.visible = IsDlgButtonChecked(hwnd_, kIdVisible) == BST_CHECKED;
        set.patternEnabled = IsDlgButtonChecked(hwnd_, kIdEnabled) == BST_CHECKED;
        set.patternMode = Mode();
        set.pattern = Text(pattern_);
    }
    set.description = Text(description_);
}

void ConfigSetGeneralEditor::FocusName() { SetFocus(isDefault_ ? description_ : name_); }

PatternMode ConfigSetGeneralEditor::Mode() const {
    return IsDlgButtonChecked(hwnd_, kIdRegex) == BST_CHECKED ? PatternMode::Regex : PatternMode::Glob;
}

std::wstring ConfigSetGeneralEditor::Text(HWND edit) const {
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
    GetWindowTextW(edit, text.data(), static_cast<int>(text.size()));
    text.resize(wcslen(text.c_str()));
    return text;
}

void ConfigSetGeneralEditor::UpdateStates() {
    // [default]: Name, Checkbox und Muster gesperrt; das Testfeld zeigt
    // trotzdem, welcher Satz gewaehlt wuerde.
    const bool editable = !isDefault_;
    for (HWND control : {name_, visible_, enabled_, glob_, regex_, pattern_}) {
        EnableWindow(control, editable ? TRUE : FALSE);
    }
    UpdateStatus();
    RefreshTest();
}

void ConfigSetGeneralEditor::UpdateStatus() {
    const std::wstring pattern = Text(pattern_);
    std::wstring text;
    bool error = false;
    if (isDefault_) {
        text.clear();
    } else if (pattern.empty()) {
        text = LoadStr(IDS_CS_PATTERN_EMPTY);
    } else if (const std::optional<PathPatternProblem> problem = ValidatePathPattern(Mode(), pattern)) {
        error = true;
        text = DescribePathPatternProblem(*problem);
    } else {
        text = LoadStr(Mode() == PatternMode::Regex ? IDS_CS_REGEX_HELP : IDS_CS_GLOB_HELP);
    }
    statusError_ = error;
    SetWindowTextW(status_, text.c_str());
    InvalidateRect(status_, nullptr, TRUE);
}

void ConfigSetGeneralEditor::RefreshTest() {
    const std::wstring path = Text(test_);
    std::wstring text;
    bool match = false;
    if (path.empty()) {
        text = LoadStr(IDS_CS_TEST_EMPTY);
    } else {
        const Choice choice = callbacks_.choose ? callbacks_.choose(path) : Choice{};
        const bool matches = !isDefault_ && PathPatternMatches(Mode(), Text(pattern_), path);
        wchar_t buffer[1024]{};
        if (choice.thisSet) {
            match = true;
            text = LoadStr(IDS_CS_TEST_CHOSEN);
        } else if (matches && IsDlgButtonChecked(hwnd_, kIdEnabled) != BST_CHECKED) {
            swprintf_s(buffer, LoadStr(IDS_CS_TEST_DISABLED).c_str(), choice.name.c_str());
            text = buffer;
        } else if (matches) {
            swprintf_s(buffer, LoadStr(IDS_CS_TEST_OTHER).c_str(), choice.name.c_str());
            text = buffer;
        } else {
            swprintf_s(buffer, LoadStr(IDS_CS_TEST_NO_MATCH).c_str(), choice.name.c_str());
            text = buffer;
        }
    }
    resultMatch_ = match;
    SetWindowTextW(result_, text.c_str());
    InvalidateRect(result_, nullptr, TRUE);
}

void ConfigSetGeneralEditor::OnCommand(int id, int code) {
    if (updating_) {
        return;
    }
    switch (id) {
        case kIdName:
        case kIdDescription:
        case kIdPattern:
            if (code != EN_CHANGE) {
                return;
            }
            if (id == kIdPattern) {
                UpdateStatus();
            }
            break;
        case kIdTest:
            if (code == EN_CHANGE) {
                RefreshTest();
            }
            return;
        case kIdVisible:
        case kIdEnabled:
        case kIdGlob:
        case kIdRegex:
            if (code != BN_CLICKED) {
                return;
            }
            UpdateStatus();
            break;
        default:
            return;
    }
    // Erst melden (der Dialog uebernimmt die Eingaben in den Satz), dann das
    // Testergebnis mit dem neuen Stand.
    if (callbacks_.changed) {
        callbacks_.changed();
    }
    RefreshTest();
}

LRESULT CALLBACK ConfigSetGeneralEditor::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<ConfigSetGeneralEditor*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<ConfigSetGeneralEditor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT ConfigSetGeneralEditor::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            OnCommand(LOWORD(wParam), HIWORD(wParam));
            return 0;
        case WM_CTLCOLORSTATIC: {
            // Statuszeile grau bzw. bei einem Fehler rot; das Testergebnis
            // gruen, wenn dieser Satz gewaehlt wuerde.
            HDC dc = reinterpret_cast<HDC>(wParam);
            const auto control = reinterpret_cast<HWND>(lParam);
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            if (control == status_) {
                SetTextColor(dc, statusError_ ? kErrorColor : GetSysColor(COLOR_GRAYTEXT));
            } else if (control == result_) {
                SetTextColor(dc, resultMatch_ ? kMatchColor : GetSysColor(COLOR_GRAYTEXT));
            }
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
