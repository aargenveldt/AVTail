#include "HighlightRulesEditor.h"

#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "FilterLibraryRegistry.h"
#include "FontOptionsDialog.h"
#include "GlyphDrawing.h"
#include "Matcher.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailHighlightRulesEditor";

enum : int {
    kIdList = 100,
    kIdAdd,
    kIdApply,
    kIdDelete,
    kIdClear,
    kIdMoveUp,
    kIdMoveDown,
    kIdFgLabel = 110,
    kIdFgCombo,
    kIdBgLabel,
    kIdBgCombo,
    kIdBold,
    kIdItalic,
    kIdFontLabel,
    kIdFontCheck,
    kIdFontCombo,
    kIdSizeLabel,
    kIdSizeCheck,
    kIdSizeCombo,
    kIdFontOptions,
    kCmdFgPick = 130,
    kCmdBgPick,
    kCmdScope,  // match only <-> whole line, ein Button (Rueckmeldung zu Phase 10).
    kCmdAlways,
};

enum : int {
    kImgPie,
    kImgMatchOnly,
    kImgWholeLine,
    kImgAlways,
};

// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 8;
constexpr int kButtonGapMin = 8;  // [12]: "schmale Luecke von 8 Pixeln".
constexpr int kColorGroupGap = 16;
constexpr int kOptionGapMax = 30;  // [12]: Darstellungsoptionen "moderat auf max. 30 Pixel".
constexpr int kOptionRowGap = 4;
constexpr int kFontComboWidth = 170;
constexpr int kSizeComboWidth = 70;

// Eintraege der Farbauswahl: 0 = Default, 1 = Custom, ab 2 die benannten
// Farben (NamedHighlightColors()).
constexpr int kColorDefault = 0;
constexpr int kColorCustom = 1;
constexpr int kColorNamed = 2;

int TextWidth(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    RECT rect{};
    DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE);  // ohne das "&" der Mnemonics.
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

SIZE ToolbarSize(HWND toolbar) {
    SIZE size{};
    SendMessageW(toolbar, TB_GETMAXSIZE, 0, reinterpret_cast<LPARAM>(&size));
    return size;
}

void Place(HWND hwnd, int x, int y, int width, int height) {
    SetWindowPos(hwnd, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Farbkreis: sechs Tortenstuecke in den Grundfarben.
void DrawPieSlice(HDC dc, int size, int slice) {
    const double pi = 3.14159265358979;
    const double from = slice * pi / 3.0;
    const double to = (slice + 1) * pi / 3.0;
    const int c = size / 2;
    const int r = size / 2 - 1;
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(BLACK_PEN));
    Pie(dc, c - r, c - r, c + r + 1, c + r + 1, c + static_cast<int>(r * 2 * std::cos(from)),
        c - static_cast<int>(r * 2 * std::sin(from)), c + static_cast<int>(r * 2 * std::cos(to)),
        c - static_cast<int>(r * 2 * std::sin(to)));
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

}  // namespace

HighlightRulesEditor::~HighlightRulesEditor() {
    if (images_) {
        ImageList_Destroy(images_);
    }
    if (disabledImages_) {
        ImageList_Destroy(disabledImages_);
    }
    for (HICON icon : scopeIcons_) {
        if (icon) {
            DestroyIcon(icon);
        }
    }
}

bool HighlightRulesEditor::Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont,
                                  FilterLibrary* history) {
    instance_ = instance;
    uiFont_ = uiFont;
    inputFont_ = inputFont;
    history_ = history;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &HighlightRulesEditor::StaticWndProc;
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
    UpdateScopeStates();
    UpdateFontControls();
    UpdateButtons();
    return true;
}

HIMAGELIST HighlightRulesEditor::BuildImages(COLORREF glyph) const {
    HIMAGELIST images = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 4, 0);
    auto add = [images](HBITMAP bitmap) {
        ImageList_Add(images, bitmap, nullptr);
        DeleteObject(bitmap);
    };
    const bool disabled = glyph != RGB(30, 30, 30);
    const COLORREF pie[6] = {RGB(230, 40, 40), RGB(240, 200, 0), RGB(40, 180, 40),
                             RGB(0, 190, 210), RGB(40, 80, 230), RGB(200, 40, 200)};
    std::vector<GlyphLayer> slices;
    for (int i = 0; i < 6; ++i) {
        slices.push_back(GlyphLayer{disabled ? glyph : pie[i], [i](HDC dc, int size) { DrawPieSlice(dc, size, i); }});
    }
    add(RenderGlyphLayers(iconSize_, slices));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphMatchOnly(dc, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphWholeLine(dc, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"\x2200"); }));
    return images;
}

HWND HighlightRulesEditor::CreateToolbar(const std::vector<TBBUTTON>& buttons) {
    HWND toolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr,
                                   WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TBSTYLE_FLAT | TBSTYLE_LIST |
                                       TBSTYLE_TOOLTIPS | CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
                                   0, 0, 0, 0, hwnd_, nullptr, instance_, nullptr);
    SendMessageW(toolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessageW(toolbar, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_DOUBLEBUFFER);
    SendMessageW(toolbar, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    SendMessageW(toolbar, TB_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(images_));
    SendMessageW(toolbar, TB_SETDISABLEDIMAGELIST, 0, reinterpret_cast<LPARAM>(disabledImages_));
    SendMessageW(toolbar, TB_ADDBUTTONS, buttons.size(), reinterpret_cast<LPARAM>(buttons.data()));
    // Lange Tooltips umbrechen.
    if (HWND tip = reinterpret_cast<HWND>(SendMessageW(toolbar, TB_GETTOOLTIPS, 0, 0))) {
        SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, iconSize_, 16));
    }
    return toolbar;
}

