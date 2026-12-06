#include "SearchInput.h"

#include <algorithm>
#include <cstdlib>

#include "GlyphDrawing.h"
#include "Strings.h"
#include "AppSettings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailSearchInput";

enum : int {
    kCmdEditGroup = 3201,
    kCmdDropDown,
    kCmdRegex,
    kCmdText,
    kCmdIgnoreCase,
    kCmdWholeWord,
    kCmdInvert,
    kIdEdit = 3301,
};

// Indizes in der Image-Liste.
enum : int {
    kImgEditGroup,
    kImgFavoriteMark,  // reiner Stern: Markierung "ist Favorit".
    kImgRegex,
    kImgText,
    kImgIgnoreCase,
    kImgWholeWord,
    kImgInvert,
    kImgDropDown,
    kImgGroup,  // "{" + Liste: Gruppe mit mehreren Eintraegen.
    kImgScopedGroup,  // [20] "{" + Zahnrad: Scoped group.
};

// Abstand zwischen Regex|Textsearch und den uebrigen Optionen (Pixel bei
// 96 dpi).
constexpr int kOptionsGapPx = 8;
// Abstand zwischen Eingabezeile/Buttons und den Optionen.
constexpr int kInputGapPx = 8;

// 3x ESC innerhalb dieser Zeit stellt den Zustand zu Sitzungsbeginn wieder
// her ([12] Rueckfrage 8).

enum : UINT {
    kMenuUndo = 1,
    kMenuCut,
    kMenuCopy,
    kMenuPaste,
    kMenuDelete,
    kMenuSelectAll,
};

constexpr UINT_PTR kFlashTimerId = 1;
constexpr UINT kFlashTimerMs = 120;
constexpr COLORREF kFlashColor = RGB(255, 190, 190);

struct IntSize {
    int cx = 0;
    int cy = 0;
};

IntSize ToolbarSize(HWND toolbar) {
    SIZE size{};
    SendMessageW(toolbar, TB_GETMAXSIZE, 0, reinterpret_cast<LPARAM>(&size));
    return IntSize{static_cast<int>(size.cx), static_cast<int>(size.cy)};
}

}  // namespace

SearchInput::~SearchInput() {
    if (starIcon_) {
        DestroyIcon(starIcon_);
    }
    for (HICON icon : referenceIcons_) {
        if (icon) {
            DestroyIcon(icon);
        }
    }
    for (HICON icon : groupIcons_) {
        if (icon) {
            DestroyIcon(icon);
        }
    }
    if (images_) {
        ImageList_Destroy(images_);
    }
    if (disabledImages_) {
        ImageList_Destroy(disabledImages_);
    }
}

