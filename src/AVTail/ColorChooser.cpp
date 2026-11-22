#include "ColorChooser.h"

#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <cwchar>
#include <vector>

#include "FontList.h"
#include "GlyphDrawing.h"
#include "HighlightRuleList.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailColorChooser";
constexpr int kIdCombo = 1;
constexpr int kCmdPick = 2;

// Eigene Farben des Farbauswahldialogs - fuer alle Farbauswahlen gemeinsam.
COLORREF g_customColors[16] = {};

int Dpi(HWND hwnd) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return dpi;
}

HIMAGELIST BuildPie(int size, bool disabled) {
    HIMAGELIST images = ImageList_Create(size, size, ILC_COLOR32, 1, 0);
    const COLORREF pie[6] = {RGB(230, 40, 40), RGB(240, 200, 0), RGB(40, 180, 40),
                             RGB(0, 190, 210), RGB(40, 80, 230), RGB(200, 40, 200)};
    std::vector<GlyphLayer> slices;
    for (int i = 0; i < 6; ++i) {
        slices.push_back(GlyphLayer{disabled ? GetSysColor(COLOR_GRAYTEXT) : pie[i],
                                    [i](HDC dc, int s) { DrawGlyphPieSlice(dc, s, i); }});
    }
    HBITMAP bitmap = RenderGlyphLayers(size, slices);
    ImageList_Add(images, bitmap, nullptr);
    DeleteObject(bitmap);
    return images;
}

}  // namespace

ColorChooser::~ColorChooser() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    if (images_) {
        ImageList_Destroy(images_);
    }
    if (disabledImages_) {
        ImageList_Destroy(disabledImages_);
    }
}

bool ColorChooser::Create(HWND parent, HINSTANCE instance, HFONT uiFont, const Options& options) {
    instance_ = instance;
    uiFont_ = uiFont;
    options_ = options;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &ColorChooser::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(WS_EX_CONTROLPARENT, kClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, parent, nullptr,
                    instance, this);
    if (!hwnd_) {
        return false;
    }
    const int dpi = Dpi(hwnd_);
    gap_ = MulDiv(2, dpi, 96);

    combo_ = CreateWindowExW(0, WC_COMBOBOXW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED |
                                 CBS_HASSTRINGS,
                             0, 0, 100, MulDiv(300, dpi, 96), hwnd_,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdCombo)), instance, nullptr);
    SendMessageW(combo_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    // Beim Fuellen nicht neu zeichnen - sonst kostet jeder Eintrag spuerbar
    // Zeit (Aufbau des Dialogs der Konfigurationssaetze, Abschnitt 42).
    SendMessageW(combo_, WM_SETREDRAW, FALSE, 0);
    if (options_.withDefault) {
        SendMessageW(combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_HL_COLOR_DEFAULT).c_str()));
    }
    SendMessageW(combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_HL_COLOR_CUSTOM).c_str()));
    for (const NamedColor& color : NamedHighlightColors()) {
        SendMessageW(combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(color.name));
    }
    SendMessageW(combo_, WM_SETREDRAW, TRUE, 0);
    SendMessageW(combo_, CB_SETMINVISIBLE, 24, 0);
    SendMessageW(combo_, CB_SETCURSEL, 0, 0);
    RECT rect{};
    GetWindowRect(combo_, &rect);
    comboHeight_ = rect.bottom - rect.top;

    const int iconSize = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
    images_ = BuildPie(iconSize, false);
    disabledImages_ = BuildPie(iconSize, true);
    pick_ = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr,
                            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TBSTYLE_FLAT | TBSTYLE_LIST | TBSTYLE_TOOLTIPS |
                                CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
                            0, 0, 0, 0, hwnd_, nullptr, instance, nullptr);
    SendMessageW(pick_, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessageW(pick_, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_DOUBLEBUFFER);
    SendMessageW(pick_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    SendMessageW(pick_, TB_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(images_));
    SendMessageW(pick_, TB_SETDISABLEDIMAGELIST, 0, reinterpret_cast<LPARAM>(disabledImages_));
    const std::wstring pickText = LoadStr(IDS_HL_PICK_COLOR_TIP);
    TBBUTTON button{};
    button.iBitmap = 0;
    button.idCommand = kCmdPick;
    button.fsState = TBSTATE_ENABLED;
    button.fsStyle = BTNS_AUTOSIZE;
    button.iString = reinterpret_cast<INT_PTR>(pickText.c_str());
    SendMessageW(pick_, TB_ADDBUTTONS, 1, reinterpret_cast<LPARAM>(&button));

    // Tooltip der Klappliste mit der aktuellen Farbe (TTN_GETDISPINFO).
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, instance, nullptr);
    if (tip_) {
        TTTOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = hwnd_;
        info.uId = reinterpret_cast<UINT_PTR>(combo_);
        info.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, dpi, 96));
    }
    return true;
}

