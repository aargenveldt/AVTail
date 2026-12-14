#include "TextViewControl.h"

#include <algorithm>

namespace avtail {

namespace {

// Bounds followLines_ to roughly this many bytes' worth of lines - see
// TrimFollowLinesToBudget(). Deliberately independent of both
// FileWatchHandler::followWindowSize_ (TextViewControl has no reference to
// FileViewManager/FileWatchHandler at all - docs/Decisions.md #13's
// "bewusste Vereinfachung", carried forward into #15) and of
// ManualWindowPlanner::Config::windowSize (an entirely separate buffer for
// an entirely separate purpose) - just a generous, simple constant that
// keeps trims infrequent without growing forever, which is the one property
// that actually matters here (docs/Decisions.md #15).
// Standard 4 MiB: followLinesBudgetBytes_, einstellbar ueber
// SetBufferConfig() ([14] Advanced: Buffers).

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

}  // namespace

TextViewControl::TextViewControl() = default;

TextViewControl::~TextViewControl() = default;


// ---------------------------------------------------------------------------
// Follow-buffer feed (docs/Decisions.md #15)
// ---------------------------------------------------------------------------

void TextViewControl::SetFollowLines(std::vector<DisplayLine> lines, std::optional<DisplayLine> pendingLine,
                                     std::int64_t fileSize) {
    EnsureFont();
    followLines_ = std::move(lines);
    // See AppendFollowLines() on the pending (not yet terminated) last line.
    followHasPendingLine_ = pendingLine.has_value();
    if (pendingLine) {
        followLines_.push_back(std::move(*pendingLine));
    }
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
    // left to keep showing from a stale manual window. A fresh file also ends
    // an explicit "stop following" (followLocked_) - FileTab re-applies it
    // where the re-delivery is only an encoding change.
    followLocked_ = false;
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
    SetTopPos({});
    ScrollVerticalTo(MaxTopPos());
    ReportAutoScrollIfChanged();  // erst mit fertigem Zustand - siehe ResumeFollowing().
}

void TextViewControl::AppendFollowLines(std::vector<DisplayLine> newLines, std::optional<DisplayLine> pendingLine,
                                        std::int64_t fileSize) {
    // The not yet terminated last line ([03]/[04]: shown live while it is
    // being written) is always the last entry of followLines_ and is
    // replaced on every event: drop the previous one, append the new lines,
    // then the current pending line (if any). Once it is terminated it
    // arrives in newLines with the same file offset.
    if (followHasPendingLine_ || pendingLine) {
        if (followHasPendingLine_ && !followLines_.empty()) {
            followLines_.pop_back();
        }
        followHasPendingLine_ = false;
        if (pendingLine) {
            newLines.push_back(std::move(*pendingLine));
            followHasPendingLine_ = true;
        }
        if (newLines.empty()) {
            // Only a pending line vanished (e.g. it turned out to be a lone
            // line terminator) - widths may shrink.
            RecomputeMaxLineWidth();
        }
    }
    fileSize_ = fileSize;
    if (newLines.empty()) {
        // Even with nothing new to show, fileSize_ may have moved (e.g. an
        // Overload event already reports the backlog's true current size,
        // ahead of what has actually been read back yet) - the scrollbar
        // must track that regardless of mode (docs/Decisions.md #15).
        UpdateVerticalScrollBar();
        return;
    }

    // Measured against followLines_ specifically, even while manual mode is
    // showing something else entirely right now - correct as soon as
    // ResumeFollowing() makes this buffer visible again, and cheap
    // regardless (one GetTextExtentPoint32W() call per new line, not a
    // rescan of the whole buffer).
    const int newMaxWidth = std::max(maxLineWidthPx_, MeasureMaxTextWidth(newLines));
    for (auto& line : newLines) {
        followLines_.push_back(std::move(line));
    }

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
    // Auto-scroll follows the new tail: pin directly to the new bottom, as
    // OnLayoutChanged() does - NOT through ScrollVerticalTo(). The trim
    // above erases lines at the FRONT of followLines_, which shifts every
    // index while topLineIndex_ keeps its old value; when a fast-growing
    // log trimmed more lines than this cycle appended (or a pending line
    // vanished), the new bottom position is numerically BELOW the stale
    // top index. ScrollVerticalTo() took that for "scrolled up by the
    // user" and ended following on its own.
    SetTopPos(MaxTopPos());
    UpdateVerticalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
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
    // (SetTopPos(MaxTopPos()) in AppendFollowLines(), right after the trim) -
    // trimming from the front never reaches that far. While autoScroll_ is
    // false, followLines_ is not rendered at all (see ActiveLines()), so
    // trimming it cannot move anything visible either way.
    // (Never removes the last entry - so a pending last line, see
    // followHasPendingLine_, always survives.)
    // Count first, erase once: erasing line by line from the front moved
    // the whole rest of the buffer for every single line - quadratic, and
    // with a fast-growing log (tens of thousands of short lines trimmed per
    // cycle out of a few hundred thousand) it froze the UI.
    std::size_t drop = 0;
    while (drop + 1 < followLines_.size() &&
           followLines_.back().fileOffset - followLines_[drop].fileOffset > followLinesBudgetBytes_) {
        ++drop;
    }
    if (drop > 0) {
        followLines_.erase(followLines_.begin(), followLines_.begin() + static_cast<std::ptrdiff_t>(drop));
    }
}

// ---------------------------------------------------------------------------
// Manual-window plumbing (docs/Decisions.md #15)
// ---------------------------------------------------------------------------

void TextViewControl::SetBufferConfig(std::int64_t followLinesBudgetBytes, const ManualWindowPlanner::Config& manual) {
    followLinesBudgetBytes_ = std::max<std::int64_t>(1, followLinesBudgetBytes);
    manualPlanner_.SetConfig(manual);
}

void TextViewControl::SetManualWindowRequestCallback(ManualWindowRequestCallback callback) {
    manualWindowRequestCallback_ = std::move(callback);
}

void TextViewControl::SetManualWindowReleaseCallback(ManualWindowReleaseCallback callback) {
    manualWindowReleaseCallback_ = std::move(callback);
}

void TextViewControl::SetManualStallStatusChangedCallback(ManualStallStatusChangedCallback callback) {
    manualStallStatusChangedCallback_ = std::move(callback);
}

void TextViewControl::ReportAutoScrollIfChanged() {
    if (autoScroll_ == lastReportedAutoScroll_) {
        return;
    }
    lastReportedAutoScroll_ = autoScroll_;
    const wchar_t* cause = nextFollowCause_ ? nextFollowCause_ : L"scrolling";
    nextFollowCause_ = nullptr;
    if (autoScrollChangedCallback_) {
        autoScrollChangedCallback_(autoScroll_, cause);
    }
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
    const bool center = pendingJumpOffset_.has_value() && centerOnJump_;
    const std::optional<int> context = pendingJumpOffset_.has_value() ? contextOnJump_ : std::nullopt;
    if (pendingJumpOffset_) {
        // A JUMP (JumpToOffset() - e.g. Ctrl+Home or a scrollbar-thumb
        // drag) was in flight, not incremental scrolling - whatever is
        // currently on screen is irrelevant then; the whole point was to
        // go somewhere else.
        targetOffset = *pendingJumpOffset_;
        pendingJumpOffset_.reset();
        centerOnJump_ = false;
        contextOnJump_.reset();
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
    ScrollVerticalTo(center    ? CenteredTopPos(topLineIndex_)
                     : context ? ContextTopPos(topLineIndex_, *context)
                               : TopPos());

    // F2 wartete auf dieses Fenster (DeferEditMode()).
    if (pendingEditOffset_ && !autoScroll_ && manualWindowLoaded_) {
        const std::int64_t lineStart = *pendingEditOffset_;
        pendingEditOffset_.reset();
        if (!EnterEditModeAt(lineStart) && !pendingEditJumped_) {
            // Nicht im Fenster um die bisherige Position: einmal direkt hin.
            pendingEditJumped_ = true;
            pendingEditOffset_ = lineStart;
            centerOnJump_ = true;
            contextOnJump_.reset();
            JumpToOffset(lineStart);
        }
    }
}

bool TextViewControl::DeferEditMode(std::int64_t lineStart) {
    const std::vector<DisplayLine>& active = ActiveLines();
    bool loaded = false;
    if (!active.empty() && lineStart >= active.front().fileOffset && lineStart <= active.back().fileOffset) {
        loaded = active[FindLineIndexForOffset(active, lineStart)].fileOffset == lineStart;
    }
    if (!autoScroll_ && loaded) {
        return false;  // angehalten und geladen: EnterEditMode() rollt sie selbst ins Bild.
    }
    pendingEditOffset_ = lineStart;
    pendingEditJumped_ = false;
    nextFollowCause_ = L"F2";
    if (autoScroll_ && loaded) {
        // Anhalten wie "Follow Tail" aus; das Manual-Fenster um die
        // aktuelle Position enthaelt die Zeile in aller Regel - sonst
        // springt ProvideManualWindow() einmal direkt hin.
        SetAutoScroll(false);
    } else {
        followLocked_ = true;
        pendingEditJumped_ = true;
        centerOnJump_ = true;
        contextOnJump_.reset();
        JumpToOffset(lineStart);
    }
    nextFollowCause_ = nullptr;
    if (pendingEditOffset_ && !autoScroll_ && manualWindowLoaded_) {
        // Ohne Nachladen erledigt (Sprung innerhalb des Geladenen).
        const std::int64_t start = *pendingEditOffset_;
        pendingEditOffset_.reset();
        EnterEditModeAt(start);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Mode transitions
// ---------------------------------------------------------------------------

void TextViewControl::SetAutoScroll(bool enabled) {
    if (enabled) {
        ResumeFollowing();
        return;
    }
    // An explicit "stop following" (toolbar checkbox "Follow Tail", [12] GUI
    // phase 4): unlike merely scrolling up, it must hold even while the view
    // sits at the file's end - so reaching the end no longer resumes
    // following until SetAutoScroll(true), Ctrl+End or a fresh file (see
    // followLocked_).
    followLocked_ = true;
    if (!autoScroll_) {
        return;  // already manual - only the lock was missing.
    }
    // Enters manual mode centered on wherever the view currently is, same
    // mechanism as ScrollVerticalTo()'s "leaving auto-scroll" branch.
    autoScroll_ = false;
    manualWindowLoaded_ = false;
    const std::int64_t centerOffset = OffsetAtClampedIndex(followLines_, topLineIndex_);
    const FileByteRange requested = manualPlanner_.BeginAt(centerOffset, fileSize_);
    UpdateVerticalScrollBar();
    if (manualWindowRequestCallback_) {
        manualWindowRequestCallback_(requested.start, static_cast<std::size_t>(requested.Length()));
    }
    // Erst jetzt melden: der Callback blendet u.a. die Hinweiszeile ein -
    // das aendert die Groesse der Ansicht (OnLayoutChanged), und das muss
    // auf einen fertig eingestellten Zustand treffen.
    ReportAutoScrollIfChanged();
}

void TextViewControl::ResumeFollowing() {
    const bool wasManual = !autoScroll_;
    // Folgen beendet den Edit-Modus: die Zeile liefe sonst mit dem Caret aus
    // dem Bild. Sie bleibt die aktuelle Zeile - F2 haelt wieder an und holt
    // sie zurueck (DeferEditMode()).
    pendingEditOffset_.reset();
    if (IsEditing()) {
        ExitEditMode();
        NotifySelectionChanged();
    }
    followLocked_ = false;
    autoScroll_ = true;
    manualWindowLoaded_ = false;
    pendingJumpOffset_.reset();
    centerOnJump_ = false;
    contextOnJump_.reset();
    manualLines_.clear();  // no longer needed until manual mode is entered again - see ActiveLines().
    if (wasManual && manualWindowReleaseCallback_) {
        manualWindowReleaseCallback_();
    }
    ReportManualStallStatusIfChanged();  // autoScroll_ is already true above - this reports false if it was true.

    RecomputeMaxLineWidth();
    UpdateHorizontalScrollBar();
    SetTopPos({});
    ScrollVerticalTo(MaxTopPos());
    // Erst am Ende melden: der Callback blendet die Hinweiszeile aus, die
    // Ansicht waechst dadurch (OnLayoutChanged -> ScrollVerticalTo). Vorher
    // zeigte topLineIndex_ dabei noch in den Manual-Puffer - lag der Index
    // hinter dem Ende des Follow-Puffers, galt das als "nach oben
    // gescrollt", und Folgen endete sofort wieder (Toolbar blieb auf Pause).
    ReportAutoScrollIfChanged();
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
        ScrollVerticalTo({FindLineIndexForOffset(active, targetOffset), 0});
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
    ReportAutoScrollIfChanged();  // erst mit fertigem Zustand - siehe SetAutoScroll().
}

void TextViewControl::ShowLineCentered(std::int64_t lineStart) {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (!active.empty() && lineStart >= active.front().fileOffset && lineStart <= active.back().fileOffset) {
        const int index = FindLineIndexForOffset(active, lineStart);
        if (active[index].fileOffset == lineStart) {
            ShowIndexCentered(index);
            return;
        }
    }
    centerOnJump_ = true;
    contextOnJump_.reset();
    JumpToOffset(lineStart);
}

void TextViewControl::ShowLineWithContext(std::int64_t lineStart, int contextLines) {
    const std::vector<DisplayLine>& active = ActiveLines();
    if (!active.empty() && lineStart >= active.front().fileOffset && lineStart <= active.back().fileOffset) {
        const int index = FindLineIndexForOffset(active, lineStart);
        if (active[index].fileOffset == lineStart) {
            ShowIndexWithContext(index, contextLines);
            return;
        }
    }
    centerOnJump_ = false;
    contextOnJump_ = contextLines;
    JumpToOffset(lineStart);
}

void TextViewControl::JumpToEnd() {
    // Reaching the end always means "resume following", regardless of how
    // you get there (Ctrl+End here, or scrolling all the way down - see
    // ScrollVerticalTo()) - same default policy, just invoked directly.
    SetAutoScroll(true);
    nextFollowCause_ = nullptr;  // nur fuer diesen Aufruf, auch ohne Wechsel.
}

void TextViewControl::JumpToStart() {
    // A JUMP straight to file offset 0, not an incremental move to array
    // index 0 of whatever happens to be loaded - see JumpToOffset()'s
    // comment. This is precisely the fix for the originally reported bug:
    // index 0 of a loaded buffer used to silently stand in for "the file's
    // real start", even when it very much was not (docs/Decisions.md #15).
    JumpToOffset(0);
}

void TextViewControl::OnVerticalThumb(int trackPos) {
    // The scrollbar is scaled to the file's byte size, not to
    // ActiveLines()'s index space (see kScrollRangeMax's comment) - trackPos
    // is a position in that scaled space, so dragging the thumb is a JUMP to
    // an arbitrary file offset, not an incremental index move: the target is
    // very likely nowhere near what is currently loaded (e.g. dragging from
    // the middle of a large file straight to the end). Repeated
    // SB_THUMBTRACK messages during one drag are naturally coalesced:
    // ManualWindowPlanner::OnViewportChanged()/BeginAt() only ever track the
    // LATEST requested range, and FileWatchHandler::RequestDisplayWindow()
    // itself only ever services whatever is pending at the start of its next
    // poll cycle - so a fast drag does not queue up a storm of disk reads, it
    // just converges on wherever the thumb ends up.
    const std::int64_t targetOffset =
        fileSize_ > 0 ? (static_cast<std::int64_t>(trackPos) * fileSize_) / kScrollRangeMax : 0;
    JumpToOffset(targetOffset);
}

void TextViewControl::ForEachLineBuffer(const std::function<void(std::vector<DisplayLine>&)>& visit) {
    // Both buffers - followLines_ keeps being fed while manual mode shows
    // manualLines_, and either can become the rendered one again.
    visit(followLines_);
    visit(manualLines_);
}

void TextViewControl::OnSelectionStarted() {
    if (autoScroll_ || !followLocked_) {
        SetAutoScroll(false);
    }
}

void TextViewControl::OnLayoutChanged() {
    if (!autoScroll_ && !manualWindowLoaded_) {
        // Manual mode was just entered and its window is still being read:
        // topLineIndex_ still refers to followLines_ (ProvideManualWindow()
        // re-locates exactly that position), while ActiveLines() is the
        // still-empty manualLines_. Clamping here would reset it to 0 - and
        // the manual window would then center on the file's START. Seen when
        // leaving auto-scroll in a small file: the scrollbar disappears for
        // that moment (resize -> here). Just repaint.
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    // If following, re-pin to the (possibly new) bottom so a resize never
    // breaks auto-scroll. Grows the view (e.g. the paused notice bar hides
    // right after resuming), the new bottom lies ABOVE the old top - through
    // ScrollVerticalTo() that counted as "scrolled up" and ended following
    // again at once. So pin directly here.
    if (autoScroll_) {
        SetTopPos(MaxTopPos());
        UpdateVerticalScrollBar();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    ScrollVerticalTo(TopPos());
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

// ---------------------------------------------------------------------------
// Scrolling
// ---------------------------------------------------------------------------

void TextViewControl::ScrollVerticalTo(ScrollPos target) {
    const bool wasAutoScroll = autoScroll_;
    target = ClampTopPos(target);

    // Default policy transitions from the feature spec (unchanged from
    // section 13): scrolling away from the bottom while following leaves
    // auto-scroll ("Automodus verlassen"); reaching the bottom by any
    // means re-enables it ("am Dateiende in Automodus wechseln"). Making
    // either transition independently configurable (the spec's respective
    // non-default policy option) is deferred - see docs/Decisions.md #13.
    if (target < TopPos() && wasAutoScroll) {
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
        SetTopPos(target);
        autoScroll_ = false;
        manualWindowLoaded_ = false;
        const std::int64_t centerOffset = OffsetAtClampedIndex(followLines_, topLineIndex_);
        const FileByteRange requested = manualPlanner_.BeginAt(centerOffset, fileSize_);
        if (manualWindowRequestCallback_) {
            manualWindowRequestCallback_(requested.start, static_cast<std::size_t>(requested.Length()));
        }
        UpdateVerticalScrollBar();
        InvalidateRect(hwnd_, nullptr, FALSE);
        ReportAutoScrollIfChanged();  // erst mit fertigem Zustand - siehe SetAutoScroll().
        return;
    }

    SetTopPos(target);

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
        // permanently stuck once MaxTopPos()'s array-index clamp was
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
    if (TopPos() >= MaxTopPos() && LoadedReachesFileEnd()) {
        if (!autoScroll_ && !followLocked_) {
            ResumeFollowing();  // already updates the scrollbar/repaints.
            return;
        }
        // Otherwise either already following (nothing to do), or following
        // was stopped explicitly (followLocked_) and stays stopped even here
        // at the end - see SetAutoScroll(false).
    }

    UpdateVerticalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace avtail
