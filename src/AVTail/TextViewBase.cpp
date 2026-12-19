#include "TextViewBase.h"

#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <cwctype>

#include "AppSettings.h"
#include "TextWrap.h"

namespace avtail {

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailTextView";

// Markierung ohne Fokus ([12] Phase 7; docs/Decisions.md #31/#35): frueher
// COLOR_BTNFACE - auf weissem Grund kaum zu sehen. Jetzt die Markierungs-
// farbe des Systems, zu kInactiveSelectionPercent auf den Hintergrund
// gemischt, mit normaler Textfarbe - deutlich sichtbar und trotzdem klar
// von der Markierung mit Fokus (volle Farbe, weisse Schrift) zu
// unterscheiden. Konfigurationskandidat (docs/ToDo.md).
constexpr int kInactiveSelectionPercent = 45;

COLORREF MixColor(COLORREF color, COLORREF base, int percent) {
    auto channel = [percent](int c, int b) { return (c * percent + b * (100 - percent) + 50) / 100; };
    return RGB(channel(GetRValue(color), GetRValue(base)), channel(GetGValue(color), GetGValue(base)),
               channel(GetBValue(color), GetBValue(base)));
}

// Hinter- und Vordergrund markierter Zeilen bzw. Zeichen.
COLORREF SelectionBackground(bool focused, COLORREF background) {
    return focused ? GetSysColor(COLOR_HIGHLIGHT)
                   : MixColor(GetSysColor(COLOR_HIGHLIGHT), background, kInactiveSelectionPercent);
}
COLORREF SelectionForeground(bool focused, COLORREF text) {
    return focused ? GetSysColor(COLOR_HIGHLIGHTTEXT) : text;
}

// Linke Leiste mit den Zeilenanfangs-Markierungen ([12] GUI, Phase 6;
// docs/Decisions.md #29). Werte aus [12], spaeter konfigurierbar
// (docs/ToDo.md). "Dunkelgrau" bewusst nicht zu dunkel, damit der schwarze
// Rand der Markierung sichtbar bleibt (Rueckfrage 6).
// Breite der Leiste, Abstand zum Text, Markierung und Farben: [14]
// Advanced: Colors & Markers (CurrentSettings()). Fest bleibt nur die
// Trennlinie.
constexpr int kGutterLinePx = 1;

// Ziehen ueber den Fensterrand hinaus (Phase 7): Takt des automatischen
// Rollens. Zeilen je Takt wachsen quadratisch mit dem Abstand zum Rand (in
// Zeilenhoehen d): 1 + d + d*d/4 - knapp ueber dem Rand fein (d=1: 2),
// weiter draussen sehr schnell (d=10: 36, d=40: 441), bis
// kDragMaxRowsPerTick (auf Wunsch des Projektverantwortlichen staerker
// beschleunigt als anfangs linear).
constexpr UINT_PTR kDragTimerId = 1;
constexpr int kDragMaxRowsPerTick = 2000;

// Zweimal ESC hintereinander (ohne andere Taste dazwischen) verwirft die
// Markierung der Ansicht ([12] Phase 7, Ergaenzung) - die zweite Taste
// innerhalb dieser Zeit.

// Font fallback chain from the feature spec: Cascadia Mono if installed,
// else Consolas, else Courier New. Checked in this order because later
// entries are progressively older/more universally present on Windows.
constexpr const wchar_t* kFontFallbackChain[] = {L"Cascadia Mono", L"Consolas", L"Courier New"};

int CALLBACK RecordFontFound(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    *reinterpret_cast<bool*>(lParam) = true;
    return 0;  // Stop enumeration - one match is enough to know the face exists.
}

bool FontFaceExists(HDC dc, const wchar_t* faceName) {
    LOGFONTW query{};
    query.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(query.lfFaceName, faceName, LF_FACESIZE - 1);
    bool found = false;
    EnumFontFamiliesExW(dc, &query, RecordFontFound, reinterpret_cast<LPARAM>(&found), 0);
    return found;
}

int MeasureTextWidth(HDC dc, const std::wstring& text) {
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    return static_cast<int>(size.cx);
}

// Breite von `count` Leerzeichen in der gewaehlten Schrift (inkl. eines
// gesetzten Zeichenabstands) - die Breite eines Tabs ([24], TabWidth).
int SpacesWidth(HDC dc, int count) {
    if (count <= 0) {
        return 0;
    }
    const std::wstring spaces(static_cast<std::size_t>(count), L' ');
    SIZE size{};
    GetTextExtentPoint32W(dc, spaces.c_str(), count, &size);
    return static_cast<int>(size.cx);
}

int TextExtentPx(HDC dc, const wchar_t* text, std::size_t count) {
    SIZE size{};
    GetTextExtentPoint32W(dc, text, static_cast<int>(count), &size);
    return static_cast<int>(size.cx);
}

// Unter- und Durchstreichen der Laufschrift ueber ein Kaestchen hinweg
// ([24]: eine ausgezeichnete Strecke soll nicht unterbrochen wirken).
void DrawFontLinesAcross(HDC dc, int x, int y, int width, COLORREF color) {
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    if (!metrics.tmUnderlined && !metrics.tmStruckOut) {
        return;
    }
    OUTLINETEXTMETRICW outline{};
    outline.otmSize = sizeof(outline);
    const bool hasOutline = GetOutlineTextMetricsW(dc, sizeof(outline), &outline) != 0;
    const int baseline = y + static_cast<int>(metrics.tmAscent);
    HBRUSH brush = CreateSolidBrush(color);
    auto bar = [&](int top, int thickness) {
        const RECT rect{x, top, x + width, top + std::max(1, thickness)};
        FillRect(dc, &rect, brush);
    };
    if (metrics.tmUnderlined) {
        hasOutline ? bar(baseline - outline.otmsUnderscorePosition, static_cast<int>(outline.otmsUnderscoreSize))
                   : bar(baseline + 1, 1);
    }
    if (metrics.tmStruckOut) {
        hasOutline ? bar(baseline - outline.otmsStrikeoutPosition, static_cast<int>(outline.otmsStrikeoutSize))
                   : bar(baseline - static_cast<int>(metrics.tmAscent) / 3, 1);
    }
    DeleteObject(brush);
}


// Ruft fn(start, length, style) fuer jeden Lauf einer Zeile auf - die
// Format-Segmente und die unformatierten Stuecke dazwischen (leerer Stil).
template <typename Fn>
void ForEachRun(const std::wstring& text, const std::vector<StyledSegment>& segments, Fn&& fn) {
    std::size_t pos = 0;
    for (const StyledSegment& segment : segments) {
        if (segment.start > pos) {
            fn(pos, segment.start - pos, HighlightStyle{});
        }
        fn(segment.start, segment.length, segment.style);
        pos = segment.start + segment.length;
    }
    if (pos < text.size()) {
        fn(pos, text.size() - pos, HighlightStyle{});
    }
}

// [22] Legt die Bereiche `matches` (sortiert, ueberschneidungsfrei) mit dem
// Hintergrund `background` ueber die Laeufe der Zeile: Laeufe werden an den
// Bereichsgrenzen geteilt, Schrift und Vordergrund bleiben erhalten.
std::vector<StyledSegment> OverlayBackground(const std::wstring& text, const std::vector<StyledSegment>& segments,
                                             const std::vector<std::pair<std::size_t, std::size_t>>& matches,
                                             COLORREF background) {
    std::vector<StyledSegment> result;
    std::size_t next = 0;  // erster Bereich, der noch nicht vor dem Lauf endet.
    ForEachRun(text, segments, [&](std::size_t start, std::size_t length, const HighlightStyle& style) {
        const std::size_t end = start + length;
        std::size_t pos = start;
        while (next < matches.size() && matches[next].first + matches[next].second <= pos) {
            ++next;
        }
        for (std::size_t m = next; m < matches.size() && matches[m].first < end && pos < end; ++m) {
            const std::size_t from = std::max(matches[m].first, pos);
            const std::size_t to = std::min(matches[m].first + matches[m].second, end);
            if (from > pos) {
                result.push_back({pos, from - pos, style});
            }
            HighlightStyle marked = style;
            marked.background = background;
            result.push_back({from, to - from, marked});
            pos = to;
        }
        if (pos < end) {
            result.push_back({pos, end - pos, style});
        }
    });
    return result;
}

}  // namespace

TextViewBase::TextViewBase() = default;

TextViewBase::~TextViewBase() {
    // WM_DESTROY (which releases font_/the back buffer via OnDestroy())
    // normally fires through the owning window's own teardown. If this
    // object outlives that - e.g. it is destroyed without its parent ever
    // having been destroyed - the window is destroyed here instead. By now
    // the derived part of this object is already gone, so the window is
    // detached from it FIRST (no message DestroyWindow() triggers may reach
    // a virtual method of a half-destroyed object) and OnDestroy() - a
    // plain, non-virtual base method - is called directly afterwards.
    if (hwnd_) {
        HWND hwnd = hwnd_;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        hwnd_ = nullptr;
        DestroyWindow(hwnd);
        OnDestroy();
    }
}

void TextViewBase::RegisterWindowClass(HINSTANCE instance) {
    static bool registered = false;
    if (registered) {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    // CS_DBLCLKS: Doppelklick startet den Edit-Modus (Phase 8).
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = StaticWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    // No class background brush: WM_ERASEBKGND is suppressed and WM_PAINT
    // repaints every pixel itself (see the class comment on backBufferDc_).
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&wc);
    registered = true;
}

HWND TextViewBase::Create(HWND parent, HINSTANCE instance, int id, int x, int y, int width,
                              int height) {
    RegisterWindowClass(instance);
    CreateWindowExW(WS_EX_CLIENTEDGE, kWindowClassName, L"",
                     // WS_CLIPSIBLINGS: [22] die Aktivitaetsanzeige der Suche liegt als
                     // Geschwisterfenster ueber der Ansicht.
                     WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP, x, y, width,
                     height, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance,
                     this);
    // hwnd_ is already set by WM_NCCREATE (StaticWndProc) by the time
    // CreateWindowExW returns.
    return hwnd_;
}