bool SearchInput::Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont, const Config& config) {
    instance_ = instance;
    uiFont_ = uiFont;
    inputFont_ = inputFont;
    config_ = config;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &SearchInput::StaticWndProc;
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
    CreateImages();

    texts_ = {L"", L"", LoadStr(IDS_FP_REGEX), LoadStr(IDS_FP_TEXT), LoadStr(IDS_FP_IGNORE_CASE),
              LoadStr(IDS_FP_WHOLE_WORD), LoadStr(IDS_FP_INVERT)};
    // Nur Symbole - der Text erscheint als Tooltip (Rueckmeldung zur Pruefung
    // der Phase 9).
    auto button = [](int image, int command, BYTE style, const std::wstring& text) {
        TBBUTTON b{};
        b.iBitmap = image;
        b.idCommand = command;
        b.fsState = TBSTATE_ENABLED;
        b.fsStyle = static_cast<BYTE>(style | BTNS_AUTOSIZE);
        b.iString = reinterpret_cast<INT_PTR>(text.c_str());
        return b;
    };
    // Die Beschriftung vor der Eingabezeile: ihr Mnemonic setzt den Fokus
    // auf das naechste Steuerelement mit WS_TABSTOP.
    if (config_.labelId) {
        label_ = CreateWindowExW(0, WC_STATICW, LoadStr(config_.labelId).c_str(),
                                 WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS, 0, 0, 0, 0, hwnd_, nullptr,
                                 instance_, nullptr);
        SendMessageW(label_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    }
    // WS_CLIPCHILDREN: das Edit-Control zeichnet nicht ueber den Stern.
    edit_ = CreateWindowExW(WS_EX_CLIENTEDGE, WC_EDITW, L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN | ES_AUTOHSCROLL, 0, 0, 0, 0,
                            hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdEdit)), instance_, nullptr);
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(inputFont_), FALSE);
    SetWindowSubclass(edit_, &SearchInput::EditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    // Gelber Stern fuer einen aus der Liste gewaehlten Favoriten ([12]).
    starIcon_ = ImageList_GetIcon(images_, kImgFavoriteMark, ILD_TRANSPARENT);
    star_ = CreateWindowExW(0, WC_STATICW, nullptr, WS_CHILD | SS_ICON | SS_CENTERIMAGE, 1, 0, iconSize_, iconSize_,
                            edit_, nullptr, instance_, nullptr);
    SendMessageW(star_, STM_SETICON, reinterpret_cast<WPARAM>(starIcon_), 0);
    groupIcons_[0] = ImageList_GetIcon(images_, kImgGroup, ILD_TRANSPARENT);
    groupIcons_[1] = ImageList_GetIcon(images_, kImgScopedGroup, ILD_TRANSPARENT);
    groupMark_ = CreateWindowExW(0, WC_STATICW, nullptr, WS_CHILD | SS_ICON | SS_CENTERIMAGE, 1, 0, iconSize_,
                                 iconSize_, edit_, nullptr, instance_, nullptr);
    std::vector<TBBUTTON> inputButtons;
    if (config_.groupEditButton) {
        inputButtons.push_back(button(kImgEditGroup, kCmdEditGroup, 0, texts_[0]));
    }
    inputButtons.push_back(button(kImgDropDown, kCmdDropDown, 0, texts_[1]));
    inputButtons_ = CreateToolbar(inputButtons);
    // Regex|Textsearch in einer eigenen Toolbar - so entsteht der Abstand zu
    // den uebrigen Optionen ohne Trennlinie (ein Trenner zeichnet in einer
    // flachen Toolbar eine).
    modeBar_ = CreateToolbar({button(kImgRegex, kCmdRegex, BTNS_CHECKGROUP, texts_[2]),
                              button(kImgText, kCmdText, BTNS_CHECKGROUP, texts_[3])});
    optionsBar_ = CreateToolbar({button(kImgIgnoreCase, kCmdIgnoreCase, BTNS_CHECK, texts_[4]),
                                 button(kImgWholeWord, kCmdWholeWord, BTNS_CHECK, texts_[5]),
                                 button(kImgInvert, kCmdInvert, BTNS_CHECK, texts_[6])});
    SendMessageW(optionsBar_, TB_SETDISABLEDIMAGELIST, 0, reinterpret_cast<LPARAM>(disabledImages_));
    SendMessageW(modeBar_, TB_SETDISABLEDIMAGELIST, 0, reinterpret_cast<LPARAM>(disabledImages_));
    // [12]: Standard "Regex", die uebrigen Optionen aus.
    SendMessageW(modeBar_, TB_CHECKBUTTON, kCmdRegex, MAKELPARAM(TRUE, 0));
    UpdateOptionStates();

    // Tooltip der Eingabezeile.
    tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance_,
                               nullptr);
    SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, GetSystemMetrics(SM_CXSCREEN) / 2);
    TOOLINFOW editTool{};
    editTool.cbSize = sizeof(editTool);
    editTool.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
    editTool.hwnd = hwnd_;
    editTool.uId = reinterpret_cast<UINT_PTR>(edit_);
    editTool.lpszText = LPSTR_TEXTCALLBACKW;
    SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&editTool));

    // Hoehe: Buttons bzw. Eingabezeile plus etwas Rand.
    const DWORD buttonSize = static_cast<DWORD>(SendMessageW(optionsBar_, TB_GETBUTTONSIZE, 0, 0));
    const int buttonHeight = HIWORD(buttonSize);
    TEXTMETRICW metrics{};
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, inputFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    const int editHeight = metrics.tmHeight + 2 * GetSystemMetrics(SM_CYEDGE) + 4;
    rowHeight_ = std::max(buttonHeight, editHeight) + 4;

    // Ausklappliste der Eingabezeile.
    dropDown_ = std::make_unique<FilterDropDown>();
    FilterDropDown::Glyphs glyphs;
    glyphs.regex = kImgRegex;
    glyphs.text = kImgText;
    glyphs.group = kImgGroup;
    glyphs.scopedGroup = kImgScopedGroup;
    glyphs.ignoreCase = kImgIgnoreCase;
    glyphs.wholeWord = kImgWholeWord;
    glyphs.invert = kImgInvert;
    glyphs.favorite = kImgFavoriteMark;
    FilterDropDown::Callbacks callbacks;
    callbacks.select = [this](const FilterGroup& group, bool favorite) {
        CloseList();
        SelectGroup(group, favorite);
        SetFocus(edit_);
    };
    dropDown_->Create(instance_, GetAncestor(hwnd_, GA_ROOT), inputFont_, images_, iconSize_, glyphs, callbacks);
    return true;
}

void SearchInput::CreateImages() {
    // Symbolgroesse nach System-DPI wie in der Symbolleiste (16/20/24/32).
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    iconSize_ = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
    images_ = BuildImageList(RGB(30, 30, 30));
    disabledImages_ = BuildImageList(GetSysColor(COLOR_GRAYTEXT));
}

HIMAGELIST SearchInput::BuildImageList(COLORREF glyph) const {
    HIMAGELIST images = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 10, 0);
    for (int id : {IDI_TB_EDIT_GROUP, IDI_TB_FAVORITE_MARK}) {
        HICON icon = static_cast<HICON>(
            LoadImageW(instance_, MAKEINTRESOURCEW(id), IMAGE_ICON, iconSize_, iconSize_, LR_DEFAULTCOLOR));
        ImageList_AddIcon(images, icon);
        DestroyIcon(icon);
    }
    auto add = [images](HBITMAP bitmap) {
        ImageList_Add(images, bitmap, nullptr);
        DeleteObject(bitmap);
    };
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L".*"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"Aaa"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"Ab"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphWholeWord(dc, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"!"); }));
    // Das Dreieck ist schwarz (ausgegraut: wie die Glyphen).
    const COLORREF triangle = glyph == RGB(30, 30, 30) ? RGB(0, 0, 0) : glyph;
    add(RenderGlyph(iconSize_, triangle, [](HDC dc, int size) { DrawGlyphTriangle(dc, size, false, size / 3); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"{\x2261"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"{\x2699"); }));
    return images;
}