void HighlightRulesEditor::CreateControls() {
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    iconSize_ = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
    images_ = BuildImages(RGB(30, 30, 30));
    disabledImages_ = BuildImages(GetSysColor(COLOR_GRAYTEXT));

    auto create = [this](const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0) {
        HWND hwnd = CreateWindowExW(exStyle, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 300, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };

    // Reihenfolge = Tab-Reihenfolge.
    listView_.Create(hwnd_, instance_, kIdList, uiFont_, inputFont_);
    listView_.SetSelectCallback([this](int index) {
        list_.SetCurrent(index);
        if (const HighlightRuleEntry* entry = list_.CurrentEntry()) {
            LoadEntry(*entry);
        }
        UpdateButtons();
    });
    // Markierungen ([12] Phase 10A) - keine Aenderung der Regeln.
    listView_.SetMarkCallback([this](int index) {
        if (index < 0) {
            list_.ToggleAllMarks();
        } else {
            list_.SetMarked(index, !list_.IsMarked(index));
        }
        RefreshList();
        UpdateButtons();
    });

    const UINT buttonTexts[6] = {IDS_HL_ADD, IDS_HL_APPLY, IDS_HL_DELETE, IDS_HL_CLEAR, IDS_HL_MOVE_UP,
                                 IDS_HL_MOVE_DOWN};
    int widest = 0;
    for (int i = 0; i < 6; ++i) {
        const std::wstring text = LoadStr(buttonTexts[i]);
        buttons_[i] = create(WC_BUTTONW, text, WS_TABSTOP | BS_PUSHBUTTON, kIdAdd + i);
        widest = std::max(widest, TextWidth(hwnd_, uiFont_, text));
    }
    const int textHeight = TextHeight(hwnd_, uiFont_);
    buttonWidth_ = std::max(MulDiv(75, dpi, 96), widest + MulDiv(24, dpi, 96));
    buttonHeight_ = textHeight + MulDiv(10, dpi, 96);

    // Farben.
    const DWORD colorStyle = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
    texts_ = {LoadStr(IDS_HL_PICK_COLOR_TIP), LoadStr(IDS_HL_MATCH_ONLY), LoadStr(IDS_HL_WHOLE_LINE),
              LoadStr(IDS_HL_ALWAYS)};
    auto button = [](int image, int command, BYTE style, const std::wstring& text, bool showText) {
        TBBUTTON b{};
        b.iBitmap = image;
        b.idCommand = command;
        b.fsState = TBSTATE_ENABLED;
        b.fsStyle = static_cast<BYTE>(style | BTNS_AUTOSIZE | (showText ? BTNS_SHOWTEXT : 0));
        b.iString = reinterpret_cast<INT_PTR>(text.c_str());
        return b;
    };
    for (int pass = 0; pass < 2; ++pass) {
        const bool fg = pass == 0;
        HWND label = create(WC_STATICW, LoadStr(fg ? IDS_HL_FOREGROUND : IDS_HL_BACKGROUND), SS_RIGHT,
                            fg ? kIdFgLabel : kIdBgLabel);
        HWND combo = create(WC_COMBOBOXW, L"", colorStyle, fg ? kIdFgCombo : kIdBgCombo);
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_HL_COLOR_DEFAULT).c_str()));
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_HL_COLOR_CUSTOM).c_str()));
        for (const NamedColor& color : NamedHighlightColors()) {
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(color.name));
        }
        SendMessageW(combo, CB_SETMINVISIBLE, 24, 0);
        SendMessageW(combo, CB_SETCURSEL, kColorDefault, 0);
        HWND pick = CreateToolbar({button(kImgPie, fg ? kCmdFgPick : kCmdBgPick, 0, texts_[0], false)});
        (fg ? fgLabel_ : bgLabel_) = label;
        (fg ? fgCombo_ : bgCombo_) = combo;
        (fg ? fgPick_ : bgPick_) = pick;
    }
    RECT comboRect{};
    GetWindowRect(fgCombo_, &comboRect);
    comboHeight_ = comboRect.bottom - comboRect.top;

    // Eingabe des Suchtexts/-ausdrucks - wie in der Filteransicht, mit
    // Verlauf, ohne Favoriten.
    input_ = std::make_unique<SearchInput>();
    SearchInput::Config config;
    config.inputTipId = IDS_HL_INPUT_TIP;
    config.listTipId = IDS_HL_HISTORY_TIP;
    input_->Create(hwnd_, instance_, uiFont_, inputFont_, config);
    input_->SetLibrary(history_);
    input_->SetEventCallback([this](SearchInput::Event event) {
        if (event == SearchInput::Event::Submit) {
            ApplyOrAdd();
        }
        UpdateButtons();
    });

    // Darstellungsoptionen.
    // match only und whole line teilen sich einen Button, der bei jedem
    // Klick umschaltet; er ist so breit wie die laengere Beschriftung.
    const bool matchLonger = TextWidth(hwnd_, uiFont_, texts_[1]) >= TextWidth(hwnd_, uiFont_, texts_[2]);
    scopeBar_ = CreateToolbar({button(matchLonger ? kImgMatchOnly : kImgWholeLine, kCmdScope, 0,
                                      texts_[matchLonger ? 1 : 2], true),
                               button(kImgAlways, kCmdAlways, BTNS_CHECK, texts_[3], true)});
    {
        RECT rect{};
        SendMessageW(scopeBar_, TB_GETRECT, kCmdScope, reinterpret_cast<LPARAM>(&rect));
        scopeButtonWidth_ = static_cast<int>(rect.right - rect.left);
    }
    ShowScope(RuleScope::WholeLine);  // [12]: Standard "whole line".
    boldCheck_ = create(WC_BUTTONW, LoadStr(IDS_HL_BOLD), WS_TABSTOP | BS_AUTOCHECKBOX, kIdBold);
    italicCheck_ = create(WC_BUTTONW, LoadStr(IDS_HL_ITALIC), WS_TABSTOP | BS_AUTOCHECKBOX, kIdItalic);
    // Beschriftung, dann die Checkbox (nur das Kaestchen) direkt vor der
    // Combobox (Rueckmeldung zu Phase 10). Das Mnemonic der Beschriftung
    // fuehrt zur Checkbox.
    fontLabel_ = create(WC_STATICW, LoadStr(IDS_HL_FONT), SS_LEFT, kIdFontLabel);
    fontCheck_ = create(WC_BUTTONW, L"", WS_TABSTOP | BS_AUTOCHECKBOX, kIdFontCheck);
    fontCombo_ = create(WC_COMBOBOXW, L"", colorStyle, kIdFontCombo);
    fontList_.Fill(fontCombo_, uiFont_);
    SendMessageW(fontCombo_, CB_SETMINVISIBLE, 20, 0);
    sizeLabel_ = create(WC_STATICW, LoadStr(IDS_HL_SIZE), SS_LEFT, kIdSizeLabel);
    sizeCheck_ = create(WC_BUTTONW, L"", WS_TABSTOP | BS_AUTOCHECKBOX, kIdSizeCheck);
    // Eingabe erlaubt: Punktgroessen 4 bis 99 und die Prozentstufen.
    sizeCombo_ = create(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL, kIdSizeCombo);
    for (const std::wstring& choice : FontSizeChoices()) {
        SendMessageW(sizeCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice.c_str()));
    }
    SendMessageW(sizeCombo_, CB_SETMINVISIBLE, 24, 0);
    fontOptions_ = create(WC_BUTTONW, LoadStr(IDS_HL_FONT_OPTIONS), WS_TABSTOP | BS_PUSHBUTTON, kIdFontOptions);
    SelectFontFace(std::nullopt);
    SelectFontSize(std::nullopt);

    // Tooltips der Farbauswahl ([12] Phase 10A: mit der aktuellen Farbe) und
    // der Schriftoptionen - der Text kommt per TTN_GETDISPINFO.
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, instance_, nullptr);
    if (tip_) {
        for (HWND tool : {fgCombo_, bgCombo_, fontOptions_}) {
            TTTOOLINFOW info{};
            info.cbSize = sizeof(info);
            info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            info.hwnd = hwnd_;
            info.uId = reinterpret_cast<UINT_PTR>(tool);
            info.lpszText = LPSTR_TEXTCALLBACKW;
            SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        }
        SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, dpi, 96));
    }
    // Symbole fuer den Titel des Tooltips von match only/whole line.
    scopeIcons_[0] = ImageList_GetIcon(images_, kImgMatchOnly, ILD_TRANSPARENT);
    scopeIcons_[1] = ImageList_GetIcon(images_, kImgWholeLine, ILD_TRANSPARENT);
}

