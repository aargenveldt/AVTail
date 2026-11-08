#include "FilterPanel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

#include "IndicatorDrawing.h"
#include "ShellActions.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFilterPanel";

// Beschriftung der Buttons ([12] Phase 9): Konfigurationsoption, Standard
// nur Symbol (docs/ToDo.md).
constexpr FilterPanel::Labels kLabels = FilterPanel::Labels::Both;

// Symbol und Aktivitaetsanzeige 30 % groesser als im Reiter ([12]).
constexpr double kIndicatorScale = 1.3;
// Rahmen um Statussymbol und Aktivitaetsanzeige: Abstand zur Zeile, Abstand
// innen zu den Anzeigen, Durchmesser der Eckenrundung.
constexpr int kIndicatorFrameMargin = 2;
constexpr int kIndicatorPadding = 3;
constexpr int kIndicatorFrameRadius = 7;

enum : int {
    kCmdStart = 3001,
    kCmdPause,
    kCmdStop,
    kCmdClear,
    kCmdCollapse,
    kCmdFavorites,
    kCmdAdd,
    kCmdEditGroup,
    kCmdDropDown,
    kCmdRegex,
    kCmdText,
    kCmdIgnoreCase,
    kCmdWholeWord,
    kCmdInvert,
    kCmdTail,
    kCmdFollow,
    kIdTail = 3101,
    kIdEdit,
};

// Indizes in der Image-Liste.
enum : int {
    kImgStart,
    kImgPause,
    kImgStop,
    kImgRestart,
    kImgClear,
    kImgFavorites,
    kImgAdd,
    kImgEditGroup,
    kImgFavoriteMark,  // reiner Stern: Markierung "ist Favorit".

    kImgRegex,
    kImgText,
    kImgIgnoreCase,
    kImgWholeWord,
    kImgInvert,
    kImgCollapse,  // Dreieck nach unten: ausgeklappt, Klick klappt ein.
    kImgExpand,    // Dreieck nach oben: eingeklappt, Klick klappt aus.
    kImgDropDown,
    kImgGroup,     // "{" + Liste: Gruppe mit mehreren Eintraegen.
    kImgTailOn,    // "Filter Tail": gruenes Dreieck nach unten (wie die Statusanzeige).
    kImgTailOff,   // ... grau.
    kImgFollowAlways,  // "Follow Filter Tail": Pfeil auf Strich, blau.
    kImgFollowAuto,    // ... blau mit kleinem "A".
    kImgFollowNever,   // ... grau mit rotem Querstrich.
};

// Abstand zwischen Regex|Textsearch und den uebrigen Optionen (Pixel bei
// 96 dpi).
constexpr int kOptionsGapPx = 8;

// 3x ESC innerhalb dieser Zeit stellt den Zustand zu Sitzungsbeginn wieder
// her ([12] Rueckfrage 8).
constexpr ULONGLONG kTripleEscapeMs = 1500;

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
constexpr COLORREF kErrorColor = RGB(200, 0, 0);
constexpr UINT_PTR kToolSymbol = 1;
constexpr UINT_PTR kToolMeter = 2;
constexpr UINT_PTR kToolStatus = 3;

// Ein von der Anwendung gezeichnetes Symbol ([12] Rueckfrage 10: Text-
// Symbole und Dreiecke): schwarz auf weiss gezeichnet (Schrift mit
// Graustufen-Glaettung), daraus ein vormultiplizierter Alphakanal - so
// erscheint es auf jedem Hintergrund sauber.
using GlyphDraw = std::function<void(HDC dc, int size)>;
struct GlyphLayer {
    COLORREF color;
    GlyphDraw draw;
};

// Mehrere Ebenen uebereinander (z.B. grauer Pfeil + roter Querstrich): jede
// wird schwarz auf weiss gezeichnet, ihre Deckkraft aus der Helligkeit
// gewonnen und in ihrer Farbe ueber die bisherigen gelegt.
HBITMAP RenderGlyphLayers(int size, const std::vector<GlyphLayer>& layers) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;  // von oben nach unten.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC dc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    if (!bitmap || !dc) {
        if (dc) {
            DeleteDC(dc);
        }
        return bitmap;
    }
    const std::size_t count = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    // Ergebnis vormultipliziert, je Pixel B, G, R, A als 0..1.
    std::vector<float> result(count * 4, 0.0f);
    HGDIOBJ old = SelectObject(dc, bitmap);
    auto* pixels = static_cast<std::uint8_t*>(bits);
    for (const GlyphLayer& layer : layers) {
        const RECT all{0, 0, size, size};
        FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0, 0, 0));
        layer.draw(dc, size);
        GdiFlush();
        const float b = GetBValue(layer.color) / 255.0f;
        const float g = GetGValue(layer.color) / 255.0f;
        const float r = GetRValue(layer.color) / 255.0f;
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint8_t* p = pixels + i * 4;
            const float alpha = 1.0f - ((p[0] + p[1] + p[2]) / 3) / 255.0f;
            float* out = result.data() + i * 4;
            out[0] = b * alpha + out[0] * (1.0f - alpha);
            out[1] = g * alpha + out[1] * (1.0f - alpha);
            out[2] = r * alpha + out[2] * (1.0f - alpha);
            out[3] = alpha + out[3] * (1.0f - alpha);
        }
    }
    for (std::size_t i = 0; i < count * 4; ++i) {
        pixels[i] = static_cast<std::uint8_t>(std::lround(std::clamp(result[i], 0.0f, 1.0f) * 255.0f));
    }
    SelectObject(dc, old);
    DeleteDC(dc);
    return bitmap;
}

