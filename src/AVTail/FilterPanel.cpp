#include "FilterPanel.h"

#include "GlyphDrawing.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

#include "AppSettings.h"
#include "IndicatorDrawing.h"
#include "ShellActions.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFilterPanel";

// Beschriftung der Buttons ([12] Phase 9): Konfigurationsoptionen ([14])
// je Button der Kopfzeile (Standard Symbol + Text, Word Wrap nur Symbol) und
// gemeinsam fuer die Eingabezeile (Favorites, Add; Standard nur Symbol).
FilterPanel::Labels ToLabels(ButtonLabel label) {
    switch (label) {
        case ButtonLabel::Icon: return FilterPanel::Labels::Icon;
        case ButtonLabel::Text: return FilterPanel::Labels::Text;
        case ButtonLabel::IconAndText: break;
    }
    return FilterPanel::Labels::Both;
}

TBBUTTON MakeButton(FilterPanel::Labels labels, int image, int command, BYTE style, const std::wstring& text,
                    bool alwaysIcon = false) {
    TBBUTTON b{};
    const bool icon = alwaysIcon || labels != FilterPanel::Labels::Text;
    const bool showText = !alwaysIcon && labels != FilterPanel::Labels::Icon;
    b.iBitmap = icon ? image : I_IMAGENONE;
    b.idCommand = command;
    b.fsState = TBSTATE_ENABLED;
    b.fsStyle = static_cast<BYTE>(style | BTNS_AUTOSIZE | (showText ? BTNS_SHOWTEXT : 0));
    b.iString = reinterpret_cast<INT_PTR>(text.c_str());
    return b;
}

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
    kCmdTail,
    kCmdFollow,
    kCmdWordWrap,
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
    kImgCollapse,  // Dreieck nach unten: ausgeklappt, Klick klappt ein.
    kImgExpand,    // Dreieck nach oben: eingeklappt, Klick klappt aus.
    kImgTailOn,    // "Filter Tail": gruenes Dreieck nach unten (wie die Statusanzeige).
    kImgTailOff,   // ... grau.
    kImgFollowAlways,  // "Follow Filter Tail": Pfeil auf Strich, blau.
    kImgFollowAuto,    // ... blau mit kleinem "A".
    kImgFollowNever,   // ... grau mit rotem Querstrich.
    kImgWordWrap,      // wie in der Symbolleiste.
};

constexpr COLORREF kErrorColor = RGB(200, 0, 0);
constexpr UINT_PTR kToolSymbol = 1;
constexpr UINT_PTR kToolMeter = 2;
constexpr UINT_PTR kToolStatus = 3;
constexpr UINT_PTR kToolSpool = 4;  // [18].
constexpr COLORREF kSpoolColor = RGB(200, 0, 0);           // laufender Spool: rot.
constexpr COLORREF kSpoolStoppedColor = RGB(128, 64, 64);  // von selbst gestoppt.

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
    if (images_) {
        ImageList_Destroy(images_);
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
              LoadStr(IDS_FP_FOLLOW), LoadStr(IDS_FP_WORD_WRAP)};
    headerLabels_ = CurrentSettings().filterHeaderLabels;
    inputLabels_ = ToLabels(CurrentSettings().filterInputLabels);
    // [14]: Startzustand von "Follow Filter Tail" (Konfigurationsoption).
    follow_ = static_cast<Follow>(std::clamp(CurrentSettings().followFilterTail, 0, 2));
    CreateButtonBars();
    // Die Dreiecke sind reine Symbole ([12]: nie mit Text).
    collapseBar_ = CreateToolbar({MakeButton(Labels::Icon, kImgExpand, kCmdCollapse, 0, texts_[4], true)});
    // Eingabezeile mit Stift, Liste und Optionen (gemeinsam mit dem
    // Highlighting-Dialog, Phase 10).
    input_ = std::make_unique<SearchInput>();
    SearchInput::Config inputConfig;
    inputConfig.groupEditButton = true;
    inputConfig.inputTipId = IDS_FP_INPUT_TIP;
    inputConfig.listTipId = IDS_FP_DROPDOWN_TIP;
    if (!input_->Create(hwnd_, instance_, uiFont_, inputFont_, inputConfig)) {
        return false;
    }
    input_->SetEventCallback([this](SearchInput::Event event) {
        switch (event) {
            case SearchInput::Event::Changed: Fire(Command::InputChanged); break;
            case SearchInput::Event::Submit: Fire(Command::Start); break;
            case SearchInput::Event::EditGroup: Fire(Command::EditGroup); break;
        }
    });
    // Tooltips fuer die gezeichneten Teile der Kopfzeile.
    tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance_,
                               nullptr);
    SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, GetSystemMetrics(SM_CXSCREEN) / 2);
    for (UINT_PTR id : {kToolSymbol, kToolMeter, kToolStatus, kToolSpool}) {
        TOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.uFlags = TTF_SUBCLASS;
        tool.hwnd = hwnd_;
        tool.uId = id;
        tool.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    }
    // Hoehen: die der Buttons plus etwas Rand.
    headerHeight_ = HeaderRowHeight();
    inputHeight_ = input_->RowHeight();

    Update(HeaderState{});
    return true;
}

