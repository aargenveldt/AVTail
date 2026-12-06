#include "FilterGroupDialog.h"

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <cwchar>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ChoiceDialog.h"
#include "FilterProgram.h"
#include "GroupElementListView.h"
#include "GutterSymbols.h"
#include "Matcher.h"
#include "PathMacros.h"
#include "SearchInput.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFilterGroupDialog";
constexpr wchar_t kInfoClassName[] = L"AVTailFilterGroupMacroInfo";
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;

enum : int {
    kIdList = 100,
    kIdKindList,
    kIdKindScoped,
    kIdName,
    kIdDescription,
    kIdAdd,
    kIdApply,
    kIdDelete,
    kIdClear,
    kIdMoveUp,
    kIdMoveDown,
    kIdElementDescription,
    kIdMacro,
    kIdMacroInfo,
    kIdMacroInsert,
    kIdMaxLines,
    kIdSingleOpen,
    kIdFavorite,
    kIdStatus,
    kIdToggleTerminator,
    kIdNew,
    kIdSaveAsNew,
};
constexpr int kButtonCount = 6;  // Add, Update, Delete, Clear, Move up, Move down.

// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 8;
constexpr int kLabelGap = 2;
const COLORREF kErrorColor = RGB(192, 0, 0);
// Trennlinie der Makroliste ([20] "Makro-Eingabehilfe").
constexpr wchar_t kSeparator[] = L"\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500";

// Wie in Fast Open ([13]): Beschreibung je Makro, ueber den Namen.
struct MacroText {
    const wchar_t* name;
    UINT item;
    UINT info;
    bool timeFormat;
};
constexpr MacroText kMacroTexts[] = {
    {L"DATE", IDS_FO_MACRO_DATE_ITEM, IDS_FO_MACRO_DATE_INFO, false},
    {L"TIMESTAMP", IDS_FO_MACRO_TIMESTAMP_ITEM, IDS_FO_MACRO_TIMESTAMP_INFO, true},
    {L"TIMESTAMPUTC", IDS_FO_MACRO_UTC_ITEM, IDS_FO_MACRO_UTC_INFO, true},
};

const MacroText* FindMacroText(const wchar_t* name) {
    for (const MacroText& text : kMacroTexts) {
        if (wcscmp(text.name, name) == 0) {
            return &text;
        }
    }
    return nullptr;
}

std::wstring Printf2(UINT id, const std::wstring& a, const std::wstring& b) {
    wchar_t buffer[2048]{};
    swprintf_s(buffer, LoadStr(id).c_str(), a.c_str(), b.c_str());
    return buffer;
}

std::wstring WithCrLf(const std::wstring& text) {
    std::wstring result;
    result.reserve(text.size() + 16);
    for (const wchar_t ch : text) {
        if (ch == L'\n') {
            result += L"\r\n";
        } else {
            result += ch;
        }
    }
    return result;
}

void Place(HWND hwnd, int x, int y, int width, int height) {
    SetWindowPos(hwnd, nullptr, x, y, std::max(0, width), std::max(0, height), SWP_NOZORDER | SWP_NOACTIVATE);
}

class Dialog {
public:
    explicit Dialog(const FilterGroupDialog::Params& params)
        : instance_(params.instance),
          owner_(params.owner),
          uiFont_(params.uiFont),
          inputFont_(params.inputFont),
          history_(params.history),
          initial_(params.initial),
          favoriteOption_(params.favoriteOption),
          defaultMaxLines_(std::clamp(params.defaultMaxLines, 1, static_cast<int>(kMaxScopedMaxLines))),
          titleSuffix_(params.titleSuffix) {}
    ~Dialog() {
        if (infoIcon_) {
            DestroyIcon(infoIcon_);
        }
    }

    // Modal: eigene Nachrichtenschleife, der Besitzer ist gesperrt.
    std::optional<FilterGroupDialog::Result> Run();
    // Nicht modal ([20] Nachtrag): `onResult` bei OK bzw. "Save as new".
    bool ShowModeless(FilterGroupDialog::ResultCallback onResult);
    HWND Handle() const { return hwnd_; }
    bool Owns(HWND hwnd) const;
    bool PreTranslate(MSG& msg);
    // Schliessen ohne Uebernahme (wie Cancel).
    void Cancel() { Finish(std::nullopt); }

private:
    struct MacroItem {
        std::wstring label;
        std::wstring insert;  // leer = Trennlinie.
        std::wstring title;   // Titel des Infofensters.
        std::wstring help;
    };

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK InfoWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    int Scale(int px) const { return MulDiv(px, dpi_, 96); }
    HWND Control(const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0);
    void CreateControls();
    int Arrange(int width, int height, bool apply);
    void Layout();
    bool Create();
    // Ende des Dialogs: modal Ergebnis ablegen und die Schleife beenden;
    // nicht modal Ergebnis melden und das Fenster schliessen.
    void Finish(std::optional<FilterGroupDialog::Result> result);

    GroupShape Shape() const;
    // Position, fuer die die Eingabe gilt: das aktuelle Element, solange sie
    // dessen Text zeigt (Update), sonst die Stelle, an der Add einfuegt.
    int InputPosition() const;
    int AddPosition() const { return current_ >= 0 ? current_ + 1 : static_cast<int>(elements_.size()); }
    ScopedRole RoleAt(int index, std::size_t count) const;
    void Refresh();
    void UpdateButtons();
    void UpdateInvertLock();
    void UpdateStatus();
    void ShowStatus(const std::wstring& text, bool error);
    void UpdateScopedControls();
    void SetScoped(bool scoped);
    void LoadInput(const FilterEntry& entry);
    void SelectElement(int index);
    FilterEntry InputEntry() const;
    std::optional<std::wstring> CheckInput(int position) const;

    bool Add();
    bool Apply();
    bool ApplyOrAdd();
    void Delete();
    void Clear();
    void Move(bool up);
    void ToggleTerminator();
    void ShowListMenu(POINT screen);

    void RefreshMacros();
    const MacroItem* SelectedMacro() const;
    void OnMacroSelChange();
    void OnInsertMacro();
    void OnMacroInfo();
    void UpdateInfoWindow();
    void LayoutInfoWindow();

    FilterGroup BuildGroup() const;
    bool HasUnappliedInput() const;
    // [20] Nachtrag: neue, leere Gruppe.
    void New();
    // OK bzw. "Save as new" (`saveAsNew`).
    void OnOk(bool saveAsNew);
    // Rueckfragen zum Namen; false = abgebrochen. `asNew` kann sich aendern.
    bool ResolveName(FilterGroup& group, bool& asNew);

    std::wstring EditText(HWND edit) const;

    HINSTANCE instance_ = nullptr;
    HWND owner_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    FilterLibrary* history_ = nullptr;
    FilterGroup initial_;
    FilterGroupDialog::FavoriteOption favoriteOption_;
    int defaultMaxLines_ = static_cast<int>(kDefaultScopedMaxLines);
    std::wstring titleSuffix_;
    bool modeless_ = false;
    FilterGroupDialog::ResultCallback onResult_;
    // Nach "New": der Ausgangsstand ist leer, OK legt eine neue Gruppe an.
    bool startedNew_ = false;

    HWND hwnd_ = nullptr;
    bool running_ = false;
    std::optional<FilterGroupDialog::Result> result_;
    int dpi_ = 96;
    int textHeight_ = 16;
    int editHeight_ = 22;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;

    HWND kindList_ = nullptr;
    HWND kindScoped_ = nullptr;
    HWND nameLabel_ = nullptr;
    HWND name_ = nullptr;
    HWND descriptionLabel_ = nullptr;
    HWND description_ = nullptr;
    GroupElementListView list_;
    HWND buttons_[kButtonCount] = {};
    std::unique_ptr<SearchInput> input_;
    HWND status_ = nullptr;
    HWND elementDescriptionLabel_ = nullptr;
    HWND elementDescription_ = nullptr;
    HWND macroLabel_ = nullptr;
    HWND macroCombo_ = nullptr;
    HWND macroInfo_ = nullptr;
    HWND macroInsert_ = nullptr;
    HWND maxLinesLabel_ = nullptr;
    HWND maxLines_ = nullptr;
    HWND singleOpen_ = nullptr;
    HWND favorite_ = nullptr;
    HWND new_ = nullptr;
    HWND saveAsNew_ = nullptr;
    HWND ok_ = nullptr;
    HWND cancel_ = nullptr;
    HWND tip_ = nullptr;
    std::wstring tipText_;
    HICON infoIcon_ = nullptr;
    HWND infoWindow_ = nullptr;
    HWND infoEdit_ = nullptr;
    HWND infoClose_ = nullptr;

