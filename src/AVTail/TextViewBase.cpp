#include "TextViewBase.h"

#include <algorithm>
#include <cwchar>

namespace avtail {

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailTextView";
constexpr COLORREF kTextColor = RGB(0, 0, 0);
constexpr COLORREF kBackgroundColor = RGB(255, 255, 255);

// Linke Leiste mit den Zeilenanfangs-Markierungen ([12] GUI, Phase 6;
// docs/Decisions.md #29). Werte aus [12], spaeter konfigurierbar
// (docs/ToDo.md). "Dunkelgrau" bewusst nicht zu dunkel, damit der schwarze
// Rand der Markierung sichtbar bleibt (Rueckfrage 6).
constexpr int kGutterWidthPx = 12;      // ohne die Trennlinie rechts.
constexpr int kGutterLinePx = 1;
constexpr int kTextPaddingPx = 3;       // Abstand Leiste -> Text, >= 0.
constexpr int kMarkerDiameterPx = 6;
constexpr COLORREF kGutterColor = RGB(96, 96, 96);
constexpr COLORREF kGutterLineColor = RGB(0, 0, 0);
constexpr COLORREF kMarkerBorderColor = RGB(0, 0, 0);
constexpr COLORREF kMarkerFillColor = RGB(211, 211, 211);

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
    wc.style = CS_HREDRAW | CS_VREDRAW;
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
                     WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP, x, y, width,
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
            SetFocus(hwnd_);
            return 0;
        case WM_GETDLGCODE:
            // Claim arrow/page/home/end keys so a future dialog-based host
            // (IsDialogMessage) does not intercept them before we see them -
            // harmless today, since main.cpp uses a plain message loop.
            return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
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
    font_ = CreateFontIndirectW(&logFont);

    HFONT oldFont = static_cast<HFONT>(SelectObject(screenDc, font_));
    TEXTMETRICW metrics{};
    GetTextMetricsW(screenDc, &metrics);
    fontLineHeightPx_ = metrics.tmHeight + metrics.tmExternalLeading;
    lineHeightPx_ = fontLineHeightPx_ + extraLineSpacingPx_;
    charWidthPx_ = metrics.tmAveCharWidth;
    fontAscentPx_ = metrics.tmAscent;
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
    ForEachLineBuffer([](std::vector<DisplayLine>& lines) {
        for (DisplayLine& line : lines) {
            line.cachedHeightPx = -1;
        }
    });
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
    ScrollVerticalTo(topLineIndex_);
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
    if (hwnd_) {
        OnLayoutChanged();
    }
}

const std::vector<StyledSegment>& TextViewBase::SegmentsOf(const DisplayLine& line) const {
    if (!line.segmentsComputed) {
        line.segmentsComputed = true;
        if (segmentProvider_) {
            line.segments = segmentProvider_(line.text);
        }
    }
    return line.segments;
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
        maxWidth = std::max(maxWidth, MeasureTextWidth(dc, line.text));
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
    if (SegmentsOf(line).empty()) {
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

int TextViewBase::CountLinesForward(int startIndex, int budgetPx) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty() || startIndex >= static_cast<int>(active.size())) {
        return 1;
    }
    startIndex = std::max(startIndex, 0);
    HDC dc = GetDC(hwnd_);
    int accumulated = 0;
    int count = 0;
    for (int i = startIndex; i < static_cast<int>(active.size()); ++i) {
        const int h = LineHeightPx(active[i], dc);
        if (count > 0 && accumulated + h > budgetPx) {
            break;
        }
        accumulated += h;
        ++count;
    }
    ReleaseDC(hwnd_, dc);
    return std::max(1, count);
}

int TextViewBase::FindTopIndexForBottom(int budgetPx) const {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty()) {
        return 0;
    }
    HDC dc = GetDC(hwnd_);
    int accumulated = 0;
    int index = static_cast<int>(active.size()) - 1;
    for (; index >= 0; --index) {
        const int h = LineHeightPx(active[index], dc);
        if (accumulated > 0 && accumulated + h > budgetPx) {
            break;
        }
        accumulated += h;
    }
    ReleaseDC(hwnd_, dc);
    return index + 1;  // index over-ran (or -1, i.e. the whole buffer fits) - the last INCLUDED line is index+1.
}

int TextViewBase::VisibleLineCount() const {
    if (ActiveLines().empty()) {
        return FlatLineCountEstimate();
    }
    return CountLinesForward(topLineIndex_, clientHeightPx_);
}

int TextViewBase::MaxTopIndex() const {
    if (ActiveLines().empty()) {
        return 0;
    }
    return FindTopIndexForBottom(clientHeightPx_);
}

int TextViewBase::TextLeftPx() {
    return kGutterWidthPx + kGutterLinePx + std::max(0, kTextPaddingPx);
}

int TextViewBase::TextAreaWidthPx() const {
    return std::max(0, clientWidthPx_ - TextLeftPx());
}