// Ein von der Anwendung gezeichnetes Symbol ([12] Rueckfrage 10: Text-
// Symbole und Dreiecke): schwarz auf weiss gezeichnet (Schrift mit
// Graustufen-Glaettung), daraus ein vormultiplizierter Alphakanal - so
// erscheint es auf jedem Hintergrund sauber.
HBITMAP RenderGlyph(int size, COLORREF color, const GlyphDraw& draw) {
    return RenderGlyphLayers(size, {GlyphLayer{color, draw}});
}

// Text so gross wie moeglich in die Symbolflaeche (fett), mittig.
void DrawGlyphText(HDC dc, int size, const wchar_t* text, int top = 0, int bottom = -1) {
    if (bottom < 0) {
        bottom = size;
    }
    int height = bottom - top;
    HFONT font = nullptr;
    SIZE extent{};
    for (; height > 4; --height) {
        font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                           CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HGDIOBJ old = SelectObject(dc, font);
        GetTextExtentPoint32W(dc, text, static_cast<int>(wcslen(text)), &extent);
        SelectObject(dc, old);
        if (extent.cx <= size) {
            break;
        }
        DeleteObject(font);
        font = nullptr;
    }
    if (!font) {
        return;
    }
    HGDIOBJ old = SelectObject(dc, font);
    RECT box{0, top, size, bottom};
    DrawTextW(dc, text, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
}

void DrawGlyphTriangle(HDC dc, int size, bool up, int inset) {
    const int left = inset;
    const int right = size - inset;
    const int height = (right - left) / 2 + 1;
    const int top = (size - height) / 2;
    POINT points[3];
    if (up) {
        points[0] = POINT{left, top + height};
        points[1] = POINT{right, top + height};
        points[2] = POINT{(left + right) / 2, top};
    } else {
        points[0] = POINT{left, top};
        points[1] = POINT{right, top};
        points[2] = POINT{(left + right) / 2, top + height};
    }
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(BLACK_PEN));
    Polygon(dc, points, 3);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

// "Follow Filter Tail": Dreieck nach unten auf einen waagerechten Strich -
// "ans Ende und dort bleiben". `width`: genutzte Breite von links (Platz
// fuer das "A" der Automatik).
void DrawGlyphFollow(HDC dc, int size, int width) {
    const int inset = std::max(1, size / 8);
    const int left = inset;
    const int right = std::max(left + 4, width - inset);
    const int height = (right - left) / 2 + 1;
    const int bar = std::max(2, size / 7);
    const int gap = std::max(1, size / 16);
    const int top = (size - height - gap - bar) / 2;
    POINT points[3] = {POINT{left, top}, POINT{right, top}, POINT{(left + right) / 2, top + height}};
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(BLACK_PEN));
    Polygon(dc, points, 3);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    const RECT line{left, top + height + gap, right + 1, top + height + gap + bar};
    FillRect(dc, &line, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
}

// Kleines "A" (Automatik) unten rechts.
void DrawGlyphAutoMark(HDC dc, int size) {
    LOGFONTW font{};
    font.lfHeight = -std::max(8, size * 5 / 8);
    font.lfWeight = FW_BOLD;
    font.lfQuality = ANTIALIASED_QUALITY;
    wcscpy_s(font.lfFaceName, L"Segoe UI");
    HFONT handle = CreateFontIndirectW(&font);
    HGDIOBJ old = SelectObject(dc, handle);
    RECT area{size / 2, 0, size + 1, size + 1};
    DrawTextW(dc, L"A", 1, &area, DT_RIGHT | DT_BOTTOM | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(handle);
}

// Roter Querstrich von links oben nach rechts unten ("nie").
void DrawGlyphSlash(HDC dc, int size) {
    HPEN pen = CreatePen(PS_SOLID, std::max(2, size / 8), RGB(0, 0, 0));
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, 2, 2, nullptr);
    LineTo(dc, size - 2, size - 2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

int TextWidth(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(size.cx);
}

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

FilterPanel::~FilterPanel() {
    if (starIcon_) {
        DestroyIcon(starIcon_);
    }
    if (images_) {
        ImageList_Destroy(images_);
    }
    if (disabledImages_) {
        ImageList_Destroy(disabledImages_);
    }
}

bool FilterPanel::Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont) {
    instance_ = instance;
    uiFont_ = uiFont;
    inputFont_ = inputFont;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &FilterPanel::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0, 0, parent, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    CreateImages();

    // Kopfzeile.
    texts_ = {LoadStr(IDS_FP_START), LoadStr(IDS_FP_PAUSE), LoadStr(IDS_FP_STOP), LoadStr(IDS_FP_CLEAR),
              L"",                   LoadStr(IDS_FP_FAVORITES), LoadStr(IDS_FP_ADD), L"", L"",
              LoadStr(IDS_FP_REGEX), LoadStr(IDS_FP_TEXT), LoadStr(IDS_FP_IGNORE_CASE),
              LoadStr(IDS_FP_WHOLE_WORD), LoadStr(IDS_FP_INVERT), LoadStr(IDS_FP_TAIL),
              LoadStr(IDS_FP_FOLLOW)};
    auto button = [this](int image, int command, BYTE style, const std::wstring& text, bool alwaysIcon = false) {
        TBBUTTON b{};
        const bool icon = alwaysIcon || kLabels != Labels::Text;
        const bool showText = !alwaysIcon && kLabels != Labels::Icon;
        b.iBitmap = icon ? image : I_IMAGENONE;
        b.idCommand = command;
        b.fsState = TBSTATE_ENABLED;
        b.fsStyle = static_cast<BYTE>(style | BTNS_AUTOSIZE | (showText ? BTNS_SHOWTEXT : 0));
        b.iString = reinterpret_cast<INT_PTR>(text.c_str());
        return b;
    };
    auto separator = []() {
        TBBUTTON b{};
        b.fsStyle = BTNS_SEP;
        return b;
    };
    headerBar_ = CreateToolbar({button(kImgStart, kCmdStart, 0, texts_[0]),
                                button(kImgPause, kCmdPause, BTNS_CHECK, texts_[1]),
                                button(kImgStop, kCmdStop, 0, texts_[2]), separator(),
                                button(kImgClear, kCmdClear, 0, texts_[3])});
    // "Filter Tail" und "Follow Filter Tail" als Buttons wie die uebrigen
    // (einheitliche Formensprache, Rueckmeldung zur Pruefung). Das Symbol
    // zeigt den Zustand (SyncTailButtons()).
    tailBar_ = CreateToolbar({button(kImgTailOff, kCmdTail, BTNS_CHECK, texts_[14]),
                              button(kImgFollowAuto, kCmdFollow, 0, texts_[15])});
    SyncTailButtons();
    // Die Dreiecke sind reine Symbole ([12]: nie mit Text).
    collapseBar_ = CreateToolbar({button(kImgExpand, kCmdCollapse, 0, texts_[4], true)});

    // Eingabezeile.
    favoritesBar_ = CreateToolbar({button(kImgFavorites, kCmdFavorites, 0, texts_[5]),
                                   button(kImgAdd, kCmdAdd, 0, texts_[6])});
    // WS_CLIPCHILDREN: das Edit-Control zeichnet nicht ueber den Stern.
    edit_ = CreateWindowExW(WS_EX_CLIENTEDGE, WC_EDITW, L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN | ES_AUTOHSCROLL,
                            0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdEdit)), instance_,
                            nullptr);
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(inputFont_), FALSE);
    SetWindowSubclass(edit_, &FilterPanel::EditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    // Gelber Stern fuer einen aus der Liste gewaehlten Favoriten ([12]).
    starIcon_ = ImageList_GetIcon(images_, kImgFavoriteMark, ILD_TRANSPARENT);
    star_ = CreateWindowExW(0, WC_STATICW, nullptr, WS_CHILD | SS_ICON | SS_CENTERIMAGE, 1, 0, iconSize_, iconSize_,
                            edit_, nullptr, instance_, nullptr);
    SendMessageW(star_, STM_SETICON, reinterpret_cast<WPARAM>(starIcon_), 0);
    inputButtons_ = CreateToolbar({button(kImgEditGroup, kCmdEditGroup, 0, texts_[7], true),
                                   button(kImgDropDown, kCmdDropDown, 0, texts_[8], true)});
    // Regex|Textsearch in einer eigenen Toolbar - so entsteht der Abstand zu
    // den uebrigen Optionen ohne Trennlinie (ein Trenner zeichnet in einer
    // flachen Toolbar eine).
    modeBar_ = CreateToolbar({button(kImgRegex, kCmdRegex, BTNS_CHECKGROUP, texts_[9]),
                              button(kImgText, kCmdText, BTNS_CHECKGROUP, texts_[10])});
    optionsBar_ = CreateToolbar({button(kImgIgnoreCase, kCmdIgnoreCase, BTNS_CHECK, texts_[11]),
                                 button(kImgWholeWord, kCmdWholeWord, BTNS_CHECK, texts_[12]),
                                 button(kImgInvert, kCmdInvert, BTNS_CHECK, texts_[13])});
    SendMessageW(optionsBar_, TB_SETDISABLEDIMAGELIST, 0, reinterpret_cast<LPARAM>(disabledImages_));
    SendMessageW(modeBar_, TB_SETDISABLEDIMAGELIST, 0, reinterpret_cast<LPARAM>(disabledImages_));
    // [12]: Standard "Regex", die uebrigen Optionen aus.
    SendMessageW(OptionBar(kCmdRegex), TB_CHECKBUTTON, kCmdRegex, MAKELPARAM(TRUE, 0));
    UpdateOptionStates();

    // Tooltips fuer die gezeichneten Teile der Kopfzeile.
    tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance_,
                               nullptr);
    SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, GetSystemMetrics(SM_CXSCREEN) / 2);
    for (UINT_PTR id : {kToolSymbol, kToolMeter, kToolStatus}) {
        TOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.uFlags = TTF_SUBCLASS;
        tool.hwnd = hwnd_;
        tool.uId = id;
        tool.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    }
    // Tooltips der Eingabezeile.
    TOOLINFOW editTool{};
    editTool.cbSize = sizeof(editTool);
    editTool.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
    editTool.hwnd = hwnd_;
    editTool.uId = reinterpret_cast<UINT_PTR>(edit_);
    editTool.lpszText = LPSTR_TEXTCALLBACKW;
    SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&editTool));

    // Hoehen: die der Buttons plus etwas Rand.
    const DWORD buttonSize = static_cast<DWORD>(SendMessageW(headerBar_, TB_GETBUTTONSIZE, 0, 0));
    const int buttonHeight = HIWORD(buttonSize);
    headerHeight_ = buttonHeight + 6;
    TEXTMETRICW metrics{};
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, inputFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    const int editHeight = metrics.tmHeight + 2 * GetSystemMetrics(SM_CYEDGE) + 4;
    inputHeight_ = std::max(buttonHeight, editHeight) + 4;

    // Ausklappliste der Eingabezeile.
    dropDown_ = std::make_unique<FilterDropDown>();
    FilterDropDown::Glyphs glyphs;
    glyphs.regex = kImgRegex;
    glyphs.text = kImgText;
    glyphs.group = kImgGroup;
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

    Update(HeaderState{});
    return true;
}