    std::vector<FilterEntry> elements_;
    std::vector<bool> marked_;
    int current_ = -1;
    bool scoped_ = false;
    bool hasTerminator_ = false;
    std::vector<MacroItem> macroItems_;
    int lastMacroSel_ = 0;
    std::wstring statusText_;
    bool statusError_ = false;
    bool updating_ = false;
};

HWND Dialog::Control(const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle) {
    HWND hwnd = CreateWindowExW(exStyle, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    return hwnd;
}

bool Dialog::Create() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &Dialog::StaticWndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        WNDCLASSEXW info = wc;
        info.style = 0;
        info.lpfnWndProc = &Dialog::InfoWndProc;
        info.lpszClassName = kInfoClassName;
        RegisterClassExW(&info);
        registered = true;
    }
    const std::wstring title = LoadStr(IDS_GD_TITLE) + (titleSuffix_.empty() ? L"" : L" - " + titleSuffix_);
    CreateWindowExW(kExStyle, kClassName, title.c_str(), kStyle, 0, 0, 100, 100, owner_, nullptr, instance_, this);
    if (!hwnd_) {
        return false;
    }
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, 0);
    CreateControls();

    // Ausgangsstand.
    updating_ = true;
    elements_ = initial_.entries;
    elements_.erase(std::remove_if(elements_.begin(), elements_.end(),
                                   [](const FilterEntry& entry) { return entry.text.empty(); }),
                    elements_.end());
    marked_.assign(elements_.size(), false);
    scoped_ = initial_.IsScoped();
    hasTerminator_ = scoped_ && initial_.hasTerminator;
    SetWindowTextW(name_, initial_.name.c_str());
    SetWindowTextW(description_, initial_.description.c_str());
    const int maxLines = initial_.maxLines != 0 ? static_cast<int>(initial_.maxLines) : defaultMaxLines_;
    SetWindowTextW(maxLines_, std::to_wstring(maxLines).c_str());
    Button_SetCheck(singleOpen_, initial_.singleOpen ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(kindList_, scoped_ ? BST_UNCHECKED : BST_CHECKED);
    Button_SetCheck(kindScoped_, scoped_ ? BST_CHECKED : BST_UNCHECKED);
    updating_ = false;
    current_ = elements_.empty() ? -1 : 0;
    if (current_ >= 0) {
        LoadInput(elements_.front());
    }
    Refresh();

    // Mittig ueber dem Besitzer.
    RECT ownerRect{};
    GetWindowRect(owner_, &ownerRect);
    const int minHeight = Arrange(Scale(640), 0, false) + 6 * list_.StandardRowHeight() + list_.FrameHeight();
    RECT frame{0, 0, Scale(720), minHeight + 3 * list_.StandardRowHeight()};
    AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    SetWindowPos(hwnd_, nullptr, (ownerRect.left + ownerRect.right - width) / 2,
                 std::max(0L, (ownerRect.top + ownerRect.bottom - height) / 2), width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();
    SendMessageW(hwnd_, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    return true;
}

bool Dialog::ShowModeless(FilterGroupDialog::ResultCallback onResult) {
    modeless_ = true;
    onResult_ = std::move(onResult);
    if (!Create()) {
        return false;
    }
    ShowWindow(hwnd_, SW_SHOW);
    input_->Focus();
    return true;
}

bool Dialog::Owns(HWND hwnd) const {
    if (!hwnd) {
        return false;
    }
    return (hwnd_ && (hwnd == hwnd_ || IsChild(hwnd_, hwnd))) ||
           (infoWindow_ && (hwnd == infoWindow_ || IsChild(infoWindow_, hwnd)));
}

void Dialog::Finish(std::optional<FilterGroupDialog::Result> result) {
    if (infoWindow_) {
        DestroyWindow(infoWindow_);
    }
    if (!modeless_) {
        result_ = std::move(result);
        running_ = false;
        return;
    }
    if (result && onResult_) {
        const FilterGroupDialog::ResultCallback callback = onResult_;
        callback(*result);
    }
    const HWND owner = owner_;
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    if (owner && IsWindow(owner)) {
        SetActiveWindow(owner);
    }
}

std::optional<FilterGroupDialog::Result> Dialog::Run() {
    if (!Create()) {
        return std::nullopt;
    }
    EnableWindow(owner_, FALSE);
    ShowWindow(hwnd_, SW_SHOW);
    input_->Focus();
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
    EnableWindow(owner_, TRUE);
    SetActiveWindow(owner_);
    if (infoWindow_) {
        DestroyWindow(infoWindow_);
    }
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    return result_;
}

void Dialog::CreateControls() {
    HDC dc = GetDC(hwnd_);
    dpi_ = GetDeviceCaps(dc, LOGPIXELSY);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    textHeight_ = metrics.tmHeight;
    const UINT buttonTexts[kButtonCount] = {IDS_HL_ADD, IDS_HL_APPLY, IDS_HL_DELETE,
                                            IDS_HL_CLEAR, IDS_HL_MOVE_UP, IDS_HL_MOVE_DOWN};
    int widest = 0;
    for (UINT id : {IDS_HL_ADD, IDS_HL_APPLY, IDS_HL_DELETE, IDS_HL_CLEAR, IDS_HL_MOVE_UP, IDS_HL_MOVE_DOWN, IDS_HL_OK,
                    IDS_HL_CANCEL, IDS_FO_MACRO_INSERT, IDS_GD_NEW, IDS_GD_SAVE_AS_NEW}) {
        RECT rect{};
        const std::wstring text = LoadStr(id);
        DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE);
        widest = std::max(widest, static_cast<int>(rect.right));
    }
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    buttonWidth_ = std::max(Scale(75), widest + Scale(24));
    buttonHeight_ = textHeight_ + Scale(10);
    editHeight_ = textHeight_ + 2 * GetSystemMetrics(SM_CYEDGE) + 4;

    // Reihenfolge = Tab-Reihenfolge.
    kindList_ = Control(WC_BUTTONW, LoadStr(IDS_GD_KIND_LIST), WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON, kIdKindList);
    kindScoped_ = Control(WC_BUTTONW, LoadStr(IDS_GD_KIND_SCOPED), BS_AUTORADIOBUTTON, kIdKindScoped);
    new_ = Control(WC_BUTTONW, LoadStr(IDS_GD_NEW), WS_TABSTOP | WS_GROUP | BS_PUSHBUTTON, kIdNew);
    nameLabel_ = Control(WC_STATICW, LoadStr(IDS_FV_NAME_LABEL), WS_GROUP | SS_LEFT, -1);
    name_ = Control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdName, WS_EX_CLIENTEDGE);
    descriptionLabel_ = Control(WC_STATICW, LoadStr(IDS_FV_DESCRIPTION_LABEL), SS_LEFT, -1);
    description_ = Control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdDescription, WS_EX_CLIENTEDGE);

    list_.Create(hwnd_, instance_, kIdList, uiFont_, inputFont_);
    list_.SetSelectCallback([this](int index) { SelectElement(index); });
    list_.SetMarkCallback([this](int index) {
        if (index < 0) {
            const bool all = !marked_.empty() && std::all_of(marked_.begin(), marked_.end(), [](bool b) { return b; });
            std::fill(marked_.begin(), marked_.end(), !all);
        } else if (index < static_cast<int>(marked_.size())) {
            marked_[static_cast<std::size_t>(index)] = !marked_[static_cast<std::size_t>(index)];
        }
        Refresh();
    });
    list_.SetTerminatorToggleCallback([this]() { ToggleTerminator(); });

    for (int i = 0; i < kButtonCount; ++i) {
        buttons_[i] = Control(WC_BUTTONW, LoadStr(buttonTexts[i]), WS_TABSTOP | BS_PUSHBUTTON, kIdAdd + i);
    }

    input_ = std::make_unique<SearchInput>();
    SearchInput::Config config;
    config.inputTipId = IDS_GD_INPUT_TIP;
    config.listTipId = IDS_FV_HISTORY_TIP;
    config.labelId = IDS_FV_INPUT_LABEL;
    input_->Create(hwnd_, instance_, uiFont_, inputFont_, config);
    input_->SetLibrary(history_);
    input_->SetEventCallback([this](SearchInput::Event event) {
        if (updating_) {
            return;
        }
        if (event == SearchInput::Event::Submit) {
            ApplyOrAdd();
        }
        UpdateInvertLock();
        RefreshMacros();
        UpdateStatus();
        UpdateButtons();
    });
    status_ = Control(WC_STATICW, L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX | SS_NOTIFY, kIdStatus);
    elementDescriptionLabel_ = Control(WC_STATICW, LoadStr(IDS_GD_ELEMENT_DESCRIPTION), SS_LEFT, -1);
    elementDescription_ = Control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdElementDescription, WS_EX_CLIENTEDGE);

    macroLabel_ = Control(WC_STATICW, LoadStr(IDS_GD_MACRO_LABEL), SS_LEFT, -1);
    macroCombo_ = Control(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, kIdMacro);
    macroInfo_ = Control(WC_BUTTONW, L"", WS_TABSTOP | BS_PUSHBUTTON | BS_ICON, kIdMacroInfo);
    const int iconSize = GetSystemMetrics(SM_CXSMICON);
    if (SUCCEEDED(LoadIconWithScaleDown(nullptr, IDI_INFORMATION, iconSize, iconSize, &infoIcon_)) && infoIcon_) {
        SendMessageW(macroInfo_, BM_SETIMAGE, IMAGE_ICON, reinterpret_cast<LPARAM>(infoIcon_));
    } else {
        SetWindowTextW(macroInfo_, L"i");
    }
    macroInsert_ = Control(WC_BUTTONW, LoadStr(IDS_FO_MACRO_INSERT), WS_TABSTOP | BS_PUSHBUTTON, kIdMacroInsert);

    maxLinesLabel_ = Control(WC_STATICW, LoadStr(IDS_GD_MAX_LINES), SS_LEFT, -1);
    maxLines_ = Control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER, kIdMaxLines, WS_EX_CLIENTEDGE);
    SendMessageW(maxLines_, EM_SETLIMITTEXT, 8, 0);
    singleOpen_ = Control(WC_BUTTONW, LoadStr(IDS_GD_SINGLE_OPEN), WS_TABSTOP | BS_AUTOCHECKBOX, kIdSingleOpen);

    if (favoriteOption_ != FilterGroupDialog::FavoriteOption::None) {
        favorite_ = Control(WC_BUTTONW,
                            LoadStr(favoriteOption_ == FilterGroupDialog::FavoriteOption::Update ? IDS_GD_UPDATE_FAVORITE
                                                                                                 : IDS_GD_SAVE_FAVORITE),
                            WS_TABSTOP | BS_AUTOCHECKBOX, kIdFavorite);
    }
    saveAsNew_ = Control(WC_BUTTONW, LoadStr(IDS_GD_SAVE_AS_NEW), WS_TABSTOP | BS_PUSHBUTTON, kIdSaveAsNew);
    ok_ = Control(WC_BUTTONW, LoadStr(IDS_HL_OK), WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK);
    cancel_ = Control(WC_BUTTONW, LoadStr(IDS_HL_CANCEL), WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);

    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                           CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance_,
                           nullptr);
    SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, Scale(560));
    SendMessageW(tip_, TTM_SETDELAYTIME, TTDT_AUTOPOP, MAKELPARAM(32000, 0));
    for (HWND tool : {status_, macroCombo_, macroInfo_, macroInsert_, maxLines_, singleOpen_, elementDescription_,
                      kindList_, kindScoped_, new_, saveAsNew_}) {
        TOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
        info.hwnd = hwnd_;
        info.uId = reinterpret_cast<UINT_PTR>(tool);
        info.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    }
}