int TextViewBase::MaxHorizontalScroll() const {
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
    si.nMax = maxLineWidthPx_ > 0 ? maxLineWidthPx_ - 1 : 0;
    si.nPage = static_cast<UINT>(TextAreaWidthPx());
    si.nPos = horizontalScrollPx_;
    SetScrollInfo(hwnd_, SB_HORZ, &si, TRUE);
}

// ---------------------------------------------------------------------------
// Scrolling/input
// ---------------------------------------------------------------------------

void TextViewBase::ScrollHorizontalTo(int newLeftPx) {
    newLeftPx = std::clamp(newLeftPx, 0, MaxHorizontalScroll());
    horizontalScrollPx_ = newLeftPx;
    UpdateHorizontalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewBase::OnSize(int width, int height) {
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
            ScrollVerticalTo(topLineIndex_ - 1);
            break;
        case SB_LINEDOWN:
            ScrollVerticalTo(topLineIndex_ + 1);
            break;
        case SB_PAGEUP:
            ScrollVerticalTo(topLineIndex_ - std::max(1, VisibleLineCount() - 1));
            break;
        case SB_PAGEDOWN:
            ScrollVerticalTo(topLineIndex_ + std::max(1, VisibleLineCount() - 1));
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
    const int horizontalStep = std::max(1, charWidthPx_);
    switch (key) {
        case VK_UP:
            ScrollVerticalTo(topLineIndex_ - 1);
            break;
        case VK_DOWN:
            ScrollVerticalTo(topLineIndex_ + 1);
            break;
        case VK_PRIOR:  // Page Up
            ScrollVerticalTo(topLineIndex_ - std::max(1, VisibleLineCount() - 1));
            break;
        case VK_NEXT:  // Page Down
            ScrollVerticalTo(topLineIndex_ + std::max(1, VisibleLineCount() - 1));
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
    ScrollVerticalTo(topLineIndex_ - notches * static_cast<int>(linesPerNotch));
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
}

void TextViewBase::PaintToBackBuffer(HDC dc, int width, int height) {
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    SetBkColor(dc, kBackgroundColor);
    SetTextColor(dc, kTextColor);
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
    std::vector<int> markerCentersY;
    const std::vector<DisplayLine>& active = ActiveLines();
    int y = 0;
    int lineIndex = topLineIndex_;
    while (y < height) {
        const bool hasLine = lineIndex >= 0 && lineIndex < static_cast<int>(active.size());
        const int rowHeight = hasLine ? LineHeightPx(active[lineIndex], dc) : lineHeightPx_;
        const RECT rowRect{textLeft, y, width, y + rowHeight};
        if (hasLine) {
            // Markierung mittig auf der Textzeile (ohne den zusaetzlichen
            // Zeilenabstand darunter).
            markerCentersY.push_back(y + (rowHeight - extraLineSpacingPx_) / 2);
        }
        if (hasLine) {
            const DisplayLine& line = active[lineIndex];
            if (SegmentsOf(line).empty()) {
                // Fast path (docs/Decisions.md - Text-Highlighting-Abschnitt):
                // unveraendert gegenueber vor dem Highlighting-Feature - die
                // ueberwiegende Mehrheit der Zeilen hat keine Regel-Treffer.
                // Farben werden trotzdem explizit zurueckgesetzt (nicht nur
                // am Funktionsanfang) - eine stilisierte Vorzeile
                // (DrawStyledLine()) kann sie veraendert zurueckgelassen
                // haben. ETO_OPAQUE fills rowRect with the background color
                // before drawing; ETO_CLIPPED keeps text from spilling
                // outside it when horizontalScrollPx_ shifts the draw origin
                // left of the row - together this paints the whole row
                // (background + text) in a single call, whether or not the
                // line is scrolled into view.
                SetBkColor(dc, kBackgroundColor);
                SetTextColor(dc, kTextColor);
                ExtTextOutW(dc, textLeft - horizontalScrollPx_, y, ETO_OPAQUE | ETO_CLIPPED, &rowRect, line.text.c_str(),
                            static_cast<UINT>(line.text.size()), nullptr);
            } else {
                DrawStyledLine(dc, y, line, width);
            }
        } else {
            // DrawStyledLine() (see there) leaves the DC's current colors at
            // whatever its last-drawn run needed - reset explicitly before
            // relying on the ambient DC state here, rather than assuming a
            // preceding row left the plain defaults behind.
            SetBkColor(dc, kBackgroundColor);
            SetTextColor(dc, kTextColor);
            ExtTextOutW(dc, 0, y, ETO_OPAQUE, &rowRect, nullptr, 0, nullptr);
        }
        y += rowHeight;
        ++lineIndex;
    }

    SelectClipRgn(dc, nullptr);
    PaintGutter(dc, height, markerCentersY);
    SelectObject(dc, oldFont);
}

// Linke Leiste ([12] GUI, Phase 6): Hintergrund, Trennlinie, Abstand zum
// Text und je Zeilenanfang ein Kreis - waagerecht in der Leiste, senkrecht
// auf der (ersten) Textzeile zentriert.
void TextViewBase::PaintGutter(HDC dc, int height, const std::vector<int>& markerCentersY) const {
    auto fill = [dc](int left, int right, int bottom, COLORREF color) {
        if (right <= left) {
            return;
        }
        SetBkColor(dc, color);
        const RECT rect{left, 0, right, bottom};
        ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &rect, nullptr, 0, nullptr);
    };
    fill(0, kGutterWidthPx, height, kGutterColor);
    fill(kGutterWidthPx, kGutterWidthPx + kGutterLinePx, height, kGutterLineColor);
    fill(kGutterWidthPx + kGutterLinePx, TextLeftPx(), height, kBackgroundColor);

    HPEN pen = CreatePen(PS_SOLID, 1, kMarkerBorderColor);
    HBRUSH brush = CreateSolidBrush(kMarkerFillColor);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    const int left = (kGutterWidthPx - kMarkerDiameterPx) / 2;
    for (int centerY : markerCentersY) {
        const int top = centerY - kMarkerDiameterPx / 2;
        Ellipse(dc, left, top, left + kMarkerDiameterPx, top + kMarkerDiameterPx);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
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
    key.decoration = style.decoration.value_or(Decoration::None);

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
// einer leeren HighlightStyle (= font_/kTextColor/kBackgroundColor)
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
void TextViewBase::DrawStyledLine(HDC dc, int y, const DisplayLine& line, int width) {
    const int rowHeight = LineHeightPx(line, dc);
    const int baselineOffsetPx = LineBaselineOffsetPx(line, dc);
    const RECT rowRect{TextLeftPx(), y, width, y + rowHeight};
    int xPx = TextLeftPx() - horizontalScrollPx_;

    auto drawRun = [&](std::size_t start, std::size_t length, const HighlightStyle& style) {
        if (length == 0) {
            return;
        }
        HFONT hfont = ResolveFont(style);
        HFONT oldFont = static_cast<HFONT>(SelectObject(dc, hfont));
        TEXTMETRICW metrics{};
        GetTextMetricsW(dc, &metrics);
        const int runY = verticalAlignment_ == VerticalAlignment::SharedBaseline
                              ? rowRect.top + baselineOffsetPx - static_cast<int>(metrics.tmAscent)
                              : rowRect.top + (rowHeight - static_cast<int>(metrics.tmHeight)) / 2;

        SetTextColor(dc, style.foreground.value_or(kTextColor));
        SetBkColor(dc, style.background.value_or(kBackgroundColor));
        const Decoration decoration = style.decoration.value_or(Decoration::None);
        const bool letterSpaced = HasDecoration(decoration, Decoration::LetterSpaced);
        if (letterSpaced) {
            // Grobe, aber einfache Nachbildung von "gesperrt" - GDI-Fonts
            // kennen keine eingebaute Sperrschrift-Auszeichnung.
            SetTextCharacterExtra(dc, MulDiv(charWidthPx_, 1, 2));
        }

        const wchar_t* runText = line.text.c_str() + start;
        SIZE extent{};
        GetTextExtentPoint32W(dc, runText, static_cast<int>(length), &extent);
        const RECT runRect{xPx, rowRect.top, xPx + extent.cx, rowRect.bottom};
        ExtTextOutW(dc, xPx, runY, ETO_OPAQUE | ETO_CLIPPED, &runRect, runText, static_cast<UINT>(length), nullptr);

        if (HasDecoration(decoration, Decoration::DoubleStrikethrough)) {
            const int midY = rowRect.top + rowHeight / 2;
            HPEN pen = CreatePen(PS_SOLID, 1, style.foreground.value_or(kTextColor));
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

    std::size_t pos = 0;
    for (const StyledSegment& segment : SegmentsOf(line)) {
        if (segment.start > pos) {
            drawRun(pos, segment.start - pos, HighlightStyle{});
        }
        drawRun(segment.start, segment.length, segment.style);
        pos = segment.start + segment.length;
    }
    if (pos < line.text.size()) {
        drawRun(pos, line.text.size() - pos, HighlightStyle{});
    }
    if (xPx < width) {
        // The last drawRun() call above may have left a custom color behind
        // (e.g. the line's text ends exactly where a highlighted segment
        // does) - reset to the plain defaults before filling the trailing,
        // unstyled space to the row's right edge.
        SetBkColor(dc, kBackgroundColor);
        SetTextColor(dc, kTextColor);
        const RECT remainder{xPx, rowRect.top, width, rowRect.bottom};
        ExtTextOutW(dc, xPx, rowRect.top, ETO_OPAQUE, &remainder, nullptr, 0, nullptr);
    }
}

}  // namespace avtail