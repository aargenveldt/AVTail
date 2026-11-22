#include "ConfigSetsDialog.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cwchar>

#include "ChoiceDialog.h"
#include "ConfigSetReferences.h"
#include "FilterLibraryRegistry.h"
#include "ReferenceEditing.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailConfigSetsDialog";
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 6;
constexpr int kMinListHeight = 120;

constexpr int kIdApply = 3;  // OK = 1, Cancel = 2.
constexpr int kIdList = 100;
constexpr int kIdNew = 101;
constexpr int kIdCopy = 102;
constexpr int kIdDelete = 103;
constexpr int kIdUp = 104;
constexpr int kIdDown = 105;
constexpr int kIdTabs = 106;

int Scale(HWND hwnd, int px) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return MulDiv(px, dpi, 96);
}

std::wstring Format(UINT id, int number) {
    wchar_t text[512]{};
    swprintf_s(text, LoadStr(id).c_str(), number);
    return text;
}

std::wstring DisplayName(const ConfigSet& set) {
    return set.IsDefault() ? std::wstring(kDefaultConfigSetId) : set.name;
}

bool PatternActive(const ConfigSet& set) {
    return set.patternEnabled && set.pattern.find_first_not_of(L" \t") != std::wstring::npos;
}

// Kleine Symbole der Liste, mit GDI gezeichnet (keine Ressourcen, skaliert).
void DrawLock(HDC dc, const RECT& box, COLORREF color, int unit) {
    const int cx = (box.left + box.right) / 2;
    const int cy = (box.top + box.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, std::max(1, unit + unit / 2), color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, cx - 3 * unit, cy - 6 * unit, cx + 3 * unit + 1, cy + 2 * unit, 4 * unit, 4 * unit);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    HBRUSH brush = CreateSolidBrush(color);
    const RECT body{cx - 4 * unit, cy - unit, cx + 4 * unit + 1, cy + 5 * unit};
    FillRect(dc, &body, brush);
    DeleteObject(brush);
}

// "Show in selection lists": ein Auge.
void DrawEye(HDC dc, const RECT& box, COLORREF color, int unit) {
    const int cx = (box.left + box.right) / 2;
    const int cy = (box.top + box.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, std::max(1, unit), color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    // Ober- und Unterlid: Boegen zweier Kreise, deren Mittelpunkte 2 Einheiten
    // unter bzw. ueber der Augenmitte liegen und die sich in den Augenwinkeln
    // (6 Einheiten links und rechts) schneiden - Radius sqrt(6^2 + 2^2).
    const int r = static_cast<int>(6.32 * unit + 0.5);
    const int w = 6 * unit;
    const int d = 2 * unit;
    Arc(dc, cx - r, cy + d - r, cx + r + 1, cy + d + r + 1, cx + w, cy, cx - w, cy);
    Arc(dc, cx - r, cy - d - r, cx + r + 1, cy - d + r + 1, cx - w, cy, cx + w, cy);
    SelectObject(dc, oldBrush);
    HBRUSH brush = CreateSolidBrush(color);
    oldBrush = SelectObject(dc, brush);
    Ellipse(dc, cx - 2 * unit, cy - 2 * unit, cx + 2 * unit + 1, cy + 2 * unit + 1);
    SelectObject(dc, oldBrush);
    DeleteObject(brush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

// "Use the pattern": ein Blatt mit Stern (Dateinamensmuster).
void DrawPattern(HDC dc, const RECT& box, COLORREF color, int unit) {
    const int cx = (box.left + box.right) / 2;
    const int cy = (box.top + box.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, std::max(1, unit), color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    const int left = cx - 4 * unit;
    const int right = cx + 4 * unit;
    const int top = cy - 6 * unit;
    const int bottom = cy + 5 * unit;
    const int fold = 3 * unit;
    const POINT page[] = {{right - fold, top}, {left, top},      {left, bottom}, {right, bottom},
                          {right, top + fold}, {right - fold, top}, {right - fold, top + fold}, {right, top + fold}};
    Polyline(dc, page, static_cast<int>(std::size(page)));
    // Stern: drei Striche durch die Mitte des Blatts.
    const int sy = cy + unit;
    const int r = 2 * unit;
    MoveToEx(dc, cx, sy - r, nullptr);
    LineTo(dc, cx, sy + r + 1);
    MoveToEx(dc, cx - r, sy - r / 2, nullptr);
    LineTo(dc, cx + r + 1, sy + r / 2 + 1);
    MoveToEx(dc, cx - r, sy + r / 2, nullptr);
    LineTo(dc, cx + r + 1, sy - r / 2 - 1);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

constexpr int kIconColumns = 3;  // Schloss, Auge, Muster.
constexpr int kIconColumnWidth = 18;

std::wstring Trimmed(const std::wstring& text) {
    const std::size_t first = text.find_first_not_of(L" \t");
    if (first == std::wstring::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(L" \t") - first + 1);
}

// Tooltips der verborgenen Seiten schliessen - sie blieben sonst stehen,
// bis sich die Maus bewegt.
BOOL CALLBACK PopTooltip(HWND hwnd, LPARAM) {
    wchar_t className[32]{};
    GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
    if (wcscmp(className, TOOLTIPS_CLASSW) == 0) {
        SendMessageW(hwnd, TTM_POP, 0, 0);
    }
    return TRUE;
}

}  // namespace

ConfigSetsDialog::~ConfigSetsDialog() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    if (titleFont_) {
        DeleteObject(titleFont_);
    }
}

void ConfigSetsDialog::Run(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont,
                           FilterLibrary* highlightHistory, FilterLibrary* favoritesHistory,
                           std::vector<ConfigSet> sets, const std::wstring& selectId, Callbacks callbacks) {
    if (hwnd_) {
        return;
    }
    instance_ = instance;
    owner_ = owner;
    uiFont_ = uiFont;
    callbacks_ = std::move(callbacks);
    previewed_.clear();
    list_.Reset(std::move(sets));
    if (!Create(inputFont, highlightHistory, favoritesHistory)) {
        return;
    }
    const int index = list_.IndexOf(selectId);
    Select(index >= 0 ? index : 0);
    ShowPage(kPageGeneral);

    // Modal: das Hauptfenster gesperrt, eigene Nachrichtenschleife.
    EnableWindow(owner_, FALSE);
    // Wie DialogBox: Tastatur-Hinweise (unterstrichene Mnemonics, Fokusrahmen)
    // nach der letzten Eingabe - per Tastatur geoeffnet sofort sichtbar.
    SendMessageW(hwnd_, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    ShowWindow(hwnd_, SW_SHOW);
    SetFocus(listBox_);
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
    }
    running_ = false;
    // Erst das Hauptfenster freigeben, dann schliessen - sonst geht die
    // Aktivierung an ein anderes Programm.
    EnableWindow(owner_, TRUE);
    SetActiveWindow(owner_);
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

bool ConfigSetsDialog::Create(HFONT inputFont, FilterLibrary* highlightHistory, FilterLibrary* favoritesHistory) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &ConfigSetsDialog::StaticWndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(kExStyle, kClassName, LoadStr(IDS_CS_TITLE).c_str(), kStyle, 0, 0, 100, 100, owner_, nullptr,
                    instance_, this);
    if (!hwnd_) {
        return false;
    }
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, 0);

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
    // In Tab-Reihenfolge: Liste und ihre Buttons, die Seiten, OK/Apply/Cancel.
    listLabel_ = control(WC_STATICW, LoadStr(IDS_CS_LIST_LABEL), SS_LEFT, -1);
    listBox_ = control(WC_LISTBOXW, L"",
                       WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED |
                           LBS_HASSTRINGS,
                       kIdList, WS_EX_CLIENTEDGE);
    newButton_ = control(WC_BUTTONW, LoadStr(IDS_CS_NEW), WS_TABSTOP | BS_PUSHBUTTON, kIdNew);
    copyButton_ = control(WC_BUTTONW, LoadStr(IDS_CS_COPY), WS_TABSTOP | BS_PUSHBUTTON, kIdCopy);
    deleteButton_ = control(WC_BUTTONW, LoadStr(IDS_CS_DELETE), WS_TABSTOP | BS_PUSHBUTTON, kIdDelete);
    upButton_ = control(WC_BUTTONW, LoadStr(IDS_CS_MOVE_UP), WS_TABSTOP | BS_PUSHBUTTON, kIdUp);
    downButton_ = control(WC_BUTTONW, LoadStr(IDS_CS_MOVE_DOWN), WS_TABSTOP | BS_PUSHBUTTON, kIdDown);
    title_ = control(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, -1);
    SendMessageW(title_, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), FALSE);
    // Die Seiten sind Kinder des Tab-Controls (das sie nicht uebermalt).
    tabs_ = control(WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPCHILDREN, kIdTabs, WS_EX_CONTROLPARENT);
    const UINT pageNames[kPageCount] = {IDS_CS_PAGE_GENERAL, IDS_CS_PAGE_HIGHLIGHTING, IDS_CS_PAGE_FAVORITES,
                                        IDS_CS_PAGE_DISPLAY};
    for (int i = 0; i < kPageCount; ++i) {
        std::wstring text = LoadStr(pageNames[i]);
        TCITEMW item{};
        item.mask = TCIF_TEXT;
        item.pszText = text.data();
        SendMessageW(tabs_, TCM_INSERTITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
    }

    general_ = std::make_unique<ConfigSetGeneralEditor>();
    general_->Create(tabs_, instance_, uiFont_, inputFont);
    ConfigSetGeneralEditor::Callbacks generalCallbacks;
    generalCallbacks.changed = [this]() { OnPageChanged(kPageGeneral); };
    generalCallbacks.choose = [this](const std::wstring& path) { return Choose(path); };
    general_->SetCallbacks(std::move(generalCallbacks));

    highlighting_ = std::make_unique<HighlightRulesEditor>();
    highlighting_->Create(tabs_, instance_, uiFont_, inputFont, highlightHistory);
    highlighting_->SetChangedCallback([this]() { OnPageChanged(kPageHighlighting); });

    favorites_ = std::make_unique<FavoritesEditor>();
    favorites_->Create(tabs_, instance_, uiFont_, inputFont, favoritesHistory);
    favorites_->SetChangedCallback([this]() { OnPageChanged(kPageFavorites); });

    // Phase 14: Referenzen zwischen den Saetzen des Dialogs - die Editoren
    // aendern auch andere Saetze der Liste (Break References, Original
    // ueberschreiben, Referenzen loeschen).
    auto context = [this]() {
        ReferenceContext result;
        result.ownSetId = [this]() { return list_.CurrentEntry() ? list_.CurrentEntry()->id : std::wstring(); };
        result.sets = [this]() { return list_.Entries(); };
        result.changeOthers = [this](const std::function<void(std::vector<ConfigSet>&)>& change) {
            std::vector<ConfigSet> all = list_.Entries();
            change(all);
            ReplaceOthers(std::move(all));
        };
        return result;
    };
    highlighting_->SetReferenceContext(context());
    favorites_->SetReferenceContext(context());

    display_ = std::make_unique<DisplayDefaultsEditor>();
    display_->Create(tabs_, instance_, uiFont_);
    display_->SetChangedCallback([this]() { OnPageChanged(kPageDisplay); });

    ok_ = control(WC_BUTTONW, LoadStr(IDS_HL_OK), WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK);
    apply_ = control(WC_BUTTONW, LoadStr(IDS_HL_DIALOG_APPLY), WS_TABSTOP | BS_PUSHBUTTON, kIdApply);
    cancel_ = control(WC_BUTTONW, LoadStr(IDS_HL_CANCEL), WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);

    TEXTMETRICW metrics{};
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    textHeight_ = metrics.tmHeight;
    SendMessageW(listBox_, LB_SETITEMHEIGHT, 0, static_cast<LPARAM>(textHeight_ + Scale(hwnd_, 4)));
    // Tooltips der Symbole: ein Werkzeug, dessen Rechteck TrackListTip() auf
    // die Zelle unter der Maus setzt; der Text kommt per TTN_GETDISPINFO.
    listTip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0,
                               0, 0, hwnd_, nullptr, instance_, nullptr);
    if (listTip_) {
        TTTOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_SUBCLASS;
        info.hwnd = listBox_;
        info.uId = 1;
        info.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(listTip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        SendMessageW(listTip_, TTM_SETMAXTIPWIDTH, 0, Scale(hwnd_, 400));
        // Nach dem Tooltip eingehaengt - kommt also vor ihm an die Reihe.
        SetWindowSubclass(listBox_, &ConfigSetsDialog::ListSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    buttonWidth_ = Scale(hwnd_, 80);
    buttonHeight_ = metrics.tmHeight + Scale(hwnd_, 10);

    // Mindestgroesse, mittig ueber dem Hauptfenster (wie die anderen
    // Dialoge; die Groesse wird nicht gespeichert).
    const SIZE client = MinClientSize();
    RECT frame{0, 0, client.cx, client.cy};
    AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    RECT ownerRect{};
    GetWindowRect(owner_, &ownerRect);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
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

int ConfigSetsDialog::ListColumnWidth() const { return 3 * buttonWidth_ + 2 * Scale(hwnd_, kGap); }

SIZE ConfigSetsDialog::MinClientSize() {
    const int margin = Scale(hwnd_, kMargin);
    const int gap = Scale(hwnd_, kGap);
    SIZE page{0, 0};
    const SIZE sizes[kPageCount] = {general_->MinSize(), highlighting_->MinSize(), favorites_->MinSize(),
                                    display_->MinSize()};
    for (const SIZE& size : sizes) {
        page.cx = std::max(page.cx, size.cx);
        page.cy = std::max(page.cy, size.cy);
    }
    RECT tabRect{0, 0, page.cx, page.cy};
    SendMessageW(tabs_, TCM_ADJUSTRECT, TRUE, reinterpret_cast<LPARAM>(&tabRect));
    const int tabWidth = tabRect.right - tabRect.left;
    const int tabHeight = tabRect.bottom - tabRect.top;
    const int right = textHeight_ + gap + tabHeight;
    const int left = 2 * textHeight_ + gap + Scale(hwnd_, kMinListHeight) + 2 * (gap + buttonHeight_);
    const int width = std::max(margin + ListColumnWidth() + margin + tabWidth + margin,
                               3 * buttonWidth_ + 2 * gap + 2 * margin);
    return SIZE{width, margin + std::max(left, right) + margin + buttonHeight_ + margin};
}

void ConfigSetsDialog::Layout() {
    if (!general_) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int margin = Scale(hwnd_, kMargin);
    const int gap = Scale(hwnd_, kGap);
    const int buttonsTop = client.bottom - margin - buttonHeight_;
    const int bottom = buttonsTop - margin;
    const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;

    // Links: Beschriftung, Liste, zwei Reihen Buttons.
    const int listWidth = ListColumnWidth();
    const int labelHeight = 2 * textHeight_;
    SetWindowPos(listLabel_, nullptr, margin, margin, listWidth, labelHeight, flags);
    const int rowTop2 = bottom - buttonHeight_;
    const int rowTop1 = rowTop2 - gap - buttonHeight_;
    const int listTop = margin + labelHeight + gap;
    SetWindowPos(listBox_, nullptr, margin, listTop, listWidth, std::max(0, rowTop1 - gap - listTop), flags);
    const HWND row1[3] = {newButton_, copyButton_, deleteButton_};
    for (int i = 0; i < 3; ++i) {
        SetWindowPos(row1[i], nullptr, margin + i * (buttonWidth_ + gap), rowTop1, buttonWidth_, buttonHeight_, flags);
    }
    const int halfWidth = (listWidth - gap) / 2;
    SetWindowPos(upButton_, nullptr, margin, rowTop2, halfWidth, buttonHeight_, flags);
    SetWindowPos(downButton_, nullptr, margin + halfWidth + gap, rowTop2, listWidth - halfWidth - gap, buttonHeight_,
                 flags);

    // Rechts: Titel und Seiten.
    const int rightLeft = margin + listWidth + margin;
    const int rightWidth = std::max(0, static_cast<int>(client.right) - margin - rightLeft);
    SetWindowPos(title_, nullptr, rightLeft, margin, rightWidth, textHeight_, flags);
    const int tabTop = margin + textHeight_ + gap;
    SetWindowPos(tabs_, nullptr, rightLeft, tabTop, rightWidth, std::max(0, bottom - tabTop), flags);
    RECT display{0, 0, rightWidth, std::max(0, bottom - tabTop)};
    SendMessageW(tabs_, TCM_ADJUSTRECT, FALSE, reinterpret_cast<LPARAM>(&display));
    const int pageWidth = std::max(0, static_cast<int>(display.right - display.left));
    const int pageHeight = std::max(0, static_cast<int>(display.bottom - display.top));
    general_->SetBounds(display.left, display.top, pageWidth, pageHeight);
    highlighting_->SetBounds(display.left, display.top, pageWidth, pageHeight);
    favorites_->SetBounds(display.left, display.top, pageWidth, pageHeight);
    display_->SetBounds(display.left, display.top, pageWidth, pageHeight);

    // OK, Apply und Cancel mittig.
    const int left = (client.right - 3 * buttonWidth_ - 2 * margin) / 2;
    const HWND buttons[3] = {ok_, apply_, cancel_};
    for (int i = 0; i < 3; ++i) {
        SetWindowPos(buttons[i], nullptr, left + i * (buttonWidth_ + margin), buttonsTop, buttonWidth_, buttonHeight_,
                     flags);
    }
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

HWND ConfigSetsDialog::PageWindow(int page) const {
    switch (page) {
        case kPageGeneral: return general_->Handle();
        case kPageHighlighting: return highlighting_->Handle();
        case kPageFavorites: return favorites_->Handle();
        default: return display_->Handle();
    }
}

void ConfigSetsDialog::ShowPage(int page) {
    page_ = page;
    if (static_cast<int>(SendMessageW(tabs_, TCM_GETCURSEL, 0, 0)) != page) {
        SendMessageW(tabs_, TCM_SETCURSEL, static_cast<WPARAM>(page), 0);
    }
    for (int i = 0; i < kPageCount; ++i) {
        ShowWindow(PageWindow(i), i == page ? SW_SHOW : SW_HIDE);
    }
    EnumThreadWindows(GetCurrentThreadId(), &PopTooltip, 0);
}

bool ConfigSetsDialog::PreTranslateMessage(MSG& msg) {
    if (!hwnd_ || (msg.hwnd != hwnd_ && !IsChild(hwnd_, msg.hwnd))) {
        return false;
    }
    // Hotkeys der Seiten (nur wenn der Fokus in der Seite steht).
    if (page_ == kPageHighlighting && IsChild(highlighting_->Handle(), msg.hwnd) && highlighting_->HandleKey(msg)) {
        return true;
    }
    if (page_ == kPageFavorites && IsChild(favorites_->Handle(), msg.hwnd) && favorites_->HandleKey(msg)) {
        return true;
    }
    // Strg+Tab / Strg+Umschalt+Tab: naechste / vorige Seite.
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
        const bool back = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (ResolveUnappliedEdits()) {
            ShowPage((page_ + (back ? kPageCount - 1 : 1)) % kPageCount);
        }
        return true;
    }
    return IsDialogMessageW(hwnd_, &msg) != FALSE;
}

void ConfigSetsDialog::ReplaceOthers(std::vector<ConfigSet> sets) {
    const int current = list_.Current();
    for (int i = 0; i < static_cast<int>(sets.size()) && i < static_cast<int>(list_.Entries().size()); ++i) {
        if (i != current) {
            list_.ReplaceAt(i, std::move(sets[static_cast<std::size_t>(i)]));
        }
    }
}

std::vector<ConfigSet> ConfigSetsDialog::Workspace() const {
    std::vector<ConfigSet> sets = list_.Entries();
    RefreshReferences(sets);
    return sets;
}

void ConfigSetsDialog::PreviewRules() {
    if (!callbacks_.previewRules) {
        return;
    }
    // Alle Saetze: Referenzen tragen Aenderungen in andere (Phase 14).
    const std::vector<ConfigSet> sets = Workspace();
    for (const ConfigSet& set : sets) {
        previewed_.insert(set.id);
    }
    callbacks_.previewRules(sets);
}

void ConfigSetsDialog::LoadCurrent() {
    if (!list_.CurrentEntry()) {
        return;
    }
    // Die Editoren melden beim Laden Aenderungen - eine Kopie, die
    // Referenzen auf dem Stand der Originale.
    const std::vector<ConfigSet> sets = Workspace();
    const ConfigSet copy = sets[static_cast<std::size_t>(list_.Current())];
    loading_ = true;
    general_->Load(copy);
    highlighting_->SetRules(copy.rules);
    favorites_->SetFavorites(copy.favorites);
    display_->Load(copy.display, copy.IsDefault());
    loading_ = false;
}

void ConfigSetsDialog::StoreCurrent() {
    const ConfigSet* current = list_.CurrentEntry();
    if (!current) {
        return;
    }
    ConfigSet set = *current;
    general_->Store(set);
    set.rules = highlighting_->List().Entries();
    set.favorites = favorites_->List().Entries();
    set.display = set.IsDefault() ? DisplayDefaults{} : display_->Get();
    list_.Apply(std::move(set));
}

void ConfigSetsDialog::OnPageChanged(int page) {
    if (loading_ || !list_.CurrentEntry()) {
        return;
    }
    StoreCurrent();
    RefreshList();
    UpdateTitle();
    UpdateButtons();
    // Vorschau in den Tabs des Satzes.
    const std::wstring id = list_.CurrentEntry()->id;
    if (page == kPageHighlighting) {
        PreviewRules();
    } else if (page == kPageDisplay && callbacks_.previewDisplay) {
        previewed_.insert(id);
        callbacks_.previewDisplay(id, list_.CurrentEntry()->display);
    }
}

bool ConfigSetsDialog::ResolveUnappliedEdits() {
    // Nicht uebernommene Eingaben der Seite nachfragen (wie in den Dialogen
    // der Phasen 10 und 11).
    UINT textId = 0;
    if (page_ == kPageHighlighting && highlighting_->HasUnappliedEdits()) {
        textId = highlighting_->List().Current() >= 0 ? IDS_HL_UNAPPLIED : IDS_HL_UNADDED;
    } else if (page_ == kPageFavorites && favorites_->HasUnappliedEdits()) {
        textId = favorites_->List().Current() >= 0 ? IDS_FV_UNAPPLIED : IDS_FV_UNADDED;
    }
    if (textId == 0) {
        return true;
    }
    const int answer =
        MessageBoxW(hwnd_, LoadStr(textId).c_str(), LoadStr(IDS_CS_TITLE).c_str(), MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDCANCEL) {
        return false;
    }
    if (answer != IDYES) {
        return true;
    }
    // Ungueltiger Eintrag: zurueck zur Seite.
    return page_ == kPageHighlighting ? highlighting_->ApplyOrAdd() : favorites_->ApplyOrAdd();
}

bool ConfigSetsDialog::ValidateCurrent() {
    const ConfigSet* set = list_.CurrentEntry();
    if (!set || set->IsDefault()) {
        return true;
    }
    std::wstring problem;
    bool nameProblem = true;
    const std::wstring name = Trimmed(set->name);
    if (name.empty()) {
        problem = LoadStr(IDS_CS_NAME_EMPTY);
    } else if (ConfigSetNameTaken(list_.Entries(), name, set->id)) {
        problem = FormatStr(IDS_CS_NAME_TAKEN, name);
    } else if (const auto error = ValidatePathPattern(set->patternMode, set->pattern)) {
        nameProblem = false;
        std::wstring detail;
        if (error->kind == PathPatternProblem::Kind::InvalidCharacter) {
            wchar_t text[256]{};
            swprintf_s(text, LoadStr(IDS_CS_PATTERN_INVALID_CHAR).c_str(), error->character,
                       static_cast<int>(error->offset) + 1);
            detail = text;
        } else {
            detail = FormatStr(IDS_CS_PATTERN_REGEX_ERROR, error->regexMessage);
        }
        std::vector<wchar_t> text(LoadStr(IDS_CS_PATTERN_INVALID).size() + name.size() + detail.size() + 1);
        swprintf_s(text.data(), text.size(), LoadStr(IDS_CS_PATTERN_INVALID).c_str(), name.c_str(), detail.c_str());
        problem = text.data();
    }
    if (problem.empty()) {
        return true;
    }
    ShowPage(kPageGeneral);
    MessageBoxW(hwnd_, problem.c_str(), LoadStr(IDS_CS_TITLE).c_str(), MB_OK | MB_ICONWARNING);
    if (nameProblem) {
        general_->FocusName();
    }
    return false;
}

bool ConfigSetsDialog::LeaveCurrent() { return ResolveUnappliedEdits() && ValidateCurrent(); }

void ConfigSetsDialog::Select(int index) {
    list_.SetCurrent(index);
    LoadCurrent();
    RefreshList();
    UpdateTitle();
    UpdateButtons();
}

void ConfigSetsDialog::RefreshList() {
    const int top = static_cast<int>(SendMessageW(listBox_, LB_GETTOPINDEX, 0, 0));
    SendMessageW(listBox_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(listBox_, LB_RESETCONTENT, 0, 0);
    const std::vector<ConfigSet>& sets = list_.Entries();
    for (std::size_t i = 0; i < sets.size(); ++i) {
        std::wstring text = DisplayName(sets[i]);
        if (!sets[i].IsDefault() && !sets[i].visible) {
            text = FormatStr(IDS_CS_HIDDEN_MARK, text);
        }
        if (list_.EntryChanged(static_cast<int>(i))) {
            text = FormatStr(IDS_CS_CHANGED_MARK, text);
        }
        SendMessageW(listBox_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    }
    SendMessageW(listBox_, LB_SETTOPINDEX, static_cast<WPARAM>(std::max(0, top)), 0);
    SendMessageW(listBox_, LB_SETCURSEL, static_cast<WPARAM>(list_.Current()), 0);
    SendMessageW(listBox_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(listBox_, nullptr, TRUE);
}

void ConfigSetsDialog::DrawListItem(const DRAWITEMSTRUCT& item) {
    const std::vector<ConfigSet>& sets = list_.Entries();
    if (item.itemID == static_cast<UINT>(-1) || item.itemID >= sets.size()) {
        return;
    }
    const ConfigSet& set = sets[item.itemID];
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    const bool hidden = !set.IsDefault() && !set.visible;
    const COLORREF color =
        GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : hidden ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT);
    const int unit = std::max(1, Scale(hwnd_, 1));
    const int index = static_cast<int>(item.itemID);
    if (set.IsDefault()) {
        DrawLock(dc, IconCell(index, 0), color, unit);
    }
    if (set.IsDefault() || set.visible) {
        DrawEye(dc, IconCell(index, 1), color, unit);
    }
    if (PatternActive(set)) {
        DrawPattern(dc, IconCell(index, 2), color, unit);
    }
    const int iconWidth = IconCell(index, kIconColumns - 1).right - rect.left;
    // Der Text wie in RefreshList() (Klammern, Stern).
    const int length = static_cast<int>(SendMessageW(listBox_, LB_GETTEXTLEN, item.itemID, 0));
    std::wstring text(static_cast<std::size_t>(std::max(0, length)) + 1, L'\0');
    SendMessageW(listBox_, LB_GETTEXT, item.itemID, reinterpret_cast<LPARAM>(text.data()));
    text.resize(static_cast<std::size_t>(std::max(0, length)));
    HGDIOBJ oldFont = SelectObject(dc, set.IsDefault() && titleFont_ ? titleFont_ : uiFont_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT textRect{rect.left + iconWidth + Scale(hwnd_, 2), rect.top, rect.right - Scale(hwnd_, 2), rect.bottom};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &textRect,
              DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, oldFont);
    if (set.IsDefault() && !selected) {
        // [default] abgesetzt: Linie unter dem Eintrag.
        HPEN pen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DSHADOW));
        HGDIOBJ oldPen = SelectObject(dc, pen);
        MoveToEx(dc, rect.left, rect.bottom - 1, nullptr);
        LineTo(dc, rect.right, rect.bottom - 1);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }
    if ((item.itemState & ODS_FOCUS) != 0 && (item.itemState & ODS_NOFOCUSRECT) == 0) {
        DrawFocusRect(dc, &rect);
    }
}

int ConfigSetsDialog::IconColumnAt(int x) const {
    const int left = Scale(hwnd_, 2);
    const int width = Scale(hwnd_, kIconColumnWidth);
    if (x < left || x >= left + kIconColumns * width) {
        return -1;
    }
    return (x - left) / width;
}

RECT ConfigSetsDialog::IconCell(int item, int column) const {
    RECT rect{};
    SendMessageW(listBox_, LB_GETITEMRECT, static_cast<WPARAM>(item), reinterpret_cast<LPARAM>(&rect));
    const int left = rect.left + Scale(hwnd_, 2) + column * Scale(hwnd_, kIconColumnWidth);
    return RECT{left, rect.top, left + Scale(hwnd_, kIconColumnWidth), rect.bottom};
}

std::wstring ConfigSetsDialog::IconTip(int item, int column) const {
    const std::vector<ConfigSet>& sets = list_.Entries();
    if (item < 0 || item >= static_cast<int>(sets.size())) {
        return {};
    }
    const ConfigSet& set = sets[static_cast<std::size_t>(item)];
    switch (column) {
        case 0:
            return set.IsDefault() ? LoadStr(IDS_CS_TIP_LOCK) : std::wstring();
        case 1:
            return LoadStr(set.IsDefault() ? IDS_CS_TIP_VISIBLE_DEFAULT
                                           : set.visible ? IDS_CS_TIP_VISIBLE : IDS_CS_TIP_HIDDEN);
        case 2:
            if (set.IsDefault()) {
                return LoadStr(IDS_CS_TIP_PATTERN_DEFAULT);
            }
            if (PatternActive(set)) {
                return FormatStr(set.patternMode == PatternMode::Regex ? IDS_CS_TIP_PATTERN_REGEX
                                                                       : IDS_CS_TIP_PATTERN_GLOB,
                                 Trimmed(set.pattern));
            }
            return LoadStr(set.patternEnabled ? IDS_CS_TIP_PATTERN_EMPTY : IDS_CS_TIP_PATTERN_OFF);
        default:
            return {};
    }
}

void ConfigSetsDialog::TrackListTip(int x, int y) {
    int item = -1;
    int column = IconColumnAt(x);
    if (column >= 0) {
        const LRESULT hit = SendMessageW(listBox_, LB_ITEMFROMPOINT, 0, MAKELPARAM(x, y));
        if (HIWORD(hit) == 0 && static_cast<int>(LOWORD(hit)) < static_cast<int>(list_.Entries().size())) {
            item = LOWORD(hit);
        }
    }
    if (item < 0 || IconTip(item, column).empty()) {
        item = -1;
        column = -1;
    }
    if (item == tipItem_ && column == tipColumn_) {
        return;
    }
    tipItem_ = item;
    tipColumn_ = column;
    SendMessageW(listTip_, TTM_POP, 0, 0);
    TTTOOLINFOW info{};
    info.cbSize = sizeof(info);
    info.hwnd = listBox_;
    info.uId = 1;
    info.rect = item >= 0 ? IconCell(item, column) : RECT{0, 0, 0, 0};
    SendMessageW(listTip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&info));
}

LRESULT CALLBACK ConfigSetsDialog::ListSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                                    DWORD_PTR data) {
    auto* self = reinterpret_cast<ConfigSetsDialog*>(data);
    switch (msg) {
        case WM_MOUSEMOVE:
            self->TrackListTip(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            break;
        case WM_MOUSEWHEEL:
        case WM_VSCROLL:
        case WM_MOUSELEAVE:
            // Die Zelle unter der Maus ist danach eine andere: beim naechsten
            // WM_MOUSEMOVE neu bestimmen.
            self->tipItem_ = -2;
            break;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == self->listTip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                self->tipText_ = self->IconTip(self->tipItem_, self->tipColumn_);
                info->lpszText = self->tipText_.data();
                return 0;
            }
            break;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(hwnd, &ConfigSetsDialog::ListSubclassProc, 1);
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void ConfigSetsDialog::UpdateTitle() {
    const ConfigSet* set = list_.CurrentEntry();
    SetWindowTextW(title_, set ? FormatStr(IDS_CS_EDITING, DisplayName(*set)).c_str() : L"");
}

void ConfigSetsDialog::UpdateButtons() {
    const ConfigSet* set = list_.CurrentEntry();
    const bool isDefault = set && set->IsDefault();
    SetWindowTextW(deleteButton_, LoadStr(isDefault ? IDS_CS_RESET : IDS_CS_DELETE).c_str());
    EnableWindow(copyButton_, set != nullptr);
    EnableWindow(deleteButton_, isDefault || list_.CanDeleteSet());
    EnableWindow(upButton_, list_.CanMoveSetUp());
    EnableWindow(downButton_, list_.CanMoveSetDown());
    EnableWindow(apply_, list_.CountChanges() > 0);
}

ConfigSetGeneralEditor::Choice ConfigSetsDialog::Choose(const std::wstring& path) {
    // Mit den aktuellen Eingaben dieses Satzes.
    std::vector<ConfigSet> sets = list_.Entries();
    const int current = list_.Current();
    if (current >= 0) {
        general_->Store(sets[static_cast<std::size_t>(current)]);
    }
    const int chosen = ChooseConfigSet(sets, path);
    ConfigSetGeneralEditor::Choice choice;
    choice.thisSet = chosen == current;
    if (chosen >= 0 && chosen < static_cast<int>(sets.size())) {
        choice.name = DisplayName(sets[static_cast<std::size_t>(chosen)]);
    }
    return choice;
}

void ConfigSetsDialog::OnNew() {
    if (!LeaveCurrent()) {
        return;
    }
    ConfigSet set;
    set.id = NewFilterGroupId();
    if (set.id.empty()) {
        return;
    }
    set.name = UniqueConfigSetName(list_.Entries(), [](int n) {
        return n == 1 ? LoadStr(IDS_CS_NEW_NAME) : Format(IDS_CS_NEW_NAME_N, n);
    });
    list_.AddAtEnd(std::move(set));
    Select(list_.Current());
    ShowPage(kPageGeneral);
    general_->FocusName();
}

void ConfigSetsDialog::OnCopy() {
    const ConfigSet* current = list_.CurrentEntry();
    if (!current || !LeaveCurrent()) {
        return;
    }
    ConfigSet set = *current;
    set.id = NewFilterGroupId();
    if (set.id.empty()) {
        return;
    }
    const std::wstring base = DisplayName(*current);
    set.name = UniqueConfigSetName(list_.Entries(), [&base](int n) {
        if (n == 1) {
            return FormatStr(IDS_CS_COPY_NAME, base);
        }
        wchar_t text[512]{};
        swprintf_s(text, LoadStr(IDS_CS_COPY_NAME_N).c_str(), base.c_str(), n);
        return std::wstring(text);
    });
    if (current->IsDefault()) {
        // Die Kopie von [default] ist ein gewoehnlicher Satz.
        set.visible = true;
    }
    RenewEntryIds(set, NewFilterGroupId);  // eigene Eintraege: echte Kopien (Phase 14).
    list_.Add(std::move(set));  // hinter dem Original.
    Select(list_.Current());
    ShowPage(kPageGeneral);
    general_->FocusName();
}

void ConfigSetsDialog::OnDeleteOrReset() {
    const ConfigSet* current = list_.CurrentEntry();
    if (!current) {
        return;
    }
    // Phase 14: referenzieren andere Saetze seine Eintraege, ersetzt eine
    // Warnung mit Anzahl und Namen die gewohnte Rueckfrage; OK macht die
    // Referenzen zu lokalen Kopien (Break References), Vorgabe ist Cancel.
    const std::vector<ConfigSet> sets = Workspace();
    const ReferenceUsage usage = FindReferencesToSet(sets, current->id);
    const bool reset = current->IsDefault();
    if (!usage.Empty()) {
        wchar_t instruction[1024]{};
        if (reset) {
            swprintf_s(instruction, LoadStr(IDS_CS_REFERENCED_RESET_INSTR).c_str(), usage.count);
        } else {
            swprintf_s(instruction, LoadStr(IDS_CS_REFERENCED_DELETE_INSTR).c_str(), current->name.c_str(),
                       usage.count);
        }
        if (!ConfirmWarning(hwnd_, LoadStr(IDS_CS_TITLE), instruction,
                            FormatStr(IDS_CS_REFERENCED_CONTENT, JoinSetNames(usage.setNames)))) {
            return;
        }
        std::vector<ConfigSet> broken = sets;
        BreakReferencesToSet(broken, current->id, NewFilterGroupId);
        ReplaceOthers(std::move(broken));
        current = list_.CurrentEntry();
    } else if (reset) {
        if (MessageBoxW(hwnd_, LoadStr(IDS_CS_RESET_CONFIRM).c_str(), LoadStr(IDS_CS_TITLE).c_str(),
                        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    } else if (MessageBoxW(hwnd_, FormatStr(IDS_CS_DELETE_CONFIRM, current->name).c_str(),
                           LoadStr(IDS_CS_TITLE).c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    if (reset) {
        ConfigSet set = *current;
        set.rules.clear();
        set.favorites.clear();
        list_.Apply(set);
        Select(list_.Current());
        PreviewRules();
        return;
    }
    list_.Delete();
    Select(list_.Current());
    PreviewRules();
}

void ConfigSetsDialog::OnMove(bool up) {
    if (up ? !list_.CanMoveSetUp() : !list_.CanMoveSetDown()) {
        return;
    }
    if (up) {
        list_.MoveUp();
    } else {
        list_.MoveDown();
    }
    RefreshList();
    UpdateButtons();
    general_->RefreshTest();  // die Reihenfolge bestimmt die Wahl.
}

bool ConfigSetsDialog::Commit() {
    if (!LeaveCurrent()) {
        return false;
    }
    // Die anderen Saetze wurden beim Verlassen geprueft - bis auf Namen, die
    // inzwischen ein anderer Satz bekommen hat.
    const std::vector<ConfigSet>& sets = list_.Entries();
    for (std::size_t i = 0; i < sets.size(); ++i) {
        if (static_cast<int>(i) == list_.Current() || sets[i].IsDefault()) {
            continue;
        }
        const std::wstring name = Trimmed(sets[i].name);
        if (name.empty() || ConfigSetNameTaken(sets, name, sets[i].id) ||
            ValidatePathPattern(sets[i].patternMode, sets[i].pattern)) {
            Select(static_cast<int>(i));
            ValidateCurrent();
            return false;
        }
    }
    if (callbacks_.commit) {
        callbacks_.commit(list_.Entries());
    }
    list_.Rebase();
    previewed_.clear();
    highlighting_->MarkApplied();
    favorites_->MarkApplied();
    RefreshList();
    UpdateButtons();
    return true;
}

void ConfigSetsDialog::OnOk() {
    if (Commit()) {
        Close();
    }
}

void ConfigSetsDialog::OnCancel() {
    const int changes = list_.CountChanges();
    if (changes > 0) {
        if (MessageBoxW(hwnd_, Format(IDS_CS_CANCEL_CONFIRM, changes).c_str(), LoadStr(IDS_CS_TITLE).c_str(),
                        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    }
    if (!previewed_.empty() && callbacks_.revert) {
        callbacks_.revert(previewed_);
    }
    previewed_.clear();
    Close();
}

void ConfigSetsDialog::Close() { running_ = false; }

LRESULT CALLBACK ConfigSetsDialog::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<ConfigSetsDialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<ConfigSetsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        if (self->hwnd_ == hwnd) {
            self->hwnd_ = nullptr;
        }
        self->general_.reset();
        self->highlighting_.reset();
        self->favorites_.reset();
        self->display_.reset();
        self->running_ = false;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT ConfigSetsDialog::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            Layout();
            return 0;
        case WM_GETMINMAXINFO: {
            if (!general_) {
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
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->hwndItem == listBox_) {
                DrawListItem(*item);
                return TRUE;
            }
            break;
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == tabs_) {
                if (header->code == TCN_SELCHANGING) {
                    return ResolveUnappliedEdits() ? FALSE : TRUE;
                }
                if (header->code == TCN_SELCHANGE) {
                    ShowPage(static_cast<int>(SendMessageW(tabs_, TCM_GETCURSEL, 0, 0)));
                    return 0;
                }
            }
            break;
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDOK: OnOk(); return 0;
                case IDCANCEL: OnCancel(); return 0;
                case kIdApply: Commit(); return 0;
                case kIdNew: OnNew(); return 0;
                case kIdCopy: OnCopy(); return 0;
                case kIdDelete: OnDeleteOrReset(); return 0;
                case kIdUp: OnMove(true); return 0;
                case kIdDown: OnMove(false); return 0;
                case kIdList:
                    if (HIWORD(wParam) == LBN_SELCHANGE) {
                        const int selected = static_cast<int>(SendMessageW(listBox_, LB_GETCURSEL, 0, 0));
                        if (selected < 0 || selected == list_.Current()) {
                            return 0;
                        }
                        if (!LeaveCurrent()) {
                            SendMessageW(listBox_, LB_SETCURSEL, static_cast<WPARAM>(list_.Current()), 0);
                            return 0;
                        }
                        Select(selected);
                    }
                    return 0;
                default: break;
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