int Dialog::Arrange(int width, int height, bool apply) {
    const int margin = Scale(kMargin);
    const int gap = Scale(kGap);
    const int labelGap = Scale(kLabelGap);
    const int inner = std::max(1, width - 2 * margin);
    const int rowHeight = std::max(editHeight_, buttonHeight_);
    const int inputHeight = input_->Height(true);
    const int fixed = margin + rowHeight + gap                     // Typauswahl
                      + textHeight_ + labelGap + editHeight_ + gap  // Name, Beschreibung
                      + gap + buttonHeight_ + gap                   // Liste | Buttons
                      + inputHeight + textHeight_ + labelGap + gap  // Eingabe, Status
                      + rowHeight + gap                             // Beschreibung des Elements
                      + rowHeight + gap                             // Makros
                      + rowHeight + gap                             // Scoped group
                      + buttonHeight_ + margin;                     // OK, Cancel
    if (!apply) {
        return fixed;
    }
    auto textWidth = [this](HWND hwnd) {
        const int length = GetWindowTextLengthW(hwnd);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        text.resize(static_cast<std::size_t>(GetWindowTextW(hwnd, text.data(), length + 1)));
        HDC dc = GetDC(hwnd_);
        HGDIOBJ old = SelectObject(dc, uiFont_);
        RECT rect{};
        DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE);
        SelectObject(dc, old);
        ReleaseDC(hwnd_, dc);
        return static_cast<int>(rect.right);
    };
    const int check = GetSystemMetrics(SM_CXMENUCHECK) + Scale(8);

    int y = margin;
    const int listRadio = textWidth(kindList_) + check;
    Place(kindList_, margin, y + (rowHeight - textHeight_) / 2 - 1, listRadio, textHeight_ + 2);
    Place(kindScoped_, margin + listRadio + Scale(16), y + (rowHeight - textHeight_) / 2 - 1,
          textWidth(kindScoped_) + check, textHeight_ + 2);
    Place(new_, margin + inner - buttonWidth_, y + (rowHeight - buttonHeight_) / 2, buttonWidth_, buttonHeight_);
    y += rowHeight + gap;

    // Name und Beschreibung: 1:2.
    const int nameWidth = std::max(Scale(80), (inner - gap) / 3);
    const int descriptionX = margin + nameWidth + gap;
    const int descriptionWidth = std::max(1, inner - nameWidth - gap);
    Place(nameLabel_, margin, y, nameWidth, textHeight_);
    Place(descriptionLabel_, descriptionX, y, descriptionWidth, textHeight_);
    y += textHeight_ + labelGap;
    Place(name_, margin, y, nameWidth, editHeight_);
    Place(description_, descriptionX, y, descriptionWidth, editHeight_);
    y += editHeight_ + gap;

    const int listHeight = std::max(list_.StandardRowHeight() + list_.FrameHeight(), height - fixed);
    Place(list_.Handle(), margin, y, inner, listHeight);
    y += listHeight + gap;

    const int buttonGapMin = Scale(8);
    const int buttonGap =
        std::clamp((inner - kButtonCount * buttonWidth_) / (kButtonCount - 1), buttonGapMin, buttonWidth_ / 2);
    const int buttonsWidth = kButtonCount * buttonWidth_ + (kButtonCount - 1) * buttonGap;
    int x = margin + std::max(0, (inner - buttonsWidth) / 2);
    for (HWND button : buttons_) {
        Place(button, x, y, buttonWidth_, buttonHeight_);
        x += buttonWidth_ + buttonGap;
    }
    y += buttonHeight_ + gap;

    input_->SetBounds(margin, y, inner, true);
    y += inputHeight;
    Place(status_, margin, y + labelGap / 2, inner, textHeight_);
    y += textHeight_ + labelGap + gap;

    const int labelWidth = std::max({textWidth(elementDescriptionLabel_), textWidth(macroLabel_),
                                     textWidth(maxLinesLabel_)}) + Scale(8);
    const int fieldX = margin + labelWidth;
    const int fieldWidth = std::max(1, inner - labelWidth);
    const int labelOffset = (rowHeight - textHeight_) / 2;
    Place(elementDescriptionLabel_, margin, y + labelOffset, labelWidth, textHeight_);
    Place(elementDescription_, fieldX, y + (rowHeight - editHeight_) / 2, fieldWidth, editHeight_);
    y += rowHeight + gap;

    const int infoSize = editHeight_;
    const int comboWidth = std::max(Scale(120), fieldWidth - infoSize - buttonWidth_ - 2 * gap);
    Place(macroLabel_, margin, y + labelOffset, labelWidth, textHeight_);
    const int itemHeight = static_cast<int>(SendMessageW(macroCombo_, CB_GETITEMHEIGHT, 0, 0));
    Place(macroCombo_, fieldX, y + (rowHeight - editHeight_) / 2, comboWidth, editHeight_ + 12 * itemHeight);
    Place(macroInfo_, fieldX + comboWidth + gap, y + (rowHeight - infoSize) / 2, infoSize, infoSize);
    Place(macroInsert_, fieldX + comboWidth + gap + infoSize + gap, y + (rowHeight - buttonHeight_) / 2, buttonWidth_,
          buttonHeight_);
    y += rowHeight + gap;

    Place(maxLinesLabel_, margin, y + labelOffset, labelWidth, textHeight_);
    const int maxLinesWidth = Scale(80);
    Place(maxLines_, fieldX, y + (rowHeight - editHeight_) / 2, maxLinesWidth, editHeight_);
    Place(singleOpen_, fieldX + maxLinesWidth + Scale(16), y + labelOffset - 1, textWidth(singleOpen_) + check,
          textHeight_ + 2);
    y += rowHeight + gap;

    if (favorite_) {
        Place(favorite_, margin, y + (buttonHeight_ - textHeight_) / 2 - 1, textWidth(favorite_) + check,
              textHeight_ + 2);
    }
    Place(cancel_, margin + inner - buttonWidth_, y, buttonWidth_, buttonHeight_);
    Place(ok_, margin + inner - 2 * buttonWidth_ - gap, y, buttonWidth_, buttonHeight_);
    const int saveAsNewWidth = std::max(buttonWidth_, textWidth(saveAsNew_) + Scale(24));
    Place(saveAsNew_, margin + inner - 2 * buttonWidth_ - 2 * gap - saveAsNewWidth, y, saveAsNewWidth, buttonHeight_);
    return fixed;
}