LRESULT CALLBACK TextViewBase::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TextViewBase* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<TextViewBase*>(createStruct->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<TextViewBase*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        return self->WndProc(msg, wParam, lParam);
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

LRESULT TextViewBase::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (LRESULT result = 0; PreviewMessage(msg, wParam, lParam, result)) {
        return result;
    }
    switch (msg) {
        case WM_CREATE:
            OnCreate();
            return 0;
        case WM_DESTROY:
            OnDestroy();
            return 0;
        case WM_SIZE:
            OnSize(LOWORD(lParam), HIWORD(lParam));
            return 0;
        case WM_PAINT:
            OnPaint();
            return 0;
        case WM_ERASEBKGND:
            return 1;  // WM_PAINT repaints every pixel itself - see class comment.
        case WM_VSCROLL:
            OnVScroll(wParam);
            return 0;
        case WM_HSCROLL:
            OnHScroll(wParam);
            return 0;
        case WM_KEYDOWN:
            OnKeyDown(wParam);
            return 0;
        case WM_MOUSEWHEEL:
            OnMouseWheel(static_cast<short>(HIWORD(wParam)));
            return 0;
        case WM_LBUTTONDOWN:
            OnMouseDown(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)), wParam, false);
            return 0;
        case WM_RBUTTONDOWN:
            OnMouseDown(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)), wParam, true);
            return 0;
        case WM_LBUTTONDBLCLK:
            OnDoubleClick(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)), wParam);
            return 0;
        case WM_MOUSEMOVE:
            if (dragging_ || editDragging_) {
                OnMouseMove(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
            }
            return 0;
        case WM_LBUTTONUP:
            OnMouseUp();
            return 0;
        case WM_CAPTURECHANGED:
            EndDrag();
            return 0;
        case WM_TIMER:
            if (wParam == kDragTimerId) {
                OnDragTimer();
            }
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            // Markierung blau mit, grau ohne Fokus; das Caret des Edit-Modus
            // gibt es nur mit Fokus.
            if (msg == WM_KILLFOCUS && caretHeight_ > 0) {
                DestroyCaret();
                caretHeight_ = 0;
            }
            if (HasSelection() || IsEditing()) {
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            if (msg == WM_SETFOCUS) {
                UpdateCaret();
            }
            return 0;
        case WM_CONTEXTMENU:
            if (contextMenuCallback_) {
                POINT screen{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                if (screen.x == -1 && screen.y == -1) {
                    // Per Tastatur (Shift+F10/Kontextmenue-Taste): Fenstermitte.
                    RECT client{};
                    GetClientRect(hwnd_, &client);
                    screen = POINT{client.right / 2, client.bottom / 2};
                    ClientToScreen(hwnd_, &screen);
                }
                contextMenuCallback_(screen);
            }
            return 0;
        case WM_GETDLGCODE:
            // Claim arrow/page/home/end keys so a future dialog-based host
            // (IsDialogMessage) does not intercept them before we see them -
            // harmless today, since main.cpp uses a plain message loop.
            return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_SETCURSOR: {
            LPCWSTR cursor = busy_ ? IDC_WAIT : IDC_ARROW;
            if (!busy_ && gripVisible_ && gripCallback_) {
                POINT point{};
                GetCursorPos(&point);
                ScreenToClient(hwnd_, &point);
                const RECT grip = GripRect();
                if (PtInRect(&grip, point)) {
                    cursor = IDC_SIZENS;
                }
            }
            SetCursor(LoadCursorW(nullptr, cursor));
            return TRUE;
        }
        case WM_NCDESTROY: {
            // Last message this window ever receives - detach, so the
            // destructor does not try to destroy it a second time.
            HWND hwnd = hwnd_;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            hwnd_ = nullptr;
            return DefWindowProc(hwnd, msg, wParam, lParam);
        }
        default:
            return DefWindowProc(hwnd_, msg, wParam, lParam);
    }
}

void TextViewBase::OnCreate() {
    EnsureFont();
    backBufferDc_ = CreateCompatibleDC(nullptr);
}

void TextViewBase::OnDestroy() {
    ReleaseBackBuffer();
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
    for (auto& [key, hfont] : highlightFontCache_) {
        DeleteObject(hfont);
    }
    highlightFontCache_.clear();
    ClearBoxFonts();
}

const std::wstring& TextViewBase::DefaultFontFace() {
    // Einmal je Prozess bestimmt - die installierten Schriften aendern sich
    // waehrend der Laufzeit praktisch nie.
    static const std::wstring face = [] {
        HDC screenDc = GetDC(nullptr);
        std::wstring chosen;
        for (const wchar_t* candidate : kFontFallbackChain) {
            if (FontFaceExists(screenDc, candidate)) {
                chosen = candidate;
                break;
            }
        }
        ReleaseDC(nullptr, screenDc);
        return chosen;
    }();
    return face;
}

void TextViewBase::EnsureFont() {
    if (font_) {
        return;
    }
    HDC screenDc = GetDC(nullptr);

    const std::wstring& face = fontFace_.empty() ? DefaultFontFace() : fontFace_;
    LOGFONTW logFont{};
    logFont.lfHeight = -MulDiv(fontPointSize_, GetDeviceCaps(screenDc, LOGPIXELSY), 72);
    logFont.lfWeight = FW_NORMAL;
    logFont.lfCharSet = DEFAULT_CHARSET;
    logFont.lfOutPrecision = OUT_TT_PRECIS;
    logFont.lfQuality = CLEARTYPE_QUALITY;
    // FIXED_PITCH|FF_MODERN: if none of the fallback chain's faces are
    // installed, this still steers GDI's own substitution towards some
    // monospace font instead of a proportional default. For an explicitly
    // chosen face (toolbar, phase 4) the face name wins anyway.
    logFont.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    if (!face.empty()) {
        wcsncpy_s(logFont.lfFaceName, face.c_str(), LF_FACESIZE - 1);
    }
    // Grundauszeichnung des Konfigurationssatzes (Phase 13).
    logFont.lfWeight = HasDecoration(baseDecoration_, Decoration::Bold) ? FW_BOLD : FW_NORMAL;
    logFont.lfItalic = HasDecoration(baseDecoration_, Decoration::Italic) ? TRUE : FALSE;
    logFont.lfUnderline = HasDecoration(baseDecoration_, Decoration::Underline) ? TRUE : FALSE;
    logFont.lfStrikeOut = HasDecoration(baseDecoration_, Decoration::Strikethrough) ? TRUE : FALSE;
    font_ = CreateFontIndirectW(&logFont);

    HFONT oldFont = static_cast<HFONT>(SelectObject(screenDc, font_));
    TEXTMETRICW metrics{};
    GetTextMetricsW(screenDc, &metrics);
    fontLineHeightPx_ = metrics.tmHeight + metrics.tmExternalLeading;
    lineHeightPx_ = fontLineHeightPx_ + extraLineSpacingPx_;
    charWidthPx_ = metrics.tmAveCharWidth;
    fontAscentPx_ = metrics.tmAscent;
    wrapIndentPx_ = wrapIndentChars_ > 0 ? MeasureTextWidth(screenDc, std::wstring(wrapIndentChars_, L'W')) : 0;
    SelectObject(screenDc, oldFont);

    ReleaseDC(nullptr, screenDc);
}

int TextViewBase::FontLineHeightPx() {
    EnsureFont();
    return fontLineHeightPx_;
}

void TextViewBase::SetFont(const std::wstring& face, int pointSize, int extraLineSpacingPx) {
    if (face == fontFace_ && pointSize == fontPointSize_ && extraLineSpacingPx == extraLineSpacingPx_ && font_) {
        return;
    }
    fontFace_ = face;
    fontPointSize_ = pointSize;
    extraLineSpacingPx_ = std::max(0, extraLineSpacingPx);
    ResetFontCaches();
}

void TextViewBase::SetBaseStyle(COLORREF text, COLORREF background, Decoration decoration) {
    if (text == textColor_ && background == backgroundColor_ && decoration == baseDecoration_) {
        return;
    }
    const bool decorationChanged = decoration != baseDecoration_;
    textColor_ = text;
    backgroundColor_ = background;
    baseDecoration_ = decoration;
    baseNeedsStyledPath_ = HasDecoration(decoration, Decoration::DoubleStrikethrough) ||
                           HasDecoration(decoration, Decoration::LetterSpaced);
    if (decorationChanged && font_) {
        ResetFontCaches();
    } else if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::ResetFontCaches() {
    // Alles verwerfen, was aus der alten Schrift abgeleitet war: die
    // Schrift selbst, die Hervorhebungs-Schriften (ihre Basis sind Face und
    // Groesse von font_, siehe ResolveFont()) und je Zeile Hoehe/Grundlinie.
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
    for (auto& [key, hfont] : highlightFontCache_) {
        DeleteObject(hfont);
    }
    highlightFontCache_.clear();
    ClearBoxFonts();
    tabStopPx_ = -1;  // [24] Phase 6: Raster aus der Grundschrift.
    ForEachLineBuffer([](std::vector<DisplayLine>& lines) {
        for (DisplayLine& line : lines) {
            line.cachedHeightPx = -1;
        }
    });
    ++wrapGeneration_;
    EnsureFont();
    RecomputeMaxLineWidth();
    UpdateHorizontalScrollBar();
    OnLayoutChanged();
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::SetVerticalAlignment(VerticalAlignment mode) {
    if (mode == verticalAlignment_) {
        return;
    }
    verticalAlignment_ = mode;
    // Every currently loaded line's cached height/baseline was computed
    // under the OLD mode - EnsureLineMetricsCached()'s two branches compute
    // genuinely different numbers, not just a cosmetic reinterpretation of
    // the same ones, so a stale cache entry would silently keep rendering
    // in the old mode until that particular line happened to be replaced.
    ForEachLineBuffer([](std::vector<DisplayLine>& lines) {
        for (DisplayLine& line : lines) {
            line.cachedHeightPx = -1;
        }
    });
    // Row heights across the whole buffer may have changed - MaxTopIndex()
    // needs recomputing, same as a resize (OnSize()).
    OnLayoutChanged();
}

void TextViewBase::OnLayoutChanged() {
    ScrollVerticalTo(TopPos());
}

void TextViewBase::SetWordWrap(bool enabled) {
    if (enabled == wordWrap_) {
        return;
    }
    wordWrap_ = enabled;
    ++wrapGeneration_;
    horizontalScrollPx_ = 0;
    OnHorizontalScrolled();
    if (!hwnd_) {
        return;
    }
    // Blendet den waagerechten Rollbalken aus bzw. ein (WM_SIZE ->
    // OnLayoutChanged()); die oberste Zeile bleibt, ihre Teilzeile wird
    // geklemmt.
    UpdateHorizontalScrollBar();
    OnLayoutChanged();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewBase::InvalidateLinePrefixes(bool relayout) {
    ++wrapGeneration_;
    if (!hwnd_) {
        return;
    }
    RecomputeMaxLineWidth();
    UpdateHorizontalScrollBar();
    if (horizontalScrollPx_ > MaxHorizontalScroll()) {
        horizontalScrollPx_ = MaxHorizontalScroll();
        UpdateHorizontalScrollBar();
    }
    if (relayout) {
        OnLayoutChanged();
    }
    OnHorizontalScrolled();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewBase::RefreshGutter() {
    const int textLeft = TextLeftPx();
    if (textLeft != lastTextLeftPx_) {
        lastTextLeftPx_ = textLeft;
        ++wrapGeneration_;  // die Textbreite hat sich geaendert.
        if (hwnd_) {
            OnLayoutChanged();
        }
    }
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::SetTabWidthChars(int chars) {
    chars = std::clamp(chars, 0, 24);
    if (chars == tabWidthChars_) {
        return;
    }
    tabWidthChars_ = chars;
    tabStopPx_ = -1;
    // Breiten und Umbrueche aller Zeilen aendern sich - wie bei einer
    // geaenderten Leiste (InvalidateLinePrefixes()).
    InvalidateLinePrefixes(true);
}

void TextViewBase::SetTabStops(bool enabled) {
    if (enabled == tabStops_) {
        return;
    }
    tabStops_ = enabled;
    InvalidateLinePrefixes(true);
}

int TextViewBase::TabStopPx() const {
    if (tabStopPx_ >= 0) {
        return tabStopPx_;
    }
    if (!font_ || !hwnd_) {
        return tabWidthChars_ * std::max(1, charWidthPx_);  // noch ohne Schrift - nicht merken.
    }
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, font_);
    tabStopPx_ = SpacesWidth(dc, tabWidthChars_);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return tabStopPx_;
}

int TextViewBase::RowOrigin(const DisplayLine& line, int row) const {
    if (row <= 0 || static_cast<std::size_t>(row) > line.wrapOrigins.size()) {
        return 0;
    }
    return line.wrapOrigins[static_cast<std::size_t>(row) - 1];
}

void TextViewBase::SetSpecialChars(const SpecialCharSettings& settings) {
    SpecialCharSettings normalized = settings;
    normalized.boxFontPercent = std::clamp(normalized.boxFontPercent, 50, 100);
    if (!specialchars::IsValidReplacement(normalized.replacement)) {
        normalized.replacement = specialchars::kDefaultReplacement;
    }
    if (normalized == special_) {
        return;
    }
    special_ = normalized;
    ClearBoxFonts();
    InvalidateLinePrefixes(true);
}

void TextViewBase::ClearBoxFonts() {
    for (auto& [run, box] : boxFontCache_) {
        DeleteObject(box);
    }
    boxFontCache_.clear();
}

HFONT TextViewBase::BoxFont(HFONT runFont) const {
    if (auto it = boxFontCache_.find(runFont); it != boxFontCache_.end()) {
        return it->second;
    }
    LOGFONTW logFont{};
    GetObjectW(runFont, sizeof(logFont), &logFont);
    logFont.lfHeight = MulDiv(logFont.lfHeight, special_.boxFontPercent, 100);
    if (logFont.lfHeight == 0) {
        logFont.lfHeight = -1;
    }
    logFont.lfWidth = 0;
    logFont.lfUnderline = FALSE;  // Linien zieht DrawFontLinesAcross() ueber das ganze Kaestchen.
    logFont.lfStrikeOut = FALSE;
    HFONT box = CreateFontIndirectW(&logFont);
    boxFontCache_[runFont] = box;
    return box;
}

namespace {

// Masse eines Kuerzel-Kaestchens in der Schrift `box` innerhalb einer
// Textzelle der Hoehe `cellHeight`.
struct BoxMetrics {
    int height = 0;
    int padX = 0;
};

BoxMetrics MeasureBox(HDC dc, HFONT box, int cellHeight) {
    HGDIOBJ old = SelectObject(dc, box);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    BoxMetrics result;
    result.height = std::max(1, std::min(cellHeight, static_cast<int>(metrics.tmHeight) + 2));
    result.padX = std::max(2, result.height / 5);
    return result;
}

}  // namespace

int TextViewBase::SpecialWidth(HDC dc, const specialchars::Hit& hit, bool forceBox, int atX) const {
    using specialchars::Kind;
    if (hit.kind == Kind::Tab) {
        return tabStops_ ? specialchars::TabStopWidth(atX, TabStopPx()) : SpacesWidth(dc, tabWidthChars_);
    }
    if (special_.mode == specialchars::Mode::Replacement && !forceBox) {
        return TextExtentPx(dc, special_.replacement.c_str(), special_.replacement.size());
    }
    // Kuerzel-Kaestchen: ohne den Zeichenabstand "gesperrt" gemessen und
    // gezeichnet, je 1 px Abstand links und rechts.
    TEXTMETRICW cell{};
    GetTextMetricsW(dc, &cell);
    HFONT runFont = static_cast<HFONT>(GetCurrentObject(dc, OBJ_FONT));
    HFONT box = BoxFont(runFont);
    const BoxMetrics metrics = MeasureBox(dc, box, static_cast<int>(cell.tmHeight));
    const int extra = GetTextCharacterExtra(dc);
    SetTextCharacterExtra(dc, 0);
    HGDIOBJ old = SelectObject(dc, box);
    const std::wstring label = specialchars::Label(hit.cp);
    const int labelWidth = TextExtentPx(dc, label.c_str(), label.size());
    SelectObject(dc, old);
    SetTextCharacterExtra(dc, extra);
    return labelWidth + 2 * metrics.padX + 2;
}

void TextViewBase::DrawSpecial(HDC dc, int x, int y, int width, const specialchars::Hit& hit, const RECT* clip,
                               bool selectionColors, bool forceBox) const {
    using specialchars::Kind;
    const int saved = SaveDC(dc);
    if (clip) {
        IntersectClipRect(dc, clip->left, clip->top, clip->right, clip->bottom);
    }
    TEXTMETRICW cell{};
    GetTextMetricsW(dc, &cell);
    const int cellHeight = static_cast<int>(cell.tmHeight);
    const COLORREF text = GetTextColor(dc);
    const COLORREF background = GetBkColor(dc);
    if (hit.kind == Kind::Tab) {
        // Hintergrund wie Leerzeichen, darauf ggf. der Pfeil.
        const RECT area{x, y, x + width, y + cellHeight};
        HBRUSH brush = CreateSolidBrush(background);
        FillRect(dc, &area, brush);
        DeleteObject(brush);
        DrawFontLinesAcross(dc, x, y, width, text);
        const int margin = std::max(1, cellHeight / 8);
        if (special_.tabArrows && width > 2 * margin + 2) {
            const COLORREF color = selectionColors ? text : special_.tabArrowColor;
            const int thickness = std::max(1, cellHeight / 12);
            const int midY = y + cellHeight / 2;
            const int left = x + margin;
            const int right = x + width - margin;
            const int head = std::max(2, std::min(cellHeight / 4, (right - left) / 2));
            HPEN pen = CreatePen(PS_SOLID, thickness, color);
            HGDIOBJ oldPen = SelectObject(dc, pen);
            MoveToEx(dc, left, midY, nullptr);
            LineTo(dc, right, midY);
            MoveToEx(dc, right - head, midY - head, nullptr);
            LineTo(dc, right, midY);
            LineTo(dc, right - head - 1, midY + head + 1);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
        RestoreDC(dc, saved);
        return;
    }
    if (special_.mode == specialchars::Mode::Replacement && !forceBox) {
        ExtTextOutW(dc, x, y, 0, nullptr, special_.replacement.c_str(),
                    static_cast<UINT>(special_.replacement.size()), nullptr);
        RestoreDC(dc, saved);
        return;
    }
    // Kuerzel-Kaestchen: Hintergrund der Zelle, darauf das Kaestchen -
    // invertiert (Kaestchen in der Textfarbe, Kuerzel in der
    // Hintergrundfarbe) oder in den festen Farben.
    const RECT area{x, y, x + width, y + cellHeight};
    HBRUSH backgroundBrush = CreateSolidBrush(background);
    FillRect(dc, &area, backgroundBrush);
    DeleteObject(backgroundBrush);
    HFONT box = BoxFont(static_cast<HFONT>(GetCurrentObject(dc, OBJ_FONT)));
    const BoxMetrics metrics = MeasureBox(dc, box, cellHeight);
    const COLORREF fill = selectionColors ? text : special_.boxBackground.value_or(text);
    const COLORREF label = selectionColors ? background : special_.boxForeground.value_or(background);
    const int top = y + (cellHeight - metrics.height) / 2;
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, fill);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    const int corner = std::max(2, metrics.height / 2);
    RoundRect(dc, x + 1, top, x + width - 1, top + metrics.height, corner, corner);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
    DrawFontLinesAcross(dc, x, y, width, text);
    SelectObject(dc, box);
    SetTextCharacterExtra(dc, 0);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, label);
    RECT labelRect{x + 1, top, x + width - 1, top + metrics.height};
    const std::wstring name = specialchars::Label(hit.cp);
    DrawTextW(dc, name.c_str(), static_cast<int>(name.size()), &labelRect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);
    RestoreDC(dc, saved);
}

namespace {

// [24] Phase 3: die Zeichen des Zeilenende-Markers.
std::wstring LineEndChars(LineEnd lineEnd) {
    switch (lineEnd) {
        case LineEnd::Lf: return L"\n";
        case LineEnd::Cr: return L"\r";
        case LineEnd::CrLf: return L"\r\n";
        case LineEnd::None: break;
    }
    return {};
}

}  // namespace

int TextViewBase::LineEndWidth(HDC dc, const DisplayLine& line) const {
    if (!special_.lineEnds || line.lineEnd == LineEnd::None) {
        return 0;
    }
    int width = 0;
    for (wchar_t ch : LineEndChars(line.lineEnd)) {
        width += SpecialWidth(dc, specialchars::Hit{ch, specialchars::Kind::Control, 1}, /*forceBox=*/true);
    }
    return width;
}

void TextViewBase::DrawLineEnd(HDC dc, int x, int y, const DisplayLine& line, const RECT& clip,
                               bool selectionColors) const {
    if (!special_.lineEnds || line.lineEnd == LineEnd::None || x >= clip.right) {
        return;
    }
    HGDIOBJ oldFont = SelectObject(dc, font_);
    const int extra = GetTextCharacterExtra(dc);
    SetTextCharacterExtra(dc, 0);
    for (wchar_t ch : LineEndChars(line.lineEnd)) {
        const specialchars::Hit hit{ch, specialchars::Kind::Control, 1};
        const int width = SpecialWidth(dc, hit, /*forceBox=*/true);
        DrawSpecial(dc, x, y, width, hit, &clip, selectionColors, /*forceBox=*/true);
        x += width;
    }
    SetTextCharacterExtra(dc, extra);
    SelectObject(dc, oldFont);
}

int TextViewBase::PieceWidth(HDC dc, const wchar_t* text, std::size_t count, int originX) const {
    const specialchars::Options options = SpecialOptions();
    std::size_t next = specialchars::FindFirst(text, count, 0, options);
    if (next >= count) {
        return TextExtentPx(dc, text, count);
    }
    int width = 0;
    std::size_t i = 0;
    while (i < count) {
        if (next > i) {
            width += TextExtentPx(dc, text + i, next - i);
            i = next;
            continue;
        }
        const specialchars::Hit hit = specialchars::At(text, count, i, options);
        width += SpecialWidth(dc, hit, false, originX + width);
        i += hit.units;
        next = specialchars::FindFirst(text, count, i, options);
    }
    return width;
}

void TextViewBase::DrawPiece(HDC dc, int x, int y, UINT options, const RECT* rect, const wchar_t* text,
                             std::size_t count, bool selectionColors, int originX) const {
    const specialchars::Options special = SpecialOptions();
    std::size_t next = specialchars::FindFirst(text, count, 0, special);
    if (next >= count) {
        ExtTextOutW(dc, x, y, options, rect, text, static_cast<UINT>(count), nullptr);
        return;
    }
    // ETO_OPAQUE einmal fuer das ganze Rechteck - die Stuecke danach
    // wuerden es sonst gegenseitig wieder uebermalen.
    if ((options & ETO_OPAQUE) && rect) {
        ExtTextOutW(dc, x, y, ETO_OPAQUE, rect, nullptr, 0, nullptr);
    }
    const UINT pieceOptions = options & ~static_cast<UINT>(ETO_OPAQUE);
    int px = x;
    std::size_t i = 0;
    while (i < count) {
        if (rect && (options & ETO_CLIPPED) && px >= rect->right) {
            break;  // der Rest liegt rechts ausserhalb.
        }
        if (next > i) {
            ExtTextOutW(dc, px, y, pieceOptions, rect, text + i, static_cast<UINT>(next - i), nullptr);
            px += TextExtentPx(dc, text + i, next - i);
            i = next;
            continue;
        }
        const specialchars::Hit hit = specialchars::At(text, count, i, special);
        const int width = SpecialWidth(dc, hit, false, originX + (px - x));
        if (!rect || px + width > rect->left) {
            DrawSpecial(dc, px, y, width, hit, (options & ETO_CLIPPED) ? rect : nullptr, selectionColors);
        }
        px += width;
        i += hit.units;
        next = specialchars::FindFirst(text, count, i, special);
    }
}

void TextViewBase::SetWrapIndentChars(int chars) {
    chars = std::max(0, chars);
    if (chars == wrapIndentChars_) {
        return;
    }
    wrapIndentChars_ = chars;
    if (font_) {
        HDC screenDc = GetDC(nullptr);
        HFONT oldFont = static_cast<HFONT>(SelectObject(screenDc, font_));
        wrapIndentPx_ = chars > 0 ? MeasureTextWidth(screenDc, std::wstring(chars, L'W')) : 0;
        SelectObject(screenDc, oldFont);
        ReleaseDC(nullptr, screenDc);
    }
    ++wrapGeneration_;
    if (hwnd_) {
        OnLayoutChanged();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::SetWholeLineToEdge(bool enabled) {
    if (enabled == wholeLineToEdge_) {
        return;
    }
    wholeLineToEdge_ = enabled;
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::SetSegmentProvider(SegmentProvider provider) {
    segmentProvider_ = std::move(provider);
    // Bereits berechnete Segmente stammen vom alten Provider - verwerfen,
    // ebenso die davon abhaengigen Zeilenhoehen. Neu berechnet wird ohnehin
    // nur, was als Naechstes tatsaechlich gezeichnet wird.
    ForEachLineBuffer([](std::vector<DisplayLine>& lines) {
        for (DisplayLine& line : lines) {
            line.segments.clear();
            line.segmentsComputed = false;
            line.cachedHeightPx = -1;
        }
    });
    ++wrapGeneration_;  // andere Schriften je Lauf -> andere Breiten.
    if (hwnd_) {
        OnLayoutChanged();
    }
}

const std::vector<StyledSegment>& TextViewBase::SegmentsOf(const DisplayLine& line) const {
    if (!line.segmentsComputed) {
        line.segmentsComputed = true;
        if (segmentProvider_) {
            StyledLine styled = segmentProvider_(line.text);
            line.segments = std::move(styled.segments);
            line.lineBackground = styled.lineBackground;
        }
    }
    return line.segments;
}

std::optional<COLORREF> TextViewBase::LineFillOf(const DisplayLine& line) const {
    if (!wholeLineToEdge_) {
        return std::nullopt;
    }
    SegmentsOf(line);  // berechnet lineBackground mit.
    return line.lineBackground;
}

// ---------------------------------------------------------------------------
// Measurement/scrollbar helpers
// ---------------------------------------------------------------------------

void TextViewBase::RecomputeMaxLineWidth() {
    maxLineWidthPx_ = MeasureMaxTextWidth(ActiveLines());
}

int TextViewBase::MeasureMaxTextWidth(const std::vector<DisplayLine>& lines) const {
    if (lines.empty()) {
        return 0;
    }
    HDC dc = GetDC(hwnd_);
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    int maxWidth = 0;
    for (const auto& line : lines) {
        maxWidth = std::max(maxWidth, LinePrefixPx(line) + PieceWidth(dc, line.text.c_str(), line.text.size()) +
                                          LineEndWidth(dc, line));
    }
    SelectObject(dc, oldFont);
    ReleaseDC(hwnd_, dc);
    return maxWidth;
}

int TextViewBase::FlatLineCountEstimate() const {
    if (lineHeightPx_ <= 0) {
        return 1;
    }
    return std::max(1, clientHeightPx_ / lineHeightPx_);
}

void TextViewBase::EnsureLineMetricsCached(const DisplayLine& line, HDC dc) const {
    if (line.cachedHeightPx >= 0) {
        return;
    }
    if (SegmentsOf(line).empty() && !baseNeedsStyledPath_) {
        // Fast path - the overwhelming majority of lines: no font other than
        // font_ is ever involved, so its already-known metrics apply
        // directly, no GetTextMetricsW() call needed at all.
        line.cachedHeightPx = lineHeightPx_;  // inkl. extraLineSpacingPx_.
        line.cachedBaselineOffsetPx = fontAscentPx_;
        return;
    }

    HDC ownDc = dc ? nullptr : GetDC(hwnd_);
    HDC measureDc = dc ? dc : ownDc;

    // font_ explicitly selected for the base metrics: called from paint
    // (font_ already selected) as well as from scrolling/layout code with a
    // fresh GetDC() - which carries the SYSTEM font. Measuring that instead
    // gave styled lines a wrong (too small) height as soon as font_ grew
    // beyond ~10 pt: uneven rows from 12 pt, overlapping rows from 14 pt
    // (found with the toolbar's font size, phase 4).
    TEXTMETRICW baseMetrics{};
    HGDIOBJ baseOldFont = SelectObject(measureDc, font_);
    GetTextMetricsW(measureDc, &baseMetrics);
    SelectObject(measureDc, baseOldFont);

    if (verticalAlignment_ == VerticalAlignment::SharedBaseline) {
        // Ascent/descent are maximized SEPARATELY, not tmHeight as a whole -
        // a line mixing a tall-ascent font with a deep-descent one needs
        // room for both independently, or the shared baseline would land in
        // the wrong place and one of them would spill into the neighboring
        // row.
        int maxAscent = static_cast<int>(baseMetrics.tmAscent);
        int maxBelowBaseline = static_cast<int>(baseMetrics.tmHeight) - static_cast<int>(baseMetrics.tmAscent) +
                                static_cast<int>(baseMetrics.tmExternalLeading);

        HFONT oldFont = static_cast<HFONT>(SelectObject(measureDc, font_));
        for (const StyledSegment& segment : SegmentsOf(line)) {
            HFONT hfont = ResolveFont(segment.style);
            if (hfont == font_) {
                continue;  // already accounted for above.
            }
            SelectObject(measureDc, hfont);
            TEXTMETRICW metrics{};
            GetTextMetricsW(measureDc, &metrics);
            maxAscent = std::max(maxAscent, static_cast<int>(metrics.tmAscent));
            maxBelowBaseline = std::max(maxBelowBaseline, static_cast<int>(metrics.tmHeight) -
                                                                 static_cast<int>(metrics.tmAscent) +
                                                                 static_cast<int>(metrics.tmExternalLeading));
        }
        SelectObject(measureDc, oldFont);

        line.cachedBaselineOffsetPx = maxAscent;
        line.cachedHeightPx = maxAscent + maxBelowBaseline;
    } else {
        // Centered (Auftraggeber-Entscheidung, trivialer Ansatz): kein
        // Grundlinien-Ausgleich - die Zeilenhoehe ist schlicht das groesste
        // tmHeight aller benutzten Fonts; jeder Lauf zentriert sich
        // spaeter (DrawStyledLine()) bezogen auf sein EIGENES tmHeight in
        // dieser Box. cachedBaselineOffsetPx bleibt ungenutzt (0) - dieser
        // Modus braucht keine gemeinsame Grundlinienposition.
        int maxHeight = static_cast<int>(baseMetrics.tmHeight);

        HFONT oldFont = static_cast<HFONT>(SelectObject(measureDc, font_));
        for (const StyledSegment& segment : SegmentsOf(line)) {
            HFONT hfont = ResolveFont(segment.style);
            if (hfont == font_) {
                continue;  // already accounted for above.
            }
            SelectObject(measureDc, hfont);
            TEXTMETRICW metrics{};
            GetTextMetricsW(measureDc, &metrics);
            maxHeight = std::max(maxHeight, static_cast<int>(metrics.tmHeight));
        }
        SelectObject(measureDc, oldFont);

        line.cachedBaselineOffsetPx = 0;
        line.cachedHeightPx = maxHeight;
    }

    // Zusaetzlicher Zeilenabstand (Phase 4) liegt unter der Zeile - die
    // Grundlinie bleibt, wo sie ist.
    line.cachedHeightPx += extraLineSpacingPx_;

    if (ownDc) {
        ReleaseDC(hwnd_, ownDc);
    }
}

int TextViewBase::LineHeightPx(const DisplayLine& line, HDC dc) const {
    EnsureLineMetricsCached(line, dc);
    return line.cachedHeightPx;
}

int TextViewBase::LineBaselineOffsetPx(const DisplayLine& line, HDC dc) const {
    EnsureLineMetricsCached(line, dc);
    return line.cachedBaselineOffsetPx;
}

int TextViewBase::RowCount(const DisplayLine& line, HDC dc) const {
    if (!wordWrap_) {
        return 1;
    }
    EnsureWrapCached(line, dc);
    return static_cast<int>(line.wrapBreaks.size()) + 1;
}

int TextViewBase::LineTotalHeightPx(const DisplayLine& line, HDC dc) const {
    return LineHeightPx(line, dc) * RowCount(line, dc);
}

void TextViewBase::EnsureWrapCached(const DisplayLine& line, HDC dc) const {
    if (line.wrapGeneration == wrapGeneration_) {
        return;
    }
    line.wrapGeneration = wrapGeneration_;
    line.wrapBreaks.clear();
    line.wrapOrigins.clear();
    if (line.text.empty()) {
        return;
    }
    const int firstRowWidth = std::max(0, TextAreaWidthPx() - LinePrefixPx(line));
    const int continuationRowWidth = std::max(0, firstRowWidth - wrapIndentPx_);

    HDC ownDc = dc ? nullptr : GetDC(hwnd_);
    HDC measureDc = dc ? dc : ownDc;
    bool fits = false;
    if (SegmentsOf(line).empty() && !baseNeedsStyledPath_) {
        // Der haeufige Fall - eine kurze, unformatierte Zeile: eine einzige
        // Messung genuegt, keine Breite je Zeichen.
        HGDIOBJ oldFont = SelectObject(measureDc, font_);
        fits = PieceWidth(measureDc, line.text.c_str(), line.text.size()) + LineEndWidth(measureDc, line) <=
               firstRowWidth;
        SelectObject(measureDc, oldFont);
    }
    if (!fits) {
        std::vector<int> widths = MeasureCharWidths(line, measureDc);
        // [24] Phase 3: der Zeilenende-Marker bleibt beim letzten Zeichen -
        // passt er nicht mehr, kommt das Zeichen mit in die naechste Teilzeile.
        HGDIOBJ oldFont = SelectObject(measureDc, font_);
        widths.back() += LineEndWidth(measureDc, line);
        SelectObject(measureDc, oldFont);
        line.wrapBreaks = textwrap::ComputeBreaks(line.text, widths, firstRowWidth, continuationRowWidth);
        // [24] Phase 6: Anfang jeder Folge-Teilzeile im Zeilentext (fuer
        // Tabstopps); das letzte Zeichen (mit dem Marker) liegt nie davor.
        line.wrapOrigins.reserve(line.wrapBreaks.size());
        int x = 0;
        std::size_t done = 0;
        for (std::size_t breakAt : line.wrapBreaks) {
            for (; done < breakAt && done < widths.size(); ++done) {
                x += widths[done];
            }
            line.wrapOrigins.push_back(x);
        }
    }
    if (ownDc) {
        ReleaseDC(hwnd_, ownDc);
    }
}

std::vector<int> TextViewBase::MeasureCharWidths(const DisplayLine& line, HDC dc) const {
    // In Stuecken gemessen: GetTextExtentExPointW() liefert die kumulierten
    // Breiten; eine Zeile kann Megabytes lang sein (docs/Decisions.md #17).
    constexpr std::size_t kChunkChars = 4096;
    std::vector<int> widths(line.text.size(), 0);
    std::vector<int> cumulative(kChunkChars);
    HGDIOBJ oldFont = SelectObject(dc, font_);
    ForEachRun(line.text, SegmentsOf(line), [&](std::size_t start, std::size_t length, const HighlightStyle& style) {
        SelectObject(dc, ResolveFont(style));
        // Wie DrawStyledRow(): "gesperrt" ueber den Zeichenabstand.
        const bool letterSpaced = HasDecoration(style.decoration.value_or(baseDecoration_), Decoration::LetterSpaced);
        if (letterSpaced) {
            SetTextCharacterExtra(dc, MulDiv(charWidthPx_, 1, 2));
        }
        for (std::size_t offset = 0; offset < length; offset += kChunkChars) {
            const int count = static_cast<int>(std::min(kChunkChars, length - offset));
            SIZE size{};
            GetTextExtentExPointW(dc, line.text.c_str() + start + offset, count, 0, nullptr, cumulative.data(), &size);
            int previous = 0;
            for (int i = 0; i < count; ++i) {
                int& width = widths[start + offset + static_cast<std::size_t>(i)];
                width = cumulative[static_cast<std::size_t>(i)] - previous;
                previous = cumulative[static_cast<std::size_t>(i)];
            }
        }
        // [24] Sonderzeichen: Breite wie gezeichnet (DrawPiece()); die
        // zweite Haelfte eines Ersatzpaars zaehlt 0.
        const wchar_t* runText = line.text.c_str() + start;
        const specialchars::Options options = SpecialOptions();
        for (std::size_t i = specialchars::FindFirst(runText, length, 0, options); i < length;
             i = specialchars::FindFirst(runText, length, i, options)) {
            const specialchars::Hit hit = specialchars::At(runText, length, i, options);
            widths[start + i] = SpecialWidth(dc, hit);
            for (std::size_t unit = 1; unit < hit.units; ++unit) {
                widths[start + i + unit] = 0;
            }
            i += hit.units;
        }
        if (letterSpaced) {
            SetTextCharacterExtra(dc, 0);
        }
    });
    SelectObject(dc, oldFont);
    if (tabStops_) {
        // [24] Phase 6: ein Tab reicht bis zum naechsten Stopp - dafuer
        // zaehlt, wo er in der ganzen Zeile steht (ueber alle Laeufe).
        const int stop = TabStopPx();
        int x = 0;
        for (std::size_t i = 0; i < widths.size(); ++i) {
            if (line.text[i] == L'\t') {
                widths[i] = specialchars::TabStopWidth(x, stop);
            }
            x += widths[i];
        }
    }
    return widths;
}

int TextViewBase::CountLinesForward(ScrollPos start, int budgetPx) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty() || start.line >= static_cast<int>(active.size())) {
        return 1;
    }
    if (start.line < 0) {
        start = ScrollPos{};
    }
    HDC dc = GetDC(hwnd_);
    int accumulated = 0;
    int count = 0;
    for (int i = start.line; i < static_cast<int>(active.size()); ++i) {
        int h = LineTotalHeightPx(active[i], dc);
        if (i == start.line) {
            h -= start.row * LineHeightPx(active[i], dc);  // Teilzeilen oberhalb des Fensters.
        }
        if (count > 0 && accumulated + h > budgetPx) {
            break;
        }
        accumulated += h;
        ++count;
    }
    ReleaseDC(hwnd_, dc);
    return std::max(1, count);
}

TextViewBase::ScrollPos TextViewBase::FindTopPosForBottom(int budgetPx, int lastIndex) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty()) {
        return {};
    }
    HDC dc = GetDC(hwnd_);
    ScrollPos result{};
    int accumulated = 0;
    int index = lastIndex >= 0 ? std::min(lastIndex, static_cast<int>(active.size()) - 1)
                               : static_cast<int>(active.size()) - 1;
    for (; index >= 0; --index) {
        const int rowHeight = LineHeightPx(active[index], dc);
        const int rows = RowCount(active[index], dc);
        if (accumulated + rowHeight * rows <= budgetPx) {
            accumulated += rowHeight * rows;
            continue;
        }
        // Diese Zeile passt nicht mehr ganz. Ohne Umbruch: ab der naechsten
        // (mindestens aber die letzte Zeile selbst). Mit Umbruch: so viele
        // ihrer unteren Teilzeilen, wie noch passen (mindestens eine).
        if (wordWrap_) {
            int fittingRows = rowHeight > 0 ? (budgetPx - accumulated) / rowHeight : rows;
            if (accumulated == 0) {
                fittingRows = std::max(fittingRows, 1);
            }
            result = fittingRows > 0 ? ScrollPos{index, rows - fittingRows} : ScrollPos{index + 1, 0};
        } else {
            result = ScrollPos{accumulated == 0 ? index : index + 1, 0};
        }
        break;
    }
    ReleaseDC(hwnd_, dc);
    return result;  // index < 0: alles passt - {0, 0}.
}

int TextViewBase::VisibleLineCount() const {
    if (ActiveLines().empty()) {
        return FlatLineCountEstimate();
    }
    return CountLinesForward(TopPos(), clientHeightPx_);
}

int TextViewBase::VisibleRowCount() const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (!wordWrap_ || active.empty()) {
        return VisibleLineCount();
    }
    HDC dc = GetDC(hwnd_);
    int accumulated = 0;
    int count = 0;
    for (int i = std::max(topLineIndex_, 0); i < static_cast<int>(active.size()); ++i) {
        const int rowHeight = std::max(1, LineHeightPx(active[i], dc));
        const int rows = RowCount(active[i], dc) - (i == topLineIndex_ ? topRow_ : 0);
        if (accumulated + rowHeight * rows <= clientHeightPx_) {
            accumulated += rowHeight * rows;
            count += rows;
            continue;
        }
        count += (clientHeightPx_ - accumulated) / rowHeight;
        break;
    }
    ReleaseDC(hwnd_, dc);
    return std::max(1, count);
}

TextViewBase::ScrollPos TextViewBase::MaxTopPos() const {
    if (ActiveLines().empty()) {
        return {};
    }
    return FindTopPosForBottom(clientHeightPx_);
}

TextViewBase::ScrollPos TextViewBase::ClampTopPos(ScrollPos pos) const {
    if (pos.line < 0) {
        return {};
    }
    const ScrollPos maxPos = MaxTopPos();
    if (maxPos < pos) {
        return maxPos;
    }
    const std::vector<DisplayLine>& active = ActiveLines();
    if (!wordWrap_ || pos.line >= static_cast<int>(active.size())) {
        pos.row = 0;
    } else {
        pos.row = std::clamp(pos.row, 0, RowCount(active[pos.line]) - 1);
    }
    return pos;
}

TextViewBase::ScrollPos TextViewBase::StepRows(ScrollPos pos, int deltaRows) const {
    if (!wordWrap_) {
        return {pos.line + deltaRows, 0};
    }
    const std::vector<DisplayLine>& active = ActiveLines();
    auto rowsOf = [&](int line) {
        return line >= 0 && line < static_cast<int>(active.size()) ? RowCount(active[line]) : 1;
    };
    for (; deltaRows > 0; --deltaRows) {
        if (pos.row + 1 < rowsOf(pos.line)) {
            ++pos.row;
        } else {
            ++pos.line;
            pos.row = 0;
        }
    }
    for (; deltaRows < 0; ++deltaRows) {
        if (pos.row > 0) {
            --pos.row;
        } else {
            --pos.line;
            pos.row = rowsOf(pos.line) - 1;
        }
    }
    return pos;
}

COLORREF TextViewBase::SelectedBackground(bool focused, COLORREF background) {
    return SelectionBackground(focused, background);
}

COLORREF TextViewBase::SelectedText(bool focused, COLORREF text) {
    return SelectionForeground(focused, text);
}

int TextViewBase::GutterWidthPx() const {
    return CurrentSettings().gutterWidthPx;
}

int TextViewBase::TextLeftPx() const {
    return GutterWidthPx() + kGutterLinePx + std::max(0, CurrentSettings().textPaddingPx);
}

int TextViewBase::TextAreaWidthPx() const {
    return std::max(0, clientWidthPx_ - TextLeftPx());
}

int TextViewBase::MaxHorizontalScroll() const {
    if (wordWrap_) {
        return 0;
    }
    return std::max(0, maxLineWidthPx_ - TextAreaWidthPx());
}

std::int64_t TextViewBase::OffsetAtClampedIndex(const std::vector<DisplayLine>& lines, int index) {
    if (lines.empty()) {
        return 0;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(lines.size()) - 1);
    return lines[clamped].fileOffset;
}

int TextViewBase::FindLineIndexForOffset(const std::vector<DisplayLine>& lines, std::int64_t offset) {
    if (lines.empty()) {
        return 0;
    }
    // Both buffers are always kept sorted ascending by fileOffset (each is
    // either a full re-decode in file order, or an append/removal at one
    // end - never reordered), so a binary search for the first line whose
    // fileOffset is not less than `offset` finds exactly the line that
    // would sit at or just after that file position - the mechanism behind
    // every "keep the same file position visible across a buffer swap"
    // moment in this class (mode transitions, manual-window reloads,
    // ProvideManualWindow()).
    const auto it = std::lower_bound(lines.begin(), lines.end(), offset,
                                      [](const DisplayLine& line, std::int64_t value) {
                                          return line.fileOffset < value;
                                      });
    if (it == lines.end()) {
        return static_cast<int>(lines.size()) - 1;
    }
    return static_cast<int>(it - lines.begin());
}

void TextViewBase::UpdateHorizontalScrollBar() {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    // Mit Umbruch gibt es nichts waagerecht zu rollen - ein leerer Bereich
    // blendet den Rollbalken aus (kein SIF_DISABLENOSCROLL).
    si.nMax = (!wordWrap_ && maxLineWidthPx_ > 0) ? maxLineWidthPx_ - 1 : 0;
    si.nPage = static_cast<UINT>(TextAreaWidthPx());
    si.nPos = horizontalScrollPx_;
    SetScrollInfo(hwnd_, SB_HORZ, &si, TRUE);
}

// ---------------------------------------------------------------------------
// Scrolling/input
// ---------------------------------------------------------------------------

void TextViewBase::ScrollHorizontalTo(int newLeftPx) {
    newLeftPx = std::clamp(newLeftPx, 0, MaxHorizontalScroll());
    const bool changed = newLeftPx != horizontalScrollPx_;
    horizontalScrollPx_ = newLeftPx;
    UpdateHorizontalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (changed) {
        OnHorizontalScrolled();
    }
}

void TextViewBase::OnSize(int width, int height) {
    if (wordWrap_ && width != clientWidthPx_) {
        ++wrapGeneration_;  // neue Breite -> neu umbrechen.
    }
    clientWidthPx_ = width;
    clientHeightPx_ = height;
    ResizeBackBuffer(width, height);
    UpdateHorizontalScrollBar();
    // Re-clamps topLineIndex_ to the (possibly changed) range - the derived
    // class decides whether to re-pin to the bottom (e.g. while following),
    // so a resize never breaks auto-scroll.
    OnLayoutChanged();
}

void TextViewBase::OnVScroll(WPARAM wParam) {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(hwnd_, SB_VERT, &si);

    switch (LOWORD(wParam)) {
        case SB_LINEUP:
            ScrollVerticalTo(StepRows(TopPos(), -1));
            break;
        case SB_LINEDOWN:
            ScrollVerticalTo(StepRows(TopPos(), 1));
            break;
        case SB_PAGEUP:
            ScrollVerticalTo(StepRows(TopPos(), -std::max(1, VisibleRowCount() - 1)));
            break;
        case SB_PAGEDOWN:
            ScrollVerticalTo(StepRows(TopPos(), std::max(1, VisibleRowCount() - 1)));
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            // What a thumb position means depends entirely on how the derived
            // class scaled the scrollbar (see its UpdateVerticalScrollBar()).
            OnVerticalThumb(si.nTrackPos);
            break;
        case SB_TOP:
            JumpToStart();
            break;
        case SB_BOTTOM:
            NoteFollowCause(L"scroll bar");
            JumpToEnd();
            break;
        default:
            return;
    }
}

void TextViewBase::OnHScroll(WPARAM wParam) {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(hwnd_, SB_HORZ, &si);

    const int step = std::max(1, charWidthPx_);
    int newLeft = horizontalScrollPx_;
    switch (LOWORD(wParam)) {
        case SB_LINELEFT:
            newLeft -= step;
            break;
        case SB_LINERIGHT:
            newLeft += step;
            break;
        case SB_PAGELEFT:
            newLeft -= static_cast<int>(si.nPage);
            break;
        case SB_PAGERIGHT:
            newLeft += static_cast<int>(si.nPage);
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            newLeft = si.nTrackPos;
            break;
        case SB_LEFT:
            newLeft = 0;
            break;
        case SB_RIGHT:
            newLeft = MaxHorizontalScroll();
            break;
        default:
            return;
    }
    ScrollHorizontalTo(newLeft);
}

void TextViewBase::OnKeyDown(WPARAM key) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (IsEditing()) {
        if (key == VK_ESCAPE) {
            // ESC beendet den Edit-Modus; die Zeile bleibt markiert, erst
            // ein anschliessendes 2x ESC verwirft sie ([12] Rueckfrage 1).
            ExitEditMode();
            lastEscapeMs_ = 0;
            return;
        }
        if (OnEditKey(key, shift, ctrl)) {
            lastEscapeMs_ = 0;
            return;
        }
    } else if (key == VK_F2) {
        // F2: Edit-Modus fuer die aktuelle Zeile - die zuletzt bewegte
        // markierte, sonst die letzte ([12] Phase 8 / Phase 7 Rueckfrage 1).
        const std::vector<DisplayLine>& active = ActiveLines();
        const auto current = selection_.Current();
        // Die Zeile ist evtl. nicht (mehr) sichtbar oder geladen - z.B. nach
        // dem Wiederaufnehmen von Follow Tail: dann holt die Ansicht sie
        // erst, haelt dabei das Folgen an und beginnt den Edit-Modus selbst.
        if (!active.empty() && DeferEditMode(current ? current->start : active.back().fileOffset)) {
            lastEscapeMs_ = 0;
            return;
        }
        if (!active.empty()) {
            int index = current ? FindLineIndexForOffset(active, current->start) : static_cast<int>(active.size()) - 1;
            index = SelectableIndexFrom(index, -1) >= 0 ? SelectableIndexFrom(index, -1) : SelectableIndexFrom(index, 1);
            if (index >= 0) {
                EnterEditMode(index, 0);
            }
        }
        lastEscapeMs_ = 0;
        return;
    }
    if (key == VK_ESCAPE) {
        // Zweimal ESC hintereinander verwirft die Markierung ([12] Phase 7,
        // Ergaenzung) - beim Rollen per Tastatur gab es sonst keinen Weg.
        const ULONGLONG now = GetTickCount64();
        if (lastEscapeMs_ != 0 && now - lastEscapeMs_ <= static_cast<ULONGLONG>(CurrentSettings().doubleEscapeMs)) {
            lastEscapeMs_ = 0;
            if (HasSelection()) {
                selection_.Clear();
                NotifySelectionChanged();
            }
        } else {
            lastEscapeMs_ = now;
        }
        return;
    }
    lastEscapeMs_ = 0;  // eine andere Taste dazwischen.
    if (shift && selection_.Current() && !IsEditing()) {
        // Shift+Cursor/Seite bewegen die aktuelle Zeile und damit das Ende
        // der Markierung ([12] Phase 7); mit Ctrl bleibt der Rest stehen.
        const int page = std::max(1, VisibleLineCount() - 1);
        switch (key) {
            case VK_UP: ExtendSelectionBy(-1, ctrl); return;
            case VK_DOWN: ExtendSelectionBy(1, ctrl); return;
            case VK_PRIOR: ExtendSelectionBy(-page, ctrl); return;
            case VK_NEXT: ExtendSelectionBy(page, ctrl); return;
            default: break;
        }
    }
    if (!shift && !ctrl && !IsEditing()) {
        // Cursor/Seite ohne Modifier bewegen die aktuelle Zeile, Shift
        // markiert (oben), Ctrl rollt nur (unten) - docs/Decisions.md #35.
        const int page = std::max(1, VisibleLineCount() - 1);
        switch (key) {
            case VK_UP: MoveCurrentLineBy(-1); return;
            case VK_DOWN: MoveCurrentLineBy(1); return;
            case VK_PRIOR: MoveCurrentLineBy(-page); return;
            case VK_NEXT: MoveCurrentLineBy(page); return;
            default: break;
        }
    }
    const int horizontalStep = std::max(1, charWidthPx_);
    switch (key) {
        case VK_UP:
            ScrollVerticalTo(StepRows(TopPos(), -1));
            break;
        case VK_DOWN:
            ScrollVerticalTo(StepRows(TopPos(), 1));
            break;
        case VK_PRIOR:  // Page Up
            ScrollVerticalTo(StepRows(TopPos(), -std::max(1, VisibleRowCount() - 1)));
            break;
        case VK_NEXT:  // Page Down
            ScrollVerticalTo(StepRows(TopPos(), std::max(1, VisibleRowCount() - 1)));
            break;
        case VK_HOME:
            if (ctrl) {
                // A JUMP to the real start of the content, not an
                // incremental move to array index 0 of whatever happens to
                // be loaded - see JumpToStart() in the derived class.
                JumpToStart();
            } else {
                ScrollHorizontalTo(0);
            }
            break;
        case VK_END:
            if (ctrl) {
                NoteFollowCause(L"Ctrl+End");
                JumpToEnd();
            } else {
                ScrollHorizontalTo(MaxHorizontalScroll());
            }
            break;
        case VK_LEFT:
            ScrollHorizontalTo(horizontalScrollPx_ - horizontalStep);
            break;
        case VK_RIGHT:
            ScrollHorizontalTo(horizontalScrollPx_ + horizontalStep);
            break;
        default:
            break;
    }
}

void TextViewBase::OnMouseWheel(short wheelDelta) {
    UINT linesPerNotch = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &linesPerNotch, 0);
    const int notches = wheelDelta / WHEEL_DELTA;
    ScrollVerticalTo(StepRows(TopPos(), -notches * static_cast<int>(linesPerNotch)));
}

