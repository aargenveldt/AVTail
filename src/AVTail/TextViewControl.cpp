#include "TextViewControl.h"

#include <algorithm>
#include <cwchar>

namespace avtail {

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailTextView";
constexpr int kDefaultFontPointSize = 10;
constexpr COLORREF kTextColor = RGB(0, 0, 0);
constexpr COLORREF kBackgroundColor = RGB(255, 255, 255);

// Font fallback chain from the feature spec: Cascadia Mono if installed,
// else Consolas, else Courier New. Checked in this order because later
// entries are progressively older/more universally present on Windows.
constexpr const wchar_t* kFontFallbackChain[] = {L"Cascadia Mono", L"Consolas", L"Courier New"};

// Bounds followLines_ to roughly this many bytes' worth of lines - see
// TrimFollowLinesToBudget(). Deliberately independent of both
// FileWatchHandler::followWindowSize_ (TextViewControl has no reference to
// FileViewManager/FileWatchHandler at all - docs/Decisions.md #13's
// "bewusste Vereinfachung", carried forward into #15) and of
// ManualWindowPlanner::Config::windowSize (an entirely separate buffer for
// an entirely separate purpose) - just a generous, simple constant that
// keeps trims infrequent without growing forever, which is the one property
// that actually matters here (docs/Decisions.md #15).
constexpr std::int64_t kFollowLinesBudgetBytes = std::int64_t{4} << 20;  // 4 MiB.

// The vertical scrollbar is oriented to the file's byte size, not to
// however many lines happen to be loaded (docs/Decisions.md #15) - but
// SCROLLINFO's nMin/nMax/nPos/nPage are plain 32-bit ints, while a file
// offset is a 64-bit std::int64_t (files well over 2 GiB are an explicit
// AVTail requirement - docs/Decisions.md #6). The fix used throughout this
// file: never put a raw byte offset into a SCROLLINFO field. Instead scale
// every position into a fixed-resolution range of this many discrete steps
// (comfortably below INT_MAX, and far more steps than any screen has
// vertical pixels, so the scrollbar still feels precisely draggable) and
// convert back to a byte offset - via plain 64-bit arithmetic - only when a
// WM_VSCROLL/SB_THUMBTRACK message hands one of these scaled positions back
// in (see OnVScroll()). This intentionally loses exact-line precision for a
// very large file (dragging the thumb one scaled step can skip more than
// one line) - a truly line-precise scrollbar would need a full file-wide
// line index, which is still explicitly future work (docs/Decisions.md
// #12's "Der Zeilen-Offset-Index").
constexpr std::int64_t kScrollRangeMax = 1'000'000;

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

TextViewControl::TextViewControl() = default;

TextViewControl::~TextViewControl() {
    // WM_DESTROY (which releases font_/the back buffer via OnDestroy())
    // normally fires through the owning window's own teardown. If this
    // object outlives that - e.g. it is destroyed without its parent ever
    // having been destroyed - DestroyWindow() here still drives that same
    // path instead of leaving the HWND dangling from this object's view.
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

void TextViewControl::RegisterWindowClass(HINSTANCE instance) {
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

HWND TextViewControl::Create(HWND parent, HINSTANCE instance, int id, int x, int y, int width,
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

LRESULT CALLBACK TextViewControl::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TextViewControl* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<TextViewControl*>(createStruct->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<TextViewControl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        return self->WndProc(msg, wParam, lParam);
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

LRESULT TextViewControl::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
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
        default:
            return DefWindowProc(hwnd_, msg, wParam, lParam);
    }
}

void TextViewControl::OnCreate() {
    EnsureFont();
    backBufferDc_ = CreateCompatibleDC(nullptr);
}

void TextViewControl::OnDestroy() {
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

void TextViewControl::EnsureFont() {
    if (font_) {
        return;
    }
    HDC screenDc = GetDC(nullptr);

    const wchar_t* chosenFace = nullptr;
    for (const wchar_t* candidate : kFontFallbackChain) {
        if (FontFaceExists(screenDc, candidate)) {
            chosenFace = candidate;
            break;
        }
    }

    LOGFONTW logFont{};
    logFont.lfHeight = -MulDiv(kDefaultFontPointSize, GetDeviceCaps(screenDc, LOGPIXELSY), 72);
    logFont.lfWeight = FW_NORMAL;
    logFont.lfCharSet = DEFAULT_CHARSET;
    logFont.lfOutPrecision = OUT_TT_PRECIS;
    logFont.lfQuality = CLEARTYPE_QUALITY;
    // FIXED_PITCH|FF_MODERN: if none of the fallback chain's faces are
    // installed, this still steers GDI's own substitution towards some
    // monospace font instead of a proportional default.
    logFont.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    if (chosenFace) {
        wcsncpy_s(logFont.lfFaceName, chosenFace, LF_FACESIZE - 1);
    }
    font_ = CreateFontIndirectW(&logFont);

    HFONT oldFont = static_cast<HFONT>(SelectObject(screenDc, font_));
    TEXTMETRICW metrics{};
    GetTextMetricsW(screenDc, &metrics);
    lineHeightPx_ = metrics.tmHeight + metrics.tmExternalLeading;
    charWidthPx_ = metrics.tmAveCharWidth;
    fontAscentPx_ = metrics.tmAscent;
    SelectObject(screenDc, oldFont);

    ReleaseDC(nullptr, screenDc);
}

// ---------------------------------------------------------------------------
// Follow-buffer feed (docs/Decisions.md #15)
// ---------------------------------------------------------------------------

void TextViewControl::SetFollowLines(std::vector<DisplayLine> lines, std::int64_t fileSize) {
    EnsureFont();
    followLines_ = std::move(lines);
    TrimFollowLinesToBudget();
    fileSize_ = fileSize;

    // Loaded/Rotated/TruncatedInPlace (the only LineChangeEvent kinds
    // main.cpp ever routes here - see its kLineChangeMessage handler) all
    // mean "treat this as a freshly opened file", exactly like this
    // method's original (section 13) unconditional behavior. That is kept
    // unconditional here too, even if manual navigation was active: a
    // Rotated file's byte offsets belong to a DIFFERENT file than whatever
    // manualLines_/FileWatchHandler's manual display window currently
    // holds, and TruncatedInPlace is documented elsewhere
    // (docs/Decisions.md #12) as being treated the same way as a rotation
    // for exactly this reason (some loggers use it as a rotation strategy,
    // not a true in-place edit) - in neither case is there anything safe
    // left to keep showing from a stale manual window.
    if (!autoScroll_) {
        autoScroll_ = true;
        manualWindowLoaded_ = false;
        pendingJumpOffset_.reset();
        manualLines_.clear();
        if (manualWindowReleaseCallback_) {
            manualWindowReleaseCallback_();
        }
    }

    RecomputeMaxLineWidth();
    horizontalScrollPx_ = 0;
    UpdateHorizontalScrollBar();
    // Jump to (and thereby start following) the last line - see the class
    // comment on why this, rather than starting at the top, is the default
    // here (unchanged from section 13). ScrollVerticalTo() itself confirms
    // auto-scroll once it detects the new position is the bottom, so no
    // separate assignment is needed.
    topLineIndex_ = 0;
    ScrollVerticalTo(MaxTopIndex());
}

void TextViewControl::AppendFollowLines(std::vector<DisplayLine> newLines, std::int64_t fileSize) {
    fileSize_ = fileSize;
    if (newLines.empty()) {
        // Even with nothing new to show, fileSize_ may have moved (e.g. an
        // Overload event already reports the backlog's true current size,
        // ahead of what has actually been read back yet) - the scrollbar
        // must track that regardless of mode (docs/Decisions.md #15).
        UpdateVerticalScrollBar();
        return;
    }

    HDC dc = GetDC(hwnd_);
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    int newMaxWidth = maxLineWidthPx_;
    for (auto& line : newLines) {
        // Measured against followLines_ specifically, even while manual
        // mode is showing something else entirely right now - correct as
        // soon as ResumeFollowing() makes this buffer visible again, and
        // cheap regardless (one GetTextExtentPoint32W() call per new line,
        // not a rescan of the whole buffer).
        newMaxWidth = std::max(newMaxWidth, MeasureTextWidth(dc, line.text));
        followLines_.push_back(std::move(line));
    }
    SelectObject(dc, oldFont);
    ReleaseDC(hwnd_, dc);

    const std::size_t sizeBeforeTrim = followLines_.size();
    TrimFollowLinesToBudget();
    const bool trimmed = followLines_.size() != sizeBeforeTrim;

    if (!autoScroll_) {
        // Manual navigation is active elsewhere in the file - followLines_
        // is kept current in the background purely so ResumeFollowing()
        // can hand back up-to-date content instantly later (see class
        // comment); nothing currently on screen changes, so its width
        // measurement must not change either.
        UpdateVerticalScrollBar();
        return;
    }

    // A trim may have dropped exactly the line(s) that used to define
    // maxLineWidthPx_ - a full recompute (over the still-bounded
    // followLines_) is the simple, always-correct way to find out again,
    // and only runs on the comparatively rare cycles that actually trimmed
    // anything.
    if (trimmed) {
        RecomputeMaxLineWidth();
    } else {
        maxLineWidthPx_ = newMaxWidth;
    }
    UpdateHorizontalScrollBar();
    // Auto-scroll follows the new tail; ScrollVerticalTo()'s own bottom-
    // reached check is what keeps autoScroll_ true here (it already was) -
    // see its comment.
    ScrollVerticalTo(MaxTopIndex());
}

void TextViewControl::SetKnownFileSize(std::int64_t fileSize) {
    fileSize_ = fileSize;
    UpdateVerticalScrollBar();
}

void TextViewControl::TrimFollowLinesToBudget() {
    // Before this existed, section 13's original AppendLines() had no
    // bound at all: its backing vector grew for the entire lifetime of a
    // follow session, unboundedly - directly contradicting the "a bounded
    // read buffer" principle the follow side of AVTail is supposed to
    // follow just as much as the manual side does (docs/Decisions.md
    // #6/#15). Safe to trim from the front unconditionally: this is only
    // ever called from SetFollowLines()/AppendFollowLines(), and whenever
    // followLines_ IS the active, rendered buffer (autoScroll_ == true),
    // rendering is always pinned to its LAST VisibleLineCount() lines
    // (ScrollVerticalTo(MaxTopIndex()), called right after every trim) -
    // trimming from the front never reaches that far. While autoScroll_ is
    // false, followLines_ is not rendered at all (see ActiveLines()), so
    // trimming it cannot move anything visible either way.
    while (followLines_.size() > 1 &&
           followLines_.back().fileOffset - followLines_.front().fileOffset > kFollowLinesBudgetBytes) {
        followLines_.erase(followLines_.begin());
    }
}

// ---------------------------------------------------------------------------
// Manual-window plumbing (docs/Decisions.md #15)
// ---------------------------------------------------------------------------

void TextViewControl::SetManualWindowRequestCallback(ManualWindowRequestCallback callback) {
    manualWindowRequestCallback_ = std::move(callback);
}

void TextViewControl::SetManualWindowReleaseCallback(ManualWindowReleaseCallback callback) {
    manualWindowReleaseCallback_ = std::move(callback);
}

void TextViewControl::SetManualStallStatusChangedCallback(ManualStallStatusChangedCallback callback) {
    manualStallStatusChangedCallback_ = std::move(callback);
}

void TextViewControl::ReportManualStallStatusIfChanged() {
    // Forced false whenever not actually in manual mode - handles both
    // ResumeFollowing() (leaving manual mode should always report "no
    // longer stalled", independent of whatever the planner's own state
    // happens to still be until its next BeginAt() resets it) and a late,
    // stray ProvideManualWindow() call arriving just after auto-scroll has
    // already resumed (see its own autoScroll_ guard) - without this, such
    // a call could still update the planner's internal counter and
    // spuriously report "stalled" for a manual session that, as far as the
    // rest of this control is concerned, no longer exists.
    const bool stalled = !autoScroll_ && manualPlanner_.IsStalled();
    if (stalled == lastReportedManualStall_) {
        return;
    }
    lastReportedManualStall_ = stalled;
    if (manualStallStatusChangedCallback_) {
        manualStallStatusChangedCallback_(stalled);
    }
}

void TextViewControl::ProvideManualWindow(std::vector<DisplayLine> lines, std::int64_t windowStart,
                                           std::int64_t windowEnd, std::int64_t fileSize) {
    // docs/Decisions.md #17: `!lines.empty()` is exactly
    // ManualWindowPlanner's `containedAnyLines` - whether this window was
    // actually usable, independent of whether the caller has since left
    // manual mode (checked below) - the planner's own retry/stall
    // bookkeeping should stay accurate regardless, ready for the next
    // BeginAt() whenever manual mode is entered again.
    manualPlanner_.OnWindowServiced(FileByteRange{windowStart, windowEnd}, !lines.empty());
    ReportManualStallStatusIfChanged();
    fileSize_ = fileSize;

    if (autoScroll_) {
        // Manual mode was already left again (e.g. the user reached the
        // file's real end, or pressed Ctrl+End) before this request
        // landed - there is nothing left to swap this data into; only
        // fileSize_ above still needed updating.
        UpdateVerticalScrollBar();
        return;
    }

    // The "invisible reload" itself (docs/Decisions.md #15's "double
    // buffering"): figure out which file offset must stay at the top of
    // the viewport after the swap, THEN replace the backing data, THEN
    // re-locate that same offset in the fresh data. The visible content
    // does not move by a single pixel even though the buffer underneath it
    // was just entirely replaced - that is what makes the reload
    // unnoticeable to the user.
    //
    // Three cases for "which offset":
    std::int64_t targetOffset;
    if (pendingJumpOffset_) {
        // A JUMP (JumpToOffset() - e.g. Ctrl+Home or a scrollbar-thumb
        // drag) was in flight, not incremental scrolling - whatever is
        // currently on screen is irrelevant then; the whole point was to
        // go somewhere else.
        targetOffset = *pendingJumpOffset_;
        pendingJumpOffset_.reset();
    } else if (manualWindowLoaded_ && !manualLines_.empty()) {
        // An ordinary reload of an already-active manual session (the
        // viewport approached the loaded window's edge - see
        // ManualWindowPlanner::OnViewportChanged()): preserve exactly
        // where manualLines_ currently has the viewport.
        targetOffset = OffsetAtClampedIndex(manualLines_, topLineIndex_);
    } else if (!followLines_.empty()) {
        // The very first manual window of a fresh manual session:
        // manualLines_ is still empty (or stale from a previous session -
        // manualWindowLoaded_ guards against using it), so the position to
        // preserve is wherever followLines_ has the viewport right now -
        // it was still the active, rendered buffer at the exact moment
        // ScrollVerticalTo()'s "leaving auto-scroll" branch requested this
        // window (see that method).
        targetOffset = OffsetAtClampedIndex(followLines_, topLineIndex_);
    } else {
        targetOffset = windowStart;
    }

    manualLines_ = std::move(lines);
    manualWindowStart_ = windowStart;
    manualWindowEnd_ = windowEnd;
    manualWindowLoaded_ = true;
    topLineIndex_ = FindLineIndexForOffset(manualLines_, targetOffset);

    RecomputeMaxLineWidth();
    UpdateHorizontalScrollBar();
    // Re-issuing the same index through ScrollVerticalTo() (rather than
    // just repainting directly) reuses its existing "did this land exactly
    // on/past the file's real end" check (LoadedReachesFileEnd()) instead
    // of duplicating that logic here - relevant for a jump straight to (or
    // past) Ctrl+End's target, which should resume following immediately
    // rather than sitting in manual mode one pixel from the bottom.
    ScrollVerticalTo(topLineIndex_);
}

// ---------------------------------------------------------------------------
// Mode transitions
// ---------------------------------------------------------------------------

void TextViewControl::SetAutoScroll(bool enabled) {
    if (enabled) {
        ResumeFollowing();
        return;
    }
    if (!autoScroll_) {
        return;  // already manual - nothing to do.
    }
    // No caller currently disables auto-scroll this way (every real UI
    // path goes through ScrollVerticalTo()'s own "leaving auto-scroll"
    // branch, which additionally knows which direction/position the user
    // was actually moving toward) - kept for API completeness/symmetry
    // with SetAutoScroll(true), e.g. a future explicit "pause following"
    // command. Enters manual mode centered on wherever the view currently
    // is, same mechanism as ScrollVerticalTo()'s branch.
    autoScroll_ = false;
    manualWindowLoaded_ = false;
    const std::int64_t centerOffset = OffsetAtClampedIndex(followLines_, topLineIndex_);
    const FileByteRange requested = manualPlanner_.BeginAt(centerOffset, fileSize_);
    UpdateVerticalScrollBar();
    if (manualWindowRequestCallback_) {
        manualWindowRequestCallback_(requested.start, static_cast<std::size_t>(requested.Length()));
    }
}

void TextViewControl::SetVerticalAlignment(VerticalAlignment mode) {
    if (mode == verticalAlignment_) {
        return;
    }
    verticalAlignment_ = mode;
    // Every currently loaded line's cached height/baseline was computed
    // under the OLD mode - EnsureLineMetricsCached()'s two branches compute
    // genuinely different numbers, not just a cosmetic reinterpretation of
    // the same ones, so a stale cache entry would silently keep rendering
    // in the old mode until that particular line happened to be replaced.
    for (DisplayLine& line : followLines_) {
        line.cachedHeightPx = -1;
    }
    for (DisplayLine& line : manualLines_) {
        line.cachedHeightPx = -1;
    }
    // Row heights across the whole buffer may have changed - MaxTopIndex()
    // needs recomputing, same as a resize (OnSize()).
    ScrollVerticalTo(autoScroll_ ? MaxTopIndex() : topLineIndex_);
}

void TextViewControl::ResumeFollowing() {
    const bool wasManual = !autoScroll_;
    autoScroll_ = true;
    manualWindowLoaded_ = false;
    pendingJumpOffset_.reset();
    manualLines_.clear();  // no longer needed until manual mode is entered again - see ActiveLines().
    if (wasManual && manualWindowReleaseCallback_) {
        manualWindowReleaseCallback_();
    }
    ReportManualStallStatusIfChanged();  // autoScroll_ is already true above - this reports false if it was true.

    RecomputeMaxLineWidth();
    UpdateHorizontalScrollBar();
    topLineIndex_ = 0;
    ScrollVerticalTo(MaxTopIndex());
}

void TextViewControl::JumpToOffset(std::int64_t targetOffset) {
    targetOffset = std::clamp<std::int64_t>(targetOffset, 0, std::max<std::int64_t>(fileSize_ - 1, 0));

    const std::vector<DisplayLine>& active = ActiveLines();
    // If the target already falls within whatever is currently loaded,
    // this is just an ordinary scroll - reuse ScrollVerticalTo()'s
    // existing auto-scroll-leaving/reload-margin machinery instead of
    // duplicating it here, rather than forcing a fresh disk read for a
    // position already on hand (e.g. a small scrollbar-thumb nudge, or
    // Ctrl+Home on a file that already fits in one manual window).
    if (!active.empty() && targetOffset >= active.front().fileOffset && targetOffset <= active.back().fileOffset) {
        ScrollVerticalTo(FindLineIndexForOffset(active, targetOffset));
        return;
    }

    // A genuine jump to a position that is not currently loaded at all
    // (e.g. a large scrollbar-thumb drag, or Ctrl+Home on a file much
    // larger than one manual window) - request a manual window centered
    // directly on the target rather than first taking many small
    // ScrollVerticalTo() steps toward it. There is, by definition, nothing
    // sensible to render at the target position yet, so the currently
    // visible frame is simply left on screen until ProvideManualWindow()
    // delivers the new window and re-centers on `targetOffset` via
    // pendingJumpOffset_ below - a brief, unavoidable latency for a jump
    // to a far-away, never-before-loaded part of the file, as opposed to
    // the literally invisible reloads ordinary scrolling gets (see
    // docs/Decisions.md #15).
    autoScroll_ = false;
    manualWindowLoaded_ = false;
    pendingJumpOffset_ = targetOffset;
    const FileByteRange requested = manualPlanner_.BeginAt(targetOffset, fileSize_);
    UpdateVerticalScrollBar();  // reflect leaving the pinned-to-bottom state immediately, even before the jump's target data has arrived.
    if (manualWindowRequestCallback_) {
        manualWindowRequestCallback_(requested.start, static_cast<std::size_t>(requested.Length()));
    }
}

void TextViewControl::JumpToEnd() {
    // Reaching the end always means "resume following", regardless of how
    // you get there (Ctrl+End here, or scrolling all the way down - see
    // ScrollVerticalTo()) - same default policy, just invoked directly.
    SetAutoScroll(true);
}

// ---------------------------------------------------------------------------
// Measurement/scrollbar helpers
// ---------------------------------------------------------------------------

void TextViewControl::RecomputeMaxLineWidth() {
    maxLineWidthPx_ = 0;
    const std::vector<DisplayLine>& active = ActiveLines();
    if (active.empty()) {
        return;
    }
    HDC dc = GetDC(hwnd_);
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    for (const auto& line : active) {
        maxLineWidthPx_ = std::max(maxLineWidthPx_, MeasureTextWidth(dc, line.text));
    }
    SelectObject(dc, oldFont);
    ReleaseDC(hwnd_, dc);
}

int TextViewControl::FlatLineCountEstimate() const {
    if (lineHeightPx_ <= 0) {
        return 1;
    }
    return std::max(1, clientHeightPx_ / lineHeightPx_);
}

void TextViewControl::EnsureLineMetricsCached(const DisplayLine& line, HDC dc) const {
    if (line.cachedHeightPx >= 0) {
        return;
    }
    if (line.segments.empty()) {
        // Fast path - the overwhelming majority of lines: no font other than
        // font_ is ever involved, so its already-known metrics apply
        // directly, no GetTextMetricsW() call needed at all.
        line.cachedHeightPx = lineHeightPx_;
        line.cachedBaselineOffsetPx = fontAscentPx_;
        return;
    }

    HDC ownDc = dc ? nullptr : GetDC(hwnd_);
    HDC measureDc = dc ? dc : ownDc;

    TEXTMETRICW baseMetrics{};
    GetTextMetricsW(measureDc, &baseMetrics);  // whatever font_ measures as on THIS dc - see DrawStyledLine()'s own selection.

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
        for (const StyledSegment& segment : line.segments) {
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
        for (const StyledSegment& segment : line.segments) {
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

    if (ownDc) {
        ReleaseDC(hwnd_, ownDc);
    }
}

int TextViewControl::LineHeightPx(const DisplayLine& line, HDC dc) const {
    EnsureLineMetricsCached(line, dc);
    return line.cachedHeightPx;
}

int TextViewControl::LineBaselineOffsetPx(const DisplayLine& line, HDC dc) const {
    EnsureLineMetricsCached(line, dc);
    return line.cachedBaselineOffsetPx;
}

int TextViewControl::CountLinesForward(int startIndex, int budgetPx) const {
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

int TextViewControl::FindTopIndexForBottom(int budgetPx) const {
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

int TextViewControl::VisibleLineCount() const {
    if (ActiveLines().empty()) {
        return FlatLineCountEstimate();
    }
    return CountLinesForward(topLineIndex_, clientHeightPx_);
}

int TextViewControl::MaxTopIndex() const {
    if (ActiveLines().empty()) {
        return 0;
    }
    return FindTopIndexForBottom(clientHeightPx_);
}

int TextViewControl::MaxHorizontalScroll() const {
    return std::max(0, maxLineWidthPx_ - clientWidthPx_);
}

bool TextViewControl::LoadedReachesFileEnd() const {
    if (autoScroll_) {
        // The follow window's end, by construction (FileWatchHandler
        // always keeps it pinned to the file's current tail - see
        // docs/Decisions.md #11), IS the file's current end.
        return true;
    }
    return manualWindowLoaded_ && manualWindowEnd_ >= fileSize_;
}

std::int64_t TextViewControl::OffsetAtClampedIndex(const std::vector<DisplayLine>& lines, int index) {
    if (lines.empty()) {
        return 0;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(lines.size()) - 1);
    return lines[clamped].fileOffset;
}

int TextViewControl::FindLineIndexForOffset(const std::vector<DisplayLine>& lines, std::int64_t offset) {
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

void TextViewControl::UpdateVerticalScrollBar() {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;

    if (fileSize_ <= 0) {
        si.nMin = 0;
        si.nMax = 0;
        si.nPage = 1;
        si.nPos = 0;
        SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
        return;
    }

    const std::vector<DisplayLine>& active = ActiveLines();
    const std::int64_t topOffset =
        (!active.empty() && topLineIndex_ >= 0 && topLineIndex_ < static_cast<int>(active.size()))
            ? active[topLineIndex_].fileOffset
            : 0;

    // How many bytes are estimated to be visible on screen right now - used
    // only for the scrollbar thumb's SIZE (SIF_PAGE), never for
    // positioning. Read directly off the loaded buffer where possible
    // (exact, not an average): the file offset VisibleLineCount() lines
    // below the top, minus the top's own offset. Only falls back to a flat
    // per-line guess when fewer than two lines are available to measure
    // from (e.g. right after startup) - see docs/Decisions.md #15 on why
    // this whole scrollbar is inherently an estimate without a full
    // file-wide line index.
    std::int64_t visibleBytes;
    if (active.size() >= 2 && topLineIndex_ >= 0 && topLineIndex_ < static_cast<int>(active.size())) {
        const int endIndex = std::min<int>(topLineIndex_ + VisibleLineCount(),
                                            static_cast<int>(active.size()) - 1);
        visibleBytes = std::max<std::int64_t>(active[endIndex].fileOffset - topOffset, 1);
    } else {
        constexpr std::int64_t kAssumedBytesPerLine = 80;
        visibleBytes = static_cast<std::int64_t>(VisibleLineCount()) * kAssumedBytesPerLine;
    }

    si.nMin = 0;
    si.nMax = static_cast<int>(kScrollRangeMax - 1);
    si.nPos = static_cast<int>(
        std::clamp<std::int64_t>((topOffset * kScrollRangeMax) / fileSize_, 0, kScrollRangeMax - 1));
    si.nPage = static_cast<UINT>(
        std::clamp<std::int64_t>((visibleBytes * kScrollRangeMax) / fileSize_, 1, kScrollRangeMax));
    // No SIF_DISABLENOSCROLL: Windows hides the bar on its own whenever
    // nMax - nPage + 1 <= nMin, i.e. whenever nPage already covers the
    // whole scaled range (the visible estimate covers the whole file) -
    // same "no scrollbar unless needed" behavior section 13 relied on,
    // still automatic here even though the units underneath changed.
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void TextViewControl::UpdateHorizontalScrollBar() {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = maxLineWidthPx_ > 0 ? maxLineWidthPx_ - 1 : 0;
    si.nPage = static_cast<UINT>(clientWidthPx_);
    si.nPos = horizontalScrollPx_;
    SetScrollInfo(hwnd_, SB_HORZ, &si, TRUE);
}

// ---------------------------------------------------------------------------
// Scrolling
// ---------------------------------------------------------------------------

void TextViewControl::ScrollVerticalTo(int newTopIndex) {
    const bool wasAutoScroll = autoScroll_;
    newTopIndex = std::clamp(newTopIndex, 0, MaxTopIndex());

    // Default policy transitions from the feature spec (unchanged from
    // section 13): scrolling away from the bottom while following leaves
    // auto-scroll ("Automodus verlassen"); reaching the bottom by any
    // means re-enables it ("am Dateiende in Automodus wechseln"). Making
    // either transition independently configurable (the spec's respective
    // non-default policy option) is deferred - see docs/Decisions.md #13.
    if (newTopIndex < topLineIndex_ && wasAutoScroll) {
        // Leaving auto-scroll (docs/Decisions.md #15): apply the move
        // against the still-current followLines_ FIRST - that data is
        // already in memory, so this step is immediate, no disk I/O waited
        // on - THEN kick off a manual window centered on the resulting
        // position. Deliberately done on every very first upward step,
        // not only once the user runs out of loaded follow-buffer content:
        // manual navigation gets its OWN, independent, disk-backed buffer
        // from the moment it starts, rather than silently riding on
        // whatever the (bounded, tail-only) follow buffer happened to
        // still have in memory - that reliance was exactly the old bug
        // (see this file's/ManualWindowPlanner's class comments). The
        // requested window arrives asynchronously (ProvideManualWindow(),
        // typically well under 100ms later - see FileViewManager's poll
        // interval) and swaps itself in at this SAME file offset once
        // ready (see that method's comment), so this step never visibly
        // waits on disk I/O - only later steps might, if the user keeps
        // scrolling faster than a reload can complete.
        topLineIndex_ = newTopIndex;
        autoScroll_ = false;
        manualWindowLoaded_ = false;
        const std::int64_t centerOffset = OffsetAtClampedIndex(followLines_, topLineIndex_);
        const FileByteRange requested = manualPlanner_.BeginAt(centerOffset, fileSize_);
        if (manualWindowRequestCallback_) {
            manualWindowRequestCallback_(requested.start, static_cast<std::size_t>(requested.Length()));
        }
        UpdateVerticalScrollBar();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    topLineIndex_ = newTopIndex;

    if (!autoScroll_) {
        // Still (or again) navigating manually - ask the planner whether
        // this step brought the viewport within the reload margin of the
        // currently loaded manual window's edge. Cheap to call on every
        // single step: see ManualWindowPlanner's class comment on why most
        // calls here do nothing at all - a reload is the exception, not
        // the rule, which is exactly what "not on every line" (the feature
        // spec's explicit requirement) means in practice.
        const std::vector<DisplayLine>& active = ActiveLines();
        const std::int64_t topOffset =
            (!active.empty() && topLineIndex_ < static_cast<int>(active.size())) ? active[topLineIndex_].fileOffset
                                                                                   : manualWindowStart_;
        // The margin check must also see the BOTTOM of what is actually on
        // screen, not just the top line - see
        // ManualWindowPlanner::OnViewportChanged()'s comment for the full
        // story. Bug this fixes: with very long lines (tens of KB each), a
        // full screen's worth of visible rows can itself span hundreds of
        // KB - comparing only the top line's offset against the loaded
        // window's end could report "plenty of room left" while the bottom
        // of the screen had already run past it, so downward scrolling got
        // permanently stuck once MaxTopIndex()'s array-index clamp was
        // reached (no more lines loaded to advance topLineIndex_ into) -
        // *before* a margin-based reload had ever been triggered to load
        // more. Scrolling toward the file start never had this problem:
        // the top line IS the correct leading edge for that direction.
        const int bottomIndex = active.empty()
                                     ? 0
                                     : std::min(topLineIndex_ + VisibleLineCount() - 1,
                                                static_cast<int>(active.size()) - 1);
        const std::int64_t bottomOffset =
            (!active.empty() && bottomIndex >= 0) ? active[bottomIndex].fileOffset : topOffset;
        if (auto requested = manualPlanner_.OnViewportChanged(topOffset, bottomOffset, fileSize_)) {
            if (manualWindowRequestCallback_) {
                manualWindowRequestCallback_(requested->start, static_cast<std::size_t>(requested->Length()));
            }
        }
    }

    // Reached the bottom of whatever is currently loaded - only a genuine
    // reason to (re-)enter auto-scroll if that loaded bottom is ALSO the
    // file's real, current end (LoadedReachesFileEnd()). Otherwise this is
    // just the edge of one particular manual window with a reload already
    // under way (or just triggered above by the margin check) - not the
    // end of the file, so manual mode continues; the reload, once it
    // lands, unlocks further movement (see ProvideManualWindow()).
    if (topLineIndex_ >= MaxTopIndex() && LoadedReachesFileEnd()) {
        if (!autoScroll_) {
            ResumeFollowing();  // already updates the scrollbar/repaints.
            return;
        }
        autoScroll_ = true;  // already were following - nothing else to do.
    }

    UpdateVerticalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewControl::ScrollHorizontalTo(int newLeftPx) {
    newLeftPx = std::clamp(newLeftPx, 0, MaxHorizontalScroll());
    horizontalScrollPx_ = newLeftPx;
    UpdateHorizontalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewControl::OnSize(int width, int height) {
    clientWidthPx_ = width;
    clientHeightPx_ = height;
    ResizeBackBuffer(width, height);
    UpdateHorizontalScrollBar();
    // Re-clamps topLineIndex_ to the (possibly changed) range; if
    // following, re-pins to the new bottom so a resize never breaks
    // auto-scroll.
    ScrollVerticalTo(autoScroll_ ? MaxTopIndex() : topLineIndex_);
}

void TextViewControl::OnVScroll(WPARAM wParam) {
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
        case SB_THUMBPOSITION: {
            // The scrollbar is scaled to the file's byte size, not to
            // ActiveLines()'s index space (see kScrollRangeMax's comment) -
            // si.nTrackPos is a position in that scaled space, so dragging
            // the thumb is a JUMP to an arbitrary file offset, not an
            // incremental index move: the target is very likely nowhere
            // near what is currently loaded (e.g. dragging from the middle
            // of a large file straight to the end). Repeated
            // SB_THUMBTRACK messages during one drag are naturally
            // coalesced: ManualWindowPlanner::OnViewportChanged()/BeginAt()
            // only ever track the LATEST requested range, and
            // FileWatchHandler::RequestDisplayWindow() itself only ever
            // services whatever is pending at the start of its next poll
            // cycle - so a fast drag does not queue up a storm of disk
            // reads, it just converges on wherever the thumb ends up.
            const std::int64_t targetOffset =
                fileSize_ > 0 ? (static_cast<std::int64_t>(si.nTrackPos) * fileSize_) / kScrollRangeMax : 0;
            JumpToOffset(targetOffset);
            break;
        }
        case SB_TOP:
            JumpToOffset(0);
            break;
        case SB_BOTTOM:
            JumpToEnd();
            break;
        default:
            return;
    }
}

void TextViewControl::OnHScroll(WPARAM wParam) {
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

void TextViewControl::OnKeyDown(WPARAM key) {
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
                // A JUMP straight to file offset 0, not an incremental
                // move to array index 0 of whatever happens to be loaded -
                // see JumpToOffset()'s comment. This is precisely the fix
                // for the originally reported bug: index 0 of a loaded
                // buffer used to silently stand in for "the file's real
                // start", even when it very much was not (docs/Decisions.md
                // #15).
                JumpToOffset(0);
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

void TextViewControl::OnMouseWheel(short wheelDelta) {
    UINT linesPerNotch = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &linesPerNotch, 0);
    const int notches = wheelDelta / WHEEL_DELTA;
    ScrollVerticalTo(topLineIndex_ - notches * static_cast<int>(linesPerNotch));
}

void TextViewControl::ResizeBackBuffer(int width, int height) {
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

void TextViewControl::ReleaseBackBuffer() {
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

void TextViewControl::OnPaint() {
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

void TextViewControl::PaintToBackBuffer(HDC dc, int width, int height) {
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
    const std::vector<DisplayLine>& active = ActiveLines();
    int y = 0;
    int lineIndex = topLineIndex_;
    while (y < height) {
        const bool hasLine = lineIndex >= 0 && lineIndex < static_cast<int>(active.size());
        const int rowHeight = hasLine ? LineHeightPx(active[lineIndex], dc) : lineHeightPx_;
        const RECT rowRect{0, y, width, y + rowHeight};
        if (hasLine) {
            const DisplayLine& line = active[lineIndex];
            if (line.segments.empty()) {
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
                ExtTextOutW(dc, -horizontalScrollPx_, y, ETO_OPAQUE | ETO_CLIPPED, &rowRect, line.text.c_str(),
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

    SelectObject(dc, oldFont);
}

bool TextViewControl::FontKey::operator<(const FontKey& other) const {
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
HFONT TextViewControl::ResolveFont(const HighlightStyle& style) const {
    if (!style.fontFamily && !style.fontSize && !style.decoration) {
        return font_;
    }
    // font_ dient als Basis (Face-Fallback-Kette, Qualitaet) fuer alles, was
    // eine Regel offenlaesst - kein EnsureFont()-Aufruf hier noetig/erlaubt
    // (diese Methode ist const, EnsureFont() aendert echten Zustand, kein
    // reiner Cache): font_ ist zu diesem Zeitpunkt immer schon gueltig, da
    // SetFollowLines() selbst EnsureFont() als ersten Schritt aufruft, bevor
    // ueberhaupt eine DisplayLine existieren kann, die hierher fuehrt.
    LOGFONTW baseLogFont{};
    GetObjectW(font_, sizeof(baseLogFont), &baseLogFont);

    float pointSize = static_cast<float>(kDefaultFontPointSize);
    if (style.fontSize) {
        if (style.fontSize->kind == FontSizeSpec::Kind::Absolute) {
            pointSize = style.fontSize->absolutePoints;
        } else {
            // [10]: drei Abstufungen je Richtung, je 10% - relativeSteps ist
            // negativ (kleiner) oder positiv (groesser).
            pointSize = kDefaultFontPointSize * (1.0f + 0.10f * style.fontSize->relativeSteps);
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
void TextViewControl::DrawStyledLine(HDC dc, int y, const DisplayLine& line, int width) {
    const int rowHeight = LineHeightPx(line, dc);
    const int baselineOffsetPx = LineBaselineOffsetPx(line, dc);
    const RECT rowRect{0, y, width, y + rowHeight};
    int xPx = -horizontalScrollPx_;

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
    for (const StyledSegment& segment : line.segments) {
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