FilterPanel::Labels FilterPanel::LabelOf(int command) const {
    switch (command) {
        case kCmdStart: return ToLabels(headerLabels_.start);
        case kCmdPause: return ToLabels(headerLabels_.pause);
        case kCmdStop: return ToLabels(headerLabels_.stop);
        case kCmdClear: return ToLabels(headerLabels_.clear);
        case kCmdTail: return ToLabels(headerLabels_.tail);
        case kCmdFollow: return ToLabels(headerLabels_.follow);
        case kCmdWordWrap: return ToLabels(headerLabels_.wordWrap);
        default: return Labels::Icon;
    }
}

// Die Leisten koennen je nach Beschriftung verschieden hoch sein.
int FilterPanel::HeaderRowHeight() const {
    int height = 0;
    for (HWND bar : {headerBar_, tailBar_, wrapBar_}) {
        const DWORD size = static_cast<DWORD>(SendMessageW(bar, TB_GETBUTTONSIZE, 0, 0));
        height = std::max(height, static_cast<int>(HIWORD(size)));
    }
    return height + 6;
}

// Kopfzeile (Start ... Clear, Filter Tail, Follow, Word Wrap) und die Buttons
// der Eingabezeile - nach headerLabels_/inputLabels_.
void FilterPanel::CreateButtonBars() {
    TBBUTTON separator{};
    separator.fsStyle = BTNS_SEP;
    headerBar_ = CreateToolbar({MakeButton(LabelOf(kCmdStart), kImgStart, kCmdStart, 0, texts_[0]),
                                MakeButton(LabelOf(kCmdPause), kImgPause, kCmdPause, BTNS_CHECK, texts_[1]),
                                MakeButton(LabelOf(kCmdStop), kImgStop, kCmdStop, 0, texts_[2]), separator,
                                MakeButton(LabelOf(kCmdClear), kImgClear, kCmdClear, 0, texts_[3])});
    // "Filter Tail" und "Follow Filter Tail" als Buttons wie die uebrigen
    // (einheitliche Formensprache, Rueckmeldung zur Pruefung). Das Symbol
    // zeigt den Zustand (SyncTailButtons()).
    // Start/Neu starten und Pause/Fortsetzen behalten ihre Breite (die des
    // laengeren Texts) - sonst springt die Kopfzeile je nach Zustand.
    fixedWidths_.clear();
    FixButtonWidth(headerBar_, kCmdStart, {{kImgStart, IDS_FP_START}, {kImgRestart, IDS_FP_RESTART}});
    FixButtonWidth(headerBar_, kCmdPause, {{kImgPause, IDS_FP_PAUSE}, {kImgStart, IDS_FP_RESUME}});
    tailBar_ = CreateToolbar({MakeButton(LabelOf(kCmdTail), kImgTailOff, kCmdTail, BTNS_CHECK, texts_[14]),
                              MakeButton(LabelOf(kCmdFollow), kImgFollowAuto, kCmdFollow, 0, texts_[15])});
    wrapBar_ = CreateToolbar(
        {separator, MakeButton(LabelOf(kCmdWordWrap), kImgWordWrap, kCmdWordWrap, BTNS_CHECK, texts_[16])});
    SyncTailButtons();
    favoritesBar_ = CreateToolbar({MakeButton(inputLabels_, kImgFavorites, kCmdFavorites, 0, texts_[5]),
                                   MakeButton(inputLabels_, kImgAdd, kCmdAdd, 0, texts_[6])});
}