HWND SearchInput::CreateToolbar(const std::vector<TBBUTTON>& buttons) {
    HWND toolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr,
                                   WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TBSTYLE_FLAT | TBSTYLE_LIST |
                                       TBSTYLE_TOOLTIPS | CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
                                   0, 0, 0, 0, hwnd_, nullptr, instance_, nullptr);
    SendMessageW(toolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    // MIXEDBUTTONS: Text nur bei BTNS_SHOWTEXT sichtbar, sonst als Tooltip.
    SendMessageW(toolbar, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_DOUBLEBUFFER);
    SendMessageW(toolbar, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    SendMessageW(toolbar, TB_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(images_));
    SendMessageW(toolbar, TB_ADDBUTTONS, buttons.size(), reinterpret_cast<LPARAM>(buttons.data()));
    return toolbar;
}

HWND SearchInput::OptionBar(int command) const {
    return command == kCmdRegex || command == kCmdText ? modeBar_ : optionsBar_;
}

int SearchInput::OptionsWidth() const {
    return ToolbarSize(modeBar_).cx + MulDiv(kOptionsGapPx, iconSize_, 16) + ToolbarSize(optionsBar_).cx;
}

int SearchInput::InputButtonsWidth() const { return ToolbarSize(inputButtons_).cx; }

void SearchInput::SetBounds(int x, int y, int width, bool optionsAbove) {
    width_ = width;
    optionsAbove_ = optionsAbove;
    SetWindowPos(hwnd_, nullptr, x, y, width, Height(optionsAbove), SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();
}

void SearchInput::Layout() {
    const int width = width_;
    const IntSize inputButtonsSize = ToolbarSize(inputButtons_);
    const IntSize optionsSize = ToolbarSize(optionsBar_);
    const IntSize modeSize = ToolbarSize(modeBar_);
    const int optionsGap = MulDiv(kOptionsGapPx, iconSize_, 16);
    // Optionen: rechtsbuendig in der ersten Zeile (darueber) bzw. rechts in
    // der Zeile der Eingabe.
    const int optionsTop = 0;
    const int inputTop = optionsAbove_ ? rowHeight_ : 0;
    const int optionsX = std::max(0, width - optionsSize.cx);
    SetWindowPos(optionsBar_, nullptr, optionsX, optionsTop + (rowHeight_ - optionsSize.cy) / 2, optionsSize.cx,
                 optionsSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    const int modeX = std::max(0, optionsX - optionsGap - modeSize.cx);
    SetWindowPos(modeBar_, nullptr, modeX, optionsTop + (rowHeight_ - modeSize.cy) / 2, modeSize.cx, modeSize.cy,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    const int inputRight = optionsAbove_ ? width : modeX - MulDiv(kInputGapPx, iconSize_, 16);
    const int inputButtonsX = std::max(0, inputRight - inputButtonsSize.cx);
    SetWindowPos(inputButtons_, nullptr, inputButtonsX, inputTop + (rowHeight_ - inputButtonsSize.cy) / 2,
                 inputButtonsSize.cx, inputButtonsSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(edit_, nullptr, 0, inputTop + 2, std::max(20, inputButtonsX - 1), rowHeight_ - 4,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    if (label_) {
        // Links in der Zeile der Optionen (die Optionen haben Vorrang).
        TEXTMETRICW metrics{};
        HDC dc = GetDC(hwnd_);
        HGDIOBJ old = SelectObject(dc, uiFont_);
        GetTextMetricsW(dc, &metrics);
        SelectObject(dc, old);
        ReleaseDC(hwnd_, dc);
        const int labelHeight = static_cast<int>(metrics.tmHeight);
        const int labelWidth = std::max(0, modeX - MulDiv(kInputGapPx, iconSize_, 16));
        SetWindowPos(label_, nullptr, 0, optionsTop + (rowHeight_ - labelHeight) / 2, labelWidth, labelHeight,
                     SWP_NOZORDER | SWP_NOACTIVATE | (optionsAbove_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }
    UpdateStar();
}

FilterEntry SearchInput::Entry() const {
    FilterEntry entry;
    const int length = GetWindowTextLengthW(edit_);
    entry.text.resize(static_cast<std::size_t>(length) + 1);
    entry.text.resize(static_cast<std::size_t>(GetWindowTextW(edit_, entry.text.data(), length + 1)));
    auto checked = [this](int command) {
        return SendMessageW(OptionBar(command), TB_ISBUTTONCHECKED, command, 0) != 0;
    };
    entry.mode = checked(kCmdText) ? SearchMode::PlainText : SearchMode::Regex;
    entry.caseInsensitive = checked(kCmdIgnoreCase);
    entry.wholeWord = checked(kCmdWholeWord);
    entry.invert = checked(kCmdInvert) && !invertLocked_;
    return entry;
}

void SearchInput::SetInvertLocked(bool locked) {
    if (locked == invertLocked_) {
        return;
    }
    invertLocked_ = locked;
    if (locked) {
        SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdInvert, MAKELPARAM(FALSE, 0));
    }
    const bool groupShown = selectedGroup_ && selectedGroup_->IsMulti();
    SendMessageW(optionsBar_, TB_ENABLEBUTTON, kCmdInvert, MAKELPARAM(!locked && !groupShown, 0));
}

void SearchInput::SetEntry(const FilterEntry& entry) {
    updating_ = true;
    SetWindowTextW(edit_, entry.text.c_str());
    SendMessageW(modeBar_, TB_CHECKBUTTON, kCmdRegex, MAKELPARAM(entry.mode == SearchMode::Regex, 0));
    SendMessageW(modeBar_, TB_CHECKBUTTON, kCmdText, MAKELPARAM(entry.mode == SearchMode::PlainText, 0));
    SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdIgnoreCase, MAKELPARAM(entry.caseInsensitive, 0));
    SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdWholeWord, MAKELPARAM(entry.wholeWord, 0));
    SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdInvert, MAKELPARAM(entry.invert && !invertLocked_, 0));
    wholeWordKept_ = false;
    UpdateOptionStates();
    updating_ = false;
}

void SearchInput::UpdateOptionStates() {
    // "Whole word" nur bei Textsuche ([12]).
    const bool text = SendMessageW(modeBar_, TB_ISBUTTONCHECKED, kCmdText, 0) != 0;
    // Ein deaktivierter, aber angehakter Toolbar-Button wird nicht grau
    // gezeichnet - bei Regex deshalb den Haken abnehmen und merken, zurueck
    // bei der Textsuche wiederherstellen (wirksam ist er ohnehin nur dort).
    const bool checked = SendMessageW(optionsBar_, TB_ISBUTTONCHECKED, kCmdWholeWord, 0) != 0;
    if (!text && checked) {
        wholeWordKept_ = true;
        SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdWholeWord, MAKELPARAM(FALSE, 0));
    } else if (text && wholeWordKept_) {
        wholeWordKept_ = false;
        SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdWholeWord, MAKELPARAM(TRUE, 0));
    }
    SendMessageW(optionsBar_, TB_ENABLEBUTTON, kCmdWholeWord, MAKELPARAM(text, 0));
    if (invertLocked_) {
        SendMessageW(optionsBar_, TB_ENABLEBUTTON, kCmdInvert, MAKELPARAM(FALSE, 0));
    }
}

void SearchInput::ToggleOption(Option option) {
    switch (option) {
        case Option::Regex:
        case Option::Text:
            if (!SendMessageW(modeBar_, TB_ISBUTTONENABLED, kCmdRegex, 0)) {
                MessageBeep(MB_OK);
                return;
            }
            SendMessageW(modeBar_, TB_CHECKBUTTON, option == Option::Regex ? kCmdRegex : kCmdText,
                         MAKELPARAM(TRUE, 0));
            SendMessageW(modeBar_, TB_CHECKBUTTON, option == Option::Regex ? kCmdText : kCmdRegex,
                         MAKELPARAM(FALSE, 0));
            break;
        case Option::IgnoreCase:
        case Option::WholeWord:
        case Option::Invert: {
            const int command = option == Option::IgnoreCase ? kCmdIgnoreCase
                                : option == Option::WholeWord ? kCmdWholeWord
                                                              : kCmdInvert;
            if (!SendMessageW(OptionBar(command), TB_ISBUTTONENABLED, command, 0)) {
                MessageBeep(MB_OK);
                return;
            }
            const bool checked = SendMessageW(OptionBar(command), TB_ISBUTTONCHECKED, command, 0) != 0;
            SendMessageW(OptionBar(command), TB_CHECKBUTTON, command, MAKELPARAM(!checked, 0));
            break;
        }
    }
    UpdateOptionStates();
    OnOptionsChanged();
}

void SearchInput::Focus() {
    SetFocus(edit_);
    SendMessageW(edit_, EM_SETSEL, 0, -1);
}

void SearchInput::Flash() {
    flashCount_ = 6;  // 3x an und aus.
    SetTimer(hwnd_, kFlashTimerId, kFlashTimerMs, nullptr);
    InvalidateRect(edit_, nullptr, TRUE);
}

void SearchInput::Fire(Event event) {
    if (!updating_ && callback_) {
        callback_(event);
    }
}

std::wstring SearchInput::TooltipFor(int command) const {
    switch (command) {
        case kCmdEditGroup: return LoadStr(IDS_FP_EDIT_GROUP_TIP);
        case kCmdDropDown: return config_.listTipId ? LoadStr(config_.listTipId) : std::wstring{};
        case kCmdRegex: return LoadStr(IDS_FP_REGEX_TIP);
        case kCmdText: return LoadStr(IDS_FP_TEXT_TIP);
        case kCmdIgnoreCase: return LoadStr(IDS_FP_IGNORE_CASE_TIP);
        case kCmdWholeWord: return LoadStr(IDS_FP_WHOLE_WORD_TIP);
        case kCmdInvert: return LoadStr(IDS_FP_INVERT_TIP);
        default: return {};
    }
}

void SearchInput::OnCommand(int id, int code) {
    if (updating_) {
        return;
    }
    switch (id) {
        case kCmdEditGroup: Fire(Event::EditGroup); return;
        case kCmdDropDown: ToggleList(); return;
        case kCmdRegex:
        case kCmdText:
        case kCmdIgnoreCase:
        case kCmdWholeWord:
        case kCmdInvert:
            UpdateOptionStates();
            OnOptionsChanged();
            return;
        case kIdEdit:
            if (code == EN_CHANGE) {
                OnEditChanged();
            } else if (code == EN_KILLFOCUS) {
                CloseList();
                escCount_ = 0;
            } else if (code == EN_SETFOCUS) {
                // Beginn einer Editiersitzung (Rueckfrage 8).
                currentState_ = CaptureState();
                undo_.Begin(currentState_);
                lastChangeWasTyping_ = false;
            }
            return;
        default:
            return;
    }
}

LRESULT CALLBACK SearchInput::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<SearchInput*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<SearchInput*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT SearchInput::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            OnCommand(LOWORD(wParam), HIWORD(wParam));
            return 0;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->code == TBN_GETINFOTIPW) {
                auto* info = reinterpret_cast<NMTBGETINFOTIPW*>(lParam);
                const std::wstring tip = TooltipFor(info->iItem);
                wcsncpy_s(info->pszText, static_cast<std::size_t>(info->cchTextMax), tip.c_str(), _TRUNCATE);
                return 0;
            }
            if (header->code == TTN_GETDISPINFOW && header->hwndFrom == tooltip_) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                static std::wstring text;  // muss bis zur Anzeige bestehen.
                text = config_.inputTipId ? LoadStr(config_.inputTipId) : std::wstring{};
                info->lpszText = text.data();
                return 0;
            }
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC:  // "Nur lesen" (Gruppe mit mehreren Eintraegen).
            if (reinterpret_cast<HWND>(lParam) == edit_ && flashCount_ > 0 && flashCount_ % 2 == 0) {
                static HBRUSH flashBrush = CreateSolidBrush(kFlashColor);
                SetBkColor(reinterpret_cast<HDC>(wParam), kFlashColor);
                return reinterpret_cast<LRESULT>(flashBrush);
            }
            if (reinterpret_cast<HWND>(lParam) == edit_ && referenceMark_ != 0) {
                // Phase 14: Hintergrund wie die Zeile der Liste.
                HBRUSH tint = ReferenceTintBrush(referenceMark_ != 1);
                SetBkColor(reinterpret_cast<HDC>(wParam), referenceMark_ == 1 ? ReferenceTint() : ReferencedTint());
                if (msg == WM_CTLCOLORSTATIC) {
                    SetTextColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_GRAYTEXT));
                }
                return reinterpret_cast<LRESULT>(tint);
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_TIMER:
            if (wParam == kFlashTimerId) {
                if (--flashCount_ <= 0) {
                    flashCount_ = 0;
                    KillTimer(hwnd_, kFlashTimerId);
                }
                InvalidateRect(edit_, nullptr, TRUE);
            }
            return 0;
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

