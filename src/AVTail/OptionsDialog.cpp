#include "OptionsDialog.h"

#include <commctrl.h>
#include <commdlg.h>
#include <windowsx.h>

#include <algorithm>
#include <climits>
#include <cwchar>

#include "AppSettings.h"
#include "ChoiceDialog.h"
#include "ColorChooser.h"
#include "ConfigStore.h"
#include "ContextHelp.h"
#include "EncodingChoice.h"
#include "FontList.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "ToolbarLayoutEditor.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailOptionsDialog";
constexpr wchar_t kPanelClassName[] = L"AVTailOptionsPanel";
constexpr wchar_t kInfoClassName[] = L"AVTailOptionInfo";
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 6;

constexpr int kIdApply = 3;  // OK = 1, Cancel = 2.
constexpr int kIdGroups = 100;
constexpr int kIdResetAll = 101;
constexpr int kIdUndoAll = 102;
constexpr int kIdSearch = 103;
constexpr int kIdClear = 104;
constexpr int kIdMode = 105;
constexpr int kIdDisplay = 106;
constexpr int kIdResetPage = 107;
constexpr int kIdUndoPage = 108;
constexpr int kIdPanel = 109;
constexpr int kIdWarning = 110;

// Controls einer Zeile: kRowIdBase + Zeile * kRowIdStride + Teil.
constexpr int kRowIdBase = 1000;
constexpr int kRowIdStride = 8;
enum RowPart { kPartControl, kPartSpin, kPartBrowse, kPartInfo, kPartReset, kPartTitle };

// Nur ASCII im Quelltext: "x" zum Leeren der Suche und Aufzaehlungspunkt.
constexpr wchar_t kClearGlyph[] = L"\x00D7";
constexpr wchar_t kBullet[] = L"\x2022 ";

int Scale(HWND hwnd, int px) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return MulDiv(px, dpi, 96);
}

std::wstring WindowText(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(hwnd, text.data(), length + 1);
    text.resize(static_cast<std::size_t>(length));
    return text;
}

std::wstring Format(UINT id, int number) {
    wchar_t text[512]{};
    swprintf_s(text, LoadStr(id).c_str(), number);
    return text;
}

std::wstring GroupTitle(int group) {
    return LoadStr(SettingsGroupTitleId(static_cast<SettingsGroup>(group)));
}

bool IsComboKind(OptionKind kind) {
    return kind == OptionKind::Choice || kind == OptionKind::Encoding || kind == OptionKind::Font;
}

// Zeilenwechsel fuer ein mehrzeiliges Edit.
std::wstring WithCrLf(const std::wstring& text) {
    std::wstring result;
    for (wchar_t c : text) {
        if (c == L'\n') {
            result += L'\r';
        }
        result += c;
    }
    return result;
}

}  // namespace

struct OptionsDialog::Row {
    const OptionDef* option = nullptr;
    int index = 0;
    HWND title = nullptr;
    HWND control = nullptr;
    HWND spin = nullptr;
    HWND browse = nullptr;
    HWND range = nullptr;
    HWND info = nullptr;
    HWND reset = nullptr;
    HWND error = nullptr;
    std::unique_ptr<ColorChooser> color;
    std::unique_ptr<FontComboSupport> fonts;
    std::unique_ptr<ToolbarLayoutEditor> toolbar;
    int bodyHeight = 0;  // > 0: Control unter/neben dem Titel mit eigener Hoehe.
    std::vector<HWND> tools;  // Fenster mit einem Tooltip.
    int controlWidth = 0;     // 0 = so breit wie moeglich.
    int controlHeight = 0;
    int rangeWidth = 0;
    int top = 0;
    int height = 0;
    bool visible = true;
    bool enabled = true;
    bool hasError = false;

    int Id(RowPart part) const { return kRowIdBase + index * kRowIdStride + part; }
    // Alle Fenster der Zeile (fuer Anzeigen/Verbergen/Sperren).
    std::vector<HWND> Windows() const {
        std::vector<HWND> result;
        for (HWND hwnd : {title, control, spin, browse, range, info, reset, error}) {
            if (hwnd) {
                result.push_back(hwnd);
            }
        }
        return result;
    }
};

OptionsDialog::OptionsDialog() = default;

OptionsDialog::~OptionsDialog() {
    DestroyRows();
    if (info_) {
        DestroyWindow(info_);
    }
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    if (titleFont_) {
        DeleteObject(titleFont_);
    }
    if (warningIcon_) {
        DestroyIcon(warningIcon_);
    }
}