void TextViewBase::ResizeBackBuffer(int width, int height) {
    if (width <= 0 || height <= 0) {
        return;
    }
    if (backBufferBitmap_ && width == backBufferWidthPx_ && height == backBufferHeightPx_) {
        return;
    }
    if (backBufferBitmap_) {
        SelectObject(backBufferDc_, backBufferOldBitmap_);
        DeleteObject(backBufferBitmap_);
        backBufferBitmap_ = nullptr;
    }
    HDC screenDc = GetDC(hwnd_);
    backBufferBitmap_ = CreateCompatibleBitmap(screenDc, width, height);
    ReleaseDC(hwnd_, screenDc);
    if (!backBufferBitmap_) {
        backBufferWidthPx_ = 0;
        backBufferHeightPx_ = 0;
        return;
    }
    backBufferOldBitmap_ = static_cast<HBITMAP>(SelectObject(backBufferDc_, backBufferBitmap_));
    backBufferWidthPx_ = width;
    backBufferHeightPx_ = height;
}

void TextViewBase::ReleaseBackBuffer() {
    if (!backBufferDc_) {
        return;
    }
    if (backBufferBitmap_) {
        SelectObject(backBufferDc_, backBufferOldBitmap_);
        DeleteObject(backBufferBitmap_);
        backBufferBitmap_ = nullptr;
    }
    DeleteDC(backBufferDc_);
    backBufferDc_ = nullptr;
    backBufferWidthPx_ = 0;
    backBufferHeightPx_ = 0;
}