// ---------------------------------------------------------------------------
// Eingabeverhalten ([12] Phase 9, "Eingabeverhalten")
// ---------------------------------------------------------------------------

EditState SearchInput::CaptureState() const {
    EditState state;
    state.options = Entry();
    state.text = state.options.text;
    state.options.text.clear();
    DWORD start = 0;
    DWORD end = 0;
    SendMessageW(edit_, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    state.selectionStart = start;
    state.selectionEnd = end;
    return state;
}

void SearchInput::RestoreState(const EditState& state) {
    FilterEntry entry = state.options;
    entry.text = state.text;
    selectedGroup_.reset();
    selectedFavorite_ = false;
    completion_.reset();
    SendMessageW(edit_, EM_SETREADONLY, FALSE, 0);
    EnableOptions(true);
    SetEntry(entry);
    SendMessageW(edit_, EM_SETSEL, state.selectionStart, state.selectionEnd);
    UpdateStar();
    currentState_ = CaptureState();
    Fire(Event::Changed);
}

FilterGroup SearchInput::CurrentGroup() const {
    if (selectedGroup_) {
        return *selectedGroup_;
    }
    FilterGroup group;
    group.entries.push_back(Entry());
    return group;
}

void SearchInput::BeginSession() {
    currentState_ = CaptureState();
    undo_.Begin(currentState_);
    lastChangeWasTyping_ = false;
    RefreshList();
}

void SearchInput::LoadGroup(const FilterGroup& group) {
    if (group.entries.empty()) {
        return;
    }
    CloseList();
    completion_.reset();
    if (group.IsMulti()) {
        // Der erste Ausdruck (Rueckfrage zu Phase 11) - nicht der Name.
        SetEntry(group.entries.front());
        SendMessageW(edit_, EM_SETREADONLY, TRUE, 0);
        EnableOptions(false);
        selectedGroup_ = group;
    } else {
        selectedGroup_.reset();
        SendMessageW(edit_, EM_SETREADONLY, FALSE, 0);
        EnableOptions(true);
        SetEntry(group.entries.front());
    }
    selectedFavorite_ = false;
    UpdateStar();
    BeginSession();
}

void SearchInput::SelectGroup(const FilterGroup& group, bool favorite) {
    if (group.entries.empty()) {
        return;
    }
    undo_.Push(currentState_);
    lastChangeWasTyping_ = false;
    completion_.reset();
    // Die Optionen folgen dem gewaehlten Eintrag ([12]). Eine Gruppe mit
    // mehreren Eintraegen ist nicht direkt editierbar: grau, "Nur lesen".
    FilterEntry shown = group.entries.front();
    shown.text = group.AddressText();
    SetEntry(shown);
    const bool multi = group.IsMulti();
    SendMessageW(edit_, EM_SETREADONLY, multi, 0);
    EnableOptions(!multi);
    selectedGroup_ = group;
    selectedFavorite_ = favorite;
    UpdateStar();
    SendMessageW(edit_, EM_SETSEL, shown.text.size(), shown.text.size());
    currentState_ = CaptureState();
    Fire(Event::Changed);
}

void SearchInput::LeaveReadOnly() {
    // ESC: der Text gilt jetzt als Suchtext/-ausdruck, nicht mehr als
    // Auswahl der Gruppe ([12]).
    selectedGroup_.reset();
    selectedFavorite_ = false;
    SendMessageW(edit_, EM_SETREADONLY, FALSE, 0);
    EnableOptions(true);
    UpdateStar();
    currentState_ = CaptureState();
    Fire(Event::Changed);
}

void SearchInput::EnableOptions(bool enabled) {
    for (int command : {kCmdRegex, kCmdText, kCmdIgnoreCase, kCmdInvert}) {
        SendMessageW(OptionBar(command), TB_ENABLEBUTTON, command, MAKELPARAM(enabled, 0));
    }
    if (enabled) {
        UpdateOptionStates();
    } else {
        SendMessageW(OptionBar(kCmdWholeWord), TB_ENABLEBUTTON, kCmdWholeWord, MAKELPARAM(FALSE, 0));
    }
}

void SearchInput::OnEditChanged() {
    if (updating_) {
        return;  // SetEntry()/RestoreState() - die Aufrufer fuehren nach.
    }
    // Rueckgaengig: vor jeder Aenderung den bisherigen Stand ablegen;
    // fortlaufendes Tippen zaehlt als ein Schritt.
    if (!(typingKey_ && lastChangeWasTyping_)) {
        undo_.Push(currentState_);
    }
    lastChangeWasTyping_ = typingKey_;
    // Eine Aenderung von Hand loest die Auswahl aus der Liste.
    const bool marked = MarkedGroup() != nullptr;
    if (selectedGroup_) {
        selectedGroup_.reset();
        selectedFavorite_ = false;
        UpdateStar();
    }
    completion_.reset();
    if (marked) {
        UpdateStar();  // [20] Nachtrag: das Gruppensymbol der Vervollstaendigung.
    }
    const std::wstring text = Entry().text;
    if (dropDown_ && dropDown_->IsVisible() && listFiltering_) {
        // Liste mit leerer Eingabe geoeffnet: Eingaben filtern sie; nach ESC
        // erst mit der naechsten Eingabe wieder ([12]).
        listFilterSuspended_ = false;
        dropDown_->SetFilter(text);
    }
    currentState_ = CaptureState();
    Fire(Event::Changed);
}

void SearchInput::OnOptionsChanged() {
    if (updating_) {
        return;
    }
    undo_.Push(currentState_);
    lastChangeWasTyping_ = false;
    // Andere Optionen als der gewaehlte Favorit - kein Favorit mehr.
    if (selectedGroup_ && !selectedGroup_->IsMulti()) {
        FilterEntry entry = Entry();
        if (!entry.SameAs(selectedGroup_->entries.front())) {
            selectedGroup_.reset();
            selectedFavorite_ = false;
            UpdateStar();
        }
    }
    currentState_ = CaptureState();
    Fire(Event::Changed);
}

void SearchInput::AutoComplete() {
    // Nur beim Tippen am Ende, nicht waehrend die Liste gefiltert wird
    // ([12]: Autovervollstaendigung aus Favoriten und Verlauf).
    if (!library_ || (dropDown_->IsVisible() && listFiltering_)) {
        return;
    }
    const std::wstring typed = Entry().text;
    DWORD start = 0;
    DWORD end = 0;
    SendMessageW(edit_, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    if (start != end || end != typed.size()) {
        return;
    }
    std::optional<Completion> completion =
        avtail::AutoComplete(typed, library_->favorites, library_->history.Entries());
    if (!completion) {
        return;
    }
    // Der ergaenzte Teil steht markiert hinter dem Getippten - weitertippen
    // ersetzt ihn, ENTER uebernimmt den Eintrag.
    updating_ = true;
    SetWindowTextW(edit_, completion->text.c_str());
    SendMessageW(edit_, EM_SETSEL, typed.size(), completion->text.size());
    updating_ = false;
    completion_ = std::move(completion);
    currentState_ = CaptureState();
    UpdateStar();  // [20] Nachtrag: trifft die Vervollstaendigung eine Gruppe?
}

void SearchInput::ToggleList() {
    if (!dropDown_ || !library_) {
        return;
    }
    if (dropDown_->IsVisible()) {
        CloseList();
        return;
    }
    // Leere Eingabe: Eingaben filtern die Liste; sonst keine Filterung ([12]).
    listFiltering_ = Entry().text.empty();
    listFilterSuspended_ = false;
    RECT anchor{};
    RECT buttons{};
    GetWindowRect(edit_, &anchor);
    GetWindowRect(inputButtons_, &buttons);
    anchor.right = std::max(anchor.right, buttons.right);
    dropDown_->Show(anchor, *library_, L"");
    SetFocus(edit_);
}

void SearchInput::RefreshList() {
    if (dropDown_ && dropDown_->IsVisible()) {
        dropDown_->Rebuild();
    }
}

void SearchInput::CloseList() {
    if (dropDown_) {
        dropDown_->Hide();
    }
    listFiltering_ = false;
}

void SearchInput::UpdateStar() {
    // Gelber Stern links in der Eingabezeile fuer einen gewaehlten Favoriten
    // - bzw. das Symbol einer Referenz (Phase 14).
    const bool shown = selectedFavorite_ || referenceMark_ != 0;
    SendMessageW(star_, STM_SETICON,
                 reinterpret_cast<WPARAM>(referenceMark_ != 0 ? referenceIcons_[referenceMark_ - 1] : starIcon_), 0);
    // [20] Nachtrag: dahinter das Symbol der Gruppe - fuer die gewaehlte
    // (gesperrte) Gruppe bzw. die Gruppe, die die Vervollstaendigung trifft.
    const FilterGroup* group = MarkedGroup();
    if (group) {
        SendMessageW(groupMark_, STM_SETICON, reinterpret_cast<WPARAM>(groupIcons_[group->IsScoped() ? 1 : 0]), 0);
    }
    const int slot = iconSize_ + 2;
    const int margin = (shown ? slot : 0) + (group ? slot : 0) + (shown || group ? 2 : 1);
    SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN, MAKELPARAM(margin, 0));
    RECT client{};
    GetClientRect(edit_, &client);
    const int top = std::max(0, static_cast<int>(client.bottom) - iconSize_) / 2;
    SetWindowPos(star_, nullptr, 1, top, iconSize_, iconSize_,
                 SWP_NOZORDER | SWP_NOACTIVATE | (shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    SetWindowPos(groupMark_, nullptr, 1 + (shown ? slot : 0), top, iconSize_, iconSize_,
                 SWP_NOZORDER | SWP_NOACTIVATE | (group ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    InvalidateRect(edit_, nullptr, TRUE);
}

const FilterGroup* SearchInput::MarkedGroup() const {
    if (selectedGroup_ && selectedGroup_->IsMulti()) {
        return &*selectedGroup_;
    }
    return completion_ && completion_->group.IsMulti() ? &completion_->group : nullptr;
}

void SearchInput::SetReferenceMark(int kind) {
    kind = kind == 1 || kind == 2 ? kind : 0;
    if (kind != 0 && !referenceIcons_[kind - 1]) {
        HIMAGELIST list = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 1, 0);
        HBITMAP bitmap = kind == 1 ? RenderGlyphSmooth(iconSize_, ReferenceGlyphColor(), DrawGlyphReference)
                                   : RenderGlyphSmooth(iconSize_, ReferencedGlyphColor(), DrawGlyphReferenced);
        ImageList_Add(list, bitmap, nullptr);
        DeleteObject(bitmap);
        referenceIcons_[kind - 1] = ImageList_GetIcon(list, 0, ILD_TRANSPARENT);
        ImageList_Destroy(list);
    }
    if (kind == referenceMark_) {
        return;
    }
    referenceMark_ = kind;
    UpdateStar();
}

void SearchInput::OnEscape() {
    // Reihenfolge: Listenfilter aufheben, Liste schliessen, "Nur lesen"
    // verlassen - sonst zaehlt ESC fuer 3x ESC (Ausgangszustand).
    if (dropDown_ && dropDown_->IsVisible()) {
        if (listFiltering_ && !listFilterSuspended_ && !Entry().text.empty()) {
            listFilterSuspended_ = true;
            dropDown_->SetFilter(L"");
        } else {
            CloseList();
        }
        escCount_ = 0;
        return;
    }
    if (selectedGroup_ && selectedGroup_->IsMulti()) {
        LeaveReadOnly();
        escCount_ = 0;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (escCount_ > 0 && now - firstEscMs_ <= static_cast<ULONGLONG>(CurrentSettings().tripleEscapeMs)) {
        ++escCount_;
    } else {
        escCount_ = 1;
        firstEscMs_ = now;
    }
    if (escCount_ >= 3) {
        escCount_ = 0;
        RestoreState(undo_.Initial());
        undo_.Begin(currentState_);
    }
}

bool SearchInput::OnEditKeyDown(WPARAM key) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (key != VK_ESCAPE) {
        escCount_ = 0;
    }
    switch (key) {
        case VK_RETURN:
            // In der offenen Liste uebernimmt ENTER den markierten Eintrag;
            // sonst meldet es Submit ([12]) - eine angezeigte
            // Vervollstaendigung wird dabei uebernommen.
            if (dropDown_->IsVisible() && dropDown_->HasHighlight()) {
                dropDown_->SelectHighlighted();
                return true;
            }
            CloseList();
            if (completion_ && Entry().text == completion_->text) {
                const Completion accepted = *completion_;
                SelectGroup(accepted.group, accepted.favorite);
            }
            Fire(Event::Submit);
            return true;
        case VK_ESCAPE:
            OnEscape();
            return true;
        case VK_UP:
        case VK_DOWN:
        case VK_PRIOR:
        case VK_NEXT:
            return dropDown_->HandleNavigationKey(key);
        case VK_SPACE:
            if (ctrl && dropDown_->IsVisible() && library_) {
                // Ctrl+Leertaste: Favoritenbereich der Liste ein-/ausklappen.
                library_->favoritesCollapsed = !library_->favoritesCollapsed;
                dropDown_->Rebuild();
                return true;
            }
            return false;
        case 'Z':
            if (ctrl) {
                if (std::optional<EditState> state = undo_.Undo()) {
                    RestoreState(*state);
                } else {
                    MessageBeep(MB_OK);
                }
                return true;
            }
            return false;
        case 'A':
            if (ctrl) {
                SendMessageW(edit_, EM_SETSEL, 0, -1);
                return true;
            }
            return false;
        case VK_LEFT:
        case VK_RIGHT:
        case VK_HOME:
        case VK_END:
        case VK_DELETE:
            lastChangeWasTyping_ = false;  // Navigation/Loeschen beendet den Tipp-Schritt.
            return false;
        default:
            return false;
    }
}

void SearchInput::ShowEditContextMenu(POINT screen) {
    DWORD start = 0;
    DWORD end = 0;
    SendMessageW(edit_, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    const bool hasSelection = start != end;
    const bool readOnly = (GetWindowLongW(edit_, GWL_STYLE) & ES_READONLY) != 0;
    const bool canPaste = IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE;
    HMENU menu = CreatePopupMenu();
    auto add = [menu](UINT id, UINT text, bool enabled) {
        AppendMenuW(menu, MF_STRING | (enabled ? 0 : MF_GRAYED), id, LoadStr(text).c_str());
    };
    add(kMenuUndo, IDS_FP_MENU_UNDO, undo_.Steps() > 0);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(kMenuCut, IDS_FP_MENU_CUT, hasSelection && !readOnly);
    add(kMenuCopy, IDS_FP_MENU_COPY, hasSelection);
    add(kMenuPaste, IDS_FP_MENU_PASTE, canPaste && !readOnly);
    add(kMenuDelete, IDS_FP_MENU_DELETE, hasSelection && !readOnly);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(kMenuSelectAll, IDS_FP_MENU_SELECT_ALL, GetWindowTextLengthW(edit_) > 0);
    if (screen.x == -1 && screen.y == -1) {
        RECT rect{};
        GetWindowRect(edit_, &rect);
        screen = POINT{rect.left + 8, rect.bottom};
    }
    const UINT command = static_cast<UINT>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr));
    DestroyMenu(menu);
    switch (command) {
        case kMenuUndo:
            if (std::optional<EditState> state = undo_.Undo()) {
                RestoreState(*state);
            }
            break;
        case kMenuCut: SendMessageW(edit_, WM_CUT, 0, 0); break;
        case kMenuCopy: SendMessageW(edit_, WM_COPY, 0, 0); break;
        case kMenuPaste: SendMessageW(edit_, WM_PASTE, 0, 0); break;
        case kMenuDelete: SendMessageW(edit_, WM_CLEAR, 0, 0); break;
        case kMenuSelectAll: SendMessageW(edit_, EM_SETSEL, 0, -1); break;
        default: break;
    }
}

LRESULT CALLBACK SearchInput::EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                               DWORD_PTR refData) {
    auto* self = reinterpret_cast<SearchInput*>(refData);
    switch (msg) {
        case WM_GETDLGCODE:
            // In einem Dialog bekommt die Eingabezeile ENTER und ESC selbst
            // (Uebernehmen, Liste schliessen, 3x ESC) - nicht OK/Cancel.
            if (lParam) {
                const auto* message = reinterpret_cast<const MSG*>(lParam);
                if (message->message == WM_KEYDOWN &&
                    (message->wParam == VK_RETURN || message->wParam == VK_ESCAPE)) {
                    return DefSubclassProc(hwnd, msg, wParam, lParam) | DLGC_WANTMESSAGE;
                }
            }
            break;
        case WM_KEYDOWN:
            if (self->OnEditKeyDown(wParam)) {
                return 0;
            }
            break;
        case WM_CHAR: {
            // Steuerzeichen (ENTER, ESC, Ctrl+A/Z, Ctrl+Leertaste) nicht ans
            // Edit-Control - kein Warnton, keine Leerzeichen.
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (wParam == L'\r' || wParam == L'\n' || wParam == 0x1B || wParam == 0x01 || wParam == 0x1A ||
                (wParam == L' ' && ctrl)) {
                return 0;
            }
            const bool printable = wParam >= 0x20;
            self->typingKey_ = printable && wParam != L' ';
            const LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
            self->typingKey_ = false;
            if (printable) {
                self->AutoComplete();
            }
            return result;
        }
        case WM_LBUTTONDBLCLK:
            self->lastDoubleClickMs_ = GetTickCount64();
            self->lastDoubleClick_ = POINT{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            break;  // Doppelklick markiert das Wort (Edit-Control).
        case WM_LBUTTONDOWN: {
            // Dreifachklick: alles markieren ([12]).
            const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            if (GetTickCount64() - self->lastDoubleClickMs_ <= GetDoubleClickTime() &&
                std::abs(point.x - self->lastDoubleClick_.x) <= GetSystemMetrics(SM_CXDOUBLECLK) &&
                std::abs(point.y - self->lastDoubleClick_.y) <= GetSystemMetrics(SM_CYDOUBLECLK)) {
                self->lastDoubleClickMs_ = 0;
                SetFocus(hwnd);
                SendMessageW(hwnd, EM_SETSEL, 0, -1);
                return 0;
            }
            self->lastChangeWasTyping_ = false;
            break;
        }
        case WM_CTLCOLORSTATIC:
            if (reinterpret_cast<HWND>(lParam) == self->star_ || reinterpret_cast<HWND>(lParam) == self->groupMark_) {
                // Der Stern auf dem Hintergrund des Eingabefelds.
                if (self->referenceMark_ != 0) {
                    SetBkColor(reinterpret_cast<HDC>(wParam),
                               self->referenceMark_ == 1 ? ReferenceTint() : ReferencedTint());
                    return reinterpret_cast<LRESULT>(ReferenceTintBrush(self->referenceMark_ != 1));
                }
                // "Nur lesen" (gewaehlte Gruppe): grau wie das Eingabefeld.
                const int background =
                    (GetWindowLongW(hwnd, GWL_STYLE) & ES_READONLY) != 0 ? COLOR_3DFACE : COLOR_WINDOW;
                SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(background));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(background));
            }
            break;
        case WM_CONTEXTMENU:
            self->ShowEditContextMenu(POINT{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))});
            return 0;
        default:
            break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

}  // namespace avtail