std::wstring HighlightRulesEditor::ColorTipText(bool foreground) const {
    HWND combo = foreground ? fgCombo_ : bgCombo_;
    const int index = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    std::wstring current = LoadStr(IDS_HL_COLOR_DEFAULT);
    if (index != kColorDefault && index >= 0) {
        const COLORREF color = ColorOfItem(index, foreground);
        wchar_t text[256]{};
        swprintf_s(text, LoadStr(IDS_HL_COLOR_RGB).c_str(), ComboItemText(combo, index).c_str(),
                   static_cast<int>(GetRValue(color)), static_cast<int>(GetGValue(color)),
                   static_cast<int>(GetBValue(color)));
        current = text;
    }
    return FormatStr(foreground ? IDS_HL_FG_TIP : IDS_HL_BG_TIP, current);
}

SIZE HighlightRulesEditor::MinSize() {
    const int buttonGap = MulDiv(kButtonGapMin, iconSize_, 16);
    const int width = 2 * MulDiv(kMargin, iconSize_, 16) + 6 * buttonWidth_ + 5 * buttonGap;
    const int fixed = Arrange(width, 0, false);
    const int list = 10 * listView_.StandardRowHeight() + listView_.FrameHeight();
    return SIZE{width, fixed + list};
}

void HighlightRulesEditor::SetBounds(int x, int y, int width, int height) {
    width_ = width;
    height_ = height;
    SetWindowPos(hwnd_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    Arrange(width, height, true);
}

int HighlightRulesEditor::Arrange(int width, int height, bool apply) {
    auto scale = [this](int px) { return MulDiv(px, iconSize_, 16); };
    const int margin = scale(kMargin);
    const int gap = scale(kGap);
    const int buttonGapMin = scale(kButtonGapMin);
    const int inner = std::max(1, width - 2 * margin);
    const int minInner = 6 * buttonWidth_ + 5 * buttonGapMin;
    const int textHeight = TextHeight(hwnd_, uiFont_);

    // --- Hoehen der festen Bereiche.
    // Farben: Beschriftung bei Platz links der Combobox, sonst rechtsbuendig
    // darueber.
    const SIZE pickSize = ToolbarSize(fgPick_);
    const int labelWidth = std::max(TextWidth(hwnd_, uiFont_, LoadStr(IDS_HL_FOREGROUND)),
                                    TextWidth(hwnd_, uiFont_, LoadStr(IDS_HL_BACKGROUND)));
    const int groupGap = scale(kColorGroupGap);
    // Combobox so breit, dass bei Mindestbreite beide Gruppen (Combobox +
    // Button) nebeneinander passen.
    colorComboWidth_ = std::max(scale(60), (minInner - groupGap) / 2 - 2 - static_cast<int>(pickSize.cx));
    const int groupWidth = colorComboWidth_ + 2 + pickSize.cx;
    const bool labelsBeside = 2 * (labelWidth + 4 + groupWidth) + groupGap <= inner;
    const int colorControlHeight = std::max(comboHeight_, static_cast<int>(pickSize.cy));
    const int colorRowHeight = labelsBeside ? colorControlHeight : textHeight + 2 + colorControlHeight;

    // Eingabe: Optionen rechts daneben, sobald die Eingabezeile ihre
    // Anfangsgroesse (bei Mindestbreite) behaelt.
    const bool optionsAbove = inner - input_->OptionsWidth() - gap < minInner;
    const int inputHeight = input_->Height(optionsAbove);

    // Darstellungsoptionen: Fliesslayout.
    // Ein Element besteht aus einem oder mehreren Teilen (Beschriftung,
    // Checkbox, Combobox), mit kleinem Abstand nebeneinander.
    struct Part {
        HWND hwnd;
        int width;
        int height;       // fuer die vertikale Mitte.
        int placeHeight;  // Fensterhoehe (Combobox: samt Liste).
    };
    struct Item {
        std::vector<Part> parts;
        int partGap;
        int Width() const {
            int width = 0;
            for (const Part& part : parts) {
                width += part.width;
            }
            return width + partGap * (static_cast<int>(parts.size()) - 1);
        }
    };
    const int checkExtra = GetSystemMetrics(SM_CXMENUCHECK) + scale(8);
    // Die Checkbox ohne Text: nur das Kaestchen (seine Groesse gibt das
    // System vor).
    const int checkBox = GetSystemMetrics(SM_CXMENUCHECK) + scale(2);
    const SIZE scopeSize = ToolbarSize(scopeBar_);
    const int partGap = scale(3);
    auto single = [&](HWND hwnd, int width, int h) { return Item{{Part{hwnd, width, h, h}}, partGap}; };
    auto labeled = [&](HWND label, UINT textId, HWND check, HWND combo, int comboWidth) {
        return Item{{Part{label, TextWidth(hwnd_, uiFont_, LoadStr(textId)), textHeight, textHeight},
                     Part{check, checkBox, buttonHeight_, buttonHeight_},
                     Part{combo, comboWidth, comboHeight_, scale(300)}},
                    partGap};
    };
    std::vector<Item> items = {
        single(scopeBar_, static_cast<int>(scopeSize.cx), static_cast<int>(scopeSize.cy)),
        single(boldCheck_, TextWidth(hwnd_, uiFont_, LoadStr(IDS_HL_BOLD)) + checkExtra, buttonHeight_),
        single(italicCheck_, TextWidth(hwnd_, uiFont_, LoadStr(IDS_HL_ITALIC)) + checkExtra, buttonHeight_),
        labeled(fontLabel_, IDS_HL_FONT, fontCheck_, fontCombo_, scale(kFontComboWidth)),
        labeled(sizeLabel_, IDS_HL_SIZE, sizeCheck_, sizeCombo_, scale(kSizeComboWidth)),
        single(fontOptions_, TextWidth(hwnd_, uiFont_, LoadStr(IDS_HL_FONT_OPTIONS)) + scale(24), buttonHeight_),
    };
    std::vector<std::vector<const Item*>> rows(1);
    int rowWidth = 0;
    for (const Item& item : items) {
        if (!rows.back().empty() && rowWidth + buttonGapMin + item.Width() > inner) {
            rows.emplace_back();
            rowWidth = 0;
        }
        rowWidth += (rows.back().empty() ? 0 : buttonGapMin) + item.Width();
        rows.back().push_back(&item);
    }
    const int optionRowHeight = std::max({buttonHeight_, comboHeight_, static_cast<int>(scopeSize.cy)});
    const int optionRowGap = scale(kOptionRowGap);
    const int optionsHeight =
        static_cast<int>(rows.size()) * optionRowHeight + (static_cast<int>(rows.size()) - 1) * optionRowGap;

    const int fixed = margin + gap + buttonHeight_ + gap + colorRowHeight + gap + inputHeight + gap + optionsHeight +
                      margin;
    if (!apply) {
        return fixed;
    }

    // --- Anordnen, von oben nach unten.
    int y = margin;
    const int listHeight = std::max(listView_.StandardRowHeight() + listView_.FrameHeight(), height - fixed);
    Place(listView_.Handle(), margin, y, inner, listHeight);
    y += listHeight + gap;

    // Buttonleiste: gleich breit, mittig; die Luecken wachsen bis auf eine
    // halbe Buttonbreite.
    const int buttonGap = std::clamp((inner - 6 * buttonWidth_) / 5, buttonGapMin, buttonWidth_ / 2);
    const int buttonsWidth = 6 * buttonWidth_ + 5 * buttonGap;
    int x = margin + std::max(0, (inner - buttonsWidth) / 2);
    for (HWND button : buttons_) {
        Place(button, x, y, buttonWidth_, buttonHeight_);
        x += buttonWidth_ + buttonGap;
    }
    y += buttonHeight_ + gap;

    // Farben: beide Gruppen zusammen mittig.
    const int labelPart = labelsBeside ? labelWidth + 4 : 0;
    const int colorsWidth = 2 * (labelPart + groupWidth) + groupGap;
    x = margin + std::max(0, (inner - colorsWidth) / 2);
    const int controlsTop = y + (labelsBeside ? 0 : textHeight + 2);
    for (int pass = 0; pass < 2; ++pass) {
        HWND label = pass == 0 ? fgLabel_ : bgLabel_;
        // Ueber der Combobox linksbuendig, links daneben rechtsbuendig
        // (Rueckmeldung zu Phase 10).
        const LONG_PTR style = GetWindowLongPtrW(label, GWL_STYLE);
        const LONG_PTR align = labelsBeside ? SS_RIGHT : SS_LEFT;
        if ((style & SS_TYPEMASK) != align) {
            SetWindowLongPtrW(label, GWL_STYLE, (style & ~static_cast<LONG_PTR>(SS_TYPEMASK)) | align);
            InvalidateRect(label, nullptr, TRUE);
        }
        HWND combo = pass == 0 ? fgCombo_ : bgCombo_;
        HWND pick = pass == 0 ? fgPick_ : bgPick_;
        const int comboX = x + labelPart;
        if (labelsBeside) {
            Place(label, x, controlsTop + (colorControlHeight - textHeight) / 2, labelWidth, textHeight);
        } else {
            Place(label, comboX, y, colorComboWidth_, textHeight);
        }
        Place(combo, comboX, controlsTop + (colorControlHeight - comboHeight_) / 2, colorComboWidth_, scale(300));
        Place(pick, comboX + colorComboWidth_ + 2, controlsTop + (colorControlHeight - pickSize.cy) / 2, pickSize.cx,
              pickSize.cy);
        x += labelPart + groupWidth + groupGap;
    }
    y += colorRowHeight + gap;

    input_->SetBounds(margin, y, inner, optionsAbove);
    y += inputHeight + gap;

    // Darstellungsoptionen: bei Mindestbreite auf die Zeile verteilt, die
    // Abstaende wachsen bis 30 Pixel - danach mittig.
    const int gapMax = scale(kOptionGapMax);
    for (const std::vector<const Item*>& row : rows) {
        int sum = 0;
        for (const Item* item : row) {
            sum += item->Width();
        }
        const int count = static_cast<int>(row.size());
        int itemGap = buttonGapMin;
        int offset = 0;
        if (count > 1) {
            itemGap = std::clamp((inner - sum) / (count - 1), buttonGapMin, gapMax);
            const int total = sum + itemGap * (count - 1);
            offset = std::max(0, (inner - total) / 2);
        }
        x = margin + offset;
        for (const Item* item : row) {
            int partX = x;
            for (const Part& part : item->parts) {
                Place(part.hwnd, partX, y + (optionRowHeight - part.height) / 2, part.width, part.placeHeight);
                partX += part.width + item->partGap;
            }
            x += item->Width() + itemGap;
        }
        y += optionRowHeight + optionRowGap;
    }
    // Eine editierbare Combobox markiert beim Verschieben/Vergroessern ihren
    // Text - ohne Fokus (und ausgegraut) ist er auf der Markierungsfarbe kaum
    // lesbar. Die Markierung deshalb zuruecknehmen.
    const HWND focus = GetFocus();
    if (focus != sizeCombo_ && !IsChild(sizeCombo_, focus)) {
        SendMessageW(sizeCombo_, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
    return fixed;
}

void HighlightRulesEditor::SetRules(std::vector<HighlightRuleEntry> entries) {
    list_.Reset(std::move(entries));
    RefreshList();
    UpdateButtons();
}

void HighlightRulesEditor::RefreshList() {
    std::vector<bool> marked(list_.Entries().size());
    for (std::size_t i = 0; i < marked.size(); ++i) {
        marked[i] = list_.IsMarked(static_cast<int>(i));
    }
    listView_.SetEntries(list_.Entries(), list_.Current(), std::move(marked));
}

void HighlightRulesEditor::NotifyChanged() {
    RefreshList();
    UpdateButtons();
    if (onChanged_) {
        onChanged_();
    }
}

void HighlightRulesEditor::UpdateButtons() {
    const bool hasText = !input_->Entry().text.empty();
    const bool enabled[6] = {hasText,          hasText && list_.Current() >= 0, list_.CanDelete(),
                             list_.CanClear(), list_.CanMoveUp(),              list_.CanMoveDown()};
    for (int i = 0; i < 6; ++i) {
        // Ein Button mit Fokus, der deaktiviert wird, liesse den Fokus im
        // Nichts - dann zur Liste.
        if (!enabled[i] && GetFocus() == buttons_[i]) {
            SetFocus(listView_.Handle());
        }
        EnableWindow(buttons_[i], enabled[i]);
    }
}

void HighlightRulesEditor::UpdateScopeStates() {
    // "Always" nur bei match only ([10]: HighlightAlways gilt fuer F-Regeln).
    // Wie "Whole word": abgehakt merken, wieder an bei match only.
    const bool matches = scope_ == RuleScope::Matches;
    const bool checked = SendMessageW(scopeBar_, TB_ISBUTTONCHECKED, kCmdAlways, 0) != 0;
    if (!matches && checked) {
        alwaysKept_ = true;
        SendMessageW(scopeBar_, TB_CHECKBUTTON, kCmdAlways, MAKELPARAM(FALSE, 0));
    } else if (matches && alwaysKept_) {
        alwaysKept_ = false;
        SendMessageW(scopeBar_, TB_CHECKBUTTON, kCmdAlways, MAKELPARAM(TRUE, 0));
    }
    SendMessageW(scopeBar_, TB_ENABLEBUTTON, kCmdAlways, MAKELPARAM(matches, 0));
}

void HighlightRulesEditor::UpdateFontControls() {
    // Abgewaehlt: ausgegraut, zeigt aber den Wert, der dann gilt.
    EnableWindow(fontCombo_, IsDlgButtonChecked(hwnd_, kIdFontCheck) == BST_CHECKED);
    EnableWindow(sizeCombo_, IsDlgButtonChecked(hwnd_, kIdSizeCheck) == BST_CHECKED);
}

void HighlightRulesEditor::SelectFontFace(const std::optional<std::wstring>& face) {
    const std::wstring shown = face ? *face : TextViewBase::DefaultFontFace();
    LRESULT index =
        SendMessageW(fontCombo_, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(shown.c_str()));
    if (index == CB_ERR && !shown.empty()) {
        index = SendMessageW(fontCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(shown.c_str()));
    }
    SendMessageW(fontCombo_, CB_SETCURSEL, index == CB_ERR ? 0 : index, 0);
    CheckDlgButton(hwnd_, kIdFontCheck, face ? BST_CHECKED : BST_UNCHECKED);
}

void HighlightRulesEditor::SelectFontSize(const std::optional<FontSizeSpec>& size) {
    const std::wstring shown =
        size ? FontSizeText(*size) : std::to_wstring(TextViewBase::kDefaultFontPointSize);
    const LRESULT index =
        SendMessageW(sizeCombo_, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(shown.c_str()));
    SendMessageW(sizeCombo_, CB_SETCURSEL, index == CB_ERR ? static_cast<WPARAM>(-1) : static_cast<WPARAM>(index), 0);
    SetWindowTextW(sizeCombo_, shown.c_str());
    // Ohne Markierung: die Combobox markiert den gesetzten Text, und
    // ausgegraut waere er auf der Markierungsfarbe kaum lesbar.
    SendMessageW(sizeCombo_, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
    CheckDlgButton(hwnd_, kIdSizeCheck, size ? BST_CHECKED : BST_UNCHECKED);
}

COLORREF HighlightRulesEditor::ColorOfItem(int index, bool foreground) const {
    const COLORREF standard = GetSysColor(foreground ? COLOR_WINDOWTEXT : COLOR_WINDOW);
    if (index == kColorDefault) {
        return standard;
    }
    if (index == kColorCustom) {
        // [12]: ohne explizit definierte Farbe ist "Custom" der Standardwert.
        return (foreground ? customForeground_ : customBackground_).value_or(standard);
    }
    const std::vector<NamedColor>& colors = NamedHighlightColors();
    const std::size_t named = static_cast<std::size_t>(index - kColorNamed);
    return named < colors.size() ? colors[named].color : standard;
}

void HighlightRulesEditor::SelectColor(HWND combo, bool foreground, const std::optional<COLORREF>& color) {
    int index = kColorDefault;
    if (color) {
        const std::optional<COLORREF>& custom = foreground ? customForeground_ : customBackground_;
        if (custom && *custom == *color) {
            index = kColorCustom;
        } else if (const int named = FindNamedColor(*color); named >= 0) {
            index = kColorNamed + named;
        } else {
            (foreground ? customForeground_ : customBackground_) = color;
            index = kColorCustom;
        }
    }
    SendMessageW(combo, CB_SETCURSEL, index, 0);
}

std::optional<COLORREF> HighlightRulesEditor::SelectedColor(HWND combo, bool foreground) const {
    const int index = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    if (index <= kColorDefault) {
        return std::nullopt;  // Rueckfrage 1: "Default" = nicht gesetzt.
    }
    if (index == kColorCustom) {
        return foreground ? customForeground_ : customBackground_;
    }
    return ColorOfItem(index, foreground);
}

void HighlightRulesEditor::LoadEntry(const HighlightRuleEntry& entry) {
    updating_ = true;
    const HighlightRule& rule = entry.rule;
    FilterEntry input;
    input.text = rule.pattern;
    input.mode = rule.mode;
    input.caseInsensitive = rule.caseInsensitive;
    input.wholeWord = rule.wholeWord;
    input.invert = rule.invert;
    input_->SetEntry(input);
    input_->BeginSession();
    const bool matches = rule.scope == RuleScope::Matches;
    ShowScope(rule.scope);
    SendMessageW(scopeBar_, TB_CHECKBUTTON, kCmdAlways, MAKELPARAM(rule.highlightAlways, 0));
    alwaysKept_ = false;
    UpdateScopeStates();
    customForeground_ = entry.customForeground;
    customBackground_ = entry.customBackground;
    SelectColor(fgCombo_, true, rule.style.foreground);
    SelectColor(bgCombo_, false, rule.style.background);
    InvalidateRect(fgCombo_, nullptr, TRUE);
    InvalidateRect(bgCombo_, nullptr, TRUE);
    const Decoration decoration = rule.style.decoration.value_or(Decoration::None);
    CheckDlgButton(hwnd_, kIdBold, HasDecoration(decoration, Decoration::Bold) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd_, kIdItalic, HasDecoration(decoration, Decoration::Italic) ? BST_CHECKED : BST_UNCHECKED);
    extraDecoration_ = decoration & (Decoration::Underline | Decoration::Strikethrough |
                                     Decoration::DoubleStrikethrough | Decoration::LetterSpaced);
    SelectFontFace(rule.style.fontFamily);
    SelectFontSize(rule.style.fontSize);
    UpdateFontControls();
    updating_ = false;
}

HighlightRuleEntry HighlightRulesEditor::BuildEntry() const {
    HighlightRuleEntry entry;
    HighlightRule& rule = entry.rule;
    const FilterEntry input = input_->Entry();
    rule.pattern = input.text;
    rule.mode = input.mode;
    rule.caseInsensitive = input.caseInsensitive;
    rule.wholeWord = input.wholeWord && input.mode == SearchMode::PlainText;
    rule.invert = input.invert;
    rule.scope = scope_;
    rule.highlightAlways =
        rule.scope == RuleScope::Matches && SendMessageW(scopeBar_, TB_ISBUTTONCHECKED, kCmdAlways, 0) != 0;
    rule.style.foreground = SelectedColor(fgCombo_, true);
    rule.style.background = SelectedColor(bgCombo_, false);
    entry.customForeground = customForeground_;
    entry.customBackground = customBackground_;
    Decoration decoration = extraDecoration_;
    if (IsDlgButtonChecked(hwnd_, kIdBold) == BST_CHECKED) {
        decoration = decoration | Decoration::Bold;
    }
    if (IsDlgButtonChecked(hwnd_, kIdItalic) == BST_CHECKED) {
        decoration = decoration | Decoration::Italic;
    }
    if (decoration != Decoration::None) {
        rule.style.decoration = decoration;
    }
    if (IsDlgButtonChecked(hwnd_, kIdFontCheck) == BST_CHECKED) {
        const int index = static_cast<int>(SendMessageW(fontCombo_, CB_GETCURSEL, 0, 0));
        if (index >= 0 && index != fontList_.SeparatorIndex()) {
            rule.style.fontFamily = ComboItemText(fontCombo_, index);
        }
    }
    if (IsDlgButtonChecked(hwnd_, kIdSizeCheck) == BST_CHECKED) {
        rule.style.fontSize = ParseFontSizeText(SizeText());
    }
    return entry;
}

bool HighlightRulesEditor::HasUnappliedEdits() const {
    const HighlightRuleEntry edited = BuildEntry();
    const HighlightRuleEntry* current = list_.CurrentEntry();
    if (!current) {
        return !edited.rule.pattern.empty();
    }
    // Vergleich mit den wirksamen Optionen (ganzes Wort nur bei Textsuche,
    // Always nur bei match only) - so zaehlt eine nur ausgeblendete Option
    // nicht als Aenderung.
    HighlightRule stored = current->rule;
    stored.wholeWord = stored.wholeWord && stored.mode == SearchMode::PlainText;
    stored.highlightAlways = stored.highlightAlways && stored.scope == RuleScope::Matches;
    return !SameHighlightRule(edited.rule, stored);
}

std::wstring HighlightRulesEditor::SizeText() const {
    const int length = GetWindowTextLengthW(sizeCombo_);
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    text.resize(static_cast<std::size_t>(GetWindowTextW(sizeCombo_, text.data(), length + 1)));
    return text;
}

bool HighlightRulesEditor::Validate() {
    const FilterEntry input = input_->Entry();
    if (input.text.empty()) {
        return false;
    }
    // Eingetippte Schriftgroesse: 4 bis 99 Punkt oder eine der Prozentstufen.
    if (IsDlgButtonChecked(hwnd_, kIdSizeCheck) == BST_CHECKED && !ParseFontSizeText(SizeText())) {
        MessageBoxW(GetAncestor(hwnd_, GA_ROOT), FormatStr(IDS_HL_INVALID_SIZE, SizeText()).c_str(),
                    LoadStr(IDS_HL_TITLE).c_str(), MB_OK | MB_ICONWARNING);
        SetFocus(sizeCombo_);
        SendMessageW(sizeCombo_, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
        return false;
    }
    if (input.mode == SearchMode::Regex) {
        if (const std::optional<std::wstring> error = ValidateRegex(input.text, input.caseInsensitive)) {
            input_->Flash();
            MessageBoxW(GetAncestor(hwnd_, GA_ROOT), FormatStr(IDS_HL_INVALID_REGEX, *error).c_str(),
                        LoadStr(IDS_HL_TITLE).c_str(), MB_OK | MB_ICONWARNING);
            input_->Focus();
            return false;
        }
    }
    return true;
}

void HighlightRulesEditor::UseInHistory(const HighlightRuleEntry& entry) {
    if (!history_) {
        return;
    }
    FilterGroup group;
    FilterEntry input;
    input.text = entry.rule.pattern;
    input.mode = entry.rule.mode;
    input.caseInsensitive = entry.rule.caseInsensitive;
    input.wholeWord = entry.rule.wholeWord;
    input.invert = entry.rule.invert;
    group.entries.push_back(input);
    UseInHighlightHistory(*history_, group);
    input_->BeginSession();
}

bool HighlightRulesEditor::ApplyOrAdd() {
    if (input_->Entry().text.empty()) {
        return false;
    }
    if (!Validate()) {
        return false;
    }
    if (list_.Current() >= 0) {
        Apply();
    } else {
        Add();
    }
    return true;
}

void HighlightRulesEditor::Add() {
    if (!Validate()) {
        return;
    }
    HighlightRuleEntry entry = BuildEntry();
    entry.id = NewFilterGroupId();  // [A1]: jede Regel hat eine GUID.
    UseInHistory(entry);
    list_.Add(std::move(entry));
    NotifyChanged();
}

void HighlightRulesEditor::Apply() {
    if (!Validate()) {
        return;
    }
    const HighlightRuleEntry entry = BuildEntry();
    UseInHistory(entry);
    list_.Apply(entry);
    NotifyChanged();
}

void HighlightRulesEditor::Delete() {
    // Mehr als ein markierter Eintrag: Sicherheitsabfrage mit der Anzahl
    // ([12] Phase 10A) - sind alle markiert, wirkt Delete wie Clear.
    if (list_.MarkedCount() > 1) {
        wchar_t text[256]{};
        swprintf_s(text, LoadStr(IDS_HL_DELETE_MARKED_CONFIRM).c_str(), list_.DeleteCount());
        if (MessageBoxW(GetAncestor(hwnd_, GA_ROOT), text, LoadStr(IDS_HL_TITLE).c_str(),
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    }
    list_.Delete();
    if (const HighlightRuleEntry* entry = list_.CurrentEntry()) {
        LoadEntry(*entry);
    }
    NotifyChanged();
}

void HighlightRulesEditor::Clear() {
    if (MessageBoxW(GetAncestor(hwnd_, GA_ROOT), LoadStr(IDS_HL_CLEAR_CONFIRM).c_str(), LoadStr(IDS_HL_TITLE).c_str(),
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    list_.Clear();
    NotifyChanged();
}

void HighlightRulesEditor::PickColor(bool foreground) {
    static COLORREF customColors[16] = {};
    HWND combo = foreground ? fgCombo_ : bgCombo_;
    CHOOSECOLORW choose{};
    choose.lStructSize = sizeof(choose);
    choose.hwndOwner = GetAncestor(hwnd_, GA_ROOT);
    choose.rgbResult = ColorOfItem(static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0)), foreground);
    choose.lpCustColors = customColors;
    choose.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&choose)) {
        return;
    }
    // [12]: die explizit definierte Farbe ist ab jetzt "Custom".
    (foreground ? customForeground_ : customBackground_) = choose.rgbResult;
    SendMessageW(combo, CB_SETCURSEL, kColorCustom, 0);
    InvalidateRect(combo, nullptr, TRUE);
}

void HighlightRulesEditor::ShowFontOptions() {
    FontOptions options;
    options.decoration = extraDecoration_;
    const HighlightRuleEntry current = BuildEntry();
    options.face = current.rule.style.fontFamily;
    options.size = current.rule.style.fontSize;
    if (!ShowFontOptionsDialog(instance_, GetAncestor(hwnd_, GA_ROOT), options)) {
        return;
    }
    extraDecoration_ = options.decoration;
    // Explizit gewaehlt: angezeigt und Checkbox an; Standard: angezeigt, aus.
    SelectFontFace(options.face);
    SelectFontSize(options.size);
    UpdateFontControls();
}

void HighlightRulesEditor::SetScope(RuleScope scope) {
    ShowScope(scope);
    UpdateScopeStates();
}

void HighlightRulesEditor::ShowScope(RuleScope scope) {
    scope_ = scope;
    const bool matches = scope == RuleScope::Matches;
    TBBUTTONINFOW info{};
    info.cbSize = sizeof(info);
    info.dwMask = TBIF_TEXT | TBIF_IMAGE;
    info.iImage = matches ? kImgMatchOnly : kImgWholeLine;
    std::wstring text = LoadStr(matches ? IDS_HL_MATCH_ONLY : IDS_HL_WHOLE_LINE);
    info.pszText = text.data();
    SendMessageW(scopeBar_, TB_SETBUTTONINFOW, kCmdScope, reinterpret_cast<LPARAM>(&info));
    // Feste Breite (die der laengeren Beschriftung) - eigener Aufruf, mit
    // dem Text zusammen bemisst die Toolbar den Button neu.
    TBBUTTONINFOW size{};
    size.cbSize = sizeof(size);
    size.dwMask = TBIF_STYLE;
    SendMessageW(scopeBar_, TB_GETBUTTONINFOW, kCmdScope, reinterpret_cast<LPARAM>(&size));
    size.dwMask = TBIF_STYLE | TBIF_SIZE;
    size.fsStyle = static_cast<BYTE>(size.fsStyle & ~BTNS_AUTOSIZE);
    size.cx = static_cast<WORD>(scopeButtonWidth_);
    SendMessageW(scopeBar_, TB_SETBUTTONINFOW, kCmdScope, reinterpret_cast<LPARAM>(&size));
}

void HighlightRulesEditor::ToggleAlways() {
    if (!SendMessageW(scopeBar_, TB_ISBUTTONENABLED, kCmdAlways, 0)) {
        MessageBeep(MB_OK);
        return;
    }
    const bool checked = SendMessageW(scopeBar_, TB_ISBUTTONCHECKED, kCmdAlways, 0) != 0;
    SendMessageW(scopeBar_, TB_CHECKBUTTON, kCmdAlways, MAKELPARAM(!checked, 0));
}

bool HighlightRulesEditor::HandleKey(const MSG& msg) {
    if (msg.message != WM_SYSKEYDOWN || (GetKeyState(VK_SHIFT) & 0x8000) || (GetKeyState(VK_CONTROL) & 0x8000)) {
        return false;
    }
    switch (msg.wParam) {
        case 'R': input_->ToggleOption(SearchInput::Option::Regex); return true;
        case 'T': input_->ToggleOption(SearchInput::Option::Text); return true;
        case 'C': input_->ToggleOption(SearchInput::Option::IgnoreCase); return true;
        case 'W': input_->ToggleOption(SearchInput::Option::WholeWord); return true;
        case 'I': input_->ToggleOption(SearchInput::Option::Invert); return true;
        case 'M': SetScope(RuleScope::Matches); return true;
        case 'H': SetScope(RuleScope::WholeLine); return true;
        case 'Y': ToggleAlways(); return true;
        case VK_DOWN:
            if (GetFocus() == input_->EditHandle()) {
                input_->ToggleList();
                return true;
            }
            return false;
        default: return false;
    }
}

void HighlightRulesEditor::OnCommand(int id, int code, HWND) {
    if (updating_) {
        return;
    }
    switch (id) {
        case kIdAdd: Add(); return;
        case kIdApply: Apply(); return;
        case kIdDelete: Delete(); return;
        case kIdClear: Clear(); return;
        case kIdMoveUp:
            list_.MoveUp();
            NotifyChanged();
            return;
        case kIdMoveDown:
            list_.MoveDown();
            NotifyChanged();
            return;
        case kCmdFgPick: PickColor(true); return;
        case kCmdBgPick: PickColor(false); return;
        case kCmdScope:
            SetScope(scope_ == RuleScope::Matches ? RuleScope::WholeLine : RuleScope::Matches);
            return;
        case kCmdAlways: UpdateScopeStates(); return;
        case kIdFontCheck:
        case kIdSizeCheck: UpdateFontControls(); return;
        case kIdFontCombo:
            // Die Trennzeile ist kein Eintrag.
            if (code == CBN_SELCHANGE &&
                SendMessageW(fontCombo_, CB_GETCURSEL, 0, 0) == fontList_.SeparatorIndex()) {
                SendMessageW(fontCombo_, CB_SETCURSEL, 0, 0);
            }
            return;
        case kIdSizeCombo:
            // Beim Verlassen eine gueltige Eingabe vereinheitlichen ("+20 %"
            // -> "+20%").
            if (code == CBN_KILLFOCUS) {
                if (const std::optional<FontSizeSpec> size = ParseFontSizeText(SizeText())) {
                    SelectFontSize(size);
                    CheckDlgButton(hwnd_, kIdSizeCheck, BST_CHECKED);
                }
            }
            return;
        case kIdFontOptions: ShowFontOptions(); return;
        default: return;
    }
}

void HighlightRulesEditor::DrawColorItem(const DRAWITEMSTRUCT& item, bool foreground) {
    if (item.itemID == static_cast<UINT>(-1)) {
        return;
    }
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected && !disabled ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    // Schwarz umrandetes Kaestchen mit der Farbe, rechts der Name ([12]).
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

LRESULT CALLBACK HighlightRulesEditor::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<HighlightRulesEditor*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<HighlightRulesEditor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT HighlightRulesEditor::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            OnCommand(LOWORD(wParam), HIWORD(wParam), reinterpret_cast<HWND>(lParam));
            return 0;
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (item->CtlID == kIdFontCombo) {
                fontList_.Measure(*item, fontCombo_);
            } else {
                item->itemHeight = static_cast<UINT>(TextHeight(hwnd_, uiFont_) + (item->itemID == static_cast<UINT>(-1) ? 2 : 4));
            }
            return TRUE;
        }
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->CtlID == kIdFontCombo) {
                fontList_.Draw(*item);
            } else if (item->CtlID == kIdFgCombo || item->CtlID == kIdBgCombo) {
                DrawColorItem(*item, item->CtlID == kIdFgCombo);
            }
            return TRUE;
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (tip_ && header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                const auto tool = reinterpret_cast<HWND>(header->idFrom);
                tipText_ = tool == fontOptions_ ? LoadStr(IDS_HL_FONT_OPTIONS_TIP) : ColorTipText(tool == fgCombo_);
                info->lpszText = tipText_.data();
                return 0;
            }
            if (header->code == TBN_GETINFOTIPW) {
                auto* info = reinterpret_cast<NMTBGETINFOTIPW*>(lParam);
                // match only/whole line: der Zustand als Titel mit seinem
                // Symbol ([12] Phase 10A); die anderen Buttons ohne Titel.
                if (HWND toolbarTip = reinterpret_cast<HWND>(SendMessageW(header->hwndFrom, TB_GETTOOLTIPS, 0, 0))) {
                    if (info->iItem == kCmdScope) {
                        const bool matches = scope_ == RuleScope::Matches;
                        const std::wstring title = LoadStr(matches ? IDS_HL_TIP_SCOPE_MATCH : IDS_HL_TIP_SCOPE_LINE);
                        SendMessageW(toolbarTip, TTM_SETTITLEW, reinterpret_cast<WPARAM>(scopeIcons_[matches ? 0 : 1]),
                                     reinterpret_cast<LPARAM>(title.c_str()));
                    } else {
                        SendMessageW(toolbarTip, TTM_SETTITLEW, 0, reinterpret_cast<LPARAM>(L""));
                    }
                }
                UINT id = 0;
                switch (info->iItem) {
                    case kCmdFgPick:
                    case kCmdBgPick: id = IDS_HL_PICK_COLOR_TIP; break;
                    case kCmdScope: id = IDS_HL_SCOPE_TIP; break;
                    case kCmdAlways: id = IDS_HL_ALWAYS_TIP; break;
                    default: break;
                }
                if (id) {
                    wcsncpy_s(info->pszText, static_cast<std::size_t>(info->cchTextMax), LoadStr(id).c_str(),
                              _TRUNCATE);
                }
                return 0;
            }
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            // Beschriftungen auf dem Hintergrund des Controls.
            SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_BTNFACE));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
