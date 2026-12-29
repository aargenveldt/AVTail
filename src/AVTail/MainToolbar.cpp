#include "MainToolbar.h"

#include "GlyphDrawing.h"

#include <algorithm>

#include "AppSettings.h"
#include "FontList.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kHostClassName[] = L"AVTailToolbarHost";

// Befehle der Toolbar-Buttons (WM_COMMAND an den Host): kCmdBase + der Wert
// von ToolbarItem.
constexpr int kCmdBase = 1000;
constexpr int CommandOf(ToolbarItem item) {
    return kCmdBase + static_cast<int>(item);
}

// IDs der Steuerelemente ueber den Platzhaltern.
enum : int {
    kIdEncoding = 1102,
    kIdFont,
    kIdSize,
    kIdPath,
    kIdConfigSet,
};

// Bilder der Buttons in der ImageList (Reihenfolge des Ladens).
struct ButtonInfo {
    ToolbarItem item;
    UINT iconId;     // 0 = gezeichnet.
    UINT textId;     // Beschriftung.
    UINT tipId;      // Tooltip (0 = Beschriftung).
    bool check;      // Umschalt-Button.
};
constexpr ButtonInfo kButtons[] = {
    {ToolbarItem::Open, IDI_TB_OPEN, IDS_TB_OPEN, IDS_TB_TIP_OPEN, false},
    {ToolbarItem::Close, IDI_TB_CLOSE, IDS_TB_CLOSE, IDS_TB_TIP_CLOSE, false},
    {ToolbarItem::FollowTail, 0, IDS_TB_FOLLOWING, 0, false},
    {ToolbarItem::Filter, IDI_TB_FILTER, IDS_TB_FILTER, IDS_TB_TIP_FILTER, true},
    {ToolbarItem::WordWrap, IDI_TB_WORD_WRAP, IDS_TB_WORD_WRAP, IDS_TB_TIP_WORD_WRAP, true},
    {ToolbarItem::Highlighting, IDI_TB_HIGHLIGHTING, IDS_TB_HIGHLIGHTING, IDS_TB_TIP_HIGHLIGHTING, false},
    {ToolbarItem::FontBigger, IDI_TB_FONT_BIGGER, IDS_TB_FONT_BIGGER_SHORT, IDS_TB_FONT_BIGGER, false},
    {ToolbarItem::FontSmaller, IDI_TB_FONT_SMALLER, IDS_TB_FONT_SMALLER_SHORT, IDS_TB_FONT_SMALLER, false},
    {ToolbarItem::SpacingBigger, IDI_TB_SPACING_BIGGER, IDS_TB_SPACING_BIGGER_SHORT, IDS_TB_SPACING_BIGGER, false},
    {ToolbarItem::SpacingSmaller, IDI_TB_SPACING_SMALLER, IDS_TB_SPACING_SMALLER_SHORT, IDS_TB_SPACING_SMALLER,
     false},
    {ToolbarItem::Reset, IDI_TB_RESET, IDS_TB_RESET_SHORT, IDS_TB_RESET, false},
    // [24] gezeichnet (Pilcrow), siehe CreateImages().
    {ToolbarItem::SpecialChars, 0, IDS_TB_SPECIAL_CHARS, IDS_TB_TIP_SPECIAL_CHARS, true},
};

const ButtonInfo* FindButton(ToolbarItem item) {
    for (const ButtonInfo& info : kButtons) {
        if (info.item == item) {
            return &info;
        }
    }
    return nullptr;
}

bool HighContrast() {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

COLORREF Darken(COLORREF color, int percent) {
    auto channel = [percent](int value) { return value * (100 - percent) / 100; };
    return RGB(channel(GetRValue(color)), channel(GetGValue(color)), channel(GetBValue(color)));
}

// Schwarz oder weiss - je nachdem, was auf `background` besser lesbar ist.
COLORREF ContrastText(COLORREF background) {
    const int luminance = (299 * GetRValue(background) + 587 * GetGValue(background) + 114 * GetBValue(background)) /
                          1000;
    return luminance >= 128 ? RGB(0, 0, 0) : RGB(255, 255, 255);
}

// [12]: Liste der Schriftgroessen.
constexpr int kFontSizes[] = {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72};

// Eintraege der Kodierungs-Combobox in Listenreihenfolge ([12]; "Default"
// entfaellt, solange der Standard "Auto" ist - siehe EncodingChoice.h).
constexpr EncodingChoice::Kind kEncodingKinds[] = {
    EncodingChoice::Kind::Auto,    EncodingChoice::Kind::Ascii,   EncodingChoice::Kind::Ansi,
    EncodingChoice::Kind::Utf8,    EncodingChoice::Kind::Utf16LE, EncodingChoice::Kind::Utf16BE,
};

std::wstring WindowText(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(hwnd, text.data(), length + 1);
    text.resize(static_cast<std::size_t>(length));
    return text;
}

bool EqualsIgnoreCase(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                TRUE) == CSTR_EQUAL;
}

// Breite eines Textes in der UI-Schrift.
int TextWidth(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(size.cx);
}

}  // namespace

MainToolbar::~MainToolbar() {
    if (images_) {
        ImageList_Destroy(images_);
    }
    for (HBITMAP glyph : {followGlyph_, pauseGlyph_}) {
        if (glyph) {
            DeleteObject(glyph);
        }
    }
}

bool MainToolbar::Create(HWND parent, HINSTANCE instance, HFONT uiFont) {
    instance_ = instance;
    uiFont_ = uiFont;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &MainToolbar::StaticWndProc;
        wc.hInstance = instance;
        wc.lpszClassName = kHostClassName;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(0, kHostClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, parent, nullptr,
                    instance, this);
    if (!host_) {
        return false;
    }
    CreateToolbar();
    CreateControls();
    SetLayout(CurrentSettings().toolbar);
    Update(State{});
    return true;
}

LRESULT CALLBACK MainToolbar::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* created = reinterpret_cast<MainToolbar*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        created->host_ = hwnd;
    }
    auto* self = reinterpret_cast<MainToolbar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->host_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT MainToolbar::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            OnCommand(LOWORD(wParam), HIWORD(wParam), reinterpret_cast<HWND>(lParam));
            return 0;
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (item->CtlType == ODT_COMBOBOX && item->CtlID == kIdFont) {
                fontList_.Measure(*item, fontCombo_);
                return TRUE;
            }
            return FALSE;
        }
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->CtlType == ODT_COMBOBOX && item->CtlID == kIdFont) {
                fontList_.Draw(*item);
                return TRUE;
            }
            return FALSE;
        }
        case WM_NOTIFY: {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header->hwndFrom == controlTips_ && header->code == TTN_GETDISPINFOW) {
                OnControlTip(*reinterpret_cast<NMTTDISPINFOW*>(lParam));
                return 0;
            }
            if (header->hwndFrom == toolbar_) {
                if (header->code == NM_CUSTOMDRAW) {
                    return OnCustomDraw(*reinterpret_cast<NMTBCUSTOMDRAW*>(lParam));
                }
                if (header->code == TBN_GETINFOTIPW) {
                    OnGetInfoTip(*reinterpret_cast<NMTBGETINFOTIPW*>(lParam));
                    return 0;
                }
            }
            return DefWindowProcW(host_, msg, wParam, lParam);
        }
        case WM_CTLCOLORSTATIC:
            return DefWindowProcW(host_, msg, wParam, lParam);
        default:
            return DefWindowProcW(host_, msg, wParam, lParam);
    }
}

void MainToolbar::CreateToolbar() {
    toolbar_ = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr,
                               WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TBSTYLE_FLAT | TBSTYLE_LIST |
                                   TBSTYLE_TOOLTIPS | CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
                               0, 0, 0, 0, host_, nullptr, instance_, nullptr);
    SendMessageW(toolbar_, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    // MIXEDBUTTONS: Text nur bei BTNS_SHOWTEXT sichtbar; die Tooltips kommen
    // fuer alle Buttons aus TBN_GETINFOTIP.
    SendMessageW(toolbar_, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_DOUBLEBUFFER);
    SendMessageW(toolbar_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);

    // Symbolgroesse nach System-DPI: die naechste der vorhandenen Groessen
    // (tools/make_toolbar_icons.py: 16/20/24/32).
    HDC dc = GetDC(host_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(host_, dc);
    iconSize_ = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
    images_ = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 14, 0);
    for (const ButtonInfo& info : kButtons) {
        if (!info.iconId) {
            continue;
        }
        HICON icon = static_cast<HICON>(
            LoadImageW(instance_, MAKEINTRESOURCEW(info.iconId), IMAGE_ICON, iconSize_, iconSize_, LR_DEFAULTCOLOR));
        ImageList_AddIcon(images_, icon);
        DestroyIcon(icon);
    }
    // "Follow Tail": gezeichnete Symbole wie "Follow" der Filteransicht
    // (einheitliche Formensprache; ausgegraut zeichnet die Toolbar sie grau),
    // dazu "Paused". Fuer die eigene Darstellung auf Farbe dieselben in
    // Schwarz bzw. Weiss (ContrastText).
    auto drawFollow = [](HDC glyphDc, int size) { DrawGlyphFollow(glyphDc, size, size); };
    auto drawPause = [](HDC glyphDc, int size) { DrawGlyphPause(glyphDc, size); };
    HBITMAP follow = RenderGlyph(iconSize_, kFollowGlyphColor, drawFollow);
    followImage_ = ImageList_Add(images_, follow, nullptr);
    DeleteObject(follow);
    HBITMAP pause = RenderGlyph(iconSize_, RGB(90, 90, 90), drawPause);
    pauseImage_ = ImageList_Add(images_, pause, nullptr);
    DeleteObject(pause);
    // [24] "Special Characters": ein Pilcrow wie "Show All Characters"
    // anderer Editoren - gezeichnet, keine weitere Bilddatei.
    auto drawSpecial = [](HDC glyphDc, int size) { DrawGlyphPilcrow(glyphDc, size); };
    HBITMAP special = RenderGlyphSmooth(iconSize_, RGB(0x20, 0x50, 0x90), drawSpecial);
    specialImage_ = ImageList_Add(images_, special, nullptr);
    DeleteObject(special);
    // Ausgegraut entsaettigt die Toolbar das Bild nur - das dunkle Blau wird
    // ein fast ebenso dunkles Grau und wirkt aktiv. Deshalb ein eigenes,
    // helles Bild (SetState()).
    HBITMAP specialDisabled = RenderGlyphSmooth(iconSize_, RGB(160, 160, 160), drawSpecial);
    specialDisabledImage_ = ImageList_Add(images_, specialDisabled, nullptr);
    DeleteObject(specialDisabled);
    followGlyph_ = RenderGlyph(iconSize_, RGB(0, 0, 0), drawFollow);
    pauseGlyph_ = RenderGlyph(iconSize_, RGB(0, 0, 0), drawPause);
    SendMessageW(toolbar_, TB_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(images_));
    SendMessageW(toolbar_, TB_SETMAXTEXTROWS, 1, 0);
}

int MainToolbar::PlaceholderWidth(ToolbarItem item) const {
    // Breiten relativ zur Schrift (skaliert mit der DPI).
    TEXTMETRICW metrics{};
    HDC dc = GetDC(host_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    SelectObject(dc, old);
    ReleaseDC(host_, dc);
    const int charWidth = static_cast<int>(metrics.tmAveCharWidth);
    const int arrowWidth = GetSystemMetrics(SM_CXVSCROLL);
    switch (item) {
        case ToolbarItem::ConfigSet: return 18 * charWidth + arrowWidth + 4;
        case ToolbarItem::Encoding: return 17 * charWidth + arrowWidth + 4;
        case ToolbarItem::FontFace: return 22 * charWidth + arrowWidth + 4;
        case ToolbarItem::FontSize: return 4 * charWidth + arrowWidth + 4;
        case ToolbarItem::Path:
            for (const ToolbarEntry& entry : layout_) {
                if (entry.item == ToolbarItem::Path && !entry.spring) {
                    return MulDiv(entry.widthPx, dpi, 96) + 4;
                }
            }
            return 1;  // Restbreite - ergibt sich in Layout().
        default: return 0;
    }
}

HWND MainToolbar::ControlOf(ToolbarItem item) const {
    switch (item) {
        case ToolbarItem::ConfigSet: return configSetCombo_;
        case ToolbarItem::Encoding: return encodingCombo_;
        case ToolbarItem::FontFace: return fontCombo_;
        case ToolbarItem::FontSize: return sizeCombo_;
        case ToolbarItem::Path: return pathEdit_;
        default: return nullptr;
    }
}

int MainToolbar::IndexOf(ToolbarItem item) const {
    for (std::size_t i = 0; i < layout_.size(); ++i) {
        if (layout_[i].item == item) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void MainToolbar::SetLayout(const ToolbarLayout& layout) {
    layout_ = layout;
    updating_ = true;
    while (SendMessageW(toolbar_, TB_BUTTONCOUNT, 0, 0) > 0) {
        SendMessageW(toolbar_, TB_DELETEBUTTON, 0, 0);
    }
    buttonTexts_.assign(layout_.size(), std::wstring());
    std::vector<TBBUTTON> buttons;
    int imageIndex = 0;
    std::map<ToolbarItem, int> images;
    for (const ButtonInfo& info : kButtons) {
        if (info.iconId) {
            images[info.item] = imageIndex++;
        }
    }
    images[ToolbarItem::FollowTail] = followImage_;
    images[ToolbarItem::SpecialChars] = specialImage_;
    // Beschriftung des Follow-Schalters: so breit wie die laengste der drei.
    const std::wstring followTexts[] = {LoadStr(IDS_TB_FOLLOWING), LoadStr(IDS_TB_PAUSED),
                                        LoadStr(IDS_OPEN_FOLLOW_TAIL)};
    std::wstring longestFollow;
    for (const std::wstring& text : followTexts) {
        if (TextWidth(host_, uiFont_, text) > TextWidth(host_, uiFont_, longestFollow)) {
            longestFollow = text;
        }
    }
    for (std::size_t i = 0; i < layout_.size(); ++i) {
        const ToolbarEntry& entry = layout_[i];
        TBBUTTON b{};
        const ToolbarItemKind kind = KindOf(entry.item);
        if (kind == ToolbarItemKind::Separator) {
            b.fsStyle = BTNS_SEP;  // Breite 0 = Standardbreite mit Strich.
        } else if (kind != ToolbarItemKind::Button) {
            b.iBitmap = PlaceholderWidth(entry.item);  // bei BTNS_SEP: Breite in Pixeln.
            b.fsStyle = BTNS_SEP;
            b.idCommand = CommandOf(entry.item);
        } else {
            const ButtonInfo* info = FindButton(entry.item);
            buttonTexts_[i] = entry.item == ToolbarItem::FollowTail ? longestFollow : LoadStr(info->textId);
            b.idCommand = CommandOf(entry.item);
            b.fsState = TBSTATE_ENABLED;
            b.fsStyle = static_cast<BYTE>(BTNS_AUTOSIZE | (info->check ? BTNS_CHECK : 0) |
                                          (entry.label != ButtonLabel::Icon ? BTNS_SHOWTEXT : 0));
            b.iBitmap = entry.label == ButtonLabel::Text ? I_IMAGENONE : images[entry.item];
            b.iString = reinterpret_cast<INT_PTR>(buttonTexts_[i].c_str());
        }
        buttons.push_back(b);
    }
    if (!buttons.empty()) {
        SendMessageW(toolbar_, TB_ADDBUTTONS, buttons.size(), reinterpret_cast<LPARAM>(buttons.data()));
    }
    // Follow-Schalter: feste Breite, damit die Leiste beim Umschalten nicht
    // springt.
    followWidth_ = 0;
    if (const int index = IndexOf(ToolbarItem::FollowTail); index >= 0) {
        RECT rect{};
        SendMessageW(toolbar_, TB_GETITEMRECT, index, reinterpret_cast<LPARAM>(&rect));
        followWidth_ = rect.right - rect.left;
        TBBUTTONINFOW info{};
        info.cbSize = sizeof(info);
        info.dwMask = TBIF_SIZE | TBIF_STYLE;
        info.cx = static_cast<WORD>(followWidth_);
        info.fsStyle = static_cast<BYTE>(buttons[static_cast<std::size_t>(index)].fsStyle & ~BTNS_AUTOSIZE);
        SendMessageW(toolbar_, TB_SETBUTTONINFOW, CommandOf(ToolbarItem::FollowTail), reinterpret_cast<LPARAM>(&info));
    }
    for (ToolbarItem item : {ToolbarItem::ConfigSet, ToolbarItem::Encoding, ToolbarItem::FontFace,
                             ToolbarItem::FontSize, ToolbarItem::Path}) {
        ShowWindow(ControlOf(item), IndexOf(item) >= 0 ? SW_SHOWNA : SW_HIDE);
    }
    const DWORD buttonSize = static_cast<DWORD>(SendMessageW(toolbar_, TB_GETBUTTONSIZE, 0, 0));
    RECT comboRect{};
    GetWindowRect(encodingCombo_, &comboRect);
    height_ = std::max(static_cast<int>(HIWORD(buttonSize)), static_cast<int>(comboRect.bottom - comboRect.top)) + 4;
    updating_ = false;
    initialized_ = false;  // naechstes Update() setzt alles.
    Update(state_);
    Layout();
}

void MainToolbar::Refresh() {
    InvalidateRect(toolbar_, nullptr, TRUE);
}

void MainToolbar::CreateControls() {
    const DWORD comboStyle = WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL;
    auto create = [this](const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle, int id) {
        HWND hwnd = CreateWindowExW(exStyle, cls, text, style, 0, 0, 100, 300, host_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    // Konfigurationssatz (Phase 13): nur Auswahl, keine Eingabe.
    configSetCombo_ = create(WC_COMBOBOXW, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | CBS_DROPDOWNLIST,
                             0, kIdConfigSet);
    SendMessageW(configSetCombo_, CB_SETMINVISIBLE, 20, 0);
    encodingCombo_ = create(WC_COMBOBOXW, L"", comboStyle, 0, kIdEncoding);
    for (EncodingChoice::Kind kind : kEncodingKinds) {
        SendMessageW(encodingCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(EncodingChoiceLabel(EncodingChoice{kind, 0}).c_str()));
    }
    fontCombo_ = create(WC_COMBOBOXW, L"", comboStyle | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, 0, kIdFont);
    SendMessageW(fontCombo_, CB_SETMINVISIBLE, 20, 0);
    fontList_.Fill(fontCombo_, uiFont_);
    sizeCombo_ = create(WC_COMBOBOXW, L"", comboStyle, 0, kIdSize);
    for (int size : kFontSizes) {
        SendMessageW(sizeCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(std::to_wstring(size).c_str()));
    }
    SendMessageW(sizeCombo_, CB_SETMINVISIBLE, static_cast<WPARAM>(ARRAYSIZE(kFontSizes)), 0);
    pathEdit_ = create(WC_EDITW, L"", WS_CHILD | WS_VISIBLE | ES_READONLY | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                       kIdPath);

    // Enter/Escape im Eingabefeld der Comboboxen (Handeingabe uebernehmen
    // bzw. verwerfen) - das Edit-Control meldet sie nicht von selbst.
    for (HWND combo : {encodingCombo_, fontCombo_, sizeCombo_}) {
        COMBOBOXINFO info{};
        info.cbSize = sizeof(info);
        if (GetComboBoxInfo(combo, &info) && info.hwndItem) {
            SetWindowSubclass(info.hwndItem, &MainToolbar::ComboEditSubclassProc, 1,
                              reinterpret_cast<DWORD_PTR>(this));
        }
    }
    CreateControlTips();
}

std::span<const int> MainToolbar::FontSizes() {
    return kFontSizes;
}

std::span<const EncodingChoice::Kind> MainToolbar::EncodingKinds() {
    return kEncodingKinds;
}

void MainToolbar::CreateControlTips() {
    controlTips_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                   CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, host_, nullptr,
                                   instance_, nullptr);
    if (!controlTips_) {
        return;
    }
    // Ueber dem Eingabefeld einer Combobox kommt die Maus beim Edit-Control
    // an, nicht bei der Combobox - beide bekommen denselben Text.
    auto add = [this](HWND window) {
        TTTOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        tool.hwnd = host_;
        tool.uId = reinterpret_cast<UINT_PTR>(window);
        tool.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(controlTips_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    };
    for (HWND control : {configSetCombo_, encodingCombo_, fontCombo_, sizeCombo_, pathEdit_}) {
        add(control);
        COMBOBOXINFO info{};
        info.cbSize = sizeof(info);
        if (control != pathEdit_ && GetComboBoxInfo(control, &info) && info.hwndItem) {
            add(info.hwndItem);
        }
    }
}

void MainToolbar::OnControlTip(NMTTDISPINFOW& info) {
    HWND window = reinterpret_cast<HWND>(info.hdr.idFrom);
    if (window && GetParent(window) != host_) {
        window = GetParent(window);  // Eingabefeld einer Combobox.
    }
    UINT id = 0;
    if (window == configSetCombo_) {
        id = IDS_TB_TIP_CONFIG_SET;
    } else if (window == encodingCombo_) {
        id = IDS_TB_TIP_ENCODING;
    } else if (window == fontCombo_) {
        id = IDS_TB_TIP_FONT_FACE;
    } else if (window == sizeCombo_) {
        id = IDS_TB_TIP_FONT_SIZE;
    }
    if (window == pathEdit_) {
        // Der volle Pfad - das Feld kuerzt ihn bei schmaler Leiste.
        controlTipText_ = state_.hasTab && !state_.pathText.empty() ? state_.pathText : LoadStr(IDS_TB_TIP_PATH);
    } else {
        controlTipText_ = id ? LoadStr(id) : std::wstring();
    }
    info.lpszText = controlTipText_.data();
}

LRESULT CALLBACK MainToolbar::ComboEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                                    DWORD_PTR refData) {
    auto* self = reinterpret_cast<MainToolbar*>(refData);
    if (msg == WM_KEYDOWN && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
        HWND combo = GetParent(hwnd);
        if (SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0)) {
            return DefSubclassProc(hwnd, msg, wParam, lParam);  // Liste offen: Combobox selbst.
        }
        if (wParam == VK_RETURN) {
            self->CommitCombo(combo);
        } else if (combo == self->encodingCombo_) {
            self->ShowEncoding();
        } else if (combo == self->fontCombo_) {
            self->ShowFont();
        } else {
            self->ShowSize();
        }
        return 0;
    }
    if (msg == WM_CHAR && (wParam == L'\r' || wParam == 27)) {
        return 0;  // kein Warnton fuer Enter/Escape.
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void MainToolbar::SetBounds(int x, int y, int width) {
    width_ = width;
    SetWindowPos(host_, nullptr, x, y, width, height_, SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();
}

void MainToolbar::Layout() {
    if (width_ <= 0) {
        return;
    }
    const DWORD buttonSize = static_cast<DWORD>(SendMessageW(toolbar_, TB_GETBUTTONSIZE, 0, 0));
    const int buttonHeight = HIWORD(buttonSize);
    SetWindowPos(toolbar_, nullptr, 0, (height_ - buttonHeight) / 2, width_, buttonHeight,
                 SWP_NOZORDER | SWP_NOACTIVATE);

    // Pfadfeld mit "Spring" ([14]): nimmt die Breite, die die uebrigen
    // Eintraege frei lassen - auch wenn noch welche rechts davon stehen.
    const int pathIndex = IndexOf(ToolbarItem::Path);
    if (pathIndex >= 0 && layout_[static_cast<std::size_t>(pathIndex)].spring) {
        RECT path{};
        SendMessageW(toolbar_, TB_GETITEMRECT, pathIndex, reinterpret_cast<LPARAM>(&path));
        RECT last{};
        SendMessageW(toolbar_, TB_GETITEMRECT, layout_.size() - 1, reinterpret_cast<LPARAM>(&last));
        const int others = static_cast<int>(last.right) - static_cast<int>(path.right - path.left);
        const int width = std::max(kMinPathWidthPx, width_ - others - 4);
        if (width != path.right - path.left) {
            TBBUTTONINFOW info{};
            info.cbSize = sizeof(info);
            info.dwMask = TBIF_SIZE;
            info.cx = static_cast<WORD>(width);
            SendMessageW(toolbar_, TB_SETBUTTONINFOW, CommandOf(ToolbarItem::Path), reinterpret_cast<LPARAM>(&info));
        }
    }
    for (ToolbarItem item : {ToolbarItem::ConfigSet, ToolbarItem::Encoding, ToolbarItem::FontFace,
                             ToolbarItem::FontSize, ToolbarItem::Path}) {
        const int index = IndexOf(item);
        if (index < 0) {
            continue;
        }
        RECT rect{};
        SendMessageW(toolbar_, TB_GETITEMRECT, index, reinterpret_cast<LPARAM>(&rect));
        PositionOverPlaceholder(ControlOf(item), index, std::max(1, static_cast<int>(rect.right - rect.left) - 4));
    }
}

void MainToolbar::PositionOverPlaceholder(HWND control, int buttonIndex, int width) {
    RECT rect{};
    SendMessageW(toolbar_, TB_GETITEMRECT, buttonIndex, reinterpret_cast<LPARAM>(&rect));
    RECT toolbarRect{};
    GetWindowRect(toolbar_, &toolbarRect);
    MapWindowPoints(nullptr, host_, reinterpret_cast<POINT*>(&toolbarRect), 2);
    RECT controlRect{};
    GetWindowRect(control, &controlRect);
    int controlHeight = controlRect.bottom - controlRect.top;
    if (control == pathEdit_) {
        // So hoch wie die Comboboxen.
        RECT comboRect{};
        GetWindowRect(encodingCombo_, &comboRect);
        controlHeight = comboRect.bottom - comboRect.top;
    }
    const int x = toolbarRect.left + rect.left;
    const int y = (height_ - controlHeight) / 2;
    // Comboboxen: die angegebene Hoehe bestimmt die aufgeklappte Liste.
    const bool isCombo =
        control == configSetCombo_ || control == encodingCombo_ || control == fontCombo_ || control == sizeCombo_;
    SetWindowPos(control, HWND_TOP, x, y, width, isCombo ? 300 : controlHeight, SWP_NOACTIVATE);
    // Eine Combobox markiert bei jeder Groessenaenderung ihren Text - ausser
    // waehrend der Benutzer darin arbeitet, wieder aufheben.
    HWND focus = GetFocus();
    if (isCombo && control != configSetCombo_ && focus != control && GetParent(focus) != control) {
        SendMessageW(control, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
    }
}

void MainToolbar::OnCommand(int id, int code, HWND control) {
    if (updating_) {
        return;
    }
    switch (id) {
        case CommandOf(ToolbarItem::Open): Fire(Event{Event::Kind::Open}); return;
        case CommandOf(ToolbarItem::Close): Fire(Event{Event::Kind::Close}); return;
        case CommandOf(ToolbarItem::Highlighting): Fire(Event{Event::Kind::Highlighting}); return;
        case CommandOf(ToolbarItem::FontBigger): Fire(Event{Event::Kind::FontBigger}); return;
        case CommandOf(ToolbarItem::FontSmaller): Fire(Event{Event::Kind::FontSmaller}); return;
        case CommandOf(ToolbarItem::SpacingBigger): Fire(Event{Event::Kind::SpacingBigger}); return;
        case CommandOf(ToolbarItem::SpacingSmaller): Fire(Event{Event::Kind::SpacingSmaller}); return;
        case CommandOf(ToolbarItem::Reset): Fire(Event{Event::Kind::Reset}); return;
        case CommandOf(ToolbarItem::Filter): {
            Event event{Event::Kind::Filter};
            event.flag = SendMessageW(toolbar_, TB_ISBUTTONCHECKED, id, 0) != 0;
            Fire(event);
            return;
        }
        case CommandOf(ToolbarItem::WordWrap): {
            Event event{Event::Kind::WordWrap};
            event.flag = SendMessageW(toolbar_, TB_ISBUTTONCHECKED, id, 0) != 0;
            Fire(event);
            return;
        }
        case CommandOf(ToolbarItem::SpecialChars): {
            Event event{Event::Kind::SpecialChars};
            event.flag = SendMessageW(toolbar_, TB_ISBUTTONCHECKED, id, 0) != 0;
            Fire(event);
            return;
        }
        case CommandOf(ToolbarItem::FollowTail): {
            // Kein Umschalt-Button mehr ([14]): der Zustand kommt aus State.
            Event event{Event::Kind::Follow};
            event.flag = !state_.following;
            Fire(event);
            return;
        }
        default:
            break;
    }
    if (control == configSetCombo_) {
        if (code != CBN_SELENDOK) {
            return;
        }
        const int index = static_cast<int>(SendMessageW(control, CB_GETCURSEL, 0, 0));
        if (index < 0) {
            return;
        }
        if (index >= static_cast<int>(state_.configSets.size())) {
            // "Edit configuration sets..." - die Auswahl zeigt wieder den Satz.
            ShowConfigSets();
            Fire(Event{Event::Kind::EditConfigSets});
            return;
        }
        Event event{Event::Kind::ConfigSet};
        event.text = state_.configSets[static_cast<std::size_t>(index)].first;
        if (event.text != state_.configSetId) {
            Fire(event);
        }
        return;
    }
    if (control != encodingCombo_ && control != fontCombo_ && control != sizeCombo_) {
        return;
    }
    switch (code) {
        case CBN_SELENDOK: {
            // Auswahl aus der Liste wirkt sofort ([12]).
            const int index = static_cast<int>(SendMessageW(control, CB_GETCURSEL, 0, 0));
            if (index < 0) {
                return;
            }
            if (control == encodingCombo_) {
                Event event{Event::Kind::Encoding};
                event.encoding = EncodingChoice{kEncodingKinds[index], 0};
                if (event.encoding != state_.encoding) {
                    Fire(event);
                }
            } else if (control == fontCombo_) {
                if (fontList_.IsHeader(index)) {
                    ShowFont();  // Ueberschriften sind nicht waehlbar.
                    return;
                }
                Event event{Event::Kind::FontFace};
                event.text = ComboItemText(fontCombo_, index);
                if (!EqualsIgnoreCase(event.text, state_.fontFace)) {
                    Fire(event);
                }
            } else {
                Event event{Event::Kind::FontSize};
                event.value = kFontSizes[index];
                if (event.value != state_.fontSize) {
                    Fire(event);
                }
            }
            return;
        }
        case CBN_KILLFOCUS:
            // Handeingabe wirkt beim Verlassen der Combobox ([12]).
            CommitCombo(control);
            return;
        case CBN_EDITUPDATE:
            if (control == fontCombo_) {
                AutoCompleteFont();
            }
            return;
        default:
            return;
    }
}

void MainToolbar::CommitCombo(HWND combo) {
    if (combo == encodingCombo_) {
        CommitEncodingText();
    } else if (combo == fontCombo_) {
        CommitFontText();
    } else if (combo == sizeCombo_) {
        CommitSizeText();
    }
}

// Ungueltige Eingaben: Warnton, und der bisherige Wert erscheint wieder
// ([12]-Rueckfrage 6 zu Phase 4).
void MainToolbar::CommitEncodingText() {
    if (!state_.hasTab) {
        return;
    }
    const std::optional<EncodingChoice> choice = ParseEncodingChoice(WindowText(encodingCombo_));
    const bool valid = choice && (choice->kind != EncodingChoice::Kind::CodePage || IsValidCodePage(choice->codePage));
    if (!valid) {
        MessageBeep(MB_ICONWARNING);
        ShowEncoding();
        return;
    }
    if (*choice == state_.encoding) {
        ShowEncoding();  // Schreibweise vereinheitlichen.
        return;
    }
    Event event{Event::Kind::Encoding};
    event.encoding = *choice;
    Fire(event);
}

void MainToolbar::CommitFontText() {
    if (!state_.hasTab) {
        return;
    }
    // Auch Schriften einer eingeklappten Gruppe ([14]).
    const std::optional<std::wstring> found = fontList_.FindFace(WindowText(fontCombo_));
    if (!found) {
        MessageBeep(MB_ICONWARNING);
        ShowFont();
        return;
    }
    const std::wstring& face = *found;  // Schreibweise aus der Liste.
    if (EqualsIgnoreCase(face, state_.fontFace)) {
        ShowFont();
        return;
    }
    Event event{Event::Kind::FontFace};
    event.text = face;
    Fire(event);
}

void MainToolbar::CommitSizeText() {
    if (!state_.hasTab) {
        return;
    }
    const std::wstring text = WindowText(sizeCombo_);
    int value = 0;
    bool valid = !text.empty() && text.size() <= 2;
    for (wchar_t c : text) {
        valid = valid && c >= L'0' && c <= L'9';
        value = value * 10 + (c - L'0');
    }
    if (!valid || value < kMinFontSize || value > kMaxFontSize) {
        MessageBeep(MB_ICONWARNING);
        ShowSize();
        return;
    }
    if (value == state_.fontSize) {
        ShowSize();
        return;
    }
    Event event{Event::Kind::FontSize};
    event.value = value;
    Fire(event);
}

// Autovervollstaendigen ([12]): ergaenzt die Eingabe um den Rest des ersten
// passenden Listeneintrags und markiert die Ergaenzung - weitertippen
// ersetzt sie. Nur beim Verlaengern der Eingabe, damit Ruecktaste/Entf
// nicht sofort wieder ergaenzt werden.
void MainToolbar::AutoCompleteFont() {
    const std::wstring text = WindowText(fontCombo_);
    const std::size_t typedLength = text.size();
    const bool grew = typedLength > lastFontTextLength_;
    lastFontTextLength_ = typedLength;
    if (!grew || text.empty()) {
        return;
    }
    const std::optional<std::wstring> found = fontList_.FindFace(text, true);
    if (!found) {
        return;
    }
    const std::wstring& match = *found;
    updating_ = true;
    SetWindowTextW(fontCombo_, match.c_str());
    SendMessageW(fontCombo_, CB_SETEDITSEL, 0, MAKELPARAM(typedLength, -1));
    updating_ = false;
}

void MainToolbar::ShowEncoding() {
    updating_ = true;
    if (state_.encoding.kind == EncodingChoice::Kind::CodePage) {
        SendMessageW(encodingCombo_, CB_SETCURSEL, static_cast<WPARAM>(-1), 0);
        SetWindowTextW(encodingCombo_, EncodingChoiceLabel(state_.encoding).c_str());
    } else if (state_.encoding.kind == EncodingChoice::Kind::Auto) {
        // "Auto (UTF-8)" - die erkannte Kodierung mit anzeigen
        // ([12]-Rueckfrage 7 zu Phase 4).
        SendMessageW(encodingCombo_, CB_SETCURSEL, static_cast<WPARAM>(-1), 0);
        std::wstring text = EncodingChoiceLabel(state_.encoding);
        if (!state_.effectiveEncoding.empty()) {
            text += L" (" + state_.effectiveEncoding + L")";
        }
        SetWindowTextW(encodingCombo_, state_.hasTab ? text.c_str() : L"");
    } else {
        for (int i = 0; i < static_cast<int>(ARRAYSIZE(kEncodingKinds)); ++i) {
            if (kEncodingKinds[i] == state_.encoding.kind) {
                SendMessageW(encodingCombo_, CB_SETCURSEL, i, 0);
            }
        }
    }
    // CB_SETCURSEL markiert den Text im Eingabefeld - nicht gewollt.
    SendMessageW(encodingCombo_, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
    updating_ = false;
}

void MainToolbar::ShowFont() {
    updating_ = true;
    const int index = fontList_.SelectFace(state_.hasTab ? state_.fontFace : std::wstring(), false);
    if (index < 0) {
        SendMessageW(fontCombo_, CB_SETCURSEL, static_cast<WPARAM>(-1), 0);
        SetWindowTextW(fontCombo_, state_.hasTab ? state_.fontFace.c_str() : L"");
    }
    lastFontTextLength_ = static_cast<std::size_t>(GetWindowTextLengthW(fontCombo_));
    // CB_SETCURSEL markiert den Text im Eingabefeld - nicht gewollt.
    SendMessageW(fontCombo_, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
    updating_ = false;
}

void MainToolbar::ShowSize() {
    updating_ = true;
    const std::wstring text = state_.hasTab ? std::to_wstring(state_.fontSize) : std::wstring();
    const int index = static_cast<int>(
        SendMessageW(sizeCombo_, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(text.c_str())));
    if (state_.hasTab && index != CB_ERR) {
        SendMessageW(sizeCombo_, CB_SETCURSEL, index, 0);
    } else {
        SendMessageW(sizeCombo_, CB_SETCURSEL, static_cast<WPARAM>(-1), 0);
        SetWindowTextW(sizeCombo_, text.c_str());
    }
    // CB_SETCURSEL markiert den Text im Eingabefeld - nicht gewollt.
    SendMessageW(sizeCombo_, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
    updating_ = false;
}

void MainToolbar::ShowConfigSets() {
    updating_ = true;
    SendMessageW(configSetCombo_, CB_RESETCONTENT, 0, 0);
    int selected = -1;
    for (std::size_t i = 0; i < state_.configSets.size(); ++i) {
        SendMessageW(configSetCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(state_.configSets[i].second.c_str()));
        if (state_.configSets[i].first == state_.configSetId) {
            selected = static_cast<int>(i);
        }
    }
    const std::wstring edit = LoadStr(IDS_TB_EDIT_CONFIG_SETS);
    SendMessageW(configSetCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(edit.c_str()));
    SendMessageW(configSetCombo_, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
    updating_ = false;
}

void MainToolbar::Update(const State& state) {
    const bool configSetsChanged = state.configSets != state_.configSets || state.configSetId != state_.configSetId;
    const bool hasTabChanged = state.hasTab != state_.hasTab;
    const bool encodingChanged = state.encoding != state_.encoding || state.effectiveEncoding != state_.effectiveEncoding;
    const bool fontChanged = state.fontFace != state_.fontFace;
    const bool sizeChanged = state.fontSize != state_.fontSize;
    const bool pathChanged = state.pathText != state_.pathText;
    const bool followChanged = state.following != state_.following;
    const bool first = !initialized_;
    initialized_ = true;
    state_ = state;

    updating_ = true;
    // Alles ausser "Open" wirkt auf den aktiven Tab - ohne Tab ausgegraut.
    const bool tab = state.hasTab;
    auto enable = [this](ToolbarItem item, bool enabled) {
        SendMessageW(toolbar_, TB_ENABLEBUTTON, CommandOf(item), MAKELPARAM(enabled, 0));
    };
    auto check = [this](ToolbarItem item, bool checked) {
        SendMessageW(toolbar_, TB_CHECKBUTTON, CommandOf(item), MAKELPARAM(checked, 0));
    };
    enable(ToolbarItem::Close, tab);
    enable(ToolbarItem::Filter, tab);
    enable(ToolbarItem::WordWrap, tab);
    enable(ToolbarItem::SpecialChars, tab);
    if (const auto it = std::find_if(layout_.begin(), layout_.end(),
                                     [](const auto& entry) { return entry.item == ToolbarItem::SpecialChars; });
        it != layout_.end() && it->label != ButtonLabel::Text) {
        SendMessageW(toolbar_, TB_CHANGEBITMAP, CommandOf(ToolbarItem::SpecialChars),
                     MAKELPARAM(tab ? specialImage_ : specialDisabledImage_, 0));
    }
    // Die Highlighting-Regeln gelten fuer alle Tabs - auch ohne Tab bearbeitbar.
    enable(ToolbarItem::Highlighting, true);
    enable(ToolbarItem::FontBigger, tab && state.canFontBigger);
    enable(ToolbarItem::FontSmaller, tab && state.canFontSmaller);
    enable(ToolbarItem::SpacingBigger, tab && state.canSpacingBigger);
    enable(ToolbarItem::SpacingSmaller, tab && state.canSpacingSmaller);
    enable(ToolbarItem::Reset, tab);
    check(ToolbarItem::Filter, tab && state.filterVisible);
    check(ToolbarItem::WordWrap, tab && state.wordWrap);
    check(ToolbarItem::SpecialChars, tab && state.specialChars);
    enable(ToolbarItem::FollowTail, tab);
    for (HWND control : {encodingCombo_, fontCombo_, sizeCombo_}) {
        if ((IsWindowEnabled(control) != FALSE) != tab) {
            EnableWindow(control, tab ? TRUE : FALSE);
        }
    }
    if (followChanged || hasTabChanged || first) {
        UpdateFollowButton();
    }
    if (pathChanged || hasTabChanged || first) {
        SetWindowTextW(pathEdit_, tab ? state.pathText.c_str() : L"");
    }
    updating_ = false;

    // Comboboxen nur bei einer Aenderung neu beschriften - und nicht, waehrend
    // der Benutzer gerade darin tippt (Fokus im Eingabefeld).
    auto hasFocus = [](HWND combo) {
        HWND focus = GetFocus();
        return focus && (focus == combo || GetParent(focus) == combo);
    };
    // Die Satz-Auswahl nicht, waehrend ihre Liste offen ist.
    if ((configSetsChanged || first) && !SendMessageW(configSetCombo_, CB_GETDROPPEDSTATE, 0, 0)) {
        ShowConfigSets();
    }
    if ((encodingChanged || hasTabChanged || first) && !hasFocus(encodingCombo_)) {
        ShowEncoding();
    }
    if ((fontChanged || hasTabChanged || first) && !hasFocus(fontCombo_)) {
        ShowFont();
    }
    if ((sizeChanged || hasTabChanged || first) && !hasFocus(sizeCombo_)) {
        ShowSize();
    }
}

// Beschriftung und Symbol des Follow-Schalters nach dem Zustand ([14]):
// "Following" mit dem Follow-Symbol, "Paused" mit dem Pause-Symbol, ohne Tab
// "Follow Tail". Das gilt auch fuer die Systemdarstellung (Hochkontrast).
void MainToolbar::UpdateFollowButton() {
    const int index = IndexOf(ToolbarItem::FollowTail);
    if (index < 0) {
        return;
    }
    const bool tab = state_.hasTab;
    buttonTexts_[static_cast<std::size_t>(index)] =
        LoadStr(!tab ? IDS_OPEN_FOLLOW_TAIL : state_.following ? IDS_TB_FOLLOWING : IDS_TB_PAUSED);
    const int command = CommandOf(ToolbarItem::FollowTail);
    TBBUTTONINFOW info{};
    info.cbSize = sizeof(info);
    info.dwMask = TBIF_TEXT | TBIF_IMAGE;
    info.pszText = buttonTexts_[static_cast<std::size_t>(index)].data();
    info.iImage = layout_[static_cast<std::size_t>(index)].label == ButtonLabel::Text ? I_IMAGENONE
                  : (!tab || state_.following)                                         ? followImage_
                                                                                       : pauseImage_;
    SendMessageW(toolbar_, TB_SETBUTTONINFOW, command, reinterpret_cast<LPARAM>(&info));
    // Die Breite gesondert und NACH dem Text setzen: der neue Text laesst
    // die Leiste die Breite neu aus der Beschriftung berechnen - "Paused"
    // wurde dadurch schmaler, und die Leiste rutschte beim Umschalten.
    TBBUTTONINFOW size{};
    size.cbSize = sizeof(size);
    size.dwMask = TBIF_SIZE;
    size.cx = static_cast<WORD>(followWidth_);
    SendMessageW(toolbar_, TB_SETBUTTONINFOW, command, reinterpret_cast<LPARAM>(&size));
    InvalidateRect(toolbar_, nullptr, FALSE);
}

LRESULT MainToolbar::OnCustomDraw(NMTBCUSTOMDRAW& draw) {
    switch (draw.nmcd.dwDrawStage) {
        case CDDS_PREPAINT:
            return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT:
            if (static_cast<int>(draw.nmcd.dwItemSpec) == CommandOf(ToolbarItem::FollowTail) &&
                DrawFollowButton(draw)) {
                return CDRF_SKIPDEFAULT;
            }
            return CDRF_DODEFAULT;
        default:
            return CDRF_DODEFAULT;
    }
}

// Der Follow-Schalter auf seiner Zustandsfarbe ([14]): gruen bzw.
// bernsteinfarben, unter der Maus etwas, gedrueckt deutlich dunkler, mit
// dunklerem Rahmen; Text und Symbol schwarz oder weiss, je nach Helligkeit
// der Farbe. false = Systemdarstellung (kein Tab, Hochkontrast).
bool MainToolbar::DrawFollowButton(NMTBCUSTOMDRAW& draw) {
    if (!state_.hasTab || HighContrast()) {
        return false;
    }
    const int index = IndexOf(ToolbarItem::FollowTail);
    if (index < 0) {
        return false;
    }
    const ButtonLabel label = layout_[static_cast<std::size_t>(index)].label;
    HDC dc = draw.nmcd.hdc;
    RECT rect = draw.nmcd.rc;
    const AppSettings& settings = CurrentSettings();
    COLORREF fill = state_.following ? settings.followColor : settings.pausedColor;
    if (draw.nmcd.uItemState & CDIS_SELECTED) {
        fill = Darken(fill, 20);
    } else if (draw.nmcd.uItemState & CDIS_HOT) {
        fill = Darken(fill, 8);
    }
    InflateRect(&rect, -1, -1);
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, Darken(fill, 35));
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    const int round = std::max(3, iconSize_ / 3);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, round, round);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);

    const COLORREF ink = ContrastText(fill);
    const std::wstring& text = buttonTexts_[static_cast<std::size_t>(index)];
    const int padding = std::max(4, iconSize_ / 3);
    const int textWidth = label == ButtonLabel::Icon ? 0 : TextWidth(toolbar_, uiFont_, text);
    const int iconWidth = label == ButtonLabel::Text ? 0 : iconSize_;
    const int gap = iconWidth && textWidth ? padding / 2 + 1 : 0;
    int x = rect.left + std::max(padding, (static_cast<int>(rect.right - rect.left) - iconWidth - gap - textWidth) / 2);
    if (iconWidth) {
        // Das Symbol als Maske in der Textfarbe: die schwarze Glyphe hat
        // vormultipliziertes Alpha - fuer Weiss wird sie invertiert gemischt.
        HBITMAP glyph = state_.following ? followGlyph_ : pauseGlyph_;
        HDC glyphDc = CreateCompatibleDC(dc);
        HGDIOBJ oldBitmap = SelectObject(glyphDc, glyph);
        const int y = (rect.top + rect.bottom - iconSize_) / 2;
        if (ink == RGB(0, 0, 0)) {
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            AlphaBlend(dc, x, y, iconSize_, iconSize_, glyphDc, 0, 0, iconSize_, iconSize_, blend);
        } else {
            // Weiss: dieselbe Glyphe ueber ein weisses Rechteck als Maske.
            HBITMAP white = RenderGlyph(iconSize_, RGB(255, 255, 255), state_.following
                                                                            ? GlyphDraw([](HDC g, int size) {
                                                                                  DrawGlyphFollow(g, size, size);
                                                                              })
                                                                            : GlyphDraw([](HDC g, int size) {
                                                                                  DrawGlyphPause(g, size);
                                                                              }));
            SelectObject(glyphDc, white);
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            AlphaBlend(dc, x, y, iconSize_, iconSize_, glyphDc, 0, 0, iconSize_, iconSize_, blend);
            SelectObject(glyphDc, glyph);
            DeleteObject(white);
        }
        SelectObject(glyphDc, oldBitmap);
        DeleteDC(glyphDc);
        x += iconWidth + gap;
    }
    if (textWidth) {
        RECT textRect{x, rect.top, rect.right - 1, rect.bottom};
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, ink);
        HGDIOBJ oldFont = SelectObject(dc, uiFont_);
        DrawTextW(dc, text.c_str(), -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, oldFont);
    }
    if (draw.nmcd.uItemState & CDIS_FOCUS) {
        RECT focus = rect;
        InflateRect(&focus, -2, -2);
        SetTextColor(dc, ink);
        DrawFocusRect(dc, &focus);
    }
    return true;
}

// Tooltips ([14]): der Follow-Schalter nennt Funktion, Zustand und Taste;
// die uebrigen Buttons ihre Beschreibung, wenn sie keinen oder einen kuerzeren
// Text zeigen.
void MainToolbar::OnGetInfoTip(NMTBGETINFOTIPW& tip) {
    if (!tip.pszText || tip.cchTextMax <= 0) {
        return;
    }
    std::wstring text;
    for (std::size_t i = 0; i < layout_.size(); ++i) {
        const ToolbarEntry& entry = layout_[i];
        if (CommandOf(entry.item) != tip.iItem || KindOf(entry.item) != ToolbarItemKind::Button) {
            continue;
        }
        if (entry.item == ToolbarItem::FollowTail) {
            text = LoadStr(!state_.hasTab ? IDS_TB_FOLLOW_TIP_NONE
                           : state_.following ? IDS_TB_FOLLOW_TIP_ON
                                              : IDS_TB_FOLLOW_TIP_OFF);
        } else if (const ButtonInfo* info = FindButton(entry.item)) {
            // Immer ein Tooltip - auch bei Beschriftung mit Text (die
            // Beschreibung nennt zusaetzlich das Tastenkuerzel).
            text = LoadStr(info->tipId ? info->tipId : info->textId);
        }
        break;
    }
    wcsncpy_s(tip.pszText, static_cast<std::size_t>(tip.cchTextMax), text.c_str(), _TRUNCATE);
}

void MainToolbar::Fire(const Event& event) {
    if (eventCallback_) {
        eventCallback_(event);
    }
}

}  // namespace avtail
