#include "MainToolbar.h"

#include <algorithm>

#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kHostClassName[] = L"AVTailToolbarHost";

// Befehle der Toolbar-Buttons (WM_COMMAND an den Host).
enum : int {
    kCmdOpen = 1001,
    kCmdClose,
    kCmdFilter,
    kCmdWordWrap,
    kCmdHighlighting,
    kCmdFontBigger,
    kCmdFontSmaller,
    kCmdSpacingBigger,
    kCmdSpacingSmaller,
    kCmdReset,
};

// IDs der Steuerelemente ueber den Platzhaltern.
enum : int {
    kIdFollow = 1101,
    kIdEncoding,
    kIdFont,
    kIdSize,
    kIdPath,
};

// Reihenfolge der Toolbar-Eintraege ([12], von links nach rechts) - die
// Indizes der Platzhalter werden fuer die Positionierung gebraucht.
enum : int {
    kIndexFollowPlaceholder = 3,
    kIndexEncodingPlaceholder = 8,
    kIndexFontPlaceholder = 9,
    kIndexSizePlaceholder = 10,
    kIndexPathPlaceholder = 17,
};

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

std::wstring ComboItemText(HWND combo, int index) {
    const LRESULT length = SendMessageW(combo, CB_GETLBTEXTLEN, index, 0);
    if (length == CB_ERR) {
        return std::wstring();
    }
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    SendMessageW(combo, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(text.data()));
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

// Schriften fuer die Schriftliste ([12]-Rueckfrage 5 zu Phase 4): alle
// installierten ausser den vertikalen "@"-Varianten und reinen
// Symbolschriften (die nur im SYMBOL_CHARSET vorkommen).
int CALLBACK CollectFontFace(const LOGFONTW* logFont, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    auto* faces = reinterpret_cast<std::map<std::wstring, bool>*>(lParam);
    const std::wstring face = logFont->lfFaceName;
    if (face.empty() || face[0] == L'@') {
        return 1;
    }
    bool& usable = (*faces)[face];
    usable = usable || logFont->lfCharSet != SYMBOL_CHARSET;
    return 1;
}

}  // namespace

MainToolbar::~MainToolbar() {
    for (auto& [face, font] : previewFonts_) {
        DeleteObject(font);
    }
    if (images_) {
        ImageList_Destroy(images_);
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
                MeasureFontItem(*item);
                return TRUE;
            }
            return FALSE;
        }
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->CtlType == ODT_COMBOBOX && item->CtlID == kIdFont) {
                DrawFontItem(*item);
                return TRUE;
            }
            return FALSE;
        }
        case WM_CTLCOLORSTATIC:
            // Checkbox und schreibgeschuetztes Pfadfeld im Leistenhintergrund.
            if (reinterpret_cast<HWND>(lParam) == followCheck_) {
                SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
            }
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
    // MIXEDBUTTONS: Text nur bei BTNS_SHOWTEXT sichtbar, sonst als Tooltip.
    SendMessageW(toolbar_, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_DOUBLEBUFFER);
    SendMessageW(toolbar_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);

    // Symbolgroesse nach System-DPI: die naechste der vorhandenen Groessen
    // (tools/make_toolbar_icons.py: 16/20/24/32).
    HDC dc = GetDC(host_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(host_, dc);
    const int iconSize = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
    images_ = ImageList_Create(iconSize, iconSize, ILC_COLOR32, 10, 0);
    const int iconIds[] = {IDI_TB_OPEN,           IDI_TB_CLOSE,           IDI_TB_FILTER,
                           IDI_TB_HIGHLIGHTING,   IDI_TB_FONT_BIGGER,     IDI_TB_FONT_SMALLER,
                           IDI_TB_SPACING_BIGGER, IDI_TB_SPACING_SMALLER, IDI_TB_RESET,
                           IDI_TB_WORD_WRAP};
    for (int id : iconIds) {
        HICON icon = static_cast<HICON>(
            LoadImageW(instance_, MAKEINTRESOURCEW(id), IMAGE_ICON, iconSize, iconSize, LR_DEFAULTCOLOR));
        ImageList_AddIcon(images_, icon);
        DestroyIcon(icon);
    }
    SendMessageW(toolbar_, TB_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(images_));

    // Breiten der Platzhalter relativ zur Schrift (skaliert mit der DPI).
    TEXTMETRICW metrics{};
    dc = GetDC(host_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(host_, dc);
    const int charWidth = static_cast<int>(metrics.tmAveCharWidth);
    const int arrowWidth = GetSystemMetrics(SM_CXVSCROLL);
    const int checkWidth = GetSystemMetrics(SM_CXMENUCHECK) + 6 + TextWidth(host_, uiFont_, LoadStr(IDS_OPEN_FOLLOW_TAIL));
    const int encodingWidth = 17 * charWidth + arrowWidth;
    const int fontWidth = 22 * charWidth + arrowWidth;
    const int sizeWidth = 4 * charWidth + arrowWidth;

    buttonTexts_ = {LoadStr(IDS_TB_OPEN),           LoadStr(IDS_TB_CLOSE),         LoadStr(IDS_TB_FILTER),
             LoadStr(IDS_TB_HIGHLIGHTING),   LoadStr(IDS_TB_FONT_BIGGER),   LoadStr(IDS_TB_FONT_SMALLER),
             LoadStr(IDS_TB_SPACING_BIGGER), LoadStr(IDS_TB_SPACING_SMALLER), LoadStr(IDS_TB_RESET),
             LoadStr(IDS_TB_WORD_WRAP)};
    const std::vector<std::wstring>& texts = buttonTexts_;
    auto button = [](int image, int command, BYTE style, const std::wstring& text) {
        TBBUTTON b{};
        b.iBitmap = image;
        b.idCommand = command;
        b.fsState = TBSTATE_ENABLED;
        b.fsStyle = static_cast<BYTE>(style | BTNS_AUTOSIZE);
        b.iString = reinterpret_cast<INT_PTR>(text.c_str());
        return b;
    };
    auto placeholder = [](int width) {
        TBBUTTON b{};
        b.iBitmap = width;  // bei BTNS_SEP: Breite in Pixeln.
        b.fsStyle = BTNS_SEP;
        return b;
    };
    const TBBUTTON buttons[] = {
        button(0, kCmdOpen, BTNS_SHOWTEXT, texts[0]),
        button(1, kCmdClose, BTNS_SHOWTEXT, texts[1]),
        placeholder(0),
        placeholder(checkWidth),
        button(2, kCmdFilter, BTNS_SHOWTEXT | BTNS_CHECK, texts[2]),
        button(9, kCmdWordWrap, BTNS_SHOWTEXT | BTNS_CHECK, texts[9]),
        button(3, kCmdHighlighting, BTNS_SHOWTEXT, texts[3]),
        placeholder(0),
        placeholder(encodingWidth + 4),
        placeholder(fontWidth + 4),
        placeholder(sizeWidth + 4),
        button(4, kCmdFontBigger, 0, texts[4]),
        button(5, kCmdFontSmaller, 0, texts[5]),
        button(6, kCmdSpacingBigger, 0, texts[6]),
        button(7, kCmdSpacingSmaller, 0, texts[7]),
        button(8, kCmdReset, 0, texts[8]),
        placeholder(0),
        placeholder(1),  // Pfadfeld - Breite ergibt sich aus dem Rest (Layout()).
    };
    SendMessageW(toolbar_, TB_ADDBUTTONS, ARRAYSIZE(buttons), reinterpret_cast<LPARAM>(buttons));
    // Die "echten" Trennelemente (Breite 0 = Standardbreite mit Strich).
    const DWORD buttonSize = static_cast<DWORD>(SendMessageW(toolbar_, TB_GETBUTTONSIZE, 0, 0));
    const int buttonHeight = HIWORD(buttonSize);
    height_ = buttonHeight + 4;
}

void MainToolbar::CreateControls() {
    const DWORD comboStyle = WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL;
    auto create = [this](const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle, int id) {
        HWND hwnd = CreateWindowExW(exStyle, cls, text, style, 0, 0, 100, 300, host_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    followCheck_ = create(WC_BUTTONW, LoadStr(IDS_OPEN_FOLLOW_TAIL).c_str(),
                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, kIdFollow);
    encodingCombo_ = create(WC_COMBOBOXW, L"", comboStyle, 0, kIdEncoding);
    for (EncodingChoice::Kind kind : kEncodingKinds) {
        SendMessageW(encodingCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(EncodingChoiceLabel(EncodingChoice{kind, 0}).c_str()));
    }
    fontCombo_ = create(WC_COMBOBOXW, L"", comboStyle | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, 0, kIdFont);
    SendMessageW(fontCombo_, CB_SETMINVISIBLE, 20, 0);
    FillFontList();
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

    RECT comboRect{};
    GetWindowRect(encodingCombo_, &comboRect);
    height_ = std::max(height_, static_cast<int>(comboRect.bottom - comboRect.top) + 4);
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

void MainToolbar::FillFontList() {
    std::map<std::wstring, bool> faces;
    HDC dc = GetDC(host_);
    LOGFONTW query{};
    query.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &query, &CollectFontFace, reinterpret_cast<LPARAM>(&faces), 0);
    ReleaseDC(host_, dc);

    // [12]: zuoberst die Standardschrift, dann Consolas (sofern nicht selbst
    // Standard), eine Trennzeile, dann die uebrigen alphabetisch.
    std::vector<std::wstring> top;
    const std::wstring& standard = TextViewBase::DefaultFontFace();
    if (!standard.empty()) {
        top.push_back(standard);
    }
    if (!EqualsIgnoreCase(standard, L"Consolas") && faces.count(L"Consolas") && faces[L"Consolas"]) {
        top.push_back(L"Consolas");
    }
    std::vector<std::wstring> rest;
    for (const auto& [face, usable] : faces) {
        const bool isTop = std::any_of(top.begin(), top.end(),
                                       [&face](const std::wstring& t) { return EqualsIgnoreCase(t, face); });
        if (usable && !isTop) {
            rest.push_back(face);
        }
    }
    std::sort(rest.begin(), rest.end(), [](const std::wstring& a, const std::wstring& b) {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    for (const std::wstring& face : top) {
        SendMessageW(fontCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(face.c_str()));
    }
    if (!top.empty()) {
        fontSeparatorIndex_ = static_cast<int>(SendMessageW(fontCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"")));
    }
    for (const std::wstring& face : rest) {
        SendMessageW(fontCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(face.c_str()));
    }
}

void MainToolbar::SetBounds(int x, int y, int width) {
    width_ = width;
    SetWindowPos(host_, nullptr, x, y, width, height_, SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();
}

void MainToolbar::Layout() {
    const DWORD buttonSize = static_cast<DWORD>(SendMessageW(toolbar_, TB_GETBUTTONSIZE, 0, 0));
    const int buttonHeight = HIWORD(buttonSize);
    SetWindowPos(toolbar_, nullptr, 0, (height_ - buttonHeight) / 2, width_, buttonHeight,
                 SWP_NOZORDER | SWP_NOACTIVATE);

    RECT rect{};
    SendMessageW(toolbar_, TB_GETITEMRECT, kIndexFollowPlaceholder, reinterpret_cast<LPARAM>(&rect));
    PositionOverPlaceholder(followCheck_, kIndexFollowPlaceholder, rect.right - rect.left);
    SendMessageW(toolbar_, TB_GETITEMRECT, kIndexEncodingPlaceholder, reinterpret_cast<LPARAM>(&rect));
    PositionOverPlaceholder(encodingCombo_, kIndexEncodingPlaceholder, rect.right - rect.left - 4);
    SendMessageW(toolbar_, TB_GETITEMRECT, kIndexFontPlaceholder, reinterpret_cast<LPARAM>(&rect));
    PositionOverPlaceholder(fontCombo_, kIndexFontPlaceholder, rect.right - rect.left - 4);
    SendMessageW(toolbar_, TB_GETITEMRECT, kIndexSizePlaceholder, reinterpret_cast<LPARAM>(&rect));
    PositionOverPlaceholder(sizeCombo_, kIndexSizePlaceholder, rect.right - rect.left - 4);
    // Pfadfeld: vom letzten Platzhalter bis zum rechten Rand ([12]).
    SendMessageW(toolbar_, TB_GETITEMRECT, kIndexPathPlaceholder, reinterpret_cast<LPARAM>(&rect));
    PositionOverPlaceholder(pathEdit_, kIndexPathPlaceholder, std::max(40, width_ - static_cast<int>(rect.left) - 4));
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
    if (control == followCheck_ || control == pathEdit_) {
        // So hoch wie die Comboboxen.
        RECT comboRect{};
        GetWindowRect(encodingCombo_, &comboRect);
        controlHeight = comboRect.bottom - comboRect.top;
    }
    const int x = toolbarRect.left + rect.left + (control == followCheck_ ? 2 : 0);
    const int y = (height_ - controlHeight) / 2;
    // Comboboxen: die angegebene Hoehe bestimmt die aufgeklappte Liste.
    const bool isCombo = control == encodingCombo_ || control == fontCombo_ || control == sizeCombo_;
    SetWindowPos(control, HWND_TOP, x, y, width, isCombo ? 300 : controlHeight, SWP_NOACTIVATE);
    // Eine Combobox markiert bei jeder Groessenaenderung ihren Text - ausser
    // waehrend der Benutzer darin arbeitet, wieder aufheben.
    HWND focus = GetFocus();
    if (isCombo && focus != control && GetParent(focus) != control) {
        SendMessageW(control, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
    }
}

void MainToolbar::OnCommand(int id, int code, HWND control) {
    if (updating_) {
        return;
    }
    switch (id) {
        case kCmdOpen: Fire(Event{Event::Kind::Open}); return;
        case kCmdClose: Fire(Event{Event::Kind::Close}); return;
        case kCmdHighlighting: Fire(Event{Event::Kind::Highlighting}); return;
        case kCmdFontBigger: Fire(Event{Event::Kind::FontBigger}); return;
        case kCmdFontSmaller: Fire(Event{Event::Kind::FontSmaller}); return;
        case kCmdSpacingBigger: Fire(Event{Event::Kind::SpacingBigger}); return;
        case kCmdSpacingSmaller: Fire(Event{Event::Kind::SpacingSmaller}); return;
        case kCmdReset: Fire(Event{Event::Kind::Reset}); return;
        case kCmdFilter: {
            Event event{Event::Kind::Filter};
            event.flag = SendMessageW(toolbar_, TB_ISBUTTONCHECKED, kCmdFilter, 0) != 0;
            Fire(event);
            return;
        }
        case kCmdWordWrap: {
            Event event{Event::Kind::WordWrap};
            event.flag = SendMessageW(toolbar_, TB_ISBUTTONCHECKED, kCmdWordWrap, 0) != 0;
            Fire(event);
            return;
        }
        case kIdFollow:
            if (code == BN_CLICKED) {
                Event event{Event::Kind::Follow};
                event.flag = SendMessageW(followCheck_, BM_GETCHECK, 0, 0) == BST_CHECKED;
                Fire(event);
            }
            return;
        default:
            break;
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
                if (index == fontSeparatorIndex_) {
                    ShowFont();  // Trennzeile ist nicht waehlbar.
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
    const std::wstring text = WindowText(fontCombo_);
    const int index = static_cast<int>(
        SendMessageW(fontCombo_, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(text.c_str())));
    if (text.empty() || index == CB_ERR || index == fontSeparatorIndex_) {
        MessageBeep(MB_ICONWARNING);
        ShowFont();
        return;
    }
    const std::wstring face = ComboItemText(fontCombo_, index);  // Schreibweise aus der Liste.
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
    const int index = static_cast<int>(
        SendMessageW(fontCombo_, CB_FINDSTRING, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(text.c_str())));
    if (index == CB_ERR || index == fontSeparatorIndex_) {
        return;
    }
    const std::wstring match = ComboItemText(fontCombo_, index);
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
    const int index = static_cast<int>(SendMessageW(fontCombo_, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                                    reinterpret_cast<LPARAM>(state_.fontFace.c_str())));
    if (state_.hasTab && index != CB_ERR && !state_.fontFace.empty()) {
        SendMessageW(fontCombo_, CB_SETCURSEL, index, 0);
    } else {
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

void MainToolbar::Update(const State& state) {
    const bool hasTabChanged = state.hasTab != state_.hasTab;
    const bool encodingChanged = state.encoding != state_.encoding || state.effectiveEncoding != state_.effectiveEncoding;
    const bool fontChanged = state.fontFace != state_.fontFace;
    const bool sizeChanged = state.fontSize != state_.fontSize;
    const bool pathChanged = state.pathText != state_.pathText;
    const bool first = !initialized_;
    initialized_ = true;
    state_ = state;

    updating_ = true;
    // Alles ausser "Open" wirkt auf den aktiven Tab - ohne Tab ausgegraut.
    const bool tab = state.hasTab;
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdClose, MAKELPARAM(tab, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdFilter, MAKELPARAM(tab, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdWordWrap, MAKELPARAM(tab, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdHighlighting, MAKELPARAM(tab, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdFontBigger, MAKELPARAM(tab && state.canFontBigger, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdFontSmaller, MAKELPARAM(tab && state.canFontSmaller, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdSpacingBigger, MAKELPARAM(tab && state.canSpacingBigger, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdSpacingSmaller, MAKELPARAM(tab && state.canSpacingSmaller, 0));
    SendMessageW(toolbar_, TB_ENABLEBUTTON, kCmdReset, MAKELPARAM(tab, 0));
    SendMessageW(toolbar_, TB_CHECKBUTTON, kCmdFilter, MAKELPARAM(tab && state.filterVisible, 0));
    SendMessageW(toolbar_, TB_CHECKBUTTON, kCmdWordWrap, MAKELPARAM(tab && state.wordWrap, 0));
    for (HWND control : {followCheck_, encodingCombo_, fontCombo_, sizeCombo_}) {
        if ((IsWindowEnabled(control) != FALSE) != tab) {
            EnableWindow(control, tab ? TRUE : FALSE);
        }
    }
    SendMessageW(followCheck_, BM_SETCHECK, tab && state.following ? BST_CHECKED : BST_UNCHECKED, 0);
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

void MainToolbar::Fire(const Event& event) {
    if (eventCallback_) {
        eventCallback_(event);
    }
}

// --- Schriftliste: jeder Eintrag in seiner eigenen Schrift ([12]) ---------

void MainToolbar::MeasureFontItem(MEASUREITEMSTRUCT& item) {
    TEXTMETRICW metrics{};
    HDC dc = GetDC(host_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(host_, dc);
    // Eintraege etwas hoeher als die UI-Schrift, damit Vorschauen mit grossen
    // Ober-/Unterlaengen Luft haben; das Auswahlfeld (itemID -1) normal.
    item.itemHeight = static_cast<UINT>(metrics.tmHeight + (item.itemID == static_cast<UINT>(-1) ? 2 : 6));
}

HFONT MainToolbar::PreviewFont(const std::wstring& face) {
    if (auto it = previewFonts_.find(face); it != previewFonts_.end()) {
        return it->second;
    }
    LOGFONTW logFont{};
    GetObjectW(uiFont_, sizeof(logFont), &logFont);
    wcsncpy_s(logFont.lfFaceName, face.c_str(), LF_FACESIZE - 1);
    logFont.lfCharSet = DEFAULT_CHARSET;
    HFONT font = CreateFontIndirectW(&logFont);
    previewFonts_[face] = font;
    return font;
}

void MainToolbar::DrawFontItem(const DRAWITEMSTRUCT& item) {
    if (item.itemID == static_cast<UINT>(-1)) {
        return;
    }
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const int index = static_cast<int>(item.itemID);
    if (index == fontSeparatorIndex_) {
        FillRect(dc, &rect, GetSysColorBrush(COLOR_WINDOW));
        const int y = (rect.top + rect.bottom) / 2;
        RECT line{rect.left + 2, y, rect.right - 2, y + 1};
        FillRect(dc, &line, GetSysColorBrush(COLOR_GRAYTEXT));
        return;
    }
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    SetTextColor(dc, GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    SetBkMode(dc, TRANSPARENT);
    const std::wstring face = ComboItemText(item.hwndItem, index);
    HGDIOBJ old = SelectObject(dc, PreviewFont(face));
    rect.left += 3;
    DrawTextW(dc, face.c_str(), -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

}  // namespace avtail