SIZE ColorChooser::PickSize() const {
    SIZE size{};
    SendMessageW(pick_, TB_GETMAXSIZE, 0, reinterpret_cast<LPARAM>(&size));
    return size;
}

int ColorChooser::Width(int comboWidth) const { return comboWidth + gap_ + PickSize().cx; }

int ColorChooser::Height() const { return std::max(comboHeight_, static_cast<int>(PickSize().cy)); }

void ColorChooser::SetBounds(int x, int y, int comboWidth) {
    const SIZE pick = PickSize();
    const int height = Height();
    SetWindowPos(hwnd_, nullptr, x, y, Width(comboWidth), height, SWP_NOZORDER | SWP_NOACTIVATE);
    RECT rect{};
    GetWindowRect(combo_, &rect);
    // Die Hoehe der Klappliste bestimmt die Laenge der ausgeklappten Liste.
    SetWindowPos(combo_, nullptr, 0, (height - comboHeight_) / 2, comboWidth, MulDiv(300, Dpi(hwnd_), 96),
                 SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(pick_, nullptr, comboWidth + gap_, (height - pick.cy) / 2, pick.cx, pick.cy,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void ColorChooser::Enable(bool enable) {
    EnableWindow(combo_, enable ? TRUE : FALSE);
    SendMessageW(pick_, TB_ENABLEBUTTON, kCmdPick, MAKELPARAM(enable ? TRUE : FALSE, 0));
}

COLORREF ColorChooser::ColorOfItem(int index) const {
    if (options_.withDefault && index == 0) {
        return options_.standard;
    }
    if (index == CustomIndex()) {
        // [12]: ohne explizit definierte Farbe ist "Custom" der Standardwert.
        return custom_.value_or(options_.standard);
    }
    const std::vector<NamedColor>& colors = NamedHighlightColors();
    const int named = index - NamedIndex();
    return named >= 0 && named < static_cast<int>(colors.size()) ? colors[static_cast<std::size_t>(named)].color
                                                                  : options_.standard;
}

void ColorChooser::SetCustom(const std::optional<COLORREF>& custom) {
    custom_ = custom;
    InvalidateRect(combo_, nullptr, TRUE);
}

void ColorChooser::Set(const std::optional<COLORREF>& color) {
    int index = 0;
    if (!color && !options_.withDefault) {
        // Ohne "Default": die Standardfarbe, benannt oder als "Custom".
        Set(options_.standard);
        return;
    }
    if (color) {
        if (custom_ && *custom_ == *color) {
            index = CustomIndex();
        } else if (const int named = FindNamedColor(*color); named >= 0) {
            index = NamedIndex() + named;
        } else {
            custom_ = color;
            index = CustomIndex();
        }
    }
    SendMessageW(combo_, CB_SETCURSEL, static_cast<WPARAM>(index), 0);
    InvalidateRect(combo_, nullptr, TRUE);
}

std::optional<COLORREF> ColorChooser::Get() const {
    const int index = static_cast<int>(SendMessageW(combo_, CB_GETCURSEL, 0, 0));
    if (index < 0 || (options_.withDefault && index == 0)) {
        return options_.withDefault ? std::nullopt : std::optional<COLORREF>(options_.standard);
    }
    if (index == CustomIndex()) {
        // Mit "Default": "Custom" ohne eigene Farbe ist nicht gesetzt.
        return options_.withDefault ? custom_ : std::optional<COLORREF>(custom_.value_or(options_.standard));
    }
    return ColorOfItem(index);
}

std::wstring ColorChooser::TipText() const {
    const int index = static_cast<int>(SendMessageW(combo_, CB_GETCURSEL, 0, 0));
    std::wstring current = LoadStr(IDS_HL_COLOR_DEFAULT);
    if (index >= 0 && !(options_.withDefault && index == 0)) {
        const COLORREF color = ColorOfItem(index);
        wchar_t text[256]{};
        swprintf_s(text, LoadStr(IDS_HL_COLOR_RGB).c_str(), ComboItemText(combo_, index).c_str(),
                   static_cast<int>(GetRValue(color)), static_cast<int>(GetGValue(color)),
                   static_cast<int>(GetBValue(color)));
        current = text;
    }
    return options_.tipId ? FormatStr(options_.tipId, current) : current;
}

void ColorChooser::Pick() {
    CHOOSECOLORW choose{};
    choose.lStructSize = sizeof(choose);
    choose.hwndOwner = GetAncestor(hwnd_, GA_ROOT);
    choose.rgbResult = ColorOfItem(static_cast<int>(SendMessageW(combo_, CB_GETCURSEL, 0, 0)));
    choose.lpCustColors = g_customColors;
    choose.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&choose)) {
        return;
    }
    // [12]: die explizit definierte Farbe ist ab jetzt "Custom".
    custom_ = choose.rgbResult;
    SendMessageW(combo_, CB_SETCURSEL, static_cast<WPARAM>(CustomIndex()), 0);
    InvalidateRect(combo_, nullptr, TRUE);
    if (changed_) {
        changed_();
    }
}

void ColorChooser::DrawItem(const DRAWITEMSTRUCT& item) {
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
    HBRUSH brush = CreateSolidBrush(ColorOfItem(static_cast<int>(item.itemID)));
    FillRect(dc, &swatch, brush);
    DeleteObject(brush);
    FrameRect(dc, &swatch, static_cast<HBRUSH>(GetStockObject(disabled ? GRAY_BRUSH : BLACK_BRUSH)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    RECT text{swatch.right + 5, rect.top, rect.right - 2, rect.bottom};
    const std::wstring name = ComboItemText(item.hwndItem, static_cast<int>(item.itemID));
    DrawTextW(dc, name.c_str(), -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (item.itemState & ODS_FOCUS) {
        DrawFocusRect(dc, &item.rcItem);
    }
}

LRESULT CALLBACK ColorChooser::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<ColorChooser*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<ColorChooser*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT ColorChooser::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            if (LOWORD(wParam) == kIdCombo && HIWORD(wParam) == CBN_SELCHANGE && changed_) {
                changed_();
            } else if (LOWORD(wParam) == kCmdPick) {
                Pick();
            }
            return 0;
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            HDC dc = GetDC(hwnd_);
            HGDIOBJ old = SelectObject(dc, uiFont_);
            TEXTMETRICW metrics{};
            GetTextMetricsW(dc, &metrics);
            SelectObject(dc, old);
            ReleaseDC(hwnd_, dc);
            item->itemHeight = static_cast<UINT>(metrics.tmHeight + (item->itemID == static_cast<UINT>(-1) ? 2 : 4));
            return TRUE;
        }
        case WM_DRAWITEM:
            DrawItem(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (tip_ && header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                tipText_ = TipText();
                info->lpszText = tipText_.data();
                return 0;
            }
            if (header->code == TBN_GETINFOTIPW) {
                auto* info = reinterpret_cast<NMTBGETINFOTIPW*>(lParam);
                wcsncpy_s(info->pszText, static_cast<std::size_t>(info->cchTextMax),
                          LoadStr(IDS_HL_PICK_COLOR_TIP).c_str(), _TRUNCATE);
                return 0;
            }
            return 0;
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