void OptionsDialog::Run(HINSTANCE instance, HWND owner, HFONT uiFont, const SettingsValues& values,
                        Callbacks callbacks) {
    if (hwnd_) {
        return;
    }
    instance_ = instance;
    owner_ = owner;
    uiFont_ = uiFont;
    callbacks_ = std::move(callbacks);
    values_ = values;
    applied_ = values;
    const DialogSearchState searchState = ActiveConfigStore().LoadDialogSearchState();
    searchMode_ = searchState.mode;
    hideNonMatches_ = searchState.hideNonMatches;
    for (const OptionDef& option : SettingsCatalog()) {
        std::wstring text = LoadStr(option.titleId) + L"\n" + LoadStr(option.helpId);
        for (SettingsGroup group : option.groups) {
            text += L"\n" + GroupTitle(static_cast<int>(group));
        }
        haystacks_[option.key] = std::move(text);
    }
    if (!Create()) {
        return;
    }
    UpdateGroupList();
    ShowGroup(0);

    EnableWindow(owner_, FALSE);
    SendMessageW(hwnd_, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    ShowWindow(hwnd_, SW_SHOW);
    SetFocus(groups_);
    running_ = true;
    MSG msg{};
    while (running_) {
        const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result == 0) {
            PostQuitMessage(static_cast<int>(msg.wParam));  // fuer die Hauptschleife.
            break;
        }
        if (result == -1) {
            break;
        }
        if (!PreTranslateMessage(msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        // Per Tastatur angesteuerte Optionen in den sichtbaren Bereich holen.
        HWND focus = GetFocus();
        if (focus != lastFocus_) {
            lastFocus_ = focus;
            if (panel_ && focus && IsChild(panel_, focus)) {
                EnsureVisible(focus);
            }
        }
    }
    running_ = false;
    ActiveConfigStore().SaveDialogSearchState(DialogSearchState{searchMode_, hideNonMatches_});
    if (info_) {
        DestroyWindow(info_);
    }
    EnableWindow(owner_, TRUE);
    SetActiveWindow(owner_);
    DestroyRows();
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

int OptionsDialog::TextWidth(const std::wstring& text, HFONT font) const {
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, font ? font : uiFont_);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return size.cx;
}

bool OptionsDialog::Create() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &OptionsDialog::StaticWndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        wc.style = 0;
        wc.lpfnWndProc = &OptionsDialog::StaticPanelProc;
        wc.lpszClassName = kPanelClassName;
        RegisterClassExW(&wc);
        wc.lpfnWndProc = &OptionsDialog::StaticInfoProc;
        wc.lpszClassName = kInfoClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(kExStyle, kClassName, LoadStr(IDS_OPTDLG_TITLE).c_str(), kStyle, 0, 0, 100, 100, owner_, nullptr,
                    instance_, this);
    if (!hwnd_) {
        return false;
    }
    if (!titleFont_) {
        LOGFONTW font{};
        GetObjectW(uiFont_, sizeof(font), &font);
        font.lfWeight = FW_BOLD;
        titleFont_ = CreateFontIndirectW(&font);
    }
    auto control = [this](const wchar_t* className, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0) {
        HWND hwnd = CreateWindowExW(exStyle, className, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    TEXTMETRICW metrics{};
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    textHeight_ = metrics.tmHeight;
    buttonWidth_ = Scale(hwnd_, 80);
    buttonHeight_ = metrics.tmHeight + Scale(hwnd_, 10);
    rowHeight_ = buttonHeight_ + Scale(hwnd_, 6);

    // In Tab-Reihenfolge: Gruppen, Suche, Seite, Seiten-Buttons, OK/Apply/Cancel.
    groupsLabel_ = control(WC_STATICW, LoadStr(IDS_OPTDLG_GROUPS), SS_LEFT, -1);
    groups_ = control(WC_LISTBOXW, L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, kIdGroups,
                      WS_EX_CLIENTEDGE);
    SendMessageW(groups_, LB_SETITEMHEIGHT, 0, static_cast<LPARAM>(textHeight_ + Scale(hwnd_, 6)));
    resetAll_ = control(WC_BUTTONW, LoadStr(IDS_OPTDLG_RESET_ALL), WS_TABSTOP | BS_PUSHBUTTON, kIdResetAll);
    undoAll_ = control(WC_BUTTONW, LoadStr(IDS_OPTDLG_UNDO_ALL), WS_TABSTOP | BS_PUSHBUTTON, kIdUndoAll);
    search_ = control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdSearch, WS_EX_CLIENTEDGE);
    SendMessageW(search_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(LoadStr(IDS_OPTDLG_SEARCH_CUE).c_str()));
    clear_ = control(WC_BUTTONW, kClearGlyph, WS_TABSTOP | BS_PUSHBUTTON, kIdClear);
    mode_ = control(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, kIdMode);
    for (UINT id : {IDS_OPTDLG_MODE_ANY, IDS_OPTDLG_MODE_ALL, IDS_OPTDLG_MODE_EXACT}) {
        SendMessageW(mode_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(id).c_str()));
    }
    SendMessageW(mode_, CB_SETCURSEL, static_cast<WPARAM>(searchMode_), 0);
    display_ = control(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, kIdDisplay);
    for (UINT id : {IDS_OPTDLG_SHOW_MATCHES, IDS_OPTDLG_GRAY_OTHERS}) {
        SendMessageW(display_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(id).c_str()));
    }
    SendMessageW(display_, CB_SETCURSEL, hideNonMatches_ ? 0 : 1, 0);
    title_ = control(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, -1);
    SendMessageW(title_, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), FALSE);
    // Warnhinweis der Advanced-Seiten ([14] Stufe C): selbst gezeichnet,
    // nur auf diesen Seiten sichtbar (ShowGroup()).
    warning_ = control(WC_STATICW, LoadStr(IDS_OPTDLG_ADVANCED_WARNING), SS_OWNERDRAW, kIdWarning);
    ShowWindow(warning_, SW_HIDE);
    const int iconSize = Scale(hwnd_, 32);
    if (FAILED(LoadIconWithScaleDown(nullptr, IDI_WARNING, iconSize, iconSize, &warningIcon_))) {
        warningIcon_ = nullptr;
    }
    panel_ = CreateWindowExW(WS_EX_CONTROLPARENT | WS_EX_CLIENTEDGE, kPanelClassName, L"",
                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN, 0, 0, 0, 0, hwnd_,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdPanel)), instance_, this);
    empty_ = CreateWindowExW(0, WC_STATICW, LoadStr(IDS_OPTDLG_NO_MATCHES).c_str(), WS_CHILD | SS_LEFT | SS_NOPREFIX,
                             0, 0, 0, 0, panel_, nullptr, instance_, nullptr);
    SendMessageW(empty_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    resetPage_ = control(WC_BUTTONW, LoadStr(IDS_OPTDLG_RESET_PAGE), WS_TABSTOP | BS_PUSHBUTTON, kIdResetPage);
    undoPage_ = control(WC_BUTTONW, LoadStr(IDS_OPTDLG_UNDO_PAGE), WS_TABSTOP | BS_PUSHBUTTON, kIdUndoPage);
    // [19]: kein Standardbutton - Enter schliesst den Dialog nie; OK per
    // Alt+O (bzw. Klick, Leertaste).
    ok_ = control(WC_BUTTONW, LoadStr(IDS_OPTDLG_OK), WS_TABSTOP | BS_PUSHBUTTON, IDOK);
    apply_ = control(WC_BUTTONW, LoadStr(IDS_HL_DIALOG_APPLY), WS_TABSTOP | BS_PUSHBUTTON, kIdApply);
    cancel_ = control(WC_BUTTONW, LoadStr(IDS_HL_CANCEL), WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);

    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, instance_, nullptr);
    if (tip_) {
        SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, Scale(hwnd_, 420));
        SendMessageW(tip_, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);
        TTTOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = hwnd_;
        const std::wstring clearTip = LoadStr(IDS_OPTDLG_SEARCH_CLEAR_TIP);
        info.uId = reinterpret_cast<UINT_PTR>(clear_);
        info.lpszText = const_cast<wchar_t*>(clearTip.c_str());
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    }

    // Spalte der Titel: so breit wie der laengste Titel aller Gruppen (die
    // Spalte springt beim Wechsel der Gruppe nicht); LayoutRows() begrenzt sie.
    titleColumn_ = 0;
    for (const OptionDef& option : SettingsCatalog()) {
        titleColumn_ = std::max(titleColumn_, TextWidth(LoadStr(option.titleId)));
    }

    // Groesse: minimal, bzw. "optimiert" so hoch, dass die laengste Gruppe
    // ohne Scrollen passt (General > Dialog initial size, [14]).
    SIZE client = MinClientSize();
    if (CurrentSettings().dialogsOptimizedSize) {
        std::size_t most = 0;
        for (int group = 0; group < kSettingsGroupCount; ++group) {
            most = std::max(most, OptionsOfGroup(static_cast<SettingsGroup>(group)).size());
        }
        const int margin = Scale(hwnd_, kMargin);
        const int chrome = 4 * margin + 3 * buttonHeight_ + textHeight_ + 4 * Scale(hwnd_, kGap);
        client.cy = std::max<LONG>(client.cy, chrome + static_cast<int>(most) * rowHeight_ + 2 * margin);
        client.cx = std::max<LONG>(client.cx, Scale(hwnd_, 980));
    }
    RECT frame{0, 0, client.cx, client.cy};
    AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
    int width = frame.right - frame.left;
    int height = frame.bottom - frame.top;
    RECT ownerRect{};
    GetWindowRect(owner_, &ownerRect);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
    width = std::min(width, static_cast<int>(work.right - work.left));
    height = std::min(height, static_cast<int>(work.bottom - work.top));
    const int x = std::clamp(static_cast<int>((ownerRect.left + ownerRect.right - width) / 2),
                             static_cast<int>(work.left),
                             std::max(static_cast<int>(work.left), static_cast<int>(work.right) - width));
    const int y = std::clamp(static_cast<int>((ownerRect.top + ownerRect.bottom - height) / 2),
                             static_cast<int>(work.top),
                             std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - height));
    SetWindowPos(hwnd_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();
    return true;
}

SIZE OptionsDialog::MinClientSize() const {
    return SIZE{Scale(hwnd_, 860), Scale(hwnd_, 500)};
}