// [14]: geaenderte Beschriftung - die Buttonleisten neu aufbauen, mit dem
// bisherigen Zustand.
void FilterPanel::RefreshSettings() {
    const AppSettings::FilterHeaderLabels& headerLabels = CurrentSettings().filterHeaderLabels;
    const Labels inputLabels = ToLabels(CurrentSettings().filterInputLabels);
    if (!hwnd_ || (headerLabels == headerLabels_ && inputLabels == inputLabels_)) {
        return;
    }
    headerLabels_ = headerLabels;
    inputLabels_ = inputLabels;
    for (HWND* bar : {&headerBar_, &tailBar_, &wrapBar_, &favoritesBar_}) {
        DestroyWindow(*bar);
        *bar = nullptr;
    }
    CreateButtonBars();
    headerHeight_ = HeaderRowHeight();
    initialized_ = false;
    Update(state_);
    layoutDone_ = false;
    if (width_ > 0) {
        Layout();
    }
}

void FilterPanel::CreateImages() {
    // Symbolgroesse nach System-DPI wie in der Symbolleiste (16/20/24/32).
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    iconSize_ = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
    images_ = BuildImageList();
}

HIMAGELIST FilterPanel::BuildImageList() const {
    const COLORREF glyph = RGB(30, 30, 30);
    HIMAGELIST images = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 16, 0);
    auto addIcon = [this, images](int id) {
        HICON icon = static_cast<HICON>(
            LoadImageW(instance_, MAKEINTRESOURCEW(id), IMAGE_ICON, iconSize_, iconSize_, LR_DEFAULTCOLOR));
        ImageList_AddIcon(images, icon);
        DestroyIcon(icon);
    };
    for (int id : {IDI_TB_FILTER_START, IDI_TB_FILTER_PAUSE, IDI_TB_FILTER_STOP, IDI_TB_FILTER_RESTART,
                   IDI_TB_FILTER_CLEAR, IDI_TB_FAVORITES, IDI_TB_FAVORITE_ADD}) {
        addIcon(id);
    }
    auto add = [images](HBITMAP bitmap) {
        ImageList_Add(images, bitmap, nullptr);
        DeleteObject(bitmap);
    };
    // Die Dreiecke sind schwarz.
    const COLORREF triangle = RGB(0, 0, 0);
    add(RenderGlyph(iconSize_, triangle, [](HDC dc, int size) { DrawGlyphTriangle(dc, size, false, size / 5); }));
    add(RenderGlyph(iconSize_, triangle, [](HDC dc, int size) { DrawGlyphTriangle(dc, size, true, size / 5); }));
    // Filter Tail / Follow Filter Tail.
    const COLORREF tailColor = RGB(0, 170, 0);  // wie das Symbol in der Statusanzeige.
    const COLORREF followColor = kFollowGlyphColor;
    const COLORREF offColor = RGB(150, 150, 150);
    const COLORREF slashColor = RGB(210, 30, 30);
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
    addIcon(IDI_TB_WORD_WRAP);
    return images;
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
    x += tailSize.cx;
    // "Word Wrap" schliesst sich an (die Leiste beginnt mit dem Trenner).
    const IntSize wrapSize = ToolbarSize(wrapBar_);
    SetWindowPos(wrapBar_, nullptr, x, (headerHeight_ - wrapSize.cy) / 2, wrapSize.cx, wrapSize.cy,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    x += wrapSize.cx + 10;
    const IntSize collapseSize = ToolbarSize(collapseBar_);
    const int collapseX = std::max(x, width - collapseSize.cx - 4);
    SetWindowPos(collapseBar_, nullptr, collapseX, (headerHeight_ - collapseSize.cy) / 2, collapseSize.cx,
                 collapseSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    // [18] Spool-Anzeige rechts vor dem Ein-/Ausklappen: Punkt und Text, so
    // breit wie noetig (hoechstens die Haelfte des Platzes).
    int statusRight = std::max(x, collapseX - 8);
    spoolRect_ = RECT{};
    if (!state_.spoolText.empty()) {
        const int dot = std::max(6, fontHeight / 2);
        const int wanted = dot + 6 + TextWidth(hwnd_, uiFont_, state_.spoolText) + 8;
        const int width = std::min(wanted, std::max(0, (statusRight - x) / 2));
        spoolRect_ = RECT{statusRight - width, 0, statusRight, headerHeight_};
        statusRight = std::max(x, static_cast<int>(spoolRect_.left) - 8);
    }
    // Das Statuslabel fuellt den Rest ("Spring").
    statusRect_ = RECT{x, 0, statusRight, headerHeight_};

    // --- Eingabezeile: Favorites/Add, Eingabezeile (fuellt den Rest) mit
    // Stift und Liste, rechts die Optionen.
    const int rowTop = headerHeight_;
    const IntSize favoritesSize = ToolbarSize(favoritesBar_);
    int left = 4;
    SetWindowPos(favoritesBar_, nullptr, left, rowTop + (inputHeight_ - favoritesSize.cy) / 2, favoritesSize.cx,
                 favoritesSize.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    left += favoritesSize.cx + 4;
    input_->SetBounds(left, rowTop, std::max(20, width - 4 - left), /*optionsAbove=*/false);
    for (HWND control : {favoritesBar_, input_->Handle()}) {
        ShowWindow(control, withInput_ ? SW_SHOWNA : SW_HIDE);
    }

    TOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    for (const auto& [id, rect] : {std::pair<UINT_PTR, RECT>{kToolSymbol, symbolRect_}, {kToolMeter, meterRect_},
                                    {kToolStatus, statusRect_}, {kToolSpool, spoolRect_}}) {
        tool.uId = id;
        tool.rect = rect;
        SendMessageW(tooltip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tool));
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void FilterPanel::FixButtonWidth(HWND toolbar, int command, std::initializer_list<std::pair<int, UINT>> looks) {
    if (LabelOf(command) == Labels::Icon) {
        return;  // nur Symbole: immer gleich breit.
    }
    // Breite des Buttons mit der ersten Fassung plus der Unterschied zur
    // laengsten Beschriftung (TB_GETRECT liefert nach einer Textaenderung
    // noch die alte Breite).
    SetButton(toolbar, command, looks.begin()->first, looks.begin()->second);
    RECT rect{};
    SendMessageW(toolbar, TB_GETRECT, command, reinterpret_cast<LPARAM>(&rect));
    const int firstText = TextWidth(hwnd_, uiFont_, LoadStr(looks.begin()->second));
    int widestText = 0;
    for (const auto& look : looks) {
        widestText = std::max(widestText, TextWidth(hwnd_, uiFont_, LoadStr(look.second)));
    }
    const int width = static_cast<int>(rect.right - rect.left) + widestText - firstText;
    fixedWidths_[command] = width;
    SetButton(toolbar, command, looks.begin()->first, looks.begin()->second);
}

void FilterPanel::SetButton(HWND toolbar, int command, int image, UINT textId) {
    TBBUTTONINFOW info{};
    info.cbSize = sizeof(info);
    info.dwMask = TBIF_TEXT | (LabelOf(command) != Labels::Text ? TBIF_IMAGE : 0);
    info.iImage = image;
    std::wstring text = LoadStr(textId);
    info.pszText = text.data();
    SendMessageW(toolbar, TB_SETBUTTONINFOW, command, reinterpret_cast<LPARAM>(&info));
    const auto fixed = fixedWidths_.find(command);
    if (fixed != fixedWidths_.end()) {
        // Eigener Aufruf: zusammen mit dem Text uebernimmt die Toolbar cx
        // nicht, sie bemisst den Button nach dem neuen Text.
        TBBUTTONINFOW size{};
        size.cbSize = sizeof(size);
        size.dwMask = TBIF_STYLE;
        SendMessageW(toolbar, TB_GETBUTTONINFOW, command, reinterpret_cast<LPARAM>(&size));
        size.dwMask = TBIF_SIZE;
        // Ohne AUTOSIZE haelt die Toolbar auch bei "nur Text" Platz fuer ein
        // Symbol frei und kuerzt den Text ("Pau...") - dort bleibt es gesetzt.
        if (LabelOf(command) != Labels::Text) {
            size.dwMask |= TBIF_STYLE;
            size.fsStyle = static_cast<BYTE>(size.fsStyle & ~BTNS_AUTOSIZE);
        }
        size.cx = static_cast<WORD>(fixed->second);
        SendMessageW(toolbar, TB_SETBUTTONINFOW, command, reinterpret_cast<LPARAM>(&size));
    }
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
    if (first || previous.wordWrap != state.wordWrap) {
        SendMessageW(wrapBar_, TB_CHECKBUTTON, kCmdWordWrap, MAKELPARAM(state.wordWrap, 0));
    }
    if (first || previous.expanded != state.expanded) {
        TBBUTTONINFOW info{};
        info.cbSize = sizeof(info);
        info.dwMask = TBIF_IMAGE;
        info.iImage = state.expanded ? kImgCollapse : kImgExpand;
        SendMessageW(collapseBar_, TB_SETBUTTONINFOW, kCmdCollapse, reinterpret_cast<LPARAM>(&info));
    }
    updating_ = false;
    if (first || previous.run != state.run) {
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
    if (previous.spoolText != state.spoolText || previous.spoolStopped != state.spoolStopped) {
        Layout();  // die Breite folgt dem Text; zeichnet alles neu.
    }
}

FilterEntry FilterPanel::Entry() const { return input_->Entry(); }

void FilterPanel::SetEntry(const FilterEntry& entry) { input_->SetEntry(entry); }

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
    // "Nur Text" bekommt kein Symbol - dort zeigt nur der gedrueckte Button
    // den Zustand (und der Tooltip).
    if (LabelOf(kCmdTail) != Labels::Text) {
        SendMessageW(tailBar_, TB_CHANGEBITMAP, kCmdTail, MAKELPARAM(tailChecked_ ? kImgTailOn : kImgTailOff, 0));
    }
    // "Immer" erscheint gedrueckt, "nie" mit Querstrich, die Automatik mit "A".
    SendMessageW(tailBar_, TB_CHECKBUTTON, kCmdFollow, MAKELPARAM(follow_ == Follow::Always, 0));
    const int image = follow_ == Follow::Always  ? kImgFollowAlways
                      : follow_ == Follow::Never ? kImgFollowNever
                                                 : kImgFollowAuto;
    if (LabelOf(kCmdFollow) != Labels::Text) {
        SendMessageW(tailBar_, TB_CHANGEBITMAP, kCmdFollow, MAKELPARAM(image, 0));
    }
    updating_ = false;
}

void FilterPanel::ToggleOption(Option option) {
    switch (option) {
        case Option::Regex: input_->ToggleOption(SearchInput::Option::Regex); break;
        case Option::Text: input_->ToggleOption(SearchInput::Option::Text); break;
        case Option::IgnoreCase: input_->ToggleOption(SearchInput::Option::IgnoreCase); break;
        case Option::WholeWord: input_->ToggleOption(SearchInput::Option::WholeWord); break;
        case Option::Invert: input_->ToggleOption(SearchInput::Option::Invert); break;
    }
}

void FilterPanel::FocusInput() { input_->Focus(); }

void FilterPanel::FlashInput() { input_->Flash(); }

HWND FilterPanel::InputHandle() const { return input_->EditHandle(); }

void FilterPanel::ToggleList() { input_->ToggleList(); }

void FilterPanel::RefreshList() { input_->RefreshList(); }

void FilterPanel::SetLibrary(FilterLibrary* library) { input_->SetLibrary(library); }

FilterGroup FilterPanel::CurrentGroup() const { return input_->CurrentGroup(); }

void FilterPanel::LoadGroup(const FilterGroup& group) { input_->LoadGroup(group); }

void FilterPanel::ChooseGroup(const FilterGroup& group, bool favorite) { input_->ChooseGroup(group, favorite); }

void FilterPanel::OnRunStarted() { input_->BeginSession(); }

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
        case kCmdTail: return LoadStr(IDS_FP_TAIL_TIP);
        case kCmdWordWrap: return LoadStr(IDS_FP_WORD_WRAP_TIP);
        case kCmdFollow:
            return LoadStr(follow_ == Follow::Always  ? IDS_FP_FOLLOW_TIP_ALWAYS
                           : follow_ == Follow::Never ? IDS_FP_FOLLOW_TIP_NEVER
                                                      : IDS_FP_FOLLOW_TIP_AUTO);
        default: return {};
    }
}

void FilterPanel::OnCommand(int id) {
    if (updating_) {
        return;
    }
    switch (id) {
        case kCmdStart: Fire(Command::Start); return;
        case kCmdPause: Fire(Command::PauseResume); return;
        case kCmdStop: Fire(Command::Stop); return;
        case kCmdClear: Fire(Command::Clear); return;
        case kCmdCollapse: Fire(Command::Collapse); return;
        case kCmdWordWrap: Fire(Command::WordWrapToggled); return;
        case kCmdFavorites: Fire(Command::Favorites); return;
        case kCmdAdd: Fire(Command::AddFavorite); return;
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
    // [18] Spool: roter Punkt und Text; von selbst gestoppt gedaempft, mit
    // hohlem Punkt (Klick quittiert).
    if (!state_.spoolText.empty() && spoolRect_.right > spoolRect_.left) {
        const COLORREF color = state_.spoolStopped ? kSpoolStoppedColor : kSpoolColor;
        const int dot = std::max(6, static_cast<int>(spoolRect_.bottom - spoolRect_.top) / 3);
        const int top = (spoolRect_.top + spoolRect_.bottom - dot) / 2;
        HPEN pen = CreatePen(PS_SOLID, 1, color);
        HBRUSH brush = CreateSolidBrush(state_.spoolStopped ? GetSysColor(COLOR_BTNFACE) : color);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        Ellipse(dc, spoolRect_.left, top, spoolRect_.left + dot, top + dot);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(brush);
        DeleteObject(pen);
        HGDIOBJ old = SelectObject(dc, uiFont_);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, color);
        RECT text = spoolRect_;
        text.left += dot + 6;
        DrawTextW(dc, state_.spoolText.c_str(), static_cast<int>(state_.spoolText.size()), &text,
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
            OnCommand(LOWORD(wParam));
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
                } else if (id == kToolSpool) {
                    text = state_.spoolTip;
                } else if (id == kToolStatus) {
                    // [12]: Tooltip mit dem aktuellen Text.
                    text = state_.status.empty() ? LoadStr(IDS_FP_STATUS_TIP_EMPTY) : state_.status;
                }
                info->lpszText = text.data();
                return 0;
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            // [18]: Klick auf die Spool-Anzeige.
            const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            if (!state_.spoolText.empty() && PtInRect(&spoolRect_, point)) {
                Fire(Command::SpoolClicked);
                return 0;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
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
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