void TextViewBase::OnPaint() {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd_, &ps);
    if (caretHeight_ > 0) {
        HideCaret(hwnd_);
    }
    if (backBufferDc_ && backBufferBitmap_) {
        PaintToBackBuffer(backBufferDc_, backBufferWidthPx_, backBufferHeightPx_);
        BitBlt(hdc, 0, 0, backBufferWidthPx_, backBufferHeightPx_, backBufferDc_, 0, 0, SRCCOPY);
    } else {
        // Back buffer allocation failed (e.g. out of GDI resources) - fall
        // back to painting straight onto the window; flicker is preferable
        // to no output at all.
        PaintToBackBuffer(hdc, clientWidthPx_, clientHeightPx_);
    }
    EndPaint(hwnd_, &ps);
    if (caretHeight_ > 0) {
        ShowCaret(hwnd_);
    }
    // Gerollt/neu umbrochen? Das Caret folgt der Zeile.
    UpdateCaret();
}

void TextViewBase::PaintToBackBuffer(HDC dc, int width, int height) {
    // Jede Aenderung der Zeichenmarkierung (NotifySelectionChanged()) und
    // das Ende des Edit-Modus zeichnen die ganze Ansicht neu.
    selectionMatch_ = SelectionMatchText();
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    SetBkColor(dc, backgroundColor_);
    SetTextColor(dc, textColor_);
    SetBkMode(dc, OPAQUE);

    // Variable Zeilenhoehe (docs/Decisions.md - Text-Highlighting-Abschnitt,
    // Nachtrag "variable Zeilenhoehe"): statt einer festen Anzahl Zeilen a
    // lineHeightPx_ wird hier zeilenweise die tatsaechliche (ggf. gecachte)
    // Hoehe erfragt und y entsprechend weitergeschoben - die Schleife laeuft
    // bis der sichtbare Bereich gefuellt ist, statt eine vorab bekannte
    // Zeilenanzahl abzuarbeiten. Deckt dadurch auch den vormals separaten
    // "Rest unterhalb der letzten Zeile"-Fall ab (kein eigener Block mehr
    // noetig): sobald keine Zeile mehr da ist, liefert jede weitere
    // Iteration einfach eine leere, lineHeightPx_ hohe Zeile.
    //
    // Text nur rechts der linken Leiste (Phase 6): der Clip-Bereich haelt
    // auch waagerecht gerollten Text und Hervorhebungs-Laeufe von der Leiste
    // fern; die Leiste wird danach ohne Clip darueber gezeichnet.
    const int textLeft = TextLeftPx();
    IntersectClipRect(dc, textLeft, 0, width, height);
    std::vector<std::pair<int, const DisplayLine*>> markers;
    const std::vector<DisplayLine>& active = ActiveLines();
    int lineIndex = topLineIndex_;
    int y = 0;
    if (topRow_ > 0 && lineIndex >= 0 && lineIndex < static_cast<int>(active.size())) {
        // Mit Umbruch: die obersten Teilzeilen der ersten Zeile liegen
        // oberhalb des Fensters.
        y = -topRow_ * LineHeightPx(active[lineIndex], dc);
    }
    while (y < height) {
        const bool hasLine = lineIndex >= 0 && lineIndex < static_cast<int>(active.size());
        if (!hasLine) {
            // Unterhalb der letzten Zeile. DrawStyledRow() (see there) leaves
            // the DC's current colors at whatever its last-drawn run needed -
            // reset explicitly before relying on the ambient DC state here.
            const RECT rowRect{textLeft, y, width, y + lineHeightPx_};
            SetBkColor(dc, backgroundColor_);
            SetTextColor(dc, textColor_);
            ExtTextOutW(dc, 0, y, ETO_OPAQUE, &rowRect, nullptr, 0, nullptr);
            y += std::max(1, lineHeightPx_);
            ++lineIndex;
            continue;
        }
        const DisplayLine& line = active[lineIndex];
        const int rowHeight = std::max(1, LineHeightPx(line, dc));
        const int rows = RowCount(line, dc);
        if (y >= 0) {
            // Markierung mittig auf der (ersten) Textzeile, ohne den
            // zusaetzlichen Zeilenabstand darunter.
            markers.emplace_back(y + (rowHeight - extraLineSpacingPx_) / 2, &line);
        }
        // Variable Zeilenhoehe (#18) und Umbruch (#29): je Zeile so viele
        // Teilzeilen ihrer Hoehe, wie sie hat - gezeichnet nur die sichtbaren.
        // Die Zeile im Edit-Modus erscheint mit ihrem Highlighting (nicht in
        // Markierungsfarbe), dazu Rahmen und markierte Zeichen ([12] Phase 8).
        const bool editing = editKey_ && *editKey_ == line.fileOffset;
        const bool selected =
            !editing && !selection_.Empty() && selection_.Contains(line.fileOffset) && IsSelectableLine(line);
        for (int row = y < 0 ? (-y) / rowHeight : 0; row < rows; ++row) {
            const int rowY = y + row * rowHeight;
            if (rowY >= height) {
                break;
            }
            DrawRow(dc, rowY, line, row, width, selected);
            if (row == 0 && LinePrefixPx(line) > 0) {
                const int textY = verticalAlignment_ == VerticalAlignment::SharedBaseline
                                      ? rowY + LineBaselineOffsetPx(line, dc) - fontAscentPx_
                                      : rowY + (rowHeight - extraLineSpacingPx_ - fontLineHeightPx_) / 2;
                PaintLinePrefix(dc, line, textLeft - (wordWrap_ ? 0 : horizontalScrollPx_), rowY, rowHeight, textY,
                                selected);
            }
        }
        if (editing) {
            PaintEditOverlay(dc, y, line, width, height);
        }
        y += rows * rowHeight;
        ++lineIndex;
    }

    SelectClipRgn(dc, nullptr);
    PaintGutter(dc, height, markers);
    if (gripVisible_ && gripCallback_) {
        PaintGrip(dc);
    }
    SelectObject(dc, oldFont);
}