void FilterPanel::CreateImages() {
    // Symbolgroesse nach System-DPI wie in der Symbolleiste (16/20/24/32).
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    iconSize_ = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
    images_ = BuildImageList(RGB(30, 30, 30));
    disabledImages_ = BuildImageList(GetSysColor(COLOR_GRAYTEXT));
}

HIMAGELIST FilterPanel::BuildImageList(COLORREF glyph) const {
    HIMAGELIST images = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 16, 0);
    for (int id : {IDI_TB_FILTER_START, IDI_TB_FILTER_PAUSE, IDI_TB_FILTER_STOP, IDI_TB_FILTER_RESTART,
                   IDI_TB_FILTER_CLEAR, IDI_TB_FAVORITES, IDI_TB_FAVORITE_ADD, IDI_TB_EDIT_GROUP,
                   IDI_TB_FAVORITE_MARK}) {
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
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) {
        // "ab" mit darunterliegender eckiger Klammer ([12]).
        const int bracket = std::max(2, size / 6);
        DrawGlyphText(dc, size, L"ab", 0, size - bracket - 1);
        const int line = std::max(1, size / 16);
        const RECT bottom{1, size - line - 1, size - 1, size - 1};
        const RECT left{1, size - bracket - 1, 1 + line, size - 1};
        const RECT right{size - 1 - line, size - bracket - 1, size - 1, size - 1};
        for (const RECT& r : {bottom, left, right}) {
            FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        }
    }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"!"); }));
    // Die Dreiecke sind schwarz (ausgegraut: wie die Glyphen).
    const COLORREF triangle = glyph == RGB(30, 30, 30) ? RGB(0, 0, 0) : glyph;
    add(RenderGlyph(iconSize_, triangle, [](HDC dc, int size) { DrawGlyphTriangle(dc, size, false, size / 5); }));
    add(RenderGlyph(iconSize_, triangle, [](HDC dc, int size) { DrawGlyphTriangle(dc, size, true, size / 5); }));
    add(RenderGlyph(iconSize_, triangle, [](HDC dc, int size) { DrawGlyphTriangle(dc, size, false, size / 3); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"{\x2261"); }));
    // Filter Tail / Follow Filter Tail - in der ausgegrauten Fassung alles grau.
    const bool disabled = glyph != RGB(30, 30, 30);
    const COLORREF tailColor = disabled ? glyph : RGB(0, 170, 0);   // wie das Symbol in der Statusanzeige.
    const COLORREF followColor = disabled ? glyph : RGB(30, 110, 220);
    const COLORREF offColor = disabled ? glyph : RGB(150, 150, 150);
    const COLORREF slashColor = disabled ? glyph : RGB(210, 30, 30);
    auto tail = [](HDC dc, int size) { DrawGlyphTriangle(dc, size, false, size / 6); };
    add(RenderGlyph(iconSize_, tailColor, tail));
    add(RenderGlyph(iconSize_, offColor, tail));
    add(RenderGlyph(iconSize_, followColor, [](HDC dc, int size) { DrawGlyphFollow(dc, size, size); }));
    add(RenderGlyphLayers(iconSize_,
                          {GlyphLayer{followColor, [](HDC dc, int size) { DrawGlyphFollow(dc, size, size * 5 / 8); }},
                           GlyphLayer{glyph, [](HDC dc, int size) { DrawGlyphAutoMark(dc, size); }}}));
    add(RenderGlyphLayers(iconSize_,
                          {GlyphLayer{offColor, [](HDC dc, int size) { DrawGlyphFollow(dc, size, size); }},
                           GlyphLayer{slashColor, [](HDC dc, int size) { DrawGlyphSlash(dc, size); }}}));
    return images;
}