void Dialog::Layout() {
    RECT client{};
    GetClientRect(hwnd_, &client);
    Arrange(client.right, client.bottom, true);
    // Flache Toolbars zeichnen ihren Hintergrund nicht selbst (wie im
    // Favoriten-Dialog).
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

int Dialog::InputPosition() const {
    if (current_ >= 0 && current_ < static_cast<int>(elements_.size()) && !input_->ShowsMultiGroup() &&
        input_->Entry().text == elements_[static_cast<std::size_t>(current_)].text) {
        return current_;
    }
    return AddPosition();
}

GroupShape Dialog::Shape() const {
    GroupShape shape;
    shape.kind = scoped_ ? FilterGroupKind::Scoped : FilterGroupKind::List;
    shape.count = elements_.size();
    shape.hasTerminator = scoped_ && hasTerminator_;
    return shape;
}

ScopedRole Dialog::RoleAt(int index, std::size_t count) const {
    if (!scoped_) {
        return ScopedRole::General;
    }
    return ScopedRoleOf(static_cast<std::size_t>(index), count, hasTerminator_);
}

void Dialog::Refresh() {
    if (current_ >= static_cast<int>(elements_.size())) {
        current_ = static_cast<int>(elements_.size()) - 1;
    }
    marked_.resize(elements_.size(), false);
    list_.SetEntries(elements_, Shape(), current_, marked_);
    UpdateScopedControls();
    UpdateInvertLock();
    RefreshMacros();
    UpdateButtons();
    UpdateStatus();
}

void Dialog::UpdateButtons() {
    const bool hasText = !input_->Entry().text.empty();
    const bool anyMarked = std::find(marked_.begin(), marked_.end(), true) != marked_.end();
    const int count = static_cast<int>(elements_.size());
    const bool enabled[kButtonCount] = {
        hasText && count < static_cast<int>(kMaxFilterExpressions),
        hasText && current_ >= 0 && !input_->ShowsMultiGroup(),
        anyMarked || current_ >= 0,
        count > 0,
        current_ > 0,
        current_ >= 0 && current_ + 1 < count,
    };
    for (int i = 0; i < kButtonCount; ++i) {
        if (!enabled[i] && GetFocus() == buttons_[i]) {
            SetFocus(list_.Handle());
        }
        EnableWindow(buttons_[i], enabled[i]);
    }
}

void Dialog::UpdateInvertLock() {
    // [20]: "Invert match" bei Trigger und Terminator gesperrt - fuer das
    // Element, das Update aendert bzw. das Add einfuegt.
    const int index = InputPosition();
    const std::size_t count = index == current_ ? elements_.size() : elements_.size() + 1;
    input_->SetInvertLocked(scoped_ && RoleAt(index, count) != ScopedRole::General);
}

void Dialog::UpdateScopedControls() {
    for (HWND control : {maxLinesLabel_, maxLines_, singleOpen_}) {
        EnableWindow(control, scoped_);
    }
}

void Dialog::ShowStatus(const std::wstring& text, bool error) {
    if (text != statusText_ || error != statusError_) {
        statusText_ = text;
        statusError_ = error;
        SetWindowTextW(status_, statusText_.c_str());
        InvalidateRect(status_, nullptr, TRUE);
    }
}

std::optional<std::wstring> Dialog::CheckInput(int index) const {
    const FilterEntry entry = InputEntry();
    if (entry.text.empty()) {
        return std::nullopt;
    }
    // Im Zusammenhang pruefen: an seiner Position, bei Bezuegen gegen den
    // Trigger ([20] "Werte aus dem Trigger").
    FilterProgram program;
    if (scoped_ && index > 0 && !elements_.empty()) {
        program.kind = FilterGroupKind::Scoped;
        program.expressions.push_back(elements_.front().ToExpression());
        program.expressions.push_back(entry.ToExpression());
        program.expressions.back().invert = false;  // die Rolle prueft OK.
    } else {
        program.expressions.push_back(entry.ToExpression());
        program.expressions.back().invert = false;
    }
    if (const auto problem = CheckFilterProgram(program)) {
        if (problem->index + 1 == program.expressions.size()) {
            return problem->message;
        }
    }
    return std::nullopt;
}

void Dialog::UpdateStatus() {
    if (input_->ShowsMultiGroup()) {
        wchar_t buffer[512]{};
        swprintf_s(buffer, LoadStr(IDS_GD_HISTORY_GROUP).c_str(),
                   static_cast<int>(input_->CurrentGroup().entries.size()));
        ShowStatus(buffer, false);
        return;
    }
    const FilterEntry entry = InputEntry();
    if (const auto error = CheckInput(InputPosition())) {
        ShowStatus(*error, true);
        return;
    }
    if (!entry.text.empty()) {
        ShowStatus(entry.mode == SearchMode::Regex ? LoadStr(IDS_FV_REGEX_VALID) : std::wstring(), false);
        return;
    }
    // Ohne Eingabe: ein Befund der ganzen Gruppe als Hinweis (z.B. nach dem
    // Wechsel des Typs).
    if (!elements_.empty()) {
        if (const auto problem = CheckFilterProgram(BuildGroup().ToProgram(static_cast<std::uint32_t>(defaultMaxLines_)))) {
            if (problem->index < elements_.size()) {
                ShowStatus(L"#" + std::to_wstring(problem->index + 1) + L": " + problem->message, true);
            } else {
                ShowStatus(problem->message, false);
            }
            return;
        }
    }
    ShowStatus(std::wstring(), false);
}

void Dialog::SetScoped(bool scoped) {
    if (scoped == scoped_) {
        return;
    }
    scoped_ = scoped;
    Refresh();
    // Wechsel zur Liste: Bezuege und "Invert match" bei Trigger/Terminator
    // werden ungueltig ([20]) - der Befund steht in der Statuszeile.
    if (!elements_.empty()) {
        if (const auto problem = CheckFilterProgram(BuildGroup().ToProgram(static_cast<std::uint32_t>(defaultMaxLines_)))) {
            ShowStatus((problem->index < elements_.size() ? L"#" + std::to_wstring(problem->index + 1) + L": "
                                                          : std::wstring()) +
                           problem->message,
                       problem->index < elements_.size());
        }
    }
}

void Dialog::LoadInput(const FilterEntry& entry) {
    updating_ = true;
    FilterGroup single;
    single.entries.push_back(entry);
    input_->LoadGroup(single);
    SetWindowTextW(elementDescription_, entry.description.c_str());
    updating_ = false;
}

void Dialog::SelectElement(int index) {
    current_ = index;
    if (current_ >= 0 && current_ < static_cast<int>(elements_.size())) {
        LoadInput(elements_[static_cast<std::size_t>(current_)]);
    }
    Refresh();
}

FilterEntry Dialog::InputEntry() const {
    FilterEntry entry = input_->Entry();
    entry.wholeWord = entry.wholeWord && entry.mode == SearchMode::PlainText;
    entry.description = EditText(elementDescription_);
    return entry;
}

bool Dialog::Add() {
    std::vector<FilterEntry> added;
    if (input_->ShowsMultiGroup()) {
        added = input_->CurrentGroup().entries;  // eine Gruppe aus dem Verlauf: alle ihre Elemente.
    } else {
        const FilterEntry entry = InputEntry();
        if (entry.text.empty()) {
            return false;
        }
        if (const auto error = CheckInput(AddPosition())) {
            input_->Flash();
            ShowStatus(*error, true);
            input_->Focus();
            return false;
        }
        added.push_back(entry);
    }
    if (elements_.size() + added.size() > kMaxFilterExpressions) {
        MessageBeep(MB_ICONWARNING);
        return false;
    }
    const std::size_t at = current_ >= 0 ? static_cast<std::size_t>(current_) + 1 : elements_.size();
    elements_.insert(elements_.begin() + static_cast<std::ptrdiff_t>(at), added.begin(), added.end());
    marked_.insert(marked_.begin() + static_cast<std::ptrdiff_t>(at), added.size(), false);
    // Rollen ohne "Invert match" ([20]).
    for (std::size_t i = 0; i < elements_.size(); ++i) {
        if (scoped_ && RoleAt(static_cast<int>(i), elements_.size()) != ScopedRole::General) {
            if (i >= at && i < at + added.size()) {
                elements_[i].invert = false;
            }
        }
    }
    current_ = static_cast<int>(at + added.size() - 1);
    LoadInput(elements_[static_cast<std::size_t>(current_)]);
    Refresh();
    return true;
}

bool Dialog::Apply() {
    if (current_ < 0 || input_->ShowsMultiGroup()) {
        return false;
    }
    FilterEntry entry = InputEntry();
    if (entry.text.empty()) {
        return false;
    }
    if (const auto error = CheckInput(current_)) {
        input_->Flash();
        ShowStatus(*error, true);
        input_->Focus();
        return false;
    }
    if (scoped_ && RoleAt(current_, elements_.size()) != ScopedRole::General) {
        entry.invert = false;
    }
    elements_[static_cast<std::size_t>(current_)] = std::move(entry);
    Refresh();
    return true;
}

bool Dialog::ApplyOrAdd() {
    // Enter: der Text des aktuellen Elements (ggf. mit anderen Optionen)
    // aendert es, ein anderer Text kommt als neues Element dazu.
    return InputPosition() == current_ && current_ >= 0 ? Apply() : Add();
}

void Dialog::Delete() {
    const bool anyMarked = std::find(marked_.begin(), marked_.end(), true) != marked_.end();
    if (anyMarked) {
        std::vector<FilterEntry> kept;
        int newCurrent = -1;
        for (std::size_t i = 0; i < elements_.size(); ++i) {
            if (!marked_[i]) {
                if (static_cast<int>(i) <= current_) {
                    newCurrent = static_cast<int>(kept.size());
                }
                kept.push_back(elements_[i]);
            }
        }
        elements_ = std::move(kept);
        marked_.assign(elements_.size(), false);
        current_ = elements_.empty() ? -1 : std::max(0, newCurrent);
    } else if (current_ >= 0) {
        elements_.erase(elements_.begin() + current_);
        marked_.erase(marked_.begin() + current_);
        current_ = std::min(current_, static_cast<int>(elements_.size()) - 1);
    }
    if (current_ >= 0) {
        LoadInput(elements_[static_cast<std::size_t>(current_)]);
    }
    Refresh();
}

void Dialog::Clear() {
    if (MessageBoxW(hwnd_, LoadStr(IDS_GD_CLEAR_CONFIRM).c_str(), LoadStr(IDS_GD_TITLE).c_str(),
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    elements_.clear();
    marked_.clear();
    current_ = -1;
    Refresh();
}

void Dialog::Move(bool up) {
    const int other = up ? current_ - 1 : current_ + 1;
    if (current_ < 0 || other < 0 || other >= static_cast<int>(elements_.size())) {
        return;
    }
    // Die Rolle haftet an der Position ([20] "Aufbau und Rollen").
    std::swap(elements_[static_cast<std::size_t>(current_)], elements_[static_cast<std::size_t>(other)]);
    const bool mark = marked_[static_cast<std::size_t>(current_)];
    marked_[static_cast<std::size_t>(current_)] = marked_[static_cast<std::size_t>(other)];
    marked_[static_cast<std::size_t>(other)] = mark;
    current_ = other;
    Refresh();
}

void Dialog::ToggleTerminator() {
    if (!scoped_ || elements_.size() < 2) {
        MessageBeep(MB_OK);
        return;
    }
    hasTerminator_ = !hasTerminator_;
    if (hasTerminator_) {
        elements_.back().invert = false;  // beim Terminator gesperrt.
        if (current_ + 1 == static_cast<int>(elements_.size())) {
            LoadInput(elements_.back());
        }
    }
    Refresh();
}

void Dialog::ShowListMenu(POINT screen) {
    HMENU menu = CreatePopupMenu();
    const bool possible = scoped_ && elements_.size() >= 2;
    AppendMenuW(menu, MF_STRING | (possible ? 0 : MF_GRAYED) | (possible && hasTerminator_ ? MF_CHECKED : 0),
                kIdToggleTerminator, LoadStr(IDS_GD_MENU_TERMINATOR).c_str());
    if (screen.x == -1 && screen.y == -1) {
        RECT rect{};
        GetWindowRect(list_.Handle(), &rect);
        screen = POINT{rect.left + Scale(20), rect.top + Scale(20)};
    }
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    if (command == kIdToggleTerminator) {
        ToggleTerminator();
    }
}

void Dialog::RefreshMacros() {
    // [20]: oben die Gruppen des Triggers (Scoped group, Element nach dem
    // Trigger), nach einer Trennlinie die uebrigen Makros wie in Fast Open.
    std::wstring previous;
    if (const MacroItem* item = SelectedMacro()) {
        previous = item->insert;
    }
    std::vector<MacroItem> items;
    if (scoped_ && InputPosition() > 0 && !elements_.empty() && elements_.front().mode == SearchMode::Regex) {
        std::wstring trigger = elements_.front().text;
        const macros::ExpandResult expanded = macros::Expand(trigger, macros::Target::Regex);
        if (!expanded.problem) {
            trigger = expanded.text;
        }
        if (!ValidateRegex(trigger, elements_.front().caseInsensitive)) {
            SearchPattern pattern;
            pattern.pattern = trigger;
            pattern.mode = SearchMode::Regex;
            pattern.caseInsensitive = elements_.front().caseInsensitive;
            const CompiledMatcher matcher(pattern, L"Trigger expression");
            for (const CompiledMatcher::CaptureGroup& group : matcher.CaptureGroups()) {
                MacroItem item;
                const std::wstring id = group.name.empty() ? std::to_wstring(group.number) : group.name;
                item.insert = L"{x:T:" + id + L"}";
                item.label = group.name.empty() ? FormatStr(IDS_GD_TRIGGER_GROUP_NUMBER, id)
                                                : FormatStr(IDS_GD_TRIGGER_GROUP_NAMED, id);
                item.title = item.label;
                std::wstring text = CaptureGroupText(trigger, group.number);
                item.help = Printf2(IDS_GD_TRIGGER_GROUP_INFO, item.insert, text.empty() ? L"?" : text);
                items.push_back(std::move(item));
            }
        }
    }
    if (!items.empty()) {
        items.push_back(MacroItem{kSeparator, std::wstring(), std::wstring(), std::wstring()});
    }
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    for (const macros::MacroInfo& info : macros::Catalog()) {
        const MacroText* text = FindMacroText(info.name);
        MacroItem item;
        item.label = text ? LoadStr(text->item) : std::wstring(info.name);
        item.insert = info.insertText;
        item.title = FormatStr(IDS_FO_MACRO_INFO_TITLE, info.name);
        item.help = text ? LoadStr(text->info) : std::wstring(info.name);
        if (text && text->timeFormat) {
            item.help += L"\n\n" + LoadStr(IDS_FO_MACRO_TIME_FORMAT);
        }
        item.help += L"\n\n" + LoadStr(IDS_GD_MACRO_AT_START) + L"\n\n" + LoadStr(IDS_FO_MACRO_EXAMPLES);
        for (const wchar_t* example : info.examples) {
            const macros::ExpandResult result = macros::Expand(example, macros::Target::Plain, now);
            item.help += L"\n  " + std::wstring(example) + L"   ->   " + (result.problem ? L"?" : result.text);
        }
        items.push_back(std::move(item));
    }
    bool same = items.size() == macroItems_.size();
    for (std::size_t i = 0; same && i < items.size(); ++i) {
        same = items[i].label == macroItems_[i].label && items[i].insert == macroItems_[i].insert;
    }
    macroItems_ = std::move(items);
    if (same) {
        return;
    }
    SendMessageW(macroCombo_, CB_RESETCONTENT, 0, 0);
    int select = 0;
    for (std::size_t i = 0; i < macroItems_.size(); ++i) {
        SendMessageW(macroCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(macroItems_[i].label.c_str()));
        if (!previous.empty() && macroItems_[i].insert == previous) {
            select = static_cast<int>(i);
        }
    }
    SendMessageW(macroCombo_, CB_SETCURSEL, select, 0);
    lastMacroSel_ = select;
    UpdateInfoWindow();
}

const Dialog::MacroItem* Dialog::SelectedMacro() const {
    const int index = static_cast<int>(SendMessageW(macroCombo_, CB_GETCURSEL, 0, 0));
    if (index < 0 || index >= static_cast<int>(macroItems_.size())) {
        return nullptr;
    }
    const MacroItem& item = macroItems_[static_cast<std::size_t>(index)];
    return item.insert.empty() ? nullptr : &item;
}

void Dialog::OnMacroSelChange() {
    // Die Trennlinie ist nicht waehlbar: weiter in Bewegungsrichtung.
    int index = static_cast<int>(SendMessageW(macroCombo_, CB_GETCURSEL, 0, 0));
    if (index >= 0 && index < static_cast<int>(macroItems_.size()) &&
        macroItems_[static_cast<std::size_t>(index)].insert.empty()) {
        index = index > lastMacroSel_ || index == 0 ? index + 1 : index - 1;
        index = std::clamp(index, 0, static_cast<int>(macroItems_.size()) - 1);
        SendMessageW(macroCombo_, CB_SETCURSEL, index, 0);
    }
    lastMacroSel_ = index;
    UpdateInfoWindow();
}

void Dialog::OnInsertMacro() {
    const MacroItem* item = SelectedMacro();
    HWND field = input_->EditHandle();
    if (!item || !field || input_->ShowsMultiGroup()) {
        MessageBeep(MB_OK);
        return;
    }
    DWORD start = 0;
    DWORD end = 0;
    SendMessageW(field, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    // Wie in Fast Open: ganz markiert (per Tab betreten) = ans Ende.
    const DWORD length = static_cast<DWORD>(GetWindowTextLengthW(field));
    if (length > 0 && start == 0 && end >= length) {
        start = end = length;
    }
    SetFocus(field);
    SendMessageW(field, EM_SETSEL, start, end);
    SendMessageW(field, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(item->insert.c_str()));
}

void Dialog::OnMacroInfo() {
    if (!infoWindow_) {
        CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, kInfoClassName, L"",
                        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, 0, 0, 100, 100, hwnd_,
                        nullptr, instance_, this);
        if (!infoWindow_) {
            return;
        }
        infoEdit_ = CreateWindowExW(WS_EX_CLIENTEDGE, WC_EDITW, L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                                        ES_AUTOVSCROLL,
                                    0, 0, 0, 0, infoWindow_, nullptr, instance_, nullptr);
        SendMessageW(infoEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(inputFont_), FALSE);
        infoClose_ = CreateWindowExW(0, WC_BUTTONW, LoadStr(IDS_FO_PREVIEW_CLOSE).c_str(),
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 0, 0, infoWindow_,
                                     reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)), instance_, nullptr);
        SendMessageW(infoClose_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        // Rechts neben den Dialog, sonst links davon.
        RECT dialog{};
        GetWindowRect(hwnd_, &dialog);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& work = monitor.rcWork;
        const int width = std::min(Scale(560), static_cast<int>(work.right - work.left));
        const int height = std::min(Scale(420), static_cast<int>(work.bottom - work.top));
        int x = dialog.right;
        if (x + width > work.right) {
            x = std::max(static_cast<int>(work.left), static_cast<int>(dialog.left) - width);
        }
        const int y = std::clamp(static_cast<int>(dialog.top), static_cast<int>(work.top),
                                 std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - height));
        SetWindowPos(infoWindow_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
        LayoutInfoWindow();
    }
    UpdateInfoWindow();
    ShowWindow(infoWindow_, SW_SHOW);
    SetActiveWindow(infoWindow_);
    SetFocus(infoEdit_);
}

void Dialog::UpdateInfoWindow() {
    if (!infoWindow_) {
        return;
    }
    const MacroItem* item = SelectedMacro();
    SetWindowTextW(infoWindow_, item ? item->title.c_str() : L"");
    SetWindowTextW(infoEdit_, item ? WithCrLf(item->help).c_str() : L"");
}

void Dialog::LayoutInfoWindow() {
    if (!infoWindow_ || !infoEdit_ || !infoClose_) {
        return;
    }
    RECT client{};
    GetClientRect(infoWindow_, &client);
    const int margin = Scale(kMargin);
    const int buttonTop = client.bottom - margin - buttonHeight_;
    Place(infoEdit_, margin, margin, client.right - 2 * margin, buttonTop - 2 * margin);
    Place(infoClose_, (client.right - buttonWidth_) / 2, buttonTop, buttonWidth_, buttonHeight_);
}

LRESULT CALLBACK Dialog::InfoWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->infoWindow_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<Dialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) {
        switch (msg) {
            case WM_SIZE:
                self->LayoutInfoWindow();
                return 0;
            case WM_COMMAND:
                if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
                    DestroyWindow(hwnd);
                    return 0;
                }
                break;
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_NCDESTROY:
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                self->infoWindow_ = nullptr;
                self->infoEdit_ = nullptr;
                self->infoClose_ = nullptr;
                if (self->hwnd_) {
                    SetActiveWindow(self->hwnd_);
                }
                break;
            default:
                break;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

std::wstring Dialog::EditText(HWND edit) const {
    const int length = GetWindowTextLengthW(edit);
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    text.resize(static_cast<std::size_t>(GetWindowTextW(edit, text.data(), length + 1)));
    return text;
}

FilterGroup Dialog::BuildGroup() const {
    FilterGroup group = initial_;
    group.entries = elements_;
    group.name = EditText(name_);
    group.description = EditText(description_);
    group.kind = scoped_ ? FilterGroupKind::Scoped : FilterGroupKind::List;
    if (scoped_) {
        group.hasTerminator = hasTerminator_ && elements_.size() >= 2;
        const std::wstring text = EditText(maxLines_);
        long long value = text.empty() ? defaultMaxLines_ : _wtoi64(text.c_str());
        value = std::clamp<long long>(value, 1, kMaxScopedMaxLines);
        // Der Wert der Programmkonfiguration bleibt "Vorgabe" (0), solange
        // die Gruppe keinen eigenen hatte.
        group.maxLines = value == defaultMaxLines_ && initial_.maxLines == 0 ? 0 : static_cast<std::uint32_t>(value);
        group.singleOpen = Button_GetCheck(singleOpen_) == BST_CHECKED;
    } else {
        group.hasTerminator = false;
        group.maxLines = 0;
        group.singleOpen = false;
    }
    return group;
}

bool Dialog::HasUnappliedInput() const {
    if (input_->ShowsMultiGroup()) {
        return false;
    }
    const FilterEntry entry = InputEntry();
    if (entry.text.empty()) {
        return false;
    }
    if (current_ < 0) {
        return true;
    }
    const FilterEntry& stored = elements_[static_cast<std::size_t>(current_)];
    return !entry.SameAs(stored) || entry.description != stored.description;
}

void Dialog::New() {
    const bool empty = elements_.empty() && EditText(name_).empty() && EditText(description_).empty() &&
                       input_->Entry().text.empty();
    if (!empty && MessageBoxW(hwnd_, LoadStr(IDS_GD_NEW_CONFIRM).c_str(), LoadStr(IDS_GD_TITLE).c_str(),
                              MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    // Alles auf Vorgabe ([20] Nachtrag); der Ausgangsstand bleibt unberuehrt.
    updating_ = true;
    startedNew_ = true;
    elements_.clear();
    marked_.clear();
    current_ = -1;
    scoped_ = false;
    hasTerminator_ = false;
    SetWindowTextW(name_, L"");
    SetWindowTextW(description_, L"");
    SetWindowTextW(maxLines_, std::to_wstring(defaultMaxLines_).c_str());
    Button_SetCheck(singleOpen_, BST_UNCHECKED);
    Button_SetCheck(kindList_, BST_CHECKED);
    Button_SetCheck(kindScoped_, BST_UNCHECKED);
    if (favorite_) {
        // Eine neue Gruppe ist noch kein Favorit.
        SetWindowTextW(favorite_, LoadStr(IDS_GD_SAVE_FAVORITE).c_str());
        Button_SetCheck(favorite_, BST_UNCHECKED);
    }
    updating_ = false;
    LoadInput(FilterEntry{});
    ShowStatus(L"", false);
    Refresh();
    Layout();  // Breite der Checkbox.
    SetFocus(name_);
}

bool Dialog::ResolveName(FilterGroup& group, bool& asNew) {
    auto trimmed = [](const std::wstring& text) {
        const std::size_t first = text.find_first_not_of(L" \t");
        if (first == std::wstring::npos) {
            return std::wstring();
        }
        return text.substr(first, text.find_last_not_of(L" \t") - first + 1);
    };
    group.name = trimmed(group.name);
    static const std::vector<FilterGroup> kNone;
    const std::vector<FilterGroup>& favorites = history_ ? history_->favorites : kNone;
    const std::vector<FilterGroup>& history = history_ ? history_->history.Entries() : kNone;

    // Umbenannt: Absicht erfragen.
    const std::wstring originName = trimmed(initial_.name);
    if (!asNew && !originName.empty() && group.name != originName) {
        const std::wstring shownName = group.name.empty() ? LoadStr(IDS_GD_NO_NAME) : group.name;
        enum { kRename = 1001, kAsNew = 1002 };
        const int choice = ShowChoiceDialog(
            hwnd_, LoadStr(IDS_GD_TITLE), LoadStr(IDS_GD_RENAME_INSTRUCTION),
            Printf2(IDS_GD_RENAME_CONTENT, originName, shownName),
            {{kRename, LoadStr(IDS_GD_RENAME)}, {kAsNew, LoadStr(IDS_GD_RENAME_AS_NEW)}, {IDCANCEL, LoadStr(IDS_HL_CANCEL)}},
            kRename, IDCANCEL);
        if (choice == IDCANCEL) {
            return false;
        }
        asNew = choice == kAsNew;
    }
    if (group.name.empty()) {
        return true;
    }
    if (asNew) {
        // Still einen Zaehler anhaengen ("Save as new").
        group.name = UniqueGroupName(group.name, favorites, history);
        return true;
    }
    // Der Name gehoert schon einer anderen Gruppe?
    bool takenByFavorite = false;
    bool taken = false;
    for (const FilterGroup& favorite : favorites) {
        if (SameGroupName(favorite.name, group.name) && !IsSameGroupAs(favorite, initial_) &&
            (initial_.id.empty() || favorite.id != initial_.id)) {
            taken = takenByFavorite = true;
        }
    }
    for (const FilterGroup& entry : history) {
        if (SameGroupName(entry.name, group.name) && !IsSameGroupAs(entry, initial_)) {
            taken = true;
        }
    }
    if (!taken) {
        return true;
    }
    const std::wstring alternative = UniqueGroupName(group.name, favorites, history);
    enum { kReplace = 1001, kUse = 1002 };
    std::vector<ChoiceButton> buttons;
    if (!takenByFavorite) {
        buttons.push_back({kReplace, LoadStr(IDS_GD_REPLACE)});
    }
    buttons.push_back({kUse, FormatStr(IDS_GD_USE_NAME, alternative)});
    buttons.push_back({IDCANCEL, LoadStr(IDS_HL_CANCEL)});
    const int choice = ShowChoiceDialog(
        hwnd_, LoadStr(IDS_GD_TITLE), FormatStr(IDS_GD_NAME_TAKEN, group.name),
        FormatStr(takenByFavorite ? IDS_GD_NAME_TAKEN_FAVORITE : IDS_GD_NAME_TAKEN_HISTORY, alternative), buttons,
        takenByFavorite ? kUse : kReplace, IDCANCEL, true);
    if (choice == IDCANCEL) {
        return false;
    }
    if (choice == kUse) {
        group.name = alternative;
        SetWindowTextW(name_, alternative.c_str());
    }
    // Ersetzen: der Verlauf haelt Gruppen gleichen Namens nur einmal.
    return true;
}

void Dialog::OnOk(bool saveAsNew) {
    if (HasUnappliedInput()) {
        const int answer = MessageBoxW(hwnd_, LoadStr(IDS_GD_UNAPPLIED).c_str(), LoadStr(IDS_GD_TITLE).c_str(),
                                       MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer == IDCANCEL || (answer == IDYES && !ApplyOrAdd())) {
            return;
        }
    }
    FilterGroup group = BuildGroup();
    if (const auto problem = CheckFilterProgram(group.ToProgram(static_cast<std::uint32_t>(defaultMaxLines_)))) {
        if (problem->index < elements_.size()) {
            SelectElement(static_cast<int>(problem->index));
            ShowStatus(L"#" + std::to_wstring(problem->index + 1) + L": " + problem->message, true);
            SetFocus(list_.Handle());
        } else {
            ShowStatus(problem->message, true);
        }
        MessageBeep(MB_ICONWARNING);
        return;
    }
    // [20] Nachtrag: OK ersetzt den Ausgangsstand, "Save as new" (bzw. OK
    // nach "New") legt eine neue Gruppe an.
    bool asNew = saveAsNew || startedNew_;
    if (!ResolveName(group, asNew)) {
        return;
    }
    if (asNew) {
        group.id.clear();
    }
    FilterGroupDialog::Result result;
    result.group = group;
    result.origin = startedNew_ ? FilterGroup{} : initial_;
    result.favorite = favorite_ && Button_GetCheck(favorite_) == BST_CHECKED;
    result.asNew = asNew;
    Finish(std::move(result));
}

bool Dialog::PreTranslate(MSG& msg) {
    if (infoWindow_ && (msg.hwnd == infoWindow_ || IsChild(infoWindow_, msg.hwnd))) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            DestroyWindow(infoWindow_);
            return true;
        }
        return IsDialogMessageW(infoWindow_, &msg) != FALSE;
    }
    if (!hwnd_ || (msg.hwnd != hwnd_ && !IsChild(hwnd_, msg.hwnd))) {
        return false;
    }
    // [20] Nachtrag: Ctrl+N = New.
    if (msg.message == WM_KEYDOWN && msg.wParam == 'N' && (GetKeyState(VK_CONTROL) & 0x8000) &&
        !(GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000)) {
        New();
        return true;
    }
    // Enter in den Feldern des Elements: wie in der Eingabezeile.
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == elementDescription_) {
        ApplyOrAdd();
        return true;
    }
    if (msg.message == WM_SYSKEYDOWN && !(GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_CONTROL) & 0x8000)) {
        switch (msg.wParam) {
            case 'R': input_->ToggleOption(SearchInput::Option::Regex); return true;
            case 'T': input_->ToggleOption(SearchInput::Option::Text); return true;
            case 'C': input_->ToggleOption(SearchInput::Option::IgnoreCase); return true;
            case 'W': input_->ToggleOption(SearchInput::Option::WholeWord); return true;
            case 'I': input_->ToggleOption(SearchInput::Option::Invert); return true;
            case 'K': ToggleTerminator(); return true;  // [20] Terminator umschalten.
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
        case WM_SIZE:
            if (input_) {  // nicht schon waehrend CreateWindowExW().
                Layout();
            }
            return 0;
        case WM_GETMINMAXINFO: {
            if (input_) {
                auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
                RECT frame{0, 0, Scale(560), Arrange(Scale(560), 0, false) + 4 * list_.StandardRowHeight() +
                                                 list_.FrameHeight()};
                AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
                info->ptMinTrackSize.x = frame.right - frame.left;
                info->ptMinTrackSize.y = frame.bottom - frame.top;
            }
            return 0;
        }
        case WM_CONTEXTMENU:
            if (reinterpret_cast<HWND>(wParam) == list_.Handle()) {
                ShowListMenu(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
                return 0;
            }
            break;
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (updating_ && id != IDOK && id != IDCANCEL) {
                return 0;
            }
            switch (id) {
                case kIdKindList:
                case kIdKindScoped:
                    if (code == BN_CLICKED) {
                        SetScoped(id == kIdKindScoped);
                    }
                    return 0;
                case kIdAdd: Add(); return 0;
                case kIdApply: Apply(); return 0;
                case kIdDelete: Delete(); return 0;
                case kIdClear: Clear(); return 0;
                case kIdMoveUp: Move(true); return 0;
                case kIdMoveDown: Move(false); return 0;
                case kIdMacro:
                    if (code == CBN_SELCHANGE) {
                        OnMacroSelChange();
                    }
                    return 0;
                case kIdMacroInsert: OnInsertMacro(); return 0;
                case kIdMacroInfo: OnMacroInfo(); return 0;
                case kIdName:
                case kIdDescription:
                case kIdElementDescription:
                case kIdMaxLines:
                    if (code == EN_CHANGE) {
                        UpdateButtons();
                    }
                    return 0;
                case kIdNew: New(); return 0;
                case kIdSaveAsNew: OnOk(true); return 0;
                case IDOK:
                    // Enter in der Eingabezeile meldet SearchInput selbst
                    // (Submit); hier OK des Dialogs.
                    OnOk(false);
                    return 0;
                case IDCANCEL:
                    Finish(std::nullopt);
                    return 0;
                default:
                    break;
            }
            break;
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                const auto tool = reinterpret_cast<HWND>(header->idFrom);
                tipText_.clear();
                if (tool == status_) {
                    tipText_ = statusText_;
                } else if (tool == macroCombo_ || tool == macroInfo_) {
                    const bool dropped = SendMessageW(macroCombo_, CB_GETDROPPEDSTATE, 0, 0) != 0;
                    if (const MacroItem* item = SelectedMacro(); item && !dropped) {
                        tipText_ = item->help;
                    }
                } else if (tool == macroInsert_) {
                    tipText_ = LoadStr(IDS_GD_INSERT_TIP);
                } else if (tool == maxLines_) {
                    tipText_ = FormatStr(IDS_GD_MAX_LINES_TIP, std::to_wstring(defaultMaxLines_));
                } else if (tool == singleOpen_) {
                    tipText_ = LoadStr(IDS_GD_SINGLE_OPEN_TIP);
                } else if (tool == elementDescription_) {
                    tipText_ = LoadStr(IDS_GD_ELEMENT_DESCRIPTION_TIP);
                } else if (tool == kindList_) {
                    tipText_ = LoadStr(IDS_GD_KIND_LIST_TIP);
                } else if (tool == kindScoped_) {
                    tipText_ = LoadStr(IDS_GD_KIND_SCOPED_TIP);
                } else if (tool == new_) {
                    tipText_ = LoadStr(IDS_GD_NEW_TIP);
                } else if (tool == saveAsNew_) {
                    tipText_ = LoadStr(IDS_GD_SAVE_AS_NEW_TIP);
                }
                info->lpszText = tipText_.data();
                return 0;
            }
            break;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            if (reinterpret_cast<HWND>(lParam) == status_) {
                SetTextColor(dc, statusError_ ? kErrorColor : GetSysColor(COLOR_GRAYTEXT));
            }
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        case WM_CLOSE:
            Finish(std::nullopt);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace

namespace {

// Der eine nicht modale Dialog ([20] Nachtrag) und sein Ziel. Ein
// geschlossener Dialog wird erst ausserhalb seiner eigenen Nachrichten
// freigegeben (naechster Aufruf von hier).
std::unique_ptr<Dialog>& Modeless() {
    static std::unique_ptr<Dialog> dialog;
    return dialog;
}
const void*& ModelessTarget() {
    static const void* target = nullptr;
    return target;
}
void ReleaseClosed() {
    if (Modeless() && !Modeless()->Handle()) {
        Modeless().reset();
        ModelessTarget() = nullptr;
    }
}

}  // namespace

std::optional<FilterGroupDialog::Result> FilterGroupDialog::Run(const Params& params) {
    Dialog dialog(params);
    return dialog.Run();
}

void FilterGroupDialog::Show(const Params& params, const void* target, ResultCallback onResult) {
    ReleaseClosed();
    if (Modeless()) {
        Activate();
        return;
    }
    auto dialog = std::make_unique<Dialog>(params);
    if (!dialog->ShowModeless(std::move(onResult))) {
        return;
    }
    Modeless() = std::move(dialog);
    ModelessTarget() = target;
}

const void* FilterGroupDialog::OpenTarget() {
    ReleaseClosed();
    return Modeless() ? ModelessTarget() : nullptr;
}

void FilterGroupDialog::Activate() {
    if (Modeless() && Modeless()->Handle()) {
        const HWND hwnd = Modeless()->Handle();
        if (IsIconic(hwnd)) {
            ShowWindow(hwnd, SW_RESTORE);
        }
        SetActiveWindow(hwnd);
        SetForegroundWindow(hwnd);
    }
}

void FilterGroupDialog::CloseFor(const void* target) {
    if (Modeless() && ModelessTarget() == target) {
        if (Modeless()->Handle()) {
            Modeless()->Cancel();
        }
        Modeless().reset();
        ModelessTarget() = nullptr;
    }
}

bool FilterGroupDialog::Owns(HWND hwnd) {
    return Modeless() && Modeless()->Handle() && Modeless()->Owns(hwnd);
}

bool FilterGroupDialog::PreTranslateMessage(MSG& msg) {
    ReleaseClosed();
    if (!Modeless() || !Modeless()->Owns(msg.hwnd)) {
        return false;
    }
    return Modeless()->PreTranslate(msg);
}

}  // namespace avtail