// Linke Leiste ([12] GUI, Phase 6): Hintergrund, Trennlinie, Abstand zum
// Text und je Zeilenanfang ein Kreis - waagerecht in der Leiste, senkrecht
// auf der (ersten) Textzeile zentriert.
void TextViewBase::PaintGutter(HDC dc, int height,
                               const std::vector<std::pair<int, const DisplayLine*>>& markers) const {
    auto fill = [dc](int left, int right, int bottom, COLORREF color) {
        if (right <= left) {
            return;
        }
        SetBkColor(dc, color);
        const RECT rect{left, 0, right, bottom};
        ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &rect, nullptr, 0, nullptr);
    };
    const AppSettings& settings = CurrentSettings();
    const int gutterWidth = GutterWidthPx();
    fill(0, gutterWidth, height, settings.gutterColor);
    fill(gutterWidth, gutterWidth + kGutterLinePx, height, settings.gutterLineColor);
    fill(gutterWidth + kGutterLinePx, TextLeftPx(), height, backgroundColor_);

    // [20]: konstante Breite und Hoehe; Treffer mit ihrem Symbol.
    const int symbolHeight = std::max(2, settings.markerDiameterPx);
    HFONT numberFont = gutterNumberFont_.Get(gutterUiFont_, symbolHeight);
    for (const auto& [centerY, line] : markers) {
        const GutterSymbol symbol = GutterSymbolOf(*line).value_or(GutterSymbol{});
        PaintGutterSymbol(dc, symbol, gutterWidth / 2, centerY, gutterWidth, symbolHeight, numberFont);
    }
}

void TextViewBase::SetGutterUiFont(HFONT uiFont) {
    gutterUiFont_ = uiFont;
    RefreshGutter();
}

// ---------------------------------------------------------------------------
// Markieren von Zeilen ([12] GUI, Phase 7; docs/Decisions.md #31)
// ---------------------------------------------------------------------------

void TextViewBase::ClearSelection() {
    ExitEditMode();
    ClearFindMark();
    if (selection_.Empty()) {
        return;
    }
    selection_.Clear();
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::SetFindMark(std::int64_t key, FindMarkProvider spans) {
    findMarkKey_ = key;
    findMarkSpans_ = std::move(spans);
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::ClearFindMark() {
    if (!findMarkKey_) {
        return;
    }
    findMarkKey_.reset();
    findMarkSpans_ = nullptr;
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::SelectLineByKey(std::int64_t key, bool keepOthers) {
    ExitEditMode();
    if (findMarkKey_ && (*findMarkKey_ != key || keepOthers)) {
        ClearFindMark();
    }
    const LineSelection::Range line{key, key + 1};
    if (keepOthers) {
        selection_.Add(line);
    } else {
        selection_.Select(line);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewBase::SelectSpanByKeys(std::int64_t fromKey, std::int64_t toKey, bool keepOthers) {
    ExitEditMode();
    ClearFindMark();
    selection_.SelectSpan(LineSelection::Range{fromKey, fromKey + 1}, LineSelection::Range{toKey, toKey + 1},
                          keepOthers);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

RECT TextViewBase::GripRect() const {
    const int width = std::max(40, 6 * charWidthPx_);
    const int height = std::max(8, lineHeightPx_ / 2);
    const int left = TextLeftPx() + (TextAreaWidthPx() - width) / 2;
    return RECT{left, clientHeightPx_ - height - 3, left + width, clientHeightPx_ - 3};
}

void TextViewBase::SetGripVisible(bool visible) {
    if (visible == gripVisible_) {
        return;
    }
    gripVisible_ = visible;
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TextViewBase::PaintGrip(HDC dc) const {
    // Halbtransparent ueber dem Text (AlphaBlend - ein Kind-Fenster selbst
    // kann unter Windows 7 nicht durchscheinend sein), mit drei Rillen.
    const RECT grip = GripRect();
    const int width = grip.right - grip.left;
    const int height = grip.bottom - grip.top;
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    HGDIOBJ old = SelectObject(memory, bitmap);
    const RECT all{0, 0, width, height};
    HBRUSH fill = CreateSolidBrush(RGB(110, 110, 110));
    FillRect(memory, &all, fill);
    DeleteObject(fill);
    HBRUSH line = CreateSolidBrush(RGB(230, 230, 230));
    for (int i = 0; i < 3; ++i) {
        const int x = width / 2 - 8 + i * 7;
        const RECT groove{x, height / 2 - 1, x + 3, height / 2 + 1};
        FillRect(memory, &groove, line);
    }
    DeleteObject(line);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 140, 0};
    AlphaBlend(dc, grip.left, grip.top, width, height, memory, 0, 0, width, height, blend);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

void TextViewBase::SetBusy(bool busy) {
    busy_ = busy;
    if (hwnd_) {
        // Sofort sichtbar, nicht erst bei der naechsten Mausbewegung.
        POINT cursor{};
        GetCursorPos(&cursor);
        if (WindowFromPoint(cursor) == hwnd_) {
            SetCursor(LoadCursorW(nullptr, busy ? IDC_WAIT : IDC_ARROW));
        }
    }
}

void TextViewBase::NotifySelectionChanged() {
    // Eine andere aktuelle Zeile oder der Edit-Modus beenden die
    // Hervorhebung der Fundstelle ([22]).
    if (findMarkKey_) {
        const auto current = selection_.Current();
        if (IsEditing() || !current || current->start != *findMarkKey_) {
            ClearFindMark();
        }
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (selectionChangedCallback_) {
        selectionChangedCallback_();
    }
}

int TextViewBase::LineIndexAtY(int y) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty()) {
        return -1;
    }
    int index = std::clamp(topLineIndex_, 0, static_cast<int>(active.size()) - 1);
    if (y < 0) {
        return index;
    }
    HDC dc = GetDC(hwnd_);
    int lineTop = -topRow_ * LineHeightPx(active[index], dc);
    for (; index < static_cast<int>(active.size()); ++index) {
        const int lineBottom = lineTop + LineTotalHeightPx(active[index], dc);
        if (y < lineBottom) {
            break;
        }
        lineTop = lineBottom;
    }
    ReleaseDC(hwnd_, dc);
    return std::min(index, static_cast<int>(active.size()) - 1);
}

int TextViewBase::LineTopY(int index) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty() || index < 0 || index >= static_cast<int>(active.size())) {
        return 0;
    }
    HDC dc = GetDC(hwnd_);
    int y = 0;
    if (index >= topLineIndex_) {
        y = topLineIndex_ < static_cast<int>(active.size()) ? -topRow_ * LineHeightPx(active[topLineIndex_], dc) : 0;
        // Nur bis knapp unter das Fenster zaehlen - weiter unten ist die
        // genaue Lage egal.
        for (int i = topLineIndex_; i < index && y <= clientHeightPx_; ++i) {
            y += LineTotalHeightPx(active[i], dc);
        }
    } else {
        y = -topRow_ * LineHeightPx(active[topLineIndex_], dc);
        for (int i = topLineIndex_ - 1; i >= index && y >= -clientHeightPx_; --i) {
            y -= LineTotalHeightPx(active[i], dc);
        }
    }
    ReleaseDC(hwnd_, dc);
    return y;
}

LineSelection::Range TextViewBase::LineRangeAt(int index) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    const std::int64_t start = active[index].fileOffset;
    // Ende = Anfang der Folgezeile, sofern geladen - so verschmelzen
    // aneinandergrenzende Markierungen (LineSelection).
    const std::int64_t end = index + 1 < static_cast<int>(active.size()) ? active[index + 1].fileOffset : start + 1;
    return LineSelection::Range{start, std::max(end, start + 1)};
}

int TextViewBase::SelectableIndexFrom(int index, int step) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    for (; index >= 0 && index < static_cast<int>(active.size()); index += step) {
        if (IsSelectableLine(active[index])) {
            return index;
        }
    }
    return -1;
}

void TextViewBase::OnMouseDown(int x, int y, WPARAM keys, bool rightButton) {
    SetFocus(hwnd_);
    if (!rightButton && gripVisible_ && gripCallback_) {
        const RECT grip = GripRect();
        const POINT point{x, y};
        if (PtInRect(&grip, point)) {
            gripDragging_ = true;  // ausklappen beim Loslassen (OnMouseUp()).
            SetCapture(hwnd_);
            return;
        }
    }
    const int index = LineIndexAtY(y);
    const bool shift = (keys & MK_SHIFT) != 0;
    const bool ctrl = (keys & MK_CONTROL) != 0;
    if (IsEditing()) {
        const int editIndex = EditLineIndex();
        const bool onEditLine = editIndex >= 0 && index == editIndex &&
                                y < LineTopY(editIndex) + LineTotalHeightPx(ActiveLines()[editIndex]);
        if (onEditLine) {
            if (rightButton) {
                return;  // Kontextmenue (WM_CONTEXTMENU) mit der Zeichenmarkierung.
            }
            // [12] Rueckfrage 6: Klick setzt das Caret und verwirft alles,
            // Shift+Klick markiert ab dem Anker, Ctrl beginnt einen weiteren
            // Bereich (erst durch Ziehen nicht leer).
            if (!shift && IsTripleClick(x, y)) {
                // [19] Dreifachklick: das Wort bis zum naechsten Whitespace.
                wordClickMs_ = 0;
                SelectEditWord(editIndex, x, y, true, ctrl);
                return;
            }
            wordClickMs_ = 0;
            bool atRowEnd = false;
            const std::size_t pos = EditPosAt(editIndex, x, y, &atRowEnd);
            if (shift) {
                charSelection_.MoveCaret(pos, true);
            } else if (ctrl) {
                charSelection_.BeginAdditional(pos);
            } else {
                charSelection_.Reset(pos);
            }
            editCaretAtRowEnd_ = atRowEnd;
            editDesiredX_ = -1;
            editDragging_ = true;
            dragX_ = x;
            dragY_ = y;
            SetCapture(hwnd_);
            UpdateCaret();
            NotifySelectionChanged();
            return;
        }
        // Klick auf eine andere Zeile beendet den Edit-Modus und wirkt wie
        // in Phase 7 ([12] Rueckfrage 1).
        ExitEditMode();
    }
    if (index < 0 || !IsSelectableLine(ActiveLines()[index])) {
        return;
    }
    const LineSelection::Range line = LineRangeAt(index);
    // "Langsamer Doppelklick" ([12] Rueckfrage 2): zweiter einfacher Klick
    // auf die bereits als einzige markierte Zeile, nach Ablauf der
    // Doppelklickzeit - der Edit-Modus beginnt beim Loslassen, sofern nicht
    // gezogen wurde.
    slowEditPending_ = false;
    if (!rightButton && !shift && !ctrl) {
        const ULONGLONG now = GetTickCount64();
        const std::vector<LineSelection::Range> ranges = selection_.Ranges();
        const bool onlyThisLine = ranges.size() == 1 && ranges.front().start == line.start &&
                                  ranges.front().end <= line.end && selection_.Current() &&
                                  selection_.Current()->start == line.start;
        slowEditPending_ = onlyThisLine && lastClickKey_ == line.start && now - lastClickMs_ > GetDoubleClickTime();
        lastClickKey_ = line.start;
        lastClickMs_ = now;
        clickX_ = x;
        clickY_ = y;
    }
    if (rightButton) {
        // Wie im Explorer: Rechtsklick auf eine nicht markierte Zeile
        // markiert nur sie, auf eine markierte laesst die Markierung stehen.
        if (selection_.Contains(line.start)) {
            return;
        }
        selection_.Select(line);
    } else if (shift) {
        selection_.ExtendTo(line, ctrl);
    } else if (ctrl) {
        if (selection_.Contains(line.start)) {
            selection_.Remove(line);
        } else {
            selection_.Add(line);
        }
    } else {
        selection_.Select(line);
    }
    if (!rightButton) {
        dragging_ = true;
        dragY_ = y;
        SetCapture(hwnd_);
    }
    OnSelectionStarted();
    NotifySelectionChanged();
}

void TextViewBase::OnMouseMove(int x, int y) {
    if (slowEditPending_ && (std::abs(x - clickX_) > GetSystemMetrics(SM_CXDRAG) ||
                             std::abs(y - clickY_) > GetSystemMetrics(SM_CYDRAG))) {
        slowEditPending_ = false;  // gezogen - kein langsamer Doppelklick.
    }
    dragX_ = x;
    dragY_ = y;
    if (editDragging_) {
        // Zeichen markieren; ausserhalb des Fensters rollt der Takt (auch
        // waagerecht ohne Umbruch).
        const bool outside = y < 0 || y >= clientHeightPx_ ||
                             (!wordWrap_ && (x < TextLeftPx() || x >= clientWidthPx_));
        if (outside) {
            SetTimer(hwnd_, kDragTimerId, static_cast<UINT>(CurrentSettings().selectionDragScrollMs), nullptr);
        } else {
            KillTimer(hwnd_, kDragTimerId);
        }
        const int editIndex = EditLineIndex();
        if (editIndex >= 0) {
            bool atRowEnd = false;
            const std::size_t pos = EditPosAt(editIndex, x, y, &atRowEnd);
            MoveEditCaret(pos, true, false, atRowEnd);
        }
        return;
    }
    if (y < 0 || y >= clientHeightPx_) {
        // Ausserhalb des Fensters: automatisch rollen (OnDragTimer()). Erst
        // dort - so laesst sich die oberste/unterste Zeile markieren, ohne
        // dass es unabsichtlich rollt ([12] Phase 7).
        SetTimer(hwnd_, kDragTimerId, static_cast<UINT>(CurrentSettings().selectionDragScrollMs), nullptr);
        return;
    }
    KillTimer(hwnd_, kDragTimerId);
    const int index = LineIndexAtY(y);
    if (index >= 0) {
        ExtendSelectionToIndex(index, true);
    }
}

void TextViewBase::OnDragTimer() {
    if (editDragging_) {
        // Edit-Modus: waagerecht (ohne Umbruch) bzw. senkrecht rollen, das
        // Caret folgt der Maus, auf die Zeile geklemmt.
        const int editIndex = EditLineIndex();
        if (editIndex < 0) {
            KillTimer(hwnd_, kDragTimerId);
            return;
        }
        if (!wordWrap_ && (dragX_ < TextLeftPx() || dragX_ >= clientWidthPx_)) {
            const int distance = dragX_ < TextLeftPx() ? TextLeftPx() - dragX_ : dragX_ - clientWidthPx_ + 1;
            const int step = std::max(1, charWidthPx_) * (1 + distance / std::max(1, charWidthPx_));
            ScrollHorizontalTo(horizontalScrollPx_ + (dragX_ < TextLeftPx() ? -step : step));
        }
        if (dragY_ < 0 || dragY_ >= clientHeightPx_) {
            ScrollVerticalTo(StepRows(TopPos(), dragY_ < 0 ? -1 : 1));
        }
        const int x = std::clamp(dragX_, TextLeftPx(), std::max(TextLeftPx(), clientWidthPx_ - 1));
        const int y = std::clamp(dragY_, 0, std::max(0, clientHeightPx_ - 1));
        bool atRowEnd = false;
        const std::size_t pos = EditPosAt(editIndex, x, y, &atRowEnd);
        MoveEditCaret(pos, true, false, atRowEnd);
        return;
    }
    if (!dragging_) {
        KillTimer(hwnd_, kDragTimerId);
        return;
    }
    const bool up = dragY_ < 0;
    const int distance = up ? -dragY_ : dragY_ - clientHeightPx_ + 1;
    if (distance <= 0) {
        KillTimer(hwnd_, kDragTimerId);
        return;
    }
    // Schneller, je weiter die Maus ueber den Rand hinaus gezogen wird -
    // quadratisch, siehe kDragMaxRowsPerTick.
    const long long rows = distance / std::max(1, lineHeightPx_);
    const int rowsPerTick = static_cast<int>(std::clamp<long long>(1 + rows + rows * rows / 4, 1, kDragMaxRowsPerTick));
    ScrollVerticalTo(StepRows(TopPos(), up ? -rowsPerTick : rowsPerTick));
    const int index = up ? LineIndexAtY(0) : LineIndexAtY(clientHeightPx_ - 1);
    if (index >= 0) {
        ExtendSelectionToIndex(index, true);
    }
}

void TextViewBase::EndDrag() {
    dragging_ = false;
    editDragging_ = false;
    KillTimer(hwnd_, kDragTimerId);
}

void TextViewBase::OnMouseUp() {
    if (gripDragging_) {
        gripDragging_ = false;
        ReleaseCapture();
        POINT cursor{};
        GetCursorPos(&cursor);
        ScreenToClient(hwnd_, &cursor);
        if (gripCallback_) {
            gripCallback_(cursor.y);
        }
        return;
    }
    const bool slowEdit = slowEditPending_ && dragging_;
    slowEditPending_ = false;
    if (dragging_ || editDragging_) {
        ReleaseCapture();  // -> WM_CAPTURECHANGED -> EndDrag().
    }
    if (slowEdit) {
        const int index = LineIndexAtY(clickY_);
        if (index >= 0 && IsSelectableLine(ActiveLines()[index])) {
            EnterEditMode(index, 0);
            charSelection_.Reset(EditPosAt(index, clickX_, clickY_, &editCaretAtRowEnd_));
            UpdateCaret();
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }
}

void TextViewBase::OnDoubleClick(int x, int y, WPARAM keys) {
    SetFocus(hwnd_);
    const int index = LineIndexAtY(y);
    if (index < 0 || !IsSelectableLine(ActiveLines()[index]) ||
        y >= LineTopY(index) + LineTotalHeightPx(ActiveLines()[index])) {
        return;
    }
    if (IsEditing() && index == EditLineIndex()) {
        // [19] Doppelklick im Edit-Modus: das Wort bis zu den Trennzeichen.
        SelectEditWord(index, x, y, false, (keys & MK_CONTROL) != 0);
        wordClickMs_ = GetTickCount64();
        wordClickX_ = x;
        wordClickY_ = y;
        return;
    }
    // Das Caret direkt an der geklickten Stelle ([12] Phase 8).
    EnterEditMode(index, 0);
    charSelection_.Reset(EditPosAt(index, x, y, &editCaretAtRowEnd_));
    UpdateCaret();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool TextViewBase::IsTripleClick(int x, int y) const {
    return wordClickMs_ != 0 && GetTickCount64() - wordClickMs_ <= GetDoubleClickTime() &&
           std::abs(x - wordClickX_) <= GetSystemMetrics(SM_CXDOUBLECLK) / 2 &&
           std::abs(y - wordClickY_) <= GetSystemMetrics(SM_CYDOUBLECLK) / 2;
}

void TextViewBase::SelectEditWord(int index, int x, int y, bool whitespaceOnly, bool additional) {
    const DisplayLine& line = ActiveLines()[index];
    const std::size_t pos = EditPosAt(index, x, y, nullptr);
    const linecaret::SeparatorTest separator =
        whitespaceOnly ? linecaret::SeparatorTest([](wchar_t c) { return iswspace(c) != 0; })
        : wordSeparator_ ? wordSeparator_
                         : linecaret::SeparatorTest([](wchar_t c) { return c == L' ' || c == L'\t'; });
    const auto [start, end] = linecaret::WordRangeAt(line.text, pos, separator);
    if (additional) {
        charSelection_.BeginAdditional(start);
    } else {
        charSelection_.Reset(start);
    }
    // Caret am Wortende - bei Umbruch am Ende der Teilzeile des Worts.
    MoveEditCaret(end, true, false, true);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewBase::ExtendSelectionToIndex(int index, bool keepOthers) {
    const int selectable = SelectableIndexFrom(index, 1) >= 0 ? SelectableIndexFrom(index, 1) : SelectableIndexFrom(index, -1);
    if (selectable < 0) {
        return;
    }
    const LineSelection::Range line = LineRangeAt(selectable);
    const auto current = selection_.Current();
    if (current && current->start == line.start) {
        return;
    }
    selection_.ExtendTo(line, keepOthers);
    NotifySelectionChanged();
}

void TextViewBase::ExtendSelectionBy(int delta, bool keepOthers) {
    const auto current = selection_.Current();
    const std::vector<DisplayLine>& active = ActiveLines();
    if (!current || active.empty()) {
        return;
    }
    int index = FindLineIndexForOffset(active, current->start);
    const int step = delta > 0 ? 1 : -1;
    for (int moved = 0; moved != delta;) {
        const int next = SelectableIndexFrom(index + step, step);
        if (next < 0) {
            break;
        }
        index = next;
        moved += step;
    }
    OnSelectionStarted();
    selection_.ExtendTo(LineRangeAt(index), keepOthers);
    EnsureLineVisible(index);
    NotifySelectionChanged();
}

void TextViewBase::MoveCurrentLineBy(int delta) {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty()) {
        return;
    }
    const auto current = selection_.Current();
    int index = -1;
    if (current) {
        index = FindLineIndexForOffset(active, current->start);
        if (active[index].fileOffset != current->start) {
            index = -1;  // nicht (mehr) geladen - wie ohne aktuelle Zeile.
        }
    }
    if (index < 0) {
        // Ohne (geladene) aktuelle Zeile: die oberste sichtbare - der erste
        // Tastendruck markiert sie nur.
        const int top = std::clamp(topLineIndex_, 0, static_cast<int>(active.size()) - 1);
        index = SelectableIndexFrom(top, 1) >= 0 ? SelectableIndexFrom(top, 1) : SelectableIndexFrom(top, -1);
        delta = 0;
        if (index < 0) {
            return;
        }
    }
    const int step = delta > 0 ? 1 : -1;
    for (int moved = 0; moved != delta;) {
        const int next = SelectableIndexFrom(index + step, step);
        if (next < 0) {
            break;
        }
        index = next;
        moved += step;
    }
    OnSelectionStarted();
    selection_.Select(LineRangeAt(index));
    EnsureLineVisible(index);
    NotifySelectionChanged();
}

// ---------------------------------------------------------------------------
// Edit-Modus einer Zeile ([12] GUI, Phase 8; docs/Decisions.md #32)
// ---------------------------------------------------------------------------

void TextViewBase::EnterEditMode(int index, std::size_t caret) {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (index < 0 || index >= static_cast<int>(active.size())) {
        return;
    }
    // Eine Markierung ueber diese Zeile hinaus wird verworfen ([12]).
    selection_.Select(LineRangeAt(index));
    editKey_ = active[index].fileOffset;
    charSelection_.Reset(std::min(caret, active[index].text.size()));
    editCaretAtRowEnd_ = false;
    editDesiredX_ = -1;
    slowEditPending_ = false;
    // Haelt in der Hauptansicht das Folgen an (Rueckfrage 4) - die Zeile
    // wird ueber ihren fileOffset wiedergefunden, auch nach dem Wechsel in
    // den Manual-Puffer.
    OnSelectionStarted();
    EnsureCaretVisible();
    UpdateCaret();
    NotifySelectionChanged();
}

bool TextViewBase::EnterEditModeAt(std::int64_t lineStart) {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty() || lineStart < active.front().fileOffset || lineStart > active.back().fileOffset) {
        return false;
    }
    int index = FindLineIndexForOffset(active, lineStart);
    if (active[index].fileOffset != lineStart) {
        return false;
    }
    index = SelectableIndexFrom(index, -1) >= 0 ? SelectableIndexFrom(index, -1) : SelectableIndexFrom(index, 1);
    if (index < 0) {
        return false;
    }
    EnterEditMode(index, 0);
    return true;
}

void TextViewBase::ExitEditMode() {
    if (!editKey_) {
        return;
    }
    editKey_.reset();
    editDragging_ = false;
    if (caretHeight_ > 0) {
        DestroyCaret();
        caretHeight_ = 0;
    }
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

int TextViewBase::EditLineIndex() const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (!editKey_ || active.empty()) {
        return -1;
    }
    const int index = FindLineIndexForOffset(active, *editKey_);
    return active[index].fileOffset == *editKey_ ? index : -1;
}

std::optional<std::wstring> TextViewBase::EditLineText() const {
    const int index = EditLineIndex();
    if (index < 0) {
        return std::nullopt;
    }
    return ActiveLines()[index].text;
}

const std::vector<int>& TextViewBase::EditCharX(const DisplayLine& line) const {
    // Neu messen, wenn sich Zeile, Laenge (die noch wachsende letzte Zeile)
    // oder die Darstellung (Schrift, Highlighting - wrapGeneration_) geaendert
    // haben.
    if (editCharXKey_ != line.fileOffset || editCharXSize_ != line.text.size() ||
        editCharXGeneration_ != wrapGeneration_ || editCharX_.size() != line.text.size() + 1) {
        HDC dc = GetDC(hwnd_);
        const std::vector<int> widths = MeasureCharWidths(line, dc);
        ReleaseDC(hwnd_, dc);
        editCharX_.assign(line.text.size() + 1, 0);
        for (std::size_t i = 0; i < widths.size(); ++i) {
            editCharX_[i + 1] = editCharX_[i] + widths[i];
        }
        editCharXKey_ = line.fileOffset;
        editCharXSize_ = line.text.size();
        editCharXGeneration_ = wrapGeneration_;
    }
    return editCharX_;
}

std::vector<std::size_t> TextViewBase::EditBreaks(const DisplayLine& line) const {
    if (!wordWrap_) {
        return {};
    }
    EnsureWrapCached(line, nullptr);
    return line.wrapBreaks;
}

std::size_t TextViewBase::EditCaretRow(const DisplayLine& line, std::size_t pos, bool atRowEnd) const {
    const std::vector<std::size_t> breaks = EditBreaks(line);
    std::size_t row = linecaret::RowOf(breaks, std::min(pos, line.text.size()));
    // Genau an einer Umbruchstelle: Ende der vorigen dargestellten Zeile statt
    // Anfang der folgenden (End bei Umbruch, Klick hinter das Teilzeilenende).
    if (atRowEnd && row > 0 && breaks[row - 1] == pos) {
        --row;
    }
    return row;
}

int TextViewBase::EditRowX(const DisplayLine& line, std::size_t pos, bool atRowEnd) const {
    const std::vector<int>& charX = EditCharX(line);
    const std::vector<std::size_t> breaks = EditBreaks(line);
    pos = std::min(pos, line.text.size());
    const std::size_t row = EditCaretRow(line, pos, atRowEnd);
    return (row > 0 ? wrapIndentPx_ : 0) + charX[pos] - charX[linecaret::RowStart(breaks, row)];
}

std::size_t TextViewBase::EditPosNearX(const DisplayLine& line, std::size_t row, int rowX, bool* atRowEnd) const {
    const std::vector<int>& charX = EditCharX(line);
    const std::vector<std::size_t> breaks = EditBreaks(line);
    const std::size_t start = linecaret::RowStart(breaks, row);
    // Bis hinter das letzte Zeichen dieser dargestellten Zeile - bei einer
    // Folgezeile ist das die Umbruchstelle, angezeigt am Ende dieser Zeile.
    const std::size_t last = row < breaks.size() ? breaks[row] : line.text.size();
    const int target = rowX - (row > 0 ? wrapIndentPx_ : 0) + charX[start];
    // Die Grenze zwischen zwei Positionen liegt in der Mitte des Zeichens.
    std::size_t pos = start;
    while (pos < last) {
        const std::size_t next = linecaret::NextChar(line.text, pos);
        if (next > last || target < (charX[pos] + charX[next]) / 2) {
            break;
        }
        pos = next;
    }
    if (atRowEnd) {
        *atRowEnd = row < breaks.size() && pos == breaks[row];
    }
    return pos;
}

std::size_t TextViewBase::EditPosAt(int index, int x, int y, bool* atRowEnd) const {
    const DisplayLine& line = ActiveLines()[index];
    const int rowHeight = std::max(1, LineHeightPx(line));
    const int rows = RowCount(line);
    const int row = std::clamp((y - LineTopY(index)) / rowHeight - (y < LineTopY(index) ? 1 : 0), 0, rows - 1);
    const int rowX = x - TextLeftPx() - LinePrefixPx(line) + (wordWrap_ ? 0 : horizontalScrollPx_);
    return EditPosNearX(line, static_cast<std::size_t>(row), rowX, atRowEnd);
}

bool TextViewBase::OnEditKey(WPARAM key, bool shift, bool ctrl) {
    const int index = EditLineIndex();
    if (index < 0) {
        return false;
    }
    const DisplayLine& line = ActiveLines()[index];
    const std::wstring& text = line.text;
    const std::size_t caret = std::min(charSelection_.Caret(), text.size());
    const linecaret::SeparatorTest separator =
        wordSeparator_ ? wordSeparator_ : [](wchar_t c) { return c == L' ' || c == L'\t'; };
    switch (key) {
        case VK_LEFT:
            MoveEditCaret(ctrl ? linecaret::PrevWordStart(text, caret, separator) : linecaret::PrevChar(text, caret),
                          shift, false);
            return true;
        case VK_RIGHT:
            MoveEditCaret(ctrl ? linecaret::NextWordStart(text, caret, separator) : linecaret::NextChar(text, caret),
                          shift, false);
            return true;
        case VK_HOME:
        case VK_END: {
            // [12] Phase 8 (Nachtrag): Ctrl+Pos1/Ende gehen im Edit-Modus an
            // Anfang/Ende der Textzeile, nicht der Datei. Ohne Ctrl bei Umbruch
            // an Anfang/Ende der dargestellten Zeile des Carets, sonst ebenfalls
            // der Textzeile. Shift markiert jeweils mit.
            const bool home = key == VK_HOME;
            if (ctrl || !wordWrap_) {
                MoveEditCaret(home ? 0 : text.size(), shift, false);
                return true;
            }
            const std::vector<std::size_t> breaks = EditBreaks(line);
            const std::size_t row = EditCaretRow(line, caret, editCaretAtRowEnd_);
            if (home) {
                MoveEditCaret(linecaret::RowStart(breaks, row), shift, false);
            } else if (row < breaks.size()) {
                MoveEditCaret(breaks[row], shift, false, /*atRowEnd=*/true);
            } else {
                MoveEditCaret(text.size(), shift, false);
            }
            return true;
        }
        case VK_UP:
        case VK_DOWN: {
            // Nur bei Umbruch in die dargestellte Zeile darueber/darunter, an
            // gleicher waagerechter Position; die Zeile wird nie verlassen.
            const std::vector<std::size_t> breaks = EditBreaks(line);
            const std::size_t row = EditCaretRow(line, caret, editCaretAtRowEnd_);
            const bool up = key == VK_UP;
            if ((up && row == 0) || (!up && row >= breaks.size())) {
                return true;
            }
            if (editDesiredX_ < 0) {
                editDesiredX_ = EditRowX(line, caret, editCaretAtRowEnd_);
            }
            bool atRowEnd = false;
            const std::size_t pos = EditPosNearX(line, up ? row - 1 : row + 1, editDesiredX_, &atRowEnd);
            MoveEditCaret(pos, shift, true, atRowEnd);
            return true;
        }
        case 'A':
            if (!ctrl) {
                return false;
            }
            return SelectAllEditText();  // Ctrl+A: die ganze Zeile.
        default:
            return false;
    }
}

bool TextViewBase::SelectAllEditText() {
    const int index = IsEditing() ? EditLineIndex() : -1;
    if (index < 0) {
        return false;
    }
    charSelection_.SelectAll(ActiveLines()[index].text.size());
    editCaretAtRowEnd_ = false;
    EnsureCaretVisible();
    UpdateCaret();
    NotifySelectionChanged();
    return true;
}

void TextViewBase::MoveEditCaret(std::size_t pos, bool extend, bool keepDesiredX, bool atRowEnd) {
    charSelection_.MoveCaret(pos, extend);
    editCaretAtRowEnd_ = atRowEnd;
    if (!keepDesiredX) {
        editDesiredX_ = -1;
    }
    EnsureCaretVisible();
    UpdateCaret();
    NotifySelectionChanged();
}

void TextViewBase::EnsureCaretVisible() {
    const int index = EditLineIndex();
    if (index < 0) {
        return;
    }
    const DisplayLine& line = ActiveLines()[index];
    const std::size_t caret = std::min(charSelection_.Caret(), line.text.size());
    const int rowHeight = std::max(1, LineHeightPx(line));
    const int row = static_cast<int>(EditCaretRow(line, caret, editCaretAtRowEnd_));
    // Senkrecht: die dargestellte Zeile des Carets ins Fenster rollen.
    const int rowTop = LineTopY(index) + row * rowHeight;
    if (rowTop < 0) {
        ScrollVerticalTo(ScrollPos{index, wordWrap_ ? row : 0});
    } else if (rowTop + rowHeight > clientHeightPx_) {
        const int rowsFitting = std::max(1, clientHeightPx_ / rowHeight);
        ScrollVerticalTo(StepRows(ScrollPos{index, wordWrap_ ? row : 0}, -(rowsFitting - 1)));
    }
    // Waagerecht (ohne Umbruch): mit etwas Abstand zum Rand.
    if (!wordWrap_) {
        const int x = LinePrefixPx(line) + EditCharX(line)[caret];
        const int margin = 4 * std::max(1, charWidthPx_);
        const int area = TextAreaWidthPx();
        if (x < horizontalScrollPx_) {
            ScrollHorizontalTo(std::max(0, x - margin));
        } else if (x > horizontalScrollPx_ + area - 2) {
            ScrollHorizontalTo(x - area + margin);
        }
    }
}

void TextViewBase::UpdateCaret() {
    if (!hwnd_ || GetFocus() != hwnd_) {
        return;
    }
    const int index = EditLineIndex();
    if (!IsEditing() || index < 0) {
        if (caretHeight_ > 0) {
            DestroyCaret();
            caretHeight_ = 0;
        }
        return;
    }
    const DisplayLine& line = ActiveLines()[index];
    const int rowHeight = std::max(1, LineHeightPx(line) - extraLineSpacingPx_);
    if (caretHeight_ != rowHeight) {
        if (caretHeight_ > 0) {
            DestroyCaret();
        }
        CreateCaret(hwnd_, nullptr, 2, rowHeight);
        caretHeight_ = rowHeight;
        ShowCaret(hwnd_);
    }
    const std::size_t caret = std::min(charSelection_.Caret(), line.text.size());
    const int row = static_cast<int>(EditCaretRow(line, caret, editCaretAtRowEnd_));
    const int x = TextLeftPx() + LinePrefixPx(line) + EditRowX(line, caret, editCaretAtRowEnd_) -
                  (wordWrap_ ? 0 : horizontalScrollPx_);
    const int y = LineTopY(index) + row * std::max(1, LineHeightPx(line));
    const bool visible = x >= TextLeftPx() && x < clientWidthPx_ && y + rowHeight > 0 && y < clientHeightPx_;
    SetCaretPos(visible ? x : -100, visible ? y : -100);
}

void TextViewBase::PaintEditOverlay(HDC dc, int lineY, const DisplayLine& line, int width, int height) {
    const bool focused = GetFocus() == hwnd_;
    const int rowHeight = std::max(1, LineHeightPx(line, dc));
    const int rows = RowCount(line, dc);
    const int textLeft = TextLeftPx() + LinePrefixPx(line);
    const std::vector<int>& charX = EditCharX(line);
    const std::vector<std::size_t> breaks = EditBreaks(line);
    const std::vector<CharSelection::Range> ranges = charSelection_.Ranges();
    const std::vector<StyledSegment>& segments = SegmentsOf(line);

    // Markierte Zeichen: je dargestellte Zeile und Bereich die betroffenen
    // Laeufe in ihrer Schrift, in den Markierungsfarben (ohne Fokus heller).
    const COLORREF background = SelectionBackground(focused, backgroundColor_);
    const COLORREF foreground = SelectionForeground(focused, textColor_);
    const int baselineOffset = LineBaselineOffsetPx(line, dc);
    for (int row = 0; row < rows; ++row) {
        const int rowY = lineY + row * rowHeight;
        if (rowY + rowHeight <= 0 || rowY >= height) {
            continue;
        }
        const std::size_t rowStart = linecaret::RowStart(breaks, static_cast<std::size_t>(row));
        const std::size_t rowEnd = static_cast<std::size_t>(row) < breaks.size() ? breaks[static_cast<std::size_t>(row)]
                                                                                : line.text.size();
        const int rowOriginX = textLeft + (row > 0 ? wrapIndentPx_ : 0) - charX[rowStart] -
                               (wordWrap_ ? 0 : horizontalScrollPx_);
        for (const CharSelection::Range& range : ranges) {
            const std::size_t from = std::max(range.start, rowStart);
            const std::size_t to = std::min(range.end, rowEnd);
            if (from >= to) {
                continue;
            }
            ForEachRun(line.text, segments, [&](std::size_t runStart, std::size_t runLength, const HighlightStyle& style) {
                const std::size_t a = std::max(from, runStart);
                const std::size_t b = std::min(to, runStart + runLength);
                if (a >= b) {
                    return;
                }
                HGDIOBJ oldFont = SelectObject(dc, ResolveFont(style));
                TEXTMETRICW metrics{};
                GetTextMetricsW(dc, &metrics);
                const int runY = verticalAlignment_ == VerticalAlignment::SharedBaseline
                                     ? rowY + baselineOffset - static_cast<int>(metrics.tmAscent)
                                     : rowY + (rowHeight - static_cast<int>(metrics.tmHeight)) / 2;
                const bool letterSpaced =
                    HasDecoration(style.decoration.value_or(baseDecoration_), Decoration::LetterSpaced);
                if (letterSpaced) {
                    SetTextCharacterExtra(dc, MulDiv(charWidthPx_, 1, 2));
                }
                const RECT box{rowOriginX + charX[a], rowY, rowOriginX + charX[b], rowY + rowHeight};
                SetBkColor(dc, background);
                SetTextColor(dc, foreground);
                DrawPiece(dc, box.left, runY, ETO_OPAQUE | ETO_CLIPPED, &box, line.text.c_str() + a, b - a,
                          /*selectionColors=*/true, charX[a]);
                if (letterSpaced) {
                    SetTextCharacterExtra(dc, 0);
                }
                SelectObject(dc, oldFont);
            });
        }
    }

    // Rahmen um alle dargestellten Zeilen der Edit-Zeile.
    HBRUSH frame = CreateSolidBrush(GetSysColor(focused ? COLOR_HIGHLIGHT : COLOR_BTNSHADOW));
    const int outlineLeft = TextLeftPx() + std::max(0, LinePrefixPx(line) - (wordWrap_ ? 0 : horizontalScrollPx_));
    const RECT outline{outlineLeft, lineY, width, lineY + rows * rowHeight - extraLineSpacingPx_};
    FrameRect(dc, &outline, frame);
    DeleteObject(frame);
}

TextViewBase::ScrollPos TextViewBase::CenteredTopPos(int index) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (index < 0 || index >= static_cast<int>(active.size())) {
        return ScrollPos{std::max(index, 0), 0};
    }
    // Platz oberhalb der (ersten Teil-)Zeile: die Haelfte dessen, was neben
    // ihr bleibt - so viele Teilzeilen davor, wie hineinpassen.
    const int budget = (clientHeightPx_ - LineHeightPx(active[index])) / 2;
    ScrollPos pos{index, 0};
    int above = 0;
    while (true) {
        const ScrollPos previous = StepRows(pos, -1);
        if (previous.line < 0) {
            break;
        }
        const int height = LineHeightPx(active[previous.line]);
        if (above + height > budget) {
            break;
        }
        above += height;
        pos = previous;
    }
    return pos;
}

bool TextViewBase::IsLineVisible(int index) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (index < 0 || index >= static_cast<int>(active.size())) {
        return false;
    }
    const int top = LineTopY(index);
    return top >= 0 && top + LineTotalHeightPx(active[index]) <= clientHeightPx_;
}

void TextViewBase::ShowIndexCentered(int index) {
    if (IsLineVisible(index)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    ScrollVerticalTo(CenteredTopPos(index));
}

TextViewBase::ScrollPos TextViewBase::ContextTopPos(int index, int contextLines) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (index < 0 || index >= static_cast<int>(active.size())) {
        return ScrollPos{std::max(index, 0), 0};
    }
    // Platz oberhalb: was neben der GANZEN Zeile bleibt (eine umbrochene
    // Zeile soll moeglichst vollstaendig sichtbar sein); passt sie selbst
    // nicht, steht sie oben. Teilzeilenweise zurueck, hoechstens bis zum
    // Anfang der `contextLines`-ten Zeile darueber - von der obersten
    // Kontextzeile sind ggf. nur ihre unteren Teilzeilen zu sehen.
    const int budget = clientHeightPx_ - LineTotalHeightPx(active[index]);
    const int firstContextLine = index - std::max(contextLines, 0);
    ScrollPos pos{index, 0};
    int above = 0;
    while (true) {
        const ScrollPos previous = StepRows(pos, -1);
        if (previous.line < 0 || previous.line < firstContextLine) {
            break;
        }
        const int height = LineHeightPx(active[previous.line]);
        if (above + height > budget) {
            break;
        }
        above += height;
        pos = previous;
    }
    return pos;
}

bool TextViewBase::IsLineStartVisible(int index) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (index < 0 || index >= static_cast<int>(active.size())) {
        return false;
    }
    const int top = LineTopY(index);
    return top >= 0 && top + LineHeightPx(active[index]) <= clientHeightPx_;
}

void TextViewBase::ShowIndexWithContext(int index, int contextLines) {
    if (IsLineStartVisible(index)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    ScrollVerticalTo(ContextTopPos(index, contextLines));
}

void TextViewBase::EnsureLineVisible(int index) {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (index < 0 || index >= static_cast<int>(active.size())) {
        return;
    }
    const int top = LineTopY(index);
    const int height = LineTotalHeightPx(active[index]);
    if (top < 0 || height >= clientHeightPx_) {
        ScrollVerticalTo(ScrollPos{index, 0});
    } else if (top + height > clientHeightPx_) {
        // Unten abschliessend: so weit rollen, dass die Zeile ganz unten steht.
        ScrollVerticalTo(FindTopPosForBottom(clientHeightPx_, index));
    }
}

bool TextViewBase::FontKey::operator<(const FontKey& other) const {
    if (family != other.family) return family < other.family;
    if (pointSizeTenths != other.pointSizeTenths) return pointSizeTenths < other.pointSizeTenths;
    return static_cast<unsigned>(decoration) < static_cast<unsigned>(other.decoration);
}

// Text-Highlighting-Rendering (docs/Decisions.md - neuer Abschnitt fuer
// dieses Feature): loest eine (weiterhin optional-feldige) HighlightStyle in
// ein konkretes HFONT auf. Ein Segment, das weder Schriftart noch -groesse
// noch Auszeichnung setzt (der haeufige Fall - nur eine Farbe wird
// hervorgehoben), braucht keine eigene Schriftart und bekommt direkt font_
// zurueck, statt unnoetig den Cache zu befuellen.
HFONT TextViewBase::ResolveFont(const HighlightStyle& style) const {
    if (!style.fontFamily && !style.fontSize && !style.decoration) {
        return font_;
    }
    // font_ dient als Basis (Face-Fallback-Kette, Qualitaet) fuer alles, was
    // eine Regel offenlaesst - kein EnsureFont()-Aufruf hier noetig/erlaubt
    // (diese Methode ist const, EnsureFont() aendert echten Zustand, kein
    // reiner Cache): font_ ist zu diesem Zeitpunkt immer schon gueltig, da
    // die abgeleitete Klasse EnsureFont() als ersten Schritt ihrer Zeilenuebergabe aufruft, bevor
    // ueberhaupt eine DisplayLine existieren kann, die hierher fuehrt.
    LOGFONTW baseLogFont{};
    GetObjectW(font_, sizeof(baseLogFont), &baseLogFont);

    // Relativ zur aktuell eingestellten Groesse (Phase 4: per Symbolleiste
    // aenderbar), nicht mehr zur festen Standardgroesse.
    float pointSize = static_cast<float>(fontPointSize_);
    if (style.fontSize) {
        if (style.fontSize->kind == FontSizeSpec::Kind::Absolute) {
            pointSize = style.fontSize->absolutePoints;
        } else {
            // [10]: drei Abstufungen je Richtung, je 10% - relativeSteps ist
            // negativ (kleiner) oder positiv (groesser).
            pointSize = fontPointSize_ * (1.0f + 0.10f * style.fontSize->relativeSteps);
        }
    }

    FontKey key;
    key.family = style.fontFamily.value_or(std::wstring(baseLogFont.lfFaceName));
    key.pointSizeTenths = static_cast<int>(pointSize * 10.0f + 0.5f);
    key.decoration = style.decoration.value_or(baseDecoration_);

    if (auto it = highlightFontCache_.find(key); it != highlightFontCache_.end()) {
        return it->second;
    }

    LOGFONTW logFont = baseLogFont;
    wcsncpy_s(logFont.lfFaceName, key.family.c_str(), LF_FACESIZE - 1);
    HDC screenDc = GetDC(nullptr);
    logFont.lfHeight = -MulDiv(static_cast<int>(pointSize + 0.5f), GetDeviceCaps(screenDc, LOGPIXELSY), 72);
    ReleaseDC(nullptr, screenDc);
    logFont.lfWeight = HasDecoration(key.decoration, Decoration::Bold) ? FW_BOLD : FW_NORMAL;
    logFont.lfItalic = HasDecoration(key.decoration, Decoration::Italic) ? TRUE : FALSE;
    logFont.lfUnderline = HasDecoration(key.decoration, Decoration::Underline) ? TRUE : FALSE;
    // DoubleStrikethrough hat keine LOGFONT-Entsprechung (GDI kennt nur einen
    // einzelnen Strikeout) - wird stattdessen manuell in DrawStyledLine()
    // nachgezeichnet.
    logFont.lfStrikeOut = HasDecoration(key.decoration, Decoration::Strikethrough) ? TRUE : FALSE;

    HFONT hfont = CreateFontIndirectW(&logFont);
    highlightFontCache_[key] = hfont;
    return hfont;
}

// Zeichnet eine Zeile mit mindestens einem Format-Segment ([10] - Text
// Highlighting). Zwischen/vor/nach den Segmenten liegender Text wird mit
// einer leeren HighlightStyle (= font_/textColor_/backgroundColor_)
// gezeichnet - das ist exakt das Verhalten des Fast-Path fuer eine ganz
// unstilisierte Zeile, nur run-weise statt in einem Aufruf.
//
// Vertikale Ausrichtung (VerticalAlignment, siehe Header) haengt vom
// aktuellen Modus ab:
// - SharedBaseline (Standard laut [10]): jeder Lauf wird so verschoben,
//   dass sein eigener Ascent (TEXTMETRICW::tmAscent seiner jeweiligen
//   Schriftart) auf denselben y-Wert faellt wie LineBaselineOffsetPx()
//   dieser Zeile - dadurch teilen sich unterschiedlich grosse/schriftige
//   Laeufe in derselben Zeile eine gemeinsame Grundlinie.
// - Centered: kein Grundlinien-Ausgleich - jeder Lauf wird bezogen auf
//   sein EIGENES tmHeight in der (durch das groesste tmHeight der Zeile
//   bestimmten) Box zentriert; siehe EnsureLineMetricsCached()'s
//   Centered-Zweig.
// Die Zeilenhoehe selbst ist in beiden Faellen LineHeightPx() dieser Zeile
// (variable Zeilenhoehe, docs/Decisions.md - Text-Highlighting-Abschnitt,
// Nachtrag "variable Zeilenhoehe") - nicht mehr die feste lineHeightPx_ der
// Standardschrift; fuer eine unstilisierte oder nur farblich hervorgehobene
// Zeile ist das Ergebnis in jedem Modus trotzdem identisch zu
// lineHeightPx_ (siehe EnsureLineMetricsCached()'s Fast-Path).
void TextViewBase::DrawRow(HDC dc, int y, const DisplayLine& line, int row, int width, bool selected) {
    const int rowHeight = LineHeightPx(line, dc);
    const int textLeft = TextLeftPx();
    std::size_t start = 0;
    std::size_t end = line.text.size();
    const int prefix = LinePrefixPx(line);
    int x = textLeft + prefix - horizontalScrollPx_;
    if (wordWrap_) {
        EnsureWrapCached(line, dc);
        if (row > 0) {
            start = line.wrapBreaks[static_cast<std::size_t>(row) - 1];
        }
        if (static_cast<std::size_t>(row) < line.wrapBreaks.size()) {
            end = line.wrapBreaks[static_cast<std::size_t>(row)];
        }
        x = textLeft + prefix + (row > 0 ? wrapIndentPx_ : 0);
    }
    // [24] Phase 6: wo diese Teilzeile im Zeilentext beginnt (Tabstopps).
    const int origin = wordWrap_ ? RowOrigin(line, row) : 0;
    if (selected) {
        // Markierte Zeile ([12] Phase 7, Rueckfrage 5): Systemfarben ueber die
        // volle Zeile, das Highlighting tritt zurueck - ohne Fokus heller
        // (SelectionBackground()).
        // In der Grundschrift, auf deren Grundlinie innerhalb der (ggf. durch
        // Hervorhebungs-Schriften hoeheren) Zeile.
        const bool focused = GetFocus() == hwnd_;
        const RECT rowRect{textLeft, y, width, y + rowHeight};
        SetBkColor(dc, SelectionBackground(focused, backgroundColor_));
        SetTextColor(dc, SelectionForeground(focused, textColor_));
        const int baselineY = verticalAlignment_ == VerticalAlignment::SharedBaseline
                                  ? y + LineBaselineOffsetPx(line, dc) - fontAscentPx_
                                  : y + (rowHeight - extraLineSpacingPx_ - fontLineHeightPx_) / 2;
        DrawPiece(dc, x, baselineY, ETO_OPAQUE | ETO_CLIPPED, &rowRect, line.text.c_str() + start, end - start,
                  /*selectionColors=*/true, origin);
        if (end == line.text.size()) {
            DrawLineEnd(dc, x + PieceWidth(dc, line.text.c_str() + start, end - start, origin), baselineY, line,
                        rowRect, /*selectionColors=*/true);
        }
        if (findMarkKey_ && *findMarkKey_ == line.fileOffset && findMarkSpans_) {
            // [22] Fundstellen der Suche in der Trefferzeile: normale
            // Textfarbe auf eigenem Hintergrund, in der Grundschrift.
            SetBkColor(dc, CurrentSettings().findMatchBackground);
            SetTextColor(dc, textColor_);
            for (const MatchSpan& span : findMarkSpans_(line.text)) {
                const std::size_t from = std::max(span.start, start);
                const std::size_t to = std::min(span.start + span.length, end);
                if (from >= to) {
                    continue;
                }
                const int before = PieceWidth(dc, line.text.c_str() + start, from - start, origin);
                const int extent = PieceWidth(dc, line.text.c_str() + from, to - from, origin + before);
                const int spanX = x + before;
                RECT spanRect{std::max<int>(spanX, textLeft), y, std::min<int>(spanX + extent, width), y + rowHeight};
                if (spanRect.left < spanRect.right) {
                    DrawPiece(dc, spanX, baselineY, ETO_OPAQUE | ETO_CLIPPED, &spanRect, line.text.c_str() + from,
                              to - from, /*selectionColors=*/true);
                }
            }
        }
        return;
    }
    // [24] Phase 3: Zeilenende-Marker hinter dem letzten Zeichen der
    // letzten Teilzeile, in der Grundschrift und den Grundfarben.
    const bool lastRow = end == line.text.size();
    auto drawLineEnd = [&](int textEndX) {
        if (!lastRow) {
            return;
        }
        const RECT rowRect{textLeft, y, width, y + rowHeight};
        const int baselineY = verticalAlignment_ == VerticalAlignment::SharedBaseline
                                  ? y + LineBaselineOffsetPx(line, dc) - fontAscentPx_
                                  : y + (rowHeight - extraLineSpacingPx_ - fontLineHeightPx_) / 2;
        SetBkColor(dc, LineFillOf(line).value_or(backgroundColor_));
        SetTextColor(dc, textColor_);
        DrawLineEnd(dc, textEndX, baselineY, line, rowRect, /*selectionColors=*/false);
    };
    std::vector<StyledSegment> matched;
    if (SelectionMatchSegments(line, matched)) {
        drawLineEnd(DrawStyledRow(dc, y, line, matched, origin, start, end, x, width));
        return;
    }
    if (SegmentsOf(line).empty() && !LineFillOf(line) && !baseNeedsStyledPath_) {
        // Fast path (docs/Decisions.md - Text-Highlighting-Abschnitt): the
        // overwhelming majority of lines has no rule hits. Colors are reset
        // explicitly - a styled previous row (DrawStyledRow()) may have left
        // them changed. ETO_OPAQUE fills rowRect (including the indent of a
        // continuation row) with the background before drawing; ETO_CLIPPED
        // keeps the text inside it when horizontalScrollPx_ shifts the draw
        // origin left of the row.
        const RECT rowRect{textLeft, y, width, y + rowHeight};
        SetBkColor(dc, backgroundColor_);
        SetTextColor(dc, textColor_);
        DrawPiece(dc, x, y, ETO_OPAQUE | ETO_CLIPPED, &rowRect, line.text.c_str() + start, end - start,
                  /*selectionColors=*/false, origin);
        if (lastRow && special_.lineEnds && line.lineEnd != LineEnd::None) {
            HGDIOBJ oldFont = SelectObject(dc, font_);
            const int textWidth = PieceWidth(dc, line.text.c_str() + start, end - start, origin);
            SelectObject(dc, oldFont);
            drawLineEnd(x + textWidth);
        }
        return;
    }
    drawLineEnd(DrawStyledRow(dc, y, line, SegmentsOf(line), origin, start, end, x, width));
}

std::wstring TextViewBase::SelectionMatchText() const {
    if (!IsEditing()) {
        return {};
    }
    const std::vector<CharSelection::Range> ranges = charSelection_.Ranges();
    const std::optional<std::wstring> text = EditLineText();
    if (ranges.size() != 1 || !text || ranges.front().start >= text->size()) {
        return {};
    }
    const std::size_t end = std::min(ranges.front().end, text->size());
    std::wstring marked = text->substr(ranges.front().start, end - ranges.front().start);
    if (marked.find_first_not_of(L" \t") == std::wstring::npos) {
        return {};
    }
    return marked;
}

bool TextViewBase::SelectionMatchSegments(const DisplayLine& line, std::vector<StyledSegment>& out) const {
    if (selectionMatch_.empty()) {
        return false;
    }
    std::vector<std::pair<std::size_t, std::size_t>> matches;
    for (std::size_t pos = line.text.find(selectionMatch_); pos != std::wstring::npos;
         pos = line.text.find(selectionMatch_, pos + selectionMatch_.size())) {
        matches.emplace_back(pos, selectionMatch_.size());
    }
    if (matches.empty()) {
        return false;
    }
    out = OverlayBackground(line.text, SegmentsOf(line), matches, CurrentSettings().selectionMatchBackground);
    return true;
}

// Zeichnet die Zeichen [start, end) einer Zeile mit mindestens einem
// Format-Segment ([10] - Text Highlighting) ab x - ohne Umbruch die ganze
// Zeile, mit Umbruch eine Teilzeile. Zwischen/vor/nach den Segmenten
// liegender Text wird mit einer leeren HighlightStyle (= font_/textColor_/
// backgroundColor_) gezeichnet - das ist exakt das Verhalten des Fast-Path
// fuer eine ganz unstilisierte Zeile, nur run-weise statt in einem Aufruf.
//
// Vertikale Ausrichtung (VerticalAlignment, siehe Header) haengt vom
// aktuellen Modus ab:
// - SharedBaseline (Standard laut [10]): jeder Lauf wird so verschoben,
//   dass sein eigener Ascent (TEXTMETRICW::tmAscent seiner jeweiligen
//   Schriftart) auf denselben y-Wert faellt wie LineBaselineOffsetPx()
//   dieser Zeile - dadurch teilen sich unterschiedlich grosse/schriftige
//   Laeufe in derselben Zeile eine gemeinsame Grundlinie.
// - Centered: kein Grundlinien-Ausgleich - jeder Lauf wird bezogen auf
//   sein EIGENES tmHeight in der (durch das groesste tmHeight der Zeile
//   bestimmten) Box zentriert; siehe EnsureLineMetricsCached()'s
//   Centered-Zweig.
// Die Hoehe ist LineHeightPx() der Zeile (variable Zeilenhoehe, Nachtrag in
// docs/Decisions.md #18) - mit Umbruch gilt sie fuer jede ihrer Teilzeilen
// (Rueckfrage 5 zu Phase 6: alle Teilzeilen so hoch wie die hoechste Schrift
// der Zeile).
// Gibt das x hinter dem letzten gezeichneten Zeichen zurueck ([24] Phase 3).
int TextViewBase::DrawStyledRow(HDC dc, int y, const DisplayLine& line, const std::vector<StyledSegment>& segments,
                                int originX, std::size_t start, std::size_t end, int x, int width) {
    const int rowHeight = LineHeightPx(line, dc);
    const int baselineOffsetPx = LineBaselineOffsetPx(line, dc);
    const int textLeft = TextLeftPx();
    const RECT rowRect{textLeft, y, width, y + rowHeight};
    SetBkColor(dc, backgroundColor_);
    SetTextColor(dc, textColor_);
    if (x > textLeft) {
        // Einzug einer Folge-Teilzeile.
        const RECT indent{textLeft, rowRect.top, x, rowRect.bottom};
        ExtTextOutW(dc, textLeft, rowRect.top, ETO_OPAQUE, &indent, nullptr, 0, nullptr);
    }
    int xPx = x;

    auto drawRun = [&](std::size_t runStart, std::size_t runLength, const HighlightStyle& style) {
        // Nur der Teil des Laufs innerhalb dieser Teilzeile.
        const std::size_t from = std::max(runStart, start);
        const std::size_t to = std::min(runStart + runLength, end);
        if (from >= to || xPx >= width) {
            return;
        }
        const std::size_t length = to - from;
        HFONT hfont = ResolveFont(style);
        HFONT oldFont = static_cast<HFONT>(SelectObject(dc, hfont));
        TEXTMETRICW metrics{};
        GetTextMetricsW(dc, &metrics);
        const int runY = verticalAlignment_ == VerticalAlignment::SharedBaseline
                              ? rowRect.top + baselineOffsetPx - static_cast<int>(metrics.tmAscent)
                              : rowRect.top + (rowHeight - static_cast<int>(metrics.tmHeight)) / 2;

        SetTextColor(dc, style.foreground.value_or(textColor_));
        SetBkColor(dc, style.background.value_or(backgroundColor_));
        const Decoration decoration = style.decoration.value_or(baseDecoration_);
        const bool letterSpaced = HasDecoration(decoration, Decoration::LetterSpaced);
        if (letterSpaced) {
            // Grobe, aber einfache Nachbildung von "gesperrt" - GDI-Fonts
            // kennen keine eingebaute Sperrschrift-Auszeichnung.
            SetTextCharacterExtra(dc, MulDiv(charWidthPx_, 1, 2));
        }

        const wchar_t* runText = line.text.c_str() + from;
        SIZE extent{};
        const int runOrigin = originX + (xPx - x);  // [24] Phase 6: Tabstopps.
        extent.cx = PieceWidth(dc, runText, length, runOrigin);
        const RECT runRect{xPx, rowRect.top, xPx + extent.cx, rowRect.bottom};
        DrawPiece(dc, xPx, runY, ETO_OPAQUE | ETO_CLIPPED, &runRect, runText, length, /*selectionColors=*/false,
                  runOrigin);

        if (HasDecoration(decoration, Decoration::DoubleStrikethrough)) {
            const int midY = rowRect.top + rowHeight / 2;
            HPEN pen = CreatePen(PS_SOLID, 1, style.foreground.value_or(textColor_));
            HPEN oldPen = static_cast<HPEN>(SelectObject(dc, pen));
            MoveToEx(dc, xPx, midY - 1, nullptr);
            LineTo(dc, xPx + extent.cx, midY - 1);
            MoveToEx(dc, xPx, midY + 1, nullptr);
            LineTo(dc, xPx + extent.cx, midY + 1);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }

        if (letterSpaced) {
            SetTextCharacterExtra(dc, 0);
        }
        SelectObject(dc, oldFont);
        xPx += extent.cx;
    };
    ForEachRun(line.text, segments, drawRun);
    const int textEndX = xPx;

    xPx = std::max(xPx, textLeft);
    if (const std::optional<COLORREF> fill = LineFillOf(line); fill && xPx < width) {
        // Ganzzeilen-Highlighting bis zum rechten Rand
        // (wholeLineToEdge_): mit Umbruch die ganze Teilzeile,
        // ohne bis zum Ende der laengsten Zeile (ab ihrem Anfang x).
        const int rightEdge = wordWrap_ ? width : std::min(width, x - LinePrefixPx(line) + maxLineWidthPx_);
        if (rightEdge > xPx) {
            SetBkColor(dc, *fill);
            const RECT filled{xPx, rowRect.top, rightEdge, rowRect.bottom};
            ExtTextOutW(dc, xPx, rowRect.top, ETO_OPAQUE, &filled, nullptr, 0, nullptr);
            xPx = rightEdge;
        }
    }
    if (xPx < width) {
        // The last drawRun() call above may have left a custom color behind
        // (e.g. the row ends exactly where a highlighted segment does) -
        // reset to the plain defaults before filling the trailing, unstyled
        // space to the row's right edge.
        SetBkColor(dc, backgroundColor_);
        SetTextColor(dc, textColor_);
        const RECT remainder{xPx, rowRect.top, width, rowRect.bottom};
        ExtTextOutW(dc, xPx, rowRect.top, ETO_OPAQUE, &remainder, nullptr, 0, nullptr);
    }
    return textEndX;
}

}  // namespace avtail