HWND FilterPanel::OptionBar(int command) const {
    return command == kCmdRegex || command == kCmdText ? modeBar_ : optionsBar_;
}

HWND FilterPanel::CreateToolbar(const std::vector<TBBUTTON>& buttons) {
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

void FilterPanel::SetBounds(int x, int y, int width, bool withInput) {
    // Unveraendert: nichts tun - ein erneutes Layout() liesse alles neu
    // zeichnen (Flackern bei jeder Groessenmeldung des Tabs).
    if (layoutDone_ && IsWindowVisible(hwnd_) && withInput == withInput_ && width == width_ && x == boundsX_ &&
        y == boundsY_) {
        return;
    }
    layoutDone_ = true;
    boundsX_ = x;
    boundsY_ = y;
    withInput_ = withInput;
    width_ = width;
    SetWindowPos(hwnd_, nullptr, x, y, width, withInput ? FullHeight() : headerHeight_,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Layout();
}

void FilterPanel::Layout() {
    if (!hwnd_) {
        return;
    }
    const int width = width_;
    // --- Kopfzeile, von links nach rechts.
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    const int fontHeight = metrics.tmHeight;
    // Wie im Reiter (TabStrip::ComputeMetrics()), um 30 % vergroessert.
    const int symbolWidth = static_cast<int>(std::lround(std::max(7, fontHeight * 2 / 3) * kIndicatorScale)) | 1;
    const int meterWidth = static_cast<int>(std::lround(std::max(6, fontHeight / 2) * kIndicatorScale));
    // Sichtbarer Bereich der Kopfzeile: zwischen der Trennlinie oben (y = 0)
    // und der unten (y = headerHeight_ - 1; eingeklappt bleibt die Zeile
    // gleich hoch, damit nichts springt).
    const int contentTop = 1;
    const int contentHeight = headerHeight_ - 2;
    // Gemeinsamer Rahmen mit gerundeten Ecken um Statussymbol und
    // Aktivitaetsanzeige (Rueckmeldung zu Phase 9).
    const int frameHeight = std::max(8, contentHeight - 2 * kIndicatorFrameMargin);
    // Die Hoehe so, dass die fuenf Balken der Aktivitaetsanzeige sie ohne
    // Rest fuellen (Balken + 4 Luecken) - dann liegen Kreis/Symbol und
    // Balken auf derselben Mitte.
    const int maxIndicatorHeight =
        std::min(frameHeight - 2 * kIndicatorPadding, static_cast<int>(std::lround(fontHeight * kIndicatorScale)));
    const int barHeight = std::max(1, (maxIndicatorHeight - (ActivityMeter::kBars - 1)) / ActivityMeter::kBars);
    const int indicatorHeight = barHeight * ActivityMeter::kBars + (ActivityMeter::kBars - 1);
    const int frameTop = contentTop + (contentHeight - frameHeight) / 2;
    const int top = frameTop + (frameHeight - indicatorHeight) / 2;
    int x = 4;
    const int frameLeft = x;
    x += kIndicatorPadding + 2;
    symbolRect_ = RECT{x, top, x + symbolWidth, top + indicatorHeight};
    x += symbolWidth + 4;
    meterRect_ = RECT{x, top, x + meterWidth, top + indicatorHeight};
    x += meterWidth + kIndicatorPadding + 2;
    indicatorFrame_ = RECT{frameLeft, frameTop, x, frameTop + frameHeight};
    x += 8;

    const IntSize headerSize = ToolbarSize(headerBar_);
    const int barTop = (headerHeight_ - headerSize.cy) / 2;
    SetWindowPos(headerBar_, nullptr, x, barTop, headerSize.cx, headerSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    x += headerSize.cx + 8;
    const IntSize tailSize = ToolbarSize(tailBar_);
    SetWindowPos(tailBar_, nullptr, x, (headerHeight_ - tailSize.cy) / 2, tailSize.cx, tailSize.cy,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    x += tailSize.cx + 10;
    const IntSize collapseSize = ToolbarSize(collapseBar_);
    const int collapseX = std::max(x, width - collapseSize.cx - 4);
    SetWindowPos(collapseBar_, nullptr, collapseX, (headerHeight_ - collapseSize.cy) / 2, collapseSize.cx,
                 collapseSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    // Das Statuslabel fuellt den Rest ("Spring").
    statusRect_ = RECT{x, 0, std::max(x, collapseX - 8), headerHeight_};

    // --- Eingabezeile: Favorites/Add, Eingabezeile (fuellt den Rest) mit
    // Stift und Liste, rechts die Optionen.
    const int rowTop = headerHeight_;
    const IntSize favoritesSize = ToolbarSize(favoritesBar_);
    const IntSize inputButtonsSize = ToolbarSize(inputButtons_);
    const IntSize optionsSize = ToolbarSize(optionsBar_);
    const IntSize modeSize = ToolbarSize(modeBar_);
    const int optionsGap = MulDiv(kOptionsGapPx, iconSize_, 16);
    int left = 4;
    SetWindowPos(favoritesBar_, nullptr, left, rowTop + (inputHeight_ - favoritesSize.cy) / 2, favoritesSize.cx,
                 favoritesSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    left += favoritesSize.cx + 4;
    const int optionsX = std::max(left, width - optionsSize.cx - 4);
    SetWindowPos(optionsBar_, nullptr, optionsX, rowTop + (inputHeight_ - optionsSize.cy) / 2, optionsSize.cx,
                 optionsSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    const int modeX = std::max(left, optionsX - optionsGap - modeSize.cx);
    SetWindowPos(modeBar_, nullptr, modeX, rowTop + (inputHeight_ - modeSize.cy) / 2, modeSize.cx, modeSize.cy,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    const int inputButtonsX = std::max(left, modeX - 8 - inputButtonsSize.cx);
    SetWindowPos(inputButtons_, nullptr, inputButtonsX, rowTop + (inputHeight_ - inputButtonsSize.cy) / 2,
                 inputButtonsSize.cx, inputButtonsSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    const int editHeight = inputHeight_ - 4;
    SetWindowPos(edit_, nullptr, left, rowTop + 2, std::max(20, inputButtonsX - 1 - left), editHeight,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    for (HWND control : {favoritesBar_, edit_, inputButtons_, modeBar_, optionsBar_}) {
        ShowWindow(control, withInput_ ? SW_SHOWNA : SW_HIDE);
    }

    TOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    for (const auto& [id, rect] : {std::pair<UINT_PTR, RECT>{kToolSymbol, symbolRect_}, {kToolMeter, meterRect_},
                                    {kToolStatus, statusRect_}}) {
        tool.uId = id;
        tool.rect = rect;
        SendMessageW(tooltip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tool));
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void FilterPanel::SetButton(HWND toolbar, int command, int image, UINT textId) {
    TBBUTTONINFOW info{};
    info.cbSize = sizeof(info);
    info.dwMask = TBIF_TEXT | (kLabels != Labels::Text ? TBIF_IMAGE : 0);
    info.iImage = image;
    std::wstring text = LoadStr(textId);
    info.pszText = text.data();
    SendMessageW(toolbar, TB_SETBUTTONINFOW, command, reinterpret_cast<LPARAM>(&info));
}

void FilterPanel::Update(const HeaderState& state) {
    const bool first = !initialized_;
    initialized_ = true;
    const HeaderState previous = state_;
    state_ = state;
    updating_ = true;
    // [12] Tabelle: Button 1 "Start" ohne Lauf, sonst "Neu starten" -
    // Button 2 "Pause", pausiert "Fortsetzen" (gedrueckt); ohne Lauf aus.
    if (first || previous.run != state.run) {
        SetButton(headerBar_, kCmdStart, state.run == Run::Ready ? kImgStart : kImgRestart,
                  state.run == Run::Ready ? IDS_FP_START : IDS_FP_RESTART);
        SetButton(headerBar_, kCmdPause, state.run == Run::Paused ? kImgStart : kImgPause,
                  state.run == Run::Paused ? IDS_FP_RESUME : IDS_FP_PAUSE);
    }
    // Steuerelemente nur bei einer Aenderung anfassen - jede Nachricht laesst
    // die Toolbar neu zeichnen, und Update() laeuft im Takt.
    const bool pauseEnabled = state.run == Run::Running || (state.run == Run::Paused && state.resumeEnabled);
    const bool previousPauseEnabled =
        previous.run == Run::Running || (previous.run == Run::Paused && previous.resumeEnabled);
    if (first || previous.run != state.run) {
        SendMessageW(headerBar_, TB_CHECKBUTTON, kCmdPause, MAKELPARAM(state.run == Run::Paused, 0));
    }
    if (first || pauseEnabled != previousPauseEnabled) {
        SendMessageW(headerBar_, TB_ENABLEBUTTON, kCmdPause, MAKELPARAM(pauseEnabled, 0));
    }
    if (first || previous.highlightRestart != state.highlightRestart) {
        SendMessageW(headerBar_, TB_MARKBUTTON, kCmdStart, MAKELPARAM(state.highlightRestart, 0));
    }
    if (first || previous.stopEnabled != state.stopEnabled) {
        SendMessageW(headerBar_, TB_ENABLEBUTTON, kCmdStop, MAKELPARAM(state.stopEnabled, 0));
    }
    if (first || previous.addEnabled != state.addEnabled) {
        SendMessageW(favoritesBar_, TB_ENABLEBUTTON, kCmdAdd, MAKELPARAM(state.addEnabled, 0));
    }
    if (first || previous.expanded != state.expanded) {
        TBBUTTONINFOW info{};
        info.cbSize = sizeof(info);
        info.dwMask = TBIF_IMAGE;
        info.iImage = state.expanded ? kImgCollapse : kImgExpand;
        SendMessageW(collapseBar_, TB_SETBUTTONINFOW, kCmdCollapse, reinterpret_cast<LPARAM>(&info));
    }
    updating_ = false;
    if (kLabels != Labels::Icon && (first || previous.run != state.run)) {
        Layout();  // Beschriftungen aendern die Breite.
    }
    // Nur die gezeichneten Teile neu, und nur wenn sie sich geaendert haben.
    if (first || previous.symbol != state.symbol || previous.symbolPaused != state.symbolPaused ||
        previous.litBars != state.litBars) {
        InvalidateRect(hwnd_, &indicatorFrame_, FALSE);
    }
    if (first || previous.status != state.status || previous.statusError != state.statusError) {
        InvalidateRect(hwnd_, &statusRect_, FALSE);
    }
}

FilterEntry FilterPanel::Entry() const {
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
    entry.invert = checked(kCmdInvert);
    return entry;
}

void FilterPanel::SetEntry(const FilterEntry& entry) {
    updating_ = true;
    SetWindowTextW(edit_, entry.text.c_str());
    SendMessageW(modeBar_, TB_CHECKBUTTON, kCmdRegex, MAKELPARAM(entry.mode == SearchMode::Regex, 0));
    SendMessageW(modeBar_, TB_CHECKBUTTON, kCmdText, MAKELPARAM(entry.mode == SearchMode::PlainText, 0));
    SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdIgnoreCase, MAKELPARAM(entry.caseInsensitive, 0));
    SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdWholeWord, MAKELPARAM(entry.wholeWord, 0));
    SendMessageW(optionsBar_, TB_CHECKBUTTON, kCmdInvert, MAKELPARAM(entry.invert, 0));
    wholeWordKept_ = false;
    UpdateOptionStates();
    updating_ = false;
}

bool FilterPanel::IsTailChecked() const {
    return tailChecked_;
}

FilterPanel::Follow FilterPanel::FollowMode() const {
    return follow_;
}

void FilterPanel::CycleFollow() {
    // Automatik -> immer -> nie -> Automatik (Klick und Shift+F7).
    follow_ = follow_ == Follow::Auto ? Follow::Always : follow_ == Follow::Always ? Follow::Never : Follow::Auto;
    SyncTailButtons();
}

void FilterPanel::SetTailChecked(bool checked) {
    tailChecked_ = checked;
    SyncTailButtons();
}

void FilterPanel::SyncTailButtons() {
    updating_ = true;
    SendMessageW(tailBar_, TB_CHECKBUTTON, kCmdTail, MAKELPARAM(tailChecked_, 0));
    SendMessageW(tailBar_, TB_CHANGEBITMAP, kCmdTail, MAKELPARAM(tailChecked_ ? kImgTailOn : kImgTailOff, 0));
    // "Immer" erscheint gedrueckt, "nie" mit Querstrich, die Automatik mit "A".
    SendMessageW(tailBar_, TB_CHECKBUTTON, kCmdFollow, MAKELPARAM(follow_ == Follow::Always, 0));
    const int image = follow_ == Follow::Always  ? kImgFollowAlways
                      : follow_ == Follow::Never ? kImgFollowNever
                                                 : kImgFollowAuto;
    SendMessageW(tailBar_, TB_CHANGEBITMAP, kCmdFollow, MAKELPARAM(image, 0));
    updating_ = false;
}

void FilterPanel::UpdateOptionStates() {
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
}

void FilterPanel::ToggleOption(Option option) {
    switch (option) {
        case Option::Regex:
        case Option::Text:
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

void FilterPanel::FocusInput() {
    SetFocus(edit_);
    SendMessageW(edit_, EM_SETSEL, 0, -1);
}

void FilterPanel::FlashInput() {
    flashCount_ = 6;  // 3x an und aus.
    SetTimer(hwnd_, kFlashTimerId, kFlashTimerMs, nullptr);
    InvalidateRect(edit_, nullptr, TRUE);
}

void FilterPanel::Fire(Command command) {
    if (!updating_ && callback_) {
        callback_(command);
    }
}

std::wstring FilterPanel::TooltipFor(int command) const {
    switch (command) {
        case kCmdStart:
            return LoadStr(state_.run == Run::Ready         ? IDS_FP_START_TIP
                           : state_.highlightRestart       ? IDS_FP_RESTART_CHANGED_TIP
                                                            : IDS_FP_RESTART_TIP);
        case kCmdPause: return LoadStr(state_.run == Run::Paused ? IDS_FP_RESUME_TIP : IDS_FP_PAUSE_TIP);
        case kCmdStop: return LoadStr(IDS_FP_STOP_TIP);
        case kCmdClear: return LoadStr(IDS_FP_CLEAR_TIP);
        case kCmdCollapse: return LoadStr(state_.expanded ? IDS_FP_COLLAPSE_TIP : IDS_FP_EXPAND_TIP);
        case kCmdFavorites: return LoadStr(IDS_FP_FAVORITES_TIP);
        case kCmdAdd: return LoadStr(IDS_FP_ADD_TIP);
        case kCmdEditGroup: return LoadStr(IDS_FP_EDIT_GROUP_TIP);
        case kCmdDropDown: return LoadStr(IDS_FP_DROPDOWN_TIP);
        case kCmdRegex: return LoadStr(IDS_FP_REGEX_TIP);
        case kCmdText: return LoadStr(IDS_FP_TEXT_TIP);
        case kCmdIgnoreCase: return LoadStr(IDS_FP_IGNORE_CASE_TIP);
        case kCmdWholeWord: return LoadStr(IDS_FP_WHOLE_WORD_TIP);
        case kCmdInvert: return LoadStr(IDS_FP_INVERT_TIP);
        case kCmdTail: return LoadStr(IDS_FP_TAIL_TIP);
        case kCmdFollow:
            return LoadStr(follow_ == Follow::Always  ? IDS_FP_FOLLOW_TIP_ALWAYS
                           : follow_ == Follow::Never ? IDS_FP_FOLLOW_TIP_NEVER
                                                      : IDS_FP_FOLLOW_TIP_AUTO);
        default: return {};
    }
}

void FilterPanel::OnCommand(int id, int code) {
    if (updating_) {
        return;
    }
    switch (id) {
        case kCmdStart: Fire(Command::Start); return;
        case kCmdPause: Fire(Command::PauseResume); return;
        case kCmdStop: Fire(Command::Stop); return;
        case kCmdClear: Fire(Command::Clear); return;
        case kCmdCollapse: Fire(Command::Collapse); return;
        case kCmdFavorites: Fire(Command::Favorites); return;
        case kCmdAdd: Fire(Command::AddFavorite); return;
        case kCmdEditGroup: Fire(Command::EditGroup); return;
        case kCmdDropDown:
            ToggleList();
            return;
        case kCmdRegex:
        case kCmdText:
        case kCmdIgnoreCase:
        case kCmdWholeWord:
        case kCmdInvert:
            UpdateOptionStates();
            OnOptionsChanged();
            return;
        case kCmdTail:
            // BTNS_CHECK hat bereits umgeschaltet.
            tailChecked_ = SendMessageW(tailBar_, TB_ISBUTTONCHECKED, kCmdTail, 0) != 0;
            SyncTailButtons();
            Fire(Command::TailToggled);
            return;
        case kCmdFollow:
            CycleFollow();
            Fire(Command::FollowChanged);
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

void FilterPanel::Paint(HDC dc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    // Doppelt gepuffert (WM_PAINT): der Hintergrund kommt von hier,
    // WM_ERASEBKGND loescht nichts - sonst flackert die Kopfzeile bei jeder
    // Aktualisierung.
    FillSolid(dc, client, GetSysColor(COLOR_BTNFACE));
    // Trennlinie oben und zwischen Kopf- und Eingabezeile.
    FillSolid(dc, RECT{0, 0, client.right, 1}, GetSysColor(COLOR_3DSHADOW));
    if (withInput_) {
        FillSolid(dc, RECT{0, headerHeight_ - 1, client.right, headerHeight_}, GetSysColor(COLOR_3DLIGHT));
    }
    // Rahmen um Statussymbol und Aktivitaetsanzeige.
    {
        HPEN pen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DSHADOW));
        HBRUSH brush = CreateSolidBrush(GetSysColor(COLOR_WINDOW));
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        RoundRect(dc, indicatorFrame_.left, indicatorFrame_.top, indicatorFrame_.right, indicatorFrame_.bottom,
                  kIndicatorFrameRadius, kIndicatorFrameRadius);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(brush);
        DeleteObject(pen);
    }
    // Statussymbol: grauer Kreis ohne Filteroperation, pausiert grau.
    if (state_.symbol == TabIndicators::Filter::None) {
        DrawIdleCircle(dc, symbolRect_);
    } else {
        DrawFilterSymbol(dc, symbolRect_, state_.symbol, false,
                         state_.symbolPaused ? std::optional<COLORREF>(kIndicatorIdleColor) : std::nullopt);
    }
    DrawActivityMeter(dc, meterRect_, state_.litBars);
    // Statuslabel, Fehler in roter Schrift ([12]).
    if (!state_.status.empty()) {
        HGDIOBJ old = SelectObject(dc, uiFont_);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, state_.statusError ? kErrorColor : GetSysColor(COLOR_BTNTEXT));
        RECT text = statusRect_;
        DrawTextW(dc, state_.status.c_str(), static_cast<int>(state_.status.size()), &text,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, old);
    }
}

LRESULT CALLBACK FilterPanel::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<FilterPanel*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<FilterPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT FilterPanel::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            RECT client{};
            GetClientRect(hwnd_, &client);
            const int width = std::max(1, static_cast<int>(client.right));
            const int height = std::max(1, static_cast<int>(client.bottom));
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
            HGDIOBJ old = SelectObject(memory, bitmap);
            Paint(memory);
            BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
                   ps.rcPaint.bottom - ps.rcPaint.top, memory, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            SelectObject(memory, old);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;  // Paint() zeichnet den Hintergrund selbst.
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
                const UINT_PTR id = info->hdr.idFrom;
                if (id == kToolSymbol) {
                    text = LoadStr(IDS_FP_STATE_TIP);
                } else if (id == kToolMeter) {
                    text = LoadStr(IDS_FP_ACTIVITY_TIP);
                } else if (id == kToolStatus) {
                    // [12]: Tooltip mit dem aktuellen Text.
                    text = state_.status.empty() ? LoadStr(IDS_FP_STATUS_TIP_EMPTY) : state_.status;
                } else if (reinterpret_cast<HWND>(id) == edit_) {
                    text = LoadStr(IDS_FP_INPUT_TIP);
                }
                info->lpszText = text.data();
                return 0;
            }
            return 0;
        }
        case WM_CONTEXTMENU: {
            // [12]: Kontextmenue des Statusfelds - Inhalt in die Zwischenablage.
            POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            POINT client = point;
            ScreenToClient(hwnd_, &client);
            if (reinterpret_cast<HWND>(wParam) == hwnd_ && PtInRect(&statusRect_, client)) {
                HMENU menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING | (state_.status.empty() ? MF_GRAYED : 0), 1,
                            LoadStr(IDS_FP_COPY).c_str());
                const int command = static_cast<int>(
                    TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, hwnd_, nullptr));
                DestroyMenu(menu);
                if (command == 1) {
                    CopyTextToClipboard(hwnd_, state_.status);
                }
                return 0;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        }
        case WM_CTLCOLOREDIT:
            if (reinterpret_cast<HWND>(lParam) == edit_ && flashCount_ > 0 && flashCount_ % 2 == 0) {
                static HBRUSH flashBrush = CreateSolidBrush(kFlashColor);
                SetBkColor(reinterpret_cast<HDC>(wParam), kFlashColor);
                return reinterpret_cast<LRESULT>(flashBrush);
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

EditState FilterPanel::CaptureState() const {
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

void FilterPanel::RestoreState(const EditState& state) {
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
    Fire(Command::InputChanged);
}

FilterGroup FilterPanel::CurrentGroup() const {
    if (selectedGroup_) {
        return *selectedGroup_;
    }
    FilterGroup group;
    group.entries.push_back(Entry());
    return group;
}

void FilterPanel::OnRunStarted() {
    currentState_ = CaptureState();
    undo_.Begin(currentState_);
    lastChangeWasTyping_ = false;
    RefreshList();
}

void FilterPanel::SelectGroup(const FilterGroup& group, bool favorite) {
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
    Fire(Command::InputChanged);
}

void FilterPanel::LeaveReadOnly() {
    // ESC: der Text gilt jetzt als Suchtext/-ausdruck, nicht mehr als
    // Auswahl der Gruppe ([12]).
    selectedGroup_.reset();
    selectedFavorite_ = false;
    SendMessageW(edit_, EM_SETREADONLY, FALSE, 0);
    EnableOptions(true);
    UpdateStar();
    currentState_ = CaptureState();
    Fire(Command::InputChanged);
}

void FilterPanel::EnableOptions(bool enabled) {
    for (int command : {kCmdRegex, kCmdText, kCmdIgnoreCase, kCmdInvert}) {
        SendMessageW(OptionBar(command), TB_ENABLEBUTTON, command, MAKELPARAM(enabled, 0));
    }
    if (enabled) {
        UpdateOptionStates();
    } else {
        SendMessageW(OptionBar(kCmdWholeWord), TB_ENABLEBUTTON, kCmdWholeWord, MAKELPARAM(FALSE, 0));
    }
}

void FilterPanel::OnEditChanged() {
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
    if (selectedGroup_) {
        selectedGroup_.reset();
        selectedFavorite_ = false;
        UpdateStar();
    }
    completion_.reset();
    const std::wstring text = Entry().text;
    if (dropDown_ && dropDown_->IsVisible() && listFiltering_) {
        // Liste mit leerer Eingabe geoeffnet: Eingaben filtern sie; nach ESC
        // erst mit der naechsten Eingabe wieder ([12]).
        listFilterSuspended_ = false;
        dropDown_->SetFilter(text);
    }
    currentState_ = CaptureState();
    Fire(Command::InputChanged);
}

void FilterPanel::OnOptionsChanged() {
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
    Fire(Command::InputChanged);
}

void FilterPanel::AutoComplete() {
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
}

void FilterPanel::ToggleList() {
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

void FilterPanel::RefreshList() {
    if (dropDown_ && dropDown_->IsVisible()) {
        dropDown_->Rebuild();
    }
}

void FilterPanel::CloseList() {
    if (dropDown_) {
        dropDown_->Hide();
    }
    listFiltering_ = false;
}

void FilterPanel::UpdateStar() {
    // Gelber Stern links in der Eingabezeile fuer einen gewaehlten Favoriten.
    const int margin = selectedFavorite_ ? iconSize_ + 4 : 1;
    SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN, MAKELPARAM(margin, 0));
    RECT client{};
    GetClientRect(edit_, &client);
    SetWindowPos(star_, nullptr, 1, std::max(0, static_cast<int>(client.bottom) - iconSize_) / 2, iconSize_, iconSize_,
                 SWP_NOZORDER | SWP_NOACTIVATE | (selectedFavorite_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    InvalidateRect(edit_, nullptr, TRUE);
}

void FilterPanel::OnEscape() {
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
    if (escCount_ > 0 && now - firstEscMs_ <= kTripleEscapeMs) {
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

bool FilterPanel::OnEditKeyDown(WPARAM key) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (key != VK_ESCAPE) {
        escCount_ = 0;
    }
    switch (key) {
        case VK_RETURN:
            // In der offenen Liste uebernimmt ENTER den markierten Eintrag;
            // sonst startet es die Filterung ([12]) - eine angezeigte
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
            Fire(Command::Start);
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

void FilterPanel::ShowEditContextMenu(POINT screen) {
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

LRESULT CALLBACK FilterPanel::EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                               DWORD_PTR refData) {
    auto* self = reinterpret_cast<FilterPanel*>(refData);
    switch (msg) {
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
            if (reinterpret_cast<HWND>(lParam) == self->star_) {
                // Der Stern auf dem Hintergrund des Eingabefelds.
                SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_WINDOW));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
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