void OptionsDialog::Layout() {
    if (!panel_) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int margin = Scale(hwnd_, kMargin);
    const int gap = Scale(hwnd_, kGap);
    const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
    const auto buttonWidth = [this](HWND button) {
        return std::max(buttonWidth_, TextWidth(WindowText(button)) + Scale(hwnd_, 24));
    };

    const int buttonsTop = client.bottom - margin - buttonHeight_;
    const int bottom = buttonsTop - margin;

    // Links: Gruppen, darunter Reset All / Undo All.
    int leftWidth = buttonWidth(resetAll_);
    leftWidth = std::max(leftWidth, buttonWidth(undoAll_));
    for (int group = 0; group < kSettingsGroupCount; ++group) {
        leftWidth = std::max(leftWidth, TextWidth(GroupTitle(group) + L" (99)") + Scale(hwnd_, 30));
    }
    SetWindowPos(groupsLabel_, nullptr, margin, margin, leftWidth, textHeight_, flags);
    const int listTop = margin + textHeight_ + gap / 2;
    const int undoTop = bottom - buttonHeight_;
    const int resetTop = undoTop - gap - buttonHeight_;
    SetWindowPos(groups_, nullptr, margin, listTop, leftWidth, std::max(0, resetTop - gap - listTop), flags);
    SetWindowPos(resetAll_, nullptr, margin, resetTop, leftWidth, buttonHeight_, flags);
    SetWindowPos(undoAll_, nullptr, margin, undoTop, leftWidth, buttonHeight_, flags);

    // Rechts: Suche, Titel, Seite, Seiten-Buttons.
    const int left = margin + leftWidth + margin;
    const int width = std::max(0, static_cast<int>(client.right) - margin - left);
    int modeWidth = 0;
    for (int i = 0; i < 3; ++i) {
        modeWidth = std::max(modeWidth, TextWidth(ComboItemText(mode_, i)));
    }
    modeWidth += Scale(hwnd_, 36);
    int displayWidth = 0;
    for (int i = 0; i < 2; ++i) {
        displayWidth = std::max(displayWidth, TextWidth(ComboItemText(display_, i)));
    }
    displayWidth += Scale(hwnd_, 36);
    const int searchWidth = std::max(Scale(hwnd_, 80), width - buttonHeight_ - modeWidth - displayWidth - 3 * gap);
    RECT comboRect{};
    GetWindowRect(mode_, &comboRect);
    const int comboHeight = comboRect.bottom - comboRect.top;
    const int searchHeight = std::max(comboHeight, textHeight_ + Scale(hwnd_, 8));
    SetWindowPos(search_, nullptr, left, margin, searchWidth, searchHeight, flags);
    SetWindowPos(clear_, nullptr, left + searchWidth + gap / 2, margin, buttonHeight_, searchHeight, flags);
    int x = left + searchWidth + gap / 2 + buttonHeight_ + gap;
    SetWindowPos(mode_, nullptr, x, margin, modeWidth, Scale(hwnd_, 200), flags);
    x += modeWidth + gap;
    SetWindowPos(display_, nullptr, x, margin, std::max(0, left + width - x), Scale(hwnd_, 200), flags);

    const int titleTop = margin + searchHeight + gap + gap / 2;
    SetWindowPos(title_, nullptr, left, titleTop, width, textHeight_ + 2, flags);
    int panelTop = titleTop + textHeight_ + gap;
    if (IsWindowVisible(warning_)) {
        const int height = WarningHeight(width);
        SetWindowPos(warning_, nullptr, left, panelTop, width, height, flags);
        panelTop += height + gap;
    }
    const int pageButtonsTop = bottom - buttonHeight_;
    SetWindowPos(panel_, nullptr, left, panelTop, width, std::max(0, pageButtonsTop - gap - panelTop), flags);
    const int resetPageWidth = buttonWidth(resetPage_);
    SetWindowPos(resetPage_, nullptr, left, pageButtonsTop, resetPageWidth, buttonHeight_, flags);
    SetWindowPos(undoPage_, nullptr, left + resetPageWidth + gap, pageButtonsTop, buttonWidth(undoPage_),
                 buttonHeight_, flags);

    // OK, Apply, Cancel rechts unten.
    const HWND buttons[3] = {ok_, apply_, cancel_};
    int right = client.right - margin;
    for (int i = 2; i >= 0; --i) {
        SetWindowPos(buttons[i], nullptr, right - buttonWidth_, buttonsTop, buttonWidth_, buttonHeight_, flags);
        right -= buttonWidth_ + gap;
    }
    LayoutRows();
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

// --- Gruppen und Suche ---

bool OptionsDialog::Matches(const OptionDef& option) const {
    if (!FilterActive()) {
        return true;
    }
    const auto it = haystacks_.find(option.key);
    return it != haystacks_.end() && SearchMatches(it->second, terms_, searchMode_);
}

void OptionsDialog::UpdateGroupList() {
    updating_ = true;
    SendMessageW(groups_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(groups_, LB_RESETCONTENT, 0, 0);
    for (int group = 0; group < kSettingsGroupCount; ++group) {
        std::wstring text = GroupTitle(group);
        if (FilterActive()) {
            int hits = 0;
            for (const OptionDef* option : OptionsOfGroup(static_cast<SettingsGroup>(group))) {
                hits += Matches(*option) ? 1 : 0;
            }
            text += L" (" + std::to_wstring(hits) + L")";
        }
        SendMessageW(groups_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    }
    SendMessageW(groups_, LB_SETCURSEL, static_cast<WPARAM>(group_), 0);
    SendMessageW(groups_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(groups_, nullptr, TRUE);
    updating_ = false;
}

void OptionsDialog::UpdateFilter() {
    searchMode_ = static_cast<SettingsSearchMode>(
        std::clamp(static_cast<int>(SendMessageW(mode_, CB_GETCURSEL, 0, 0)), 0, 2));
    hideNonMatches_ = SendMessageW(display_, CB_GETCURSEL, 0, 0) != 1;
    terms_ = SearchTerms(WindowText(search_), searchMode_);
    UpdateGroupList();
    // Hat die Gruppe keinen Treffer, aber eine andere: dorthin wechseln.
    const auto hits = [this](int group) {
        int count = 0;
        for (const OptionDef* option : OptionsOfGroup(static_cast<SettingsGroup>(group))) {
            count += Matches(*option) ? 1 : 0;
        }
        return count;
    };
    if (FilterActive() && hits(group_) == 0) {
        for (int group = 0; group < kSettingsGroupCount; ++group) {
            if (hits(group) > 0) {
                ShowGroup(group);
                return;
            }
        }
    }
    for (auto& row : rows_) {
        row->visible = !hideNonMatches_ || Matches(*row->option);
        row->enabled = Matches(*row->option);
    }
    LayoutRows();
    UpdateStates();
}

// Hoehe des Warnhinweises bei dieser Breite: Symbol links, fetter Text
// umbrochen daneben, Innenabstand ringsum.
int OptionsDialog::WarningHeight(int width) const {
    const int padding = Scale(hwnd_, 8);
    const int iconSize = Scale(hwnd_, 32);
    RECT text{0, 0, std::max(1, width - 3 * padding - iconSize), 0};
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, titleFont_);
    DrawTextW(dc, LoadStr(IDS_OPTDLG_ADVANCED_WARNING).c_str(), -1, &text, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return std::max(iconSize, static_cast<int>(text.bottom)) + 2 * padding;
}

// Bernsteinfarben mit dunklem Rahmen, Warnsymbol und fettem Text; bei
// hohem Kontrast in den Systemfarben.
void OptionsDialog::DrawWarning(const DRAWITEMSTRUCT& item) const {
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    HIGHCONTRASTW contrast{sizeof(contrast)};
    const bool high = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                      (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    const COLORREF fill = high ? GetSysColor(COLOR_WINDOW) : RGB(0xFF, 0xE0, 0x82);
    const COLORREF frame = high ? GetSysColor(COLOR_WINDOWTEXT) : RGB(0xC6, 0x7C, 0x00);
    const COLORREF ink = high ? GetSysColor(COLOR_WINDOWTEXT) : RGB(0x3E, 0x27, 0x00);
    HBRUSH brush = CreateSolidBrush(fill);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
    HBRUSH frameBrush = CreateSolidBrush(frame);
    for (int i = 0; i < Scale(hwnd_, 2); ++i) {
        RECT edge{rect.left + i, rect.top + i, rect.right - i, rect.bottom - i};
        FrameRect(dc, &edge, frameBrush);
    }
    DeleteObject(frameBrush);
    const int padding = Scale(hwnd_, 8);
    const int iconSize = Scale(hwnd_, 32);
    if (warningIcon_) {
        DrawIconEx(dc, rect.left + padding, (rect.top + rect.bottom - iconSize) / 2, warningIcon_, iconSize, iconSize,
                   0, nullptr, DI_NORMAL);
    }
    RECT text{rect.left + 2 * padding + iconSize, rect.top + padding, rect.right - padding, rect.bottom - padding};
    RECT measure = text;
    HGDIOBJ old = SelectObject(dc, titleFont_);
    const std::wstring warning = LoadStr(IDS_OPTDLG_ADVANCED_WARNING);
    DrawTextW(dc, warning.c_str(), -1, &measure, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    const int offset = std::max(0, static_cast<int>((text.bottom - text.top) - (measure.bottom - measure.top)) / 2);
    text.top += offset;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    DrawTextW(dc, warning.c_str(), -1, &text, DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
}

void OptionsDialog::ShowGroup(int group) {
    group_ = std::clamp(group, 0, kSettingsGroupCount - 1);
    SendMessageW(groups_, LB_SETCURSEL, static_cast<WPARAM>(group_), 0);
    SetWindowTextW(title_, GroupTitle(group_).c_str());
    // [23] Kontexthilfe: das Thema der angezeigten Seite.
    {
        static const wchar_t* const kPageTopics[] = {
            L"options.general", L"options.opening",      L"options.display",  L"options.follow-tail",
            L"options.toolbar", L"options.filter",       L"options.highlighting", L"options.encoding",
            L"options.copy",    L"options.logging",      L"options.advanced", L"options.advanced",
            L"options.advanced"};
        static_assert(std::size(kPageTopics) == kSettingsGroupCount);
        SetHelpTopic(hwnd_, kPageTopics[group_]);
    }
    const bool advanced = IsAdvancedGroup(static_cast<SettingsGroup>(group_));
    if ((IsWindowVisible(warning_) != FALSE) != advanced) {
        ShowWindow(warning_, advanced ? SW_SHOWNA : SW_HIDE);
        Layout();
    }
    SetWindowRedraw(panel_, FALSE);
    DestroyRows();
    scroll_ = 0;
    BuildRows();
    LayoutRows();
    SetWindowRedraw(panel_, TRUE);
    RedrawWindow(panel_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    UpdateStates();
}

// --- Zeilen ---

void OptionsDialog::DestroyRows() {
    for (auto& row : rows_) {
        if (tip_) {
            for (HWND tool : row->tools) {
                TTTOOLINFOW info{};
                info.cbSize = sizeof(info);
                info.hwnd = GetParent(tool);
                info.uId = reinterpret_cast<UINT_PTR>(tool);
                SendMessageW(tip_, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&info));
            }
        }
        const bool ownWindow = row->color != nullptr || row->toolbar != nullptr;
        row->color.reset();  // zerstoeren ihr Fenster selbst.
        row->toolbar.reset();
        for (HWND hwnd : row->Windows()) {
            if (!(ownWindow && hwnd == row->control) && IsWindow(hwnd)) {
                DestroyWindow(hwnd);
            }
        }
        row->fonts.reset();
    }
    rows_.clear();
    lastFocus_ = nullptr;
}

void OptionsDialog::BuildRows() {
    const std::vector<const OptionDef*> options = OptionsOfGroup(static_cast<SettingsGroup>(group_));
    for (std::size_t i = 0; i < options.size(); ++i) {
        auto row = std::make_unique<Row>();
        row->option = options[i];
        row->visible = !hideNonMatches_ || Matches(*row->option);
        row->enabled = Matches(*row->option);
        CreateRowControls(*row, static_cast<int>(i));
        rows_.push_back(std::move(row));
    }
    for (auto& row : rows_) {
        ShowValue(*row);
        const std::optional<std::wstring> error = ValidateOptionValue(*row->option, ValueOf(*row->option));
        row->hasError = error.has_value();
        SetWindowTextW(row->error, error ? error->c_str() : L"");
    }
}

void OptionsDialog::CreateRowControls(Row& row, int index) {
    const OptionDef& option = *row.option;
    auto create = [this](const wchar_t* className, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0) {
        HWND hwnd = CreateWindowExW(exStyle, className, text.c_str(), WS_CHILD | style, 0, 0, 0, 0, panel_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    row.index = index;
    const std::wstring help = OptionHelpText(option);
    row.title = create(WC_STATICW, LoadStr(option.titleId),
                       SS_LEFT | SS_NOPREFIX | SS_NOTIFY | SS_ENDELLIPSIS | SS_CENTERIMAGE, row.Id(kPartTitle));
    std::vector<HWND> helpTools{row.title};
    row.controlHeight = textHeight_ + Scale(hwnd_, 8);
    switch (option.kind) {
        case OptionKind::Bool:
            row.control = create(WC_BUTTONW, L"", WS_TABSTOP | BS_AUTOCHECKBOX, row.Id(kPartControl));
            row.controlWidth = GetSystemMetrics(SM_CXMENUCHECK) + Scale(hwnd_, 6);
            row.controlHeight = textHeight_ + Scale(hwnd_, 4);
            break;
        case OptionKind::Int: {
            row.control = create(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, row.Id(kPartControl), WS_EX_CLIENTEDGE);
            const int digits = static_cast<int>(std::max(std::to_wstring(option.maxValue).size(),
                                                         std::to_wstring(option.minValue).size()));
            row.controlWidth =
                std::max(Scale(hwnd_, 60),
                         TextWidth(std::wstring(static_cast<std::size_t>(digits) + 1, L'0')) + Scale(hwnd_, 12));
            row.spin = create(UPDOWN_CLASSW, L"", UDS_ARROWKEYS | UDS_NOTHOUSANDS, row.Id(kPartSpin));
            SendMessageW(row.spin, UDM_SETBUDDY, reinterpret_cast<WPARAM>(row.control), 0);
            SendMessageW(row.spin, UDM_SETRANGE32, static_cast<WPARAM>(std::max<long long>(option.minValue, INT_MIN)),
                         static_cast<LPARAM>(std::min<long long>(option.maxValue, INT_MAX)));
            break;
        }
        case OptionKind::Text:
        case OptionKind::ByteSize:
        case OptionKind::LogFile:
            row.control = create(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, row.Id(kPartControl), WS_EX_CLIENTEDGE);
            row.controlWidth = option.kind == OptionKind::ByteSize ? Scale(hwnd_, 100) : 0;
            if (option.kind == OptionKind::LogFile) {
                SendMessageW(row.control, EM_SETCUEBANNER, TRUE,
                             reinterpret_cast<LPARAM>(LoadStr(IDS_SET_DEFAULT_LOG_FILE).c_str()));
                row.browse = create(WC_BUTTONW, L"...", WS_TABSTOP | BS_PUSHBUTTON, row.Id(kPartBrowse));
            }
            break;
        case OptionKind::Choice: {
            row.control = create(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, row.Id(kPartControl));
            int width = 0;
            for (const OptionChoice& choice : option.choices) {
                const std::wstring label = LoadStr(choice.labelId);
                width = std::max(width, TextWidth(label));
                SendMessageW(row.control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            }
            row.controlWidth = width + Scale(hwnd_, 36);
            break;
        }
        case OptionKind::Encoding: {
            row.control = create(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL,
                                 row.Id(kPartControl));
            int width = 0;
            for (EncodingChoice::Kind kind :
                 {EncodingChoice::Kind::Auto, EncodingChoice::Kind::Ascii, EncodingChoice::Kind::Ansi,
                  EncodingChoice::Kind::Utf8, EncodingChoice::Kind::Utf16LE, EncodingChoice::Kind::Utf16BE}) {
                const std::wstring label = EncodingChoiceLabel(EncodingChoice{kind, 0});
                width = std::max(width, TextWidth(label));
                SendMessageW(row.control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            }
            row.controlWidth = std::max(width + Scale(hwnd_, 36), Scale(hwnd_, 150));
            COMBOBOXINFO info{sizeof(info)};
            if (GetComboBoxInfo(row.control, &info) && info.hwndItem) {
                helpTools.push_back(info.hwndItem);
            }
            break;
        }
        case OptionKind::Font:
            row.control = create(WC_COMBOBOXW, L"",
                                 WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                                 row.Id(kPartControl));
            SendMessageW(row.control, CB_SETMINVISIBLE, 16, 0);
            row.fonts = std::make_unique<FontComboSupport>();
            row.fonts->Fill(row.control, uiFont_, LoadStr(IDS_SET_AUTOMATIC_FONT), true);
            row.controlWidth = Scale(hwnd_, 230);
            break;
        case OptionKind::Color:
        case OptionKind::OptColor: {
            row.color = std::make_unique<ColorChooser>();
            ColorChooser::Options options;
            options.withDefault = option.kind == OptionKind::OptColor;
            const bool background = wcscmp(option.key, L"BackgroundColor") == 0;
            options.standard = option.kind == OptionKind::OptColor
                                   ? GetSysColor(background ? COLOR_WINDOW : COLOR_WINDOWTEXT)
                                   : static_cast<COLORREF>(ParseColorText(option.defaultValue).value_or(0));
            options.tipId = IDS_OPTDLG_COLOR_TIP;
            row.color->Create(panel_, instance_, uiFont_, options);
            Row* target = &row;
            row.color->SetChangedCallback([this, target]() { OnRowEdited(*target); });
            row.control = row.color->Handle();
            row.controlWidth = row.color->Width(Scale(hwnd_, 150));
            row.controlHeight = row.color->Height();
            break;
        }
        case OptionKind::Toolbar: {
            row.toolbar = std::make_unique<ToolbarLayoutEditor>();
            row.toolbar->Create(panel_, instance_, uiFont_, row.Id(kPartControl));
            Row* target = &row;
            row.toolbar->SetChangedCallback([this, target]() { OnRowEdited(*target); });
            row.control = row.toolbar->Handle();
            row.controlWidth = 0;
            row.bodyHeight = row.toolbar->PreferredHeight();
            row.controlHeight = row.bodyHeight;
            break;
        }
    }
    if (row.control && !row.color && !row.toolbar) {
        helpTools.push_back(row.control);
    }
    if (IsComboKind(option.kind)) {
        RECT rect{};
        SetWindowPos(row.control, nullptr, 0, 0, std::max(row.controlWidth, 50), Scale(hwnd_, 300),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
        GetWindowRect(row.control, &rect);
        row.controlHeight = rect.bottom - rect.top;
    }
    const std::wstring range = OptionRangeText(option);
    if (!range.empty()) {
        row.range = create(WC_STATICW, range, SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, -1);
        row.rangeWidth = TextWidth(range) + Scale(hwnd_, 4);
    }
    row.info = create(WC_BUTTONW, LoadStr(IDS_OPTDLG_INFO), WS_TABSTOP | BS_PUSHBUTTON, row.Id(kPartInfo));
    row.reset = create(WC_BUTTONW, LoadStr(IDS_OPTDLG_RESET), WS_TABSTOP | BS_PUSHBUTTON, row.Id(kPartReset));
    row.error = create(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, -1);

    if (tip_) {
        TTTOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        const auto add = [&](HWND tool, const std::wstring& text) {
            info.hwnd = GetParent(tool);
            info.uId = reinterpret_cast<UINT_PTR>(tool);
            info.lpszText = const_cast<wchar_t*>(text.c_str());
            SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
            row.tools.push_back(tool);
        };
        for (HWND tool : helpTools) {
            add(tool, help);
        }
        add(row.info, LoadStr(IDS_OPTDLG_INFO_TIP));
        add(row.reset, FormatStr(IDS_OPTDLG_RESET_TIP, OptionDisplayValue(option, option.defaultValue)));
    }
}

void OptionsDialog::LayoutRows() {
    if (!panel_) {
        return;
    }
    RECT client{};
    GetClientRect(panel_, &client);
    const int margin = Scale(hwnd_, kMargin);
    const int gap = Scale(hwnd_, kGap);
    const int width = client.right;
    const int errorHeight = textHeight_ + Scale(hwnd_, 2);

    // Gesamthoehe und Bildlaufleiste.
    int y = margin;
    bool any = false;
    for (auto& row : rows_) {
        if (!row->visible) {
            continue;
        }
        any = true;
        row->top = y;
        // Ein grosses Control (Symbolleiste) steht unter seinem Titel.
        row->height = rowHeight_ + (row->bodyHeight > 0 ? row->bodyHeight + Scale(hwnd_, 6) : 0) +
                      (row->hasError ? errorHeight : 0);
        y += row->height;
    }
    contentHeight_ = y + margin;
    const int page = client.bottom;
    scroll_ = std::clamp(scroll_, 0, std::max(0, contentHeight_ - page));
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    info.nMin = 0;
    info.nMax = std::max(0, contentHeight_ - 1);
    info.nPage = static_cast<UINT>(std::max(0, page));
    info.nPos = scroll_;
    SetScrollInfo(panel_, SB_VERT, &info, TRUE);

    const bool showEmpty = !any && FilterActive();
    SetWindowPos(empty_, nullptr, margin, margin, std::max(0, width - 2 * margin), textHeight_ * 2,
                 SWP_NOZORDER | SWP_NOACTIVATE | (showEmpty ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));

    // Spalten: Titel | Control (Grenzen) | ... | Info Reset.
    const int titleWidth = std::min(titleColumn_ + Scale(hwnd_, 8), std::max(Scale(hwnd_, 100), width * 9 / 20));
    const int controlLeft = margin + titleWidth + gap;
    const int resetWidth = std::max(TextWidth(LoadStr(IDS_OPTDLG_RESET)) + Scale(hwnd_, 16), Scale(hwnd_, 50));
    const int infoWidth = std::max(TextWidth(LoadStr(IDS_OPTDLG_INFO)) + Scale(hwnd_, 16), Scale(hwnd_, 40));
    const int resetLeft = width - margin - resetWidth;
    const int infoLeft = resetLeft - gap / 2 - infoWidth;
    const int spinWidth = GetSystemMetrics(SM_CXVSCROLL);

    HDWP defer = BeginDeferWindowPos(static_cast<int>(rows_.size()) * 9);
    const auto place = [&defer](HWND hwnd, int x, int y, int cx, int cy, bool show) {
        if (!hwnd) {
            return;
        }
        const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
        if (defer) {
            defer = DeferWindowPos(defer, hwnd, nullptr, x, y, std::max(0, cx), std::max(0, cy), flags);
        } else {
            SetWindowPos(hwnd, nullptr, x, y, std::max(0, cx), std::max(0, cy), flags);
        }
    };
    for (auto& row : rows_) {
        if (!row->visible) {
            for (HWND hwnd : row->Windows()) {
                place(hwnd, 0, 0, 0, 0, false);
            }
            continue;
        }
        const int top = row->top - scroll_;
        const int center = top + rowHeight_ / 2;
        place(row->title, margin, top, titleWidth, rowHeight_, true);

        const int browseWidth = row->browse ? buttonHeight_ + gap / 2 : 0;
        const int spin = row->spin ? spinWidth : 0;
        const int rangeSpace = row->range ? row->rangeWidth + gap : 0;
        const int available = infoLeft - gap - rangeSpace - controlLeft - browseWidth - spin;
        int controlWidth = row->controlWidth > 0 ? std::min(row->controlWidth, std::max(Scale(hwnd_, 40), available))
                                                 : std::max(Scale(hwnd_, 120), available);
        const int controlTop = center - row->controlHeight / 2;
        if (row->toolbar) {
            place(row->control, margin + gap, top + rowHeight_, std::max(0, width - 2 * margin - gap), row->bodyHeight,
                  true);
        } else if (row->color) {
            const int comboWidth = std::max(Scale(hwnd_, 60), controlWidth - row->color->Width(0));
            row->color->SetBounds(controlLeft, controlTop, comboWidth);
            ShowWindow(row->control, SW_SHOWNA);
            controlWidth = row->color->Width(comboWidth);
        } else if (IsComboKind(row->option->kind)) {
            place(row->control, controlLeft, controlTop, controlWidth, Scale(hwnd_, 300), true);
        } else {
            place(row->control, controlLeft, controlTop, controlWidth, row->controlHeight, true);
        }
        int x = controlLeft + controlWidth;
        if (row->spin) {
            place(row->spin, x, controlTop, spinWidth, row->controlHeight, true);
            x += spinWidth;
        }
        if (row->browse) {
            place(row->browse, x + gap / 2, center - buttonHeight_ / 2, buttonHeight_, buttonHeight_, true);
            x += browseWidth;
        }
        if (row->range) {
            place(row->range, x + gap, top, row->rangeWidth, rowHeight_, true);
        }
        place(row->info, infoLeft, center - buttonHeight_ / 2, infoWidth, buttonHeight_, true);
        place(row->reset, resetLeft, center - buttonHeight_ / 2, resetWidth, buttonHeight_, true);
        place(row->error, controlLeft, top + rowHeight_ - Scale(hwnd_, 2), std::max(0, infoLeft - gap - controlLeft),
              errorHeight, row->hasError);
    }
    if (defer) {
        EndDeferWindowPos(defer);
    }
    for (auto& row : rows_) {
        const bool enable = row->enabled;
        for (HWND hwnd : {row->title, row->spin, row->browse, row->range, row->info}) {
            if (hwnd) {
                EnableWindow(hwnd, enable);
            }
        }
        if (row->color) {
            row->color->Enable(enable);
        } else if (row->toolbar) {
            row->toolbar->Enable(enable);
        } else if (row->control) {
            EnableWindow(row->control, enable);
        }
        if (row->reset) {
            EnableWindow(row->reset, enable && DiffersFromDefault(*row->option));
        }
    }
}

void OptionsDialog::ScrollTo(int position) {
    RECT client{};
    GetClientRect(panel_, &client);
    const int clamped = std::clamp(position, 0, std::max(0, contentHeight_ - static_cast<int>(client.bottom)));
    if (clamped == scroll_) {
        return;
    }
    scroll_ = clamped;
    SetWindowRedraw(panel_, FALSE);
    LayoutRows();
    SetWindowRedraw(panel_, TRUE);
    RedrawWindow(panel_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

OptionsDialog::Row* OptionsDialog::RowOfControl(HWND control) {
    while (control && GetParent(control) != panel_) {
        control = GetParent(control);
    }
    if (!control) {
        return nullptr;
    }
    for (auto& row : rows_) {
        for (HWND hwnd : row->Windows()) {
            if (hwnd == control) {
                return row.get();
            }
        }
    }
    return nullptr;
}

OptionsDialog::Row* OptionsDialog::RowOfId(int id) {
    const int index = (id - kRowIdBase) / kRowIdStride;
    if (id < kRowIdBase || index >= static_cast<int>(rows_.size())) {
        return nullptr;
    }
    return rows_[static_cast<std::size_t>(index)].get();
}

void OptionsDialog::EnsureVisible(HWND control) {
    Row* row = RowOfControl(control);
    if (!row || !row->visible) {
        return;
    }
    RECT client{};
    GetClientRect(panel_, &client);
    const int margin = Scale(hwnd_, kMargin);
    if (row->top - margin < scroll_) {
        ScrollTo(row->top - margin);
    } else if (row->top + row->height + margin > scroll_ + client.bottom) {
        ScrollTo(row->top + row->height + margin - client.bottom);
    }
}

// --- Werte ---

std::wstring OptionsDialog::Canonical(const OptionDef& option, const std::wstring& value) const {
    return ValidateOptionValue(option, value) ? value : NormalizeOptionValue(option, value);
}

const std::wstring& OptionsDialog::ValueOf(const OptionDef& option) const {
    static const std::wstring empty;
    const auto it = values_.find(option.key);
    return it != values_.end() ? it->second : empty;
}

bool OptionsDialog::DiffersFromDefault(const OptionDef& option) const {
    return Canonical(option, ValueOf(option)) != Canonical(option, option.defaultValue);
}

bool OptionsDialog::DiffersFromApplied(const OptionDef& option) const {
    const auto it = applied_.find(option.key);
    const std::wstring applied = it != applied_.end() ? it->second : std::wstring(option.defaultValue);
    return Canonical(option, ValueOf(option)) != Canonical(option, applied);
}

void OptionsDialog::SetValue(const OptionDef& option, const std::wstring& value) {
    values_[option.key] = value;
}

void OptionsDialog::ShowValue(Row& row) {
    const OptionDef& option = *row.option;
    const std::wstring& value = ValueOf(option);
    const bool wasUpdating = updating_;
    updating_ = true;
    switch (option.kind) {
        case OptionKind::Bool:
            SendMessageW(row.control, BM_SETCHECK, value == L"1" ? BST_CHECKED : BST_UNCHECKED, 0);
            break;
        case OptionKind::Int:
        case OptionKind::Text:
        case OptionKind::ByteSize:
        case OptionKind::LogFile:
        case OptionKind::Encoding:
            if (WindowText(row.control) != value) {
                SetWindowTextW(row.control, value.c_str());
            }
            break;
        case OptionKind::Choice: {
            int selected = -1;
            for (std::size_t i = 0; i < option.choices.size(); ++i) {
                if (CompareStringOrdinal(value.c_str(), -1, option.choices[i].value, -1, TRUE) == CSTR_EQUAL) {
                    selected = static_cast<int>(i);
                }
            }
            SendMessageW(row.control, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
            break;
        }
        case OptionKind::Font:
            row.fonts->SelectFace(value);
            break;
        case OptionKind::Color:
        case OptionKind::OptColor: {
            const std::optional<std::uint32_t> color = ParseColorText(value);
            row.color->Set(color ? std::optional<COLORREF>(static_cast<COLORREF>(*color)) : std::nullopt);
            break;
        }
        case OptionKind::Toolbar:
            row.toolbar->SetLayout(ParseToolbarLayout(value).value_or(DefaultToolbarLayout()));
            break;
    }
    updating_ = wasUpdating;
}

std::wstring OptionsDialog::ReadControl(const Row& row) const {
    const OptionDef& option = *row.option;
    switch (option.kind) {
        case OptionKind::Bool:
            return SendMessageW(row.control, BM_GETCHECK, 0, 0) == BST_CHECKED ? L"1" : L"0";
        case OptionKind::Int:
        case OptionKind::Text:
        case OptionKind::ByteSize:
        case OptionKind::LogFile:
        case OptionKind::Encoding:
            return WindowText(row.control);
        case OptionKind::Choice: {
            const int index = static_cast<int>(SendMessageW(row.control, CB_GETCURSEL, 0, 0));
            if (index >= 0 && index < static_cast<int>(option.choices.size())) {
                return option.choices[static_cast<std::size_t>(index)].value;
            }
            return ValueOf(option);
        }
        case OptionKind::Font: {
            const int index = static_cast<int>(SendMessageW(row.control, CB_GETCURSEL, 0, 0));
            if (index <= 0) {
                return std::wstring();  // "(Automatic)".
            }
            if (row.fonts->IsHeader(index)) {
                return ValueOf(option);
            }
            return ComboItemText(row.control, index);
        }
        case OptionKind::Color:
        case OptionKind::OptColor: {
            const std::optional<COLORREF> color = row.color->Get();
            return color ? ColorText(*color) : std::wstring();
        }
        case OptionKind::Toolbar:
            return NormalizeOptionValue(option, SerializeToolbarLayout(row.toolbar->Layout()));
    }
    return ValueOf(option);
}

void OptionsDialog::UpdateRowError(Row& row) {
    const std::optional<std::wstring> error = ValidateOptionValue(*row.option, ValueOf(*row.option));
    const bool hadError = row.hasError;
    row.hasError = error.has_value();
    SetWindowTextW(row.error, error ? error->c_str() : L"");
    if (hadError != row.hasError) {
        LayoutRows();
    }
}

void OptionsDialog::OnRowEdited(Row& row) {
    if (updating_) {
        return;
    }
    SetValue(*row.option, ReadControl(row));
    UpdateRowError(row);
    UpdateStates();
}

void OptionsDialog::Step(Row& row, int delta) {
    const OptionDef& option = *row.option;
    const long long current = ParseIntInRange(ValueOf(option), option.minValue, option.maxValue)
                                  .value_or(ParseIntInRange(option.defaultValue, option.minValue, option.maxValue)
                                                .value_or(option.minValue));
    const long long next = std::clamp(current + delta, option.minValue, option.maxValue);
    SetWindowTextW(row.control, std::to_wstring(next).c_str());  // EN_CHANGE uebernimmt.
    SendMessageW(row.control, EM_SETSEL, 0, -1);
}

void OptionsDialog::BrowseLogFile(Row& row) {
    wchar_t path[MAX_PATH]{};
    wcsncpy_s(path, WindowText(row.control).c_str(), _TRUNCATE);
    std::wstring filter = LoadStr(IDS_OPTDLG_LOG_FILTER);
    std::replace(filter.begin(), filter.end(), L'|', L'\0');
    filter.push_back(L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"log";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_NOREADONLYRETURN | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetSaveFileNameW(&ofn)) {
        SetWindowTextW(row.control, path);
    }
}

void OptionsDialog::UpdateStates() {
    bool pageDefault = false;
    bool pageApplied = false;
    for (const OptionDef* option : OptionsOfGroup(static_cast<SettingsGroup>(group_))) {
        pageDefault = pageDefault || DiffersFromDefault(*option);
        pageApplied = pageApplied || DiffersFromApplied(*option);
    }
    bool allDefault = false;
    bool allApplied = false;
    for (const OptionDef& option : SettingsCatalog()) {
        allDefault = allDefault || DiffersFromDefault(option);
        allApplied = allApplied || DiffersFromApplied(option);
    }
    EnableWindow(resetPage_, pageDefault);
    EnableWindow(undoPage_, pageApplied);
    EnableWindow(resetAll_, allDefault);
    EnableWindow(undoAll_, allApplied);
    EnableWindow(apply_, allApplied);
    for (auto& row : rows_) {
        EnableWindow(row->reset, row->enabled && DiffersFromDefault(*row->option));
    }
}

void OptionsDialog::RefreshRows() {
    for (auto& row : rows_) {
        ShowValue(*row);
        const std::optional<std::wstring> error = ValidateOptionValue(*row->option, ValueOf(*row->option));
        row->hasError = error.has_value();
        SetWindowTextW(row->error, error ? error->c_str() : L"");
    }
    LayoutRows();
    UpdateStates();
}

void OptionsDialog::ResetPage(bool toDefaults) {
    std::vector<const OptionDef*> changing;
    for (const OptionDef* option : OptionsOfGroup(static_cast<SettingsGroup>(group_))) {
        if (toDefaults ? DiffersFromDefault(*option) : DiffersFromApplied(*option)) {
            changing.push_back(option);
        }
    }
    if (changing.empty()) {
        return;
    }
    const std::wstring instruction =
        FormatStr(toDefaults ? IDS_OPTDLG_RESET_PAGE_Q : IDS_OPTDLG_UNDO_PAGE_Q, GroupTitle(group_));
    if (!ConfirmWarning(hwnd_, LoadStr(IDS_OPTDLG_TITLE), instruction,
                        Format(IDS_OPTDLG_COUNT_CHANGE, static_cast<int>(changing.size())))) {
        return;
    }
    for (const OptionDef* option : changing) {
        const auto it = applied_.find(option->key);
        SetValue(*option, toDefaults || it == applied_.end() ? std::wstring(option->defaultValue) : it->second);
    }
    RefreshRows();
}

void OptionsDialog::ResetAll(bool toDefaults) {
    std::vector<const OptionDef*> changing;
    for (const OptionDef& option : SettingsCatalog()) {
        if (toDefaults ? DiffersFromDefault(option) : DiffersFromApplied(option)) {
            changing.push_back(&option);
        }
    }
    if (changing.empty()) {
        return;
    }
    if (!ConfirmWarning(hwnd_, LoadStr(IDS_OPTDLG_TITLE),
                        LoadStr(toDefaults ? IDS_OPTDLG_RESET_ALL_Q : IDS_OPTDLG_UNDO_ALL_Q),
                        Format(IDS_OPTDLG_COUNT_CHANGE, static_cast<int>(changing.size())))) {
        return;
    }
    for (const OptionDef* option : changing) {
        const auto it = applied_.find(option->key);
        SetValue(*option, toDefaults || it == applied_.end() ? std::wstring(option->defaultValue) : it->second);
    }
    RefreshRows();
}

bool OptionsDialog::CheckValid() {
    for (int group = 0; group < kSettingsGroupCount; ++group) {
        for (const OptionDef* option : OptionsOfGroup(static_cast<SettingsGroup>(group))) {
            if (!ValidateOptionValue(*option, ValueOf(*option))) {
                continue;
            }
            // Den ersten ungueltigen Wert zeigen - notfalls ohne Suchfilter.
            if (!Matches(*option)) {
                SetWindowTextW(search_, L"");
                UpdateFilter();
            }
            if (group != group_) {
                ShowGroup(group);
            }
            for (auto& row : rows_) {
                if (row->option == option) {
                    EnsureVisible(row->control);
                    SetFocus(row->color ? row->color->Combo() : row->control);
                }
            }
            ShowChoiceDialog(hwnd_, LoadStr(IDS_OPTDLG_TITLE), LoadStr(IDS_OPTDLG_INVALID_Q),
                             LoadStr(IDS_OPTDLG_INVALID_CONTENT), {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
            return false;
        }
    }
    return true;
}

bool OptionsDialog::Apply() {
    if (!CheckValid()) {
        return false;
    }
    SettingsValues values;
    for (const OptionDef& option : SettingsCatalog()) {
        values[option.key] = Canonical(option, ValueOf(option));
    }
    const SettingsValues before = CurrentSettingsValues();
    const bool saved = ActiveConfigStore().SaveOptions(values);
    SetCurrentSettings(values);
    applied_ = values;
    values_ = values;
    RefreshRows();
    if (callbacks_.applied) {
        callbacks_.applied(before, values);
    }
    if (!saved) {
        ShowChoiceDialog(hwnd_, LoadStr(IDS_OPTDLG_TITLE), LoadStr(IDS_OPTDLG_SAVE_FAILED), std::wstring(),
                         {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
    }
    return true;
}

void OptionsDialog::TryClose() {
    int total = 0;
    for (const OptionDef& option : SettingsCatalog()) {
        total += DiffersFromApplied(option) ? 1 : 0;
    }
    if (total > 0) {
        std::wstring content = Format(IDS_OPTDLG_CANCEL_CONTENT, total);
        for (int group = 0; group < kSettingsGroupCount; ++group) {
            int count = 0;
            for (const OptionDef* option : OptionsOfGroup(static_cast<SettingsGroup>(group))) {
                count += DiffersFromApplied(*option) ? 1 : 0;
            }
            if (count > 0) {
                content += L"\n" + std::wstring(kBullet) + GroupTitle(group) + L": " + std::to_wstring(count);
            }
        }
        constexpr int kDiscard = 100;
        constexpr int kBack = 101;
        const int choice = ShowChoiceDialog(hwnd_, LoadStr(IDS_OPTDLG_TITLE), LoadStr(IDS_OPTDLG_CANCEL_Q), content,
                                            {{kDiscard, LoadStr(IDS_OPTDLG_DISCARD)}, {kBack, LoadStr(IDS_OPTDLG_BACK)}},
                                            kBack, kBack, true);
        if (choice != kDiscard) {
            return;
        }
    }
    running_ = false;
}

// --- Info-Fenster ---

void OptionsDialog::ShowInfo(const OptionDef& option) {
    const std::wstring title = FormatStr(IDS_OPTDLG_INFO_TITLE, LoadStr(option.titleId));
    const std::wstring text = WithCrLf(LoadStr(option.titleId) + L"\n\n" + OptionHelpText(option));
    if (!info_) {
        // Nicht modal, gehoert dem Dialog (bleibt ueber ihm); nur eines.
        CreateWindowExW(WS_EX_TOOLWINDOW, kInfoClassName, title.c_str(),
                        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, 0, 0, Scale(hwnd_, 440),
                        Scale(hwnd_, 260), hwnd_, nullptr, instance_, this);
        if (!info_) {
            return;
        }
        RECT dialog{};
        GetWindowRect(hwnd_, &dialog);
        RECT own{};
        GetWindowRect(info_, &own);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor);
        const int width = own.right - own.left;
        const int height = own.bottom - own.top;
        // Rechts neben den Dialog, sonst in seine rechte Haelfte.
        int x = dialog.right + Scale(hwnd_, 4);
        if (x + width > monitor.rcWork.right) {
            x = std::max(static_cast<int>(monitor.rcWork.left),
                         static_cast<int>(dialog.right) - width - Scale(hwnd_, 20));
        }
        const int y = std::clamp(static_cast<int>(dialog.top + Scale(hwnd_, 60)),
                                 static_cast<int>(monitor.rcWork.top),
                                 std::max(static_cast<int>(monitor.rcWork.top),
                                          static_cast<int>(monitor.rcWork.bottom) - height));
        SetWindowPos(info_, nullptr, x, y, 0, 0, SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    SetWindowTextW(info_, title.c_str());
    SetWindowTextW(infoText_, text.c_str());
    ShowWindow(info_, SW_SHOWNA);
}

// --- Fensterprozeduren ---

bool OptionsDialog::PreTranslateMessage(MSG& msg) {
    if (info_ && (msg.hwnd == info_ || IsChild(info_, msg.hwnd))) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            DestroyWindow(info_);
            return true;
        }
        return false;
    }
    if (!hwnd_ || (msg.hwnd != hwnd_ && !IsChild(hwnd_, msg.hwnd))) {
        return false;
    }
    if (msg.message == WM_KEYDOWN) {
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        // Strg+F / Strg+E: in die Suche.
        if (control && (msg.wParam == 'F' || msg.wParam == 'E')) {
            SetFocus(search_);
            SendMessageW(search_, EM_SETSEL, 0, -1);
            return true;
        }
        // [19] Enter schliesst den Dialog nie (IsDialogMessage machte daraus
        // IDOK). Auf einem Button loest Enter ihn aus, in einer aufgeklappten
        // Combobox uebernimmt es die Auswahl; sonst (Suche: filtert ohnehin
        // laufend, Eingabefelder, Listen) wird es verschluckt.
        if (msg.wParam == VK_RETURN) {
            HWND focus = GetFocus();
            HWND combo = focus;
            for (HWND parent = GetParent(focus); parent && parent != hwnd_; parent = GetParent(parent)) {
                if (SendMessageW(parent, CB_GETDROPPEDSTATE, 0, 0) != 0) {
                    combo = parent;  // Eingabefeld einer Combobox.
                }
            }
            if (focus && SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0) != 0) {
                return false;  // an die Combobox.
            }
            // Nur Pushbuttons: bei allem anderen (auch Checkboxen) machte
            // IsDialogMessage aus Enter wieder IDOK.
            if (focus &&
                (SendMessageW(focus, WM_GETDLGCODE, 0, 0) & (DLGC_DEFPUSHBUTTON | DLGC_UNDEFPUSHBUTTON)) != 0) {
                return IsDialogMessageW(hwnd_, &msg) != FALSE;
            }
            return true;
        }
        // Esc in der Suche mit Text: erst die Suche leeren.
        if (msg.wParam == VK_ESCAPE && msg.hwnd == search_ && GetWindowTextLengthW(search_) > 0) {
            SetWindowTextW(search_, L"");
            return true;
        }
    }
    // Mausrad ueber dem Bereich: scrollen (nicht die Auswahl einer Combobox
    // aendern, ueber der die Maus gerade steht).
    if (msg.message == WM_MOUSEWHEEL && panel_) {
        POINT point{GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)};
        RECT rect{};
        GetWindowRect(panel_, &rect);
        bool dropped = false;
        for (auto& row : rows_) {
            if (row->color) {
                dropped = dropped || SendMessageW(row->color->Combo(), CB_GETDROPPEDSTATE, 0, 0) != 0;
            } else if (IsComboKind(row->option->kind)) {
                dropped = dropped || SendMessageW(row->control, CB_GETDROPPEDSTATE, 0, 0) != 0;
            }
        }
        if (PtInRect(&rect, point) && !dropped) {
            SendMessageW(panel_, WM_MOUSEWHEEL, msg.wParam, msg.lParam);
            return true;
        }
    }
    return IsDialogMessageW(hwnd_, &msg) != FALSE;
}

LRESULT CALLBACK OptionsDialog::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    OptionsDialog* self = nullptr;
    if (msg == WM_NCCREATE) {
        self = static_cast<OptionsDialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<OptionsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        const LRESULT result = self->WndProc(msg, wParam, lParam);
        if (msg == WM_NCDESTROY) {
            self->hwnd_ = nullptr;
            self->panel_ = nullptr;
        }
        return result;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT OptionsDialog::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            Layout();
            return 0;
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->CtlID == static_cast<UINT>(kIdWarning)) {
                DrawWarning(*item);
                return TRUE;
            }
            break;
        }
        case WM_GETMINMAXINFO: {
            if (panel_) {
                const SIZE minimum = MinClientSize();
                RECT frame{0, 0, minimum.cx, minimum.cy};
                AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
                auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
                info->ptMinTrackSize.x = frame.right - frame.left;
                info->ptMinTrackSize.y = frame.bottom - frame.top;
            }
            return 0;
        }
        case WM_CLOSE:
            TryClose();
            return 0;
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            switch (id) {
                case IDOK:
                    if (Apply()) {
                        running_ = false;
                    }
                    return 0;
                case kIdApply:
                    Apply();
                    return 0;
                case IDCANCEL:
                    TryClose();
                    return 0;
                case kIdGroups:
                    if (code == LBN_SELCHANGE && !updating_) {
                        ShowGroup(static_cast<int>(SendMessageW(groups_, LB_GETCURSEL, 0, 0)));
                    }
                    return 0;
                case kIdSearch:
                    if (code == EN_CHANGE) {
                        UpdateFilter();
                    }
                    return 0;
                case kIdClear:
                    SetWindowTextW(search_, L"");
                    SetFocus(search_);
                    return 0;
                case kIdMode:
                case kIdDisplay:
                    if (code == CBN_SELCHANGE) {
                        UpdateFilter();
                    }
                    return 0;
                case kIdResetPage:
                    ResetPage(true);
                    return 0;
                case kIdUndoPage:
                    ResetPage(false);
                    return 0;
                case kIdResetAll:
                    ResetAll(true);
                    return 0;
                case kIdUndoAll:
                    ResetAll(false);
                    return 0;
                default:
                    break;
            }
            break;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

void OptionsDialog::OnPanelCommand(int id, int code, HWND) {
    Row* row = RowOfId(id);
    if (!row) {
        return;
    }
    const int part = (id - kRowIdBase) % kRowIdStride;
    const OptionDef& option = *row->option;
    switch (part) {
        case kPartControl:
            switch (option.kind) {
                case OptionKind::Bool:
                    if (code == BN_CLICKED) {
                        OnRowEdited(*row);
                    }
                    break;
                case OptionKind::Int:
                case OptionKind::Text:
                case OptionKind::ByteSize:
                case OptionKind::LogFile:
                    if (code == EN_CHANGE) {
                        OnRowEdited(*row);
                    }
                    break;
                case OptionKind::Choice:
                    if (code == CBN_SELCHANGE) {
                        OnRowEdited(*row);
                    }
                    break;
                case OptionKind::Encoding:
                    if (code == CBN_EDITCHANGE) {
                        OnRowEdited(*row);
                    } else if (code == CBN_SELCHANGE && !updating_) {
                        // Das Eingabefeld zeigt die Auswahl erst danach.
                        const int index = static_cast<int>(SendMessageW(row->control, CB_GETCURSEL, 0, 0));
                        if (index >= 0) {
                            SetValue(option, ComboItemText(row->control, index));
                            UpdateRowError(*row);
                            UpdateStates();
                        }
                    }
                    break;
                case OptionKind::Font:
                    if (code == CBN_SETFOCUS || code == CBN_DROPDOWN) {
                        row->fonts->EnsureFilled();
                    } else if (code == CBN_SELCHANGE && !updating_) {
                        if (row->fonts->SettleSelection() < 0) {
                            ShowValue(*row);
                        } else {
                            OnRowEdited(*row);
                        }
                    }
                    break;
                default:
                    break;
            }
            break;
        case kPartBrowse:
            if (code == BN_CLICKED) {
                BrowseLogFile(*row);
            }
            break;
        case kPartInfo:
            if (code == BN_CLICKED) {
                ShowInfo(option);
            }
            break;
        case kPartReset:
            if (code == BN_CLICKED) {
                SetValue(option, option.defaultValue);
                ShowValue(*row);
                UpdateRowError(*row);
                UpdateStates();
                // Der Button wird gesperrt - den Fokus nicht verlieren.
                SetFocus(row->color     ? row->color->Combo()
                         : row->toolbar ? row->toolbar->FirstControl()
                                        : row->control);
            }
            break;
        case kPartTitle:
            // Klick auf den Titel einer Checkbox schaltet sie um.
            if (code == STN_CLICKED && option.kind == OptionKind::Bool && row->enabled) {
                SendMessageW(row->control, BM_SETCHECK,
                             SendMessageW(row->control, BM_GETCHECK, 0, 0) == BST_CHECKED ? BST_UNCHECKED : BST_CHECKED,
                             0);
                SetFocus(row->control);
                OnRowEdited(*row);
            }
            break;
        default:
            break;
    }
}

LRESULT CALLBACK OptionsDialog::StaticPanelProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    OptionsDialog* self = nullptr;
    if (msg == WM_NCCREATE) {
        self = static_cast<OptionsDialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<OptionsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self && self->panel_ == hwnd) {
        return self->PanelProc(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT OptionsDialog::PanelProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            LayoutRows();
            return 0;
        case WM_COMMAND:
            OnPanelCommand(LOWORD(wParam), HIWORD(wParam), reinterpret_cast<HWND>(lParam));
            return 0;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->code == UDN_DELTAPOS) {
                if (Row* row = RowOfId(static_cast<int>(header->idFrom))) {
                    Step(*row, reinterpret_cast<const NMUPDOWN*>(lParam)->iDelta);
                }
                return 1;  // Position des Up/Down selbst bleibt.
            }
            break;
        }
        case WM_CTLCOLORSTATIC: {
            HWND control = reinterpret_cast<HWND>(lParam);
            for (auto& row : rows_) {
                if (row->error == control) {
                    HDC dc = reinterpret_cast<HDC>(wParam);
                    HIGHCONTRASTW contrast{sizeof(contrast)};
                    const bool high = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                                      (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
                    SetTextColor(dc, high ? GetSysColor(COLOR_WINDOWTEXT) : RGB(192, 0, 0));
                    SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
                    return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
                }
            }
            break;
        }
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            // Wie FontComboSupport::Measure() (die Zeile gibt es beim Anlegen
            // der Combobox noch nicht).
            item->itemHeight = static_cast<UINT>(textHeight_ + (item->itemID == static_cast<UINT>(-1) ? 2 : 6));
            return TRUE;
        }
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (Row* row = RowOfId(static_cast<int>(item->CtlID)); row && row->fonts) {
                row->fonts->Draw(*item);
                return TRUE;
            }
            break;
        }
        case WM_VSCROLL: {
            RECT client{};
            GetClientRect(panel_, &client);
            int position = scroll_;
            switch (LOWORD(wParam)) {
                case SB_LINEUP: position -= rowHeight_ / 2; break;
                case SB_LINEDOWN: position += rowHeight_ / 2; break;
                case SB_PAGEUP: position -= client.bottom - rowHeight_; break;
                case SB_PAGEDOWN: position += client.bottom - rowHeight_; break;
                case SB_TOP: position = 0; break;
                case SB_BOTTOM: position = contentHeight_; break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: {
                    SCROLLINFO info{};
                    info.cbSize = sizeof(info);
                    info.fMask = SIF_TRACKPOS;
                    GetScrollInfo(panel_, SB_VERT, &info);
                    position = info.nTrackPos;
                    break;
                }
                default: break;
            }
            ScrollTo(position);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            UINT lines = 3;
            SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            const int step = static_cast<int>(std::clamp(lines, 1u, 10u)) * rowHeight_ / 2;
            ScrollTo(scroll_ - MulDiv(delta, step, WHEEL_DELTA));
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(panel_, msg, wParam, lParam);
}

LRESULT CALLBACK OptionsDialog::StaticInfoProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    OptionsDialog* self = nullptr;
    if (msg == WM_NCCREATE) {
        self = static_cast<OptionsDialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->info_ = hwnd;
    } else {
        self = reinterpret_cast<OptionsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    switch (msg) {
        case WM_CREATE:
            if (self) {
                self->infoText_ = CreateWindowExW(
                    WS_EX_CLIENTEDGE, WC_EDITW, L"",
                    WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 0, 0, hwnd,
                    nullptr, self->instance_, nullptr);
                SendMessageW(self->infoText_, WM_SETFONT, reinterpret_cast<WPARAM>(self->uiFont_), FALSE);
            }
            return 0;
        case WM_SIZE:
            if (self && self->infoText_) {
                const int margin = Scale(hwnd, 4);
                SetWindowPos(self->infoText_, nullptr, margin, margin, std::max(0, LOWORD(lParam) - 2 * margin),
                             std::max(0, HIWORD(lParam) - 2 * margin), SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        case WM_NCDESTROY:
            if (self) {
                self->info_ = nullptr;
                self->infoText_ = nullptr;
            }
            break;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace avtail
