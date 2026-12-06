#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "ManualWindowPlanner.h"
#include "TextViewBase.h"

namespace avtail {

// AVTail's custom text-display control (docs/Decisions.md #13) - owner-drawn
// (no RichEdit/ListView underneath - see docs/Decisions.md #1 on why),
// optional line wrap (#29), native scrollbars, keyboard navigation, hardcoded default
// font/colors (no user configuration yet).
//
//
// Rendering, fonts, variable row heights, horizontal scrolling and the
// raw input handling live in TextViewBase (docs/Decisions.md #21) - this
// class adds only the data sources and the vertical navigation in file
// byte offsets described below.
//
// --- Two independent data sources, one rendered view (docs/Decisions.md #15) ---
// The control's own class comment used to say it is "decoupled from
// FileWatchHandler/FileViewManager" and "holds its entire content in
// memory" - true of the very first cut (section 13), but no longer true
// after the FOLLOW/MANUAL split added in section 15. TextViewControl still
// has no idea what a FileViewManager or an encoding is (SetFollowLines()/
// AppendFollowLines()/ProvideManualWindow() only ever take already-decoded
// text plus the file offset each line started at - see DisplayLine), but it
// is no longer a single unboundedly growing buffer either. It now keeps two:
//
// - followLines_: a small, BOUNDED mirror of FileWatchHandler's own follow
//   (tail-tracking) window, kept up to date by SetFollowLines()/
//   AppendFollowLines() REGARDLESS of which mode is currently active (see
//   TrimFollowLinesToBudget()) - this is what makes returning to auto-scroll
//   after a manual excursion instant: the tail was never allowed to fall
//   behind while the user was looking elsewhere.
// - manualLines_: only populated while manual navigation is active, sourced
//   from an on-demand FileViewManager::RequestDisplayWindow() the caller
//   services via ProvideManualWindow() - see class comment on
//   ManualWindowRequestCallback below and docs/Decisions.md #15's
//   ManualWindowPlanner writeup for the full design (centering, the
//   reload-margin, why a reload is invisible to the user).
//
// autoScroll_ (unchanged in spirit from section 13 - the feature spec's
// "Auto-/Manuell-Modus") selects which of the two is currently rendered.
// Leaving auto-scroll and returning to it work exactly like before from a
// caller's point of view (arrow keys, PageUp/Down, the mouse wheel, the
// scrollbar - see the same default policy comment on ScrollVerticalTo() as
// section 13 had); what changed is what happens UNDER THE HOOD the instant
// that transition occurs.
//
// --- File-size-oriented scrollbar (docs/Decisions.md #15) ---
// Section 13 deliberately left the vertical scrollbar oriented to
// lines_.size() (how many lines happened to be loaded), not the file's
// actual size, as a stated simplification pending exactly this wiring. It
// is now oriented to the file's actual current byte size (SetKnownFileSize()
// keeps this current on every LineChangeEvent, in BOTH modes, so the
// scrollbar reflects a growing/shrinking file even while the user is
// looking at an unrelated, unmoving part of it) via a fixed-resolution
// SCALED position, not a raw byte offset - see UpdateVerticalScrollBar()'s
// comment on why (SCROLLINFO's nMax/nPos are 32-bit ints; file offsets are
// 64-bit). An exact, file-wide line index (which would allow a truly
// line-precise scrollbar even for a huge file) is still explicitly future
// work - see docs/Decisions.md #12's "Der Zeilen-Offset-Index".
class TextViewControl : public TextViewBase {
public:
    TextViewControl();
    ~TextViewControl() override;

    TextViewControl(const TextViewControl&) = delete;
    TextViewControl& operator=(const TextViewControl&) = delete;

    // --- Follow-buffer feed (docs/Decisions.md #15) ---
    // Both keep followLines_ up to date REGARDLESS of the current mode -
    // see class comment. SetFollowLines() additionally jumps to (and
    // thereby starts/resumes following) the last line if auto-scroll is
    // currently active, mirroring section 13's original SetLines() default
    // for Loaded/Rotated/TruncatedInPlace: those events hand back the
    // decoder's full re-decode of the current follow window from scratch,
    // which is indistinguishable from a freshly opened file as far as this
    // control is concerned. `fileSize` is threaded through on every call -
    // see SetKnownFileSize().
    //
    // `pendingLine`: the current, not yet terminated last line of the file
    // (LineChangeEvent::pendingLeftover) - [03]/[04] want it shown live
    // while it is being written. It is kept as the last entry of
    // followLines_ and replaced on every call; once terminated it arrives as
    // an ordinary line with the same file offset.
    void SetFollowLines(std::vector<DisplayLine> lines, std::optional<DisplayLine> pendingLine,
                        std::int64_t fileSize);
    void AppendFollowLines(std::vector<DisplayLine> newLines, std::optional<DisplayLine> pendingLine,
                           std::int64_t fileSize);

    // Updates only the scrollbar's file-size bound, touching neither
    // followLines_ nor manualLines_ - for LineChangeEvent kinds that carry
    // no new line content (Unchanged/Deleted) but do carry the file's
    // current size, and for keeping the scrollbar accurate while manual
    // mode is showing unrelated content elsewhere in the file (see class
    // comment "File-size-oriented scrollbar"). SetFollowLines()/
    // AppendFollowLines()/ProvideManualWindow() already update this
    // themselves - only needed as its own call for events that call none
    // of those.
    void SetKnownFileSize(std::int64_t fileSize);

    // --- Manual-window plumbing (docs/Decisions.md #15) ---
    // Fired whenever manual navigation needs a window loaded from disk -
    // either the instant the user leaves auto-follow (first entry into
    // manual mode - see ScrollVerticalTo()/JumpToOffset()) or, later,
    // whenever ManualWindowPlanner::OnViewportChanged() decides the
    // viewport has come within the reload margin of the currently loaded
    // manual window's edge. The callback's job is exactly one call:
    // FileViewManager::RequestDisplayWindow(offset, length) - and, once
    // that request has actually been serviced (which fires no event of its
    // own - see FileViewManager::CurrentDisplayWindow()'s comment), calling
    // ProvideManualWindow() back in here. TextViewControl deliberately has
    // no reference to FileViewManager itself (see docs/Decisions.md #13's
    // "bewusste Vereinfachung", carried forward): it only ever asks for a
    // byte range and later receives decoded lines for one.
    using ManualWindowRequestCallback = std::function<void(std::int64_t offset, std::size_t length)>;
    void SetManualWindowRequestCallback(ManualWindowRequestCallback callback);

    // Fired the moment manual mode ends and auto-scroll resumes (reaching
    // the file's true current end, by any means - see ScrollVerticalTo()'s
    // default-policy comment) - the caller's job is
    // FileViewManager::ReleaseManualWindow(), handing the display window
    // back to mirroring the follow window (docs/Decisions.md #11/#12).
    // Fired only for an actual manual->follow transition, never
    // spuriously - see ResumeFollowing()'s guard.
    using ManualWindowReleaseCallback = std::function<void()>;
    void SetManualWindowReleaseCallback(ManualWindowReleaseCallback callback);

    // docs/Decisions.md #17 - "Robustheit bei extrem langen Zeilen": fired
    // whenever ManualWindowPlanner::IsStalled() changes value - i.e. edge-
    // triggered, not on every check - so a client can update a status
    // display (e.g. "keine Zeilengrenze in der Naehe gefunden") without
    // having to poll or de-duplicate itself. `stalled == true` means manual
    // navigation has given up finding a line boundary in the current
    // direction after Config::maxConsecutiveEmptyReloads attempts (a single
    // line spans at least that many half-windows with no terminator
    // anywhere in it); `false` means it is navigable again - either a
    // reload succeeded, or the user left manual mode entirely (see
    // ResumeFollowing(), which always reports false on the way out).
    using ManualStallStatusChangedCallback = std::function<void(bool stalled)>;
    void SetManualStallStatusChangedCallback(ManualStallStatusChangedCallback callback);

    // Delivers a previously requested manual window's decoded content
    // (windowStart/windowEnd are the RAW byte bounds actually served - not
    // necessarily lines.front()/back().fileOffset, since a window's first/
    // last line can itself be a dropped fragment; TextViewControl needs the
    // true bounds to know whether scrolling further would even need
    // another reload, see CanReachFileStart()/CanReachFileEnd() usage in
    // ScrollVerticalTo()). If this control has since left manual mode again
    // (e.g. the user hit Ctrl+End before this request landed), the call is
    // a no-op other than updating fileSize_ - there is nothing left to
    // swap in for. Otherwise performs the "seamless swap" central to
    // docs/Decisions.md #15: the exact file offset currently at the top of
    // the viewport is preserved across the swap (re-located in the new
    // data), so nothing visibly moves even though the underlying buffer
    // was just replaced.
    void ProvideManualWindow(std::vector<DisplayLine> lines, std::int64_t windowStart,
                              std::int64_t windowEnd, std::int64_t fileSize);

    // Whether the view currently follows the end of the content ("Auto
    // mode" in the feature spec). Also flips as a side effect of vertical
    // scrolling (see ScrollVerticalTo()'s comment) to match the spec's
    // stated *default* policies for both mode transitions. Making either
    // transition independently configurable (the spec's non-default policy
    // option) is deferred - see docs/Decisions.md #13.
    bool IsAutoScroll() const { return autoScroll_; }
    // true: resume following (like Ctrl+End). false: an explicit "stop
    // following" (toolbar, [12] GUI phase 4) - the view stays where it is,
    // even at the file's end, until following is resumed explicitly (see
    // followLocked_). Plain scrolling keeps its default policies.
    void SetAutoScroll(bool enabled);
    bool IsFollowLocked() const { return followLocked_; }

    // Shows the start of the file - the same jump as Ctrl+Home. For opening
    // a file without "Follow Tail" ([12] GUI, Phase 1, "Open..."): called
    // once right after the first SetFollowLines(). If the whole file fits on
    // one page, the view is already at its top and simply keeps following;
    // otherwise this leaves auto-scroll exactly like scrolling up would.
    void ShowFileStart() { JumpToStart(); }

    // Toolbar checkbox "Follow Tail" ([12] GUI, Phase 4): fired whenever
    // IsAutoScroll() changes - edge-triggered, by any means (scrolling,
    // Ctrl+End, SetAutoScroll(), a fresh Loaded file...). Synchronous, on the
    // UI thread.
    // `cause`: Ausloeser fuer das Log ([14]) - "scrolling", "Ctrl+End" oder
    // was SetNextFollowCause() vorher gesetzt hat.
    using AutoScrollChangedCallback = std::function<void(bool autoScroll, const wchar_t* cause)>;
    // Ausloeser des naechsten Wechsels (nur fuer diesen einen Aufruf).
    void SetNextFollowCause(const wchar_t* cause) { nextFollowCause_ = cause; }
    // [14] Advanced: Buffers - Zeilenbudget des Follow-Puffers (Rohbyte-
    // Spanne) und die Grenzen des Manual-Fensters; gelten sofort.
    void SetBufferConfig(std::int64_t followLinesBudgetBytes, const ManualWindowPlanner::Config& manual);
    void SetAutoScrollChangedCallback(AutoScrollChangedCallback callback) {
        autoScrollChangedCallback_ = std::move(callback);
    }

    // File offset of the topmost visible line, and a jump to an arbitrary
    // offset (the same jump the scrollbar thumb performs) - used to keep the
    // position across an encoding change, which re-delivers the file as a
    // fresh Loaded event (FileViewManager::SetEncodingOverride()).
    std::int64_t TopFileOffset() const { return OffsetAtClampedIndex(ActiveLines(), topLineIndex_); }
    void ShowFileOffset(std::int64_t offset) { JumpToOffset(offset); }

    // "Goto Line" ([12] Phase 7): die Zeile, die bei `lineStart` beginnt,
    // anzeigen - liegt sie nicht schon ganz im sichtbaren Bereich, moeglichst
    // senkrecht mittig. Ausserhalb des geladenen Puffers ueber einen Sprung
    // (Manual-Fenster), gezeichnet wird erst, wenn es da ist.
    void ShowLineCentered(std::int64_t lineStart);
    // Mitfuehren mit der Trefferansicht (docs/Decisions.md #35): die Zeile,
    // die bei `lineStart` beginnt, so anzeigen, dass ihr Anfang sichtbar ist
    // - ist er das nicht schon, mit bis zu `contextLines` Zeilen darueber
    // (siehe TextViewBase::ContextTopPos()). Ausserhalb des geladenen Puffers
    // wie ShowLineCentered() ueber einen Sprung.
    void ShowLineWithContext(std::int64_t lineStart, int contextLines);
    // Anfang der letzten Zeile der Datei (der Folge-Puffer reicht immer bis
    // zum Dateiende) - die "aktuelle Zeile", solange nichts markiert ist.
    std::optional<std::int64_t> LastLineOffset() const {
        return followLines_.empty() ? std::nullopt : std::optional<std::int64_t>(followLines_.back().fileOffset);
    }

    // [20] Hauptansicht: Symbol eines Filtertreffers fuer die Zeile ab
    // `fileOffset` (nullopt = Zeilenstartkreis).
    using HitSymbolProvider = std::function<std::optional<GutterSymbol>(std::int64_t fileOffset)>;
    void SetHitSymbolProvider(HitSymbolProvider provider) { hitSymbolProvider_ = std::move(provider); }

protected:
    std::optional<GutterSymbol> GutterSymbolOf(const DisplayLine& line) const override {
        return hitSymbolProvider_ ? hitSymbolProvider_(line.fileOffset) : std::nullopt;
    }
    // TextViewBase hooks - see there.
    // Bis das erste Manual-Fenster einer Manual-Sitzung eintrifft, bleibt
    // der Folge-Puffer sichtbar (statt eines leeren Bildes) - topLineIndex_
    // zeigt bis dahin ohnehin in ihn (siehe ProvideManualWindow()). Wichtig
    // seit Phase 7: ein Klick zum Markieren haelt das Folgen an.
    const std::vector<DisplayLine>& ActiveLines() const override {
        return autoScroll_ || manualLines_.empty() ? followLines_ : manualLines_;
    }

    // Ordinary, incremental vertical scrolling: `target.line` is an index
    // into the CURRENTLY active buffer (followLines_ while auto-scrolling,
    // manualLines_ in manual mode). See the .cpp for the mode-transition and
    // manual-reload-margin logic layered underneath this in section 15.
    void ScrollVerticalTo(ScrollPos target) override;
    void UpdateVerticalScrollBar() override;
    // Ctrl+Home/SB_TOP: a jump to file offset 0 (JumpToOffset()).
    void JumpToStart() override;
    // Ctrl+End/SB_BOTTOM: always exactly SetAutoScroll(true)'s effect
    // (reaching the end always means "resume following", regardless of
    // how you got there - same default policy as ordinary scrolling).
    void JumpToEnd() override;
    void NoteFollowCause(const wchar_t* cause) override { nextFollowCause_ = cause; }
    // Thumb drag: a jump to the file offset the scaled position stands for.
    void OnVerticalThumb(int trackPos) override;
    void ForEachLineBuffer(const std::function<void(std::vector<DisplayLine>&)>& visit) override;
    void OnLayoutChanged() override;
    // Markieren haelt das Folgen an ([12] Phase 7, Rueckfrage 4) - wie
    // "Follow Tail" aus; Ctrl+End nimmt es wieder auf.
    void OnSelectionStarted() override;
    // F2 waehrend des Folgens oder fuer eine nicht geladene Zeile: Folgen
    // anhalten, die Zeile holen, dann erst der Edit-Modus.
    bool DeferEditMode(std::int64_t lineStart) override;

private:
    HitSymbolProvider hitSymbolProvider_;
    // A JUMP to an arbitrary file offset, as opposed to an incremental
    // move - used for Ctrl+Home (offset 0), and for a scrollbar-thumb drag
    // (SB_THUMBTRACK/SB_THUMBPOSITION), which can land anywhere in the file
    // in one step, not just one line away from wherever the view currently
    // is. See the .cpp for why this needs different handling from
    // ScrollVerticalTo() (the target is very likely not even in the
    // currently loaded buffer at all).
    void JumpToOffset(std::int64_t targetOffset);

    // Shared by the "scrolled down to the file's true current end"
    // detection inside ScrollVerticalTo() and by SetAutoScroll(true)/
    // JumpToEnd(): leaves manual mode (if it was active - see the
    // ManualWindowReleaseCallback guard inside), resumes rendering
    // followLines_, and re-pins the view to its end.
    void ResumeFollowing();

    // Compares manualPlanner_.IsStalled() against the last value reported
    // via ManualStallStatusChangedCallback and fires the callback only if
    // it changed (docs/Decisions.md #17) - called after every
    // OnWindowServiced() (inside ProvideManualWindow()) and from
    // ResumeFollowing(), the only two places the planner's stalled state
    // can possibly change.
    void ReportManualStallStatusIfChanged();
    // Fires autoScrollChangedCallback_ if autoScroll_ differs from what was
    // last reported - called right after every assignment to autoScroll_.
    void ReportAutoScrollIfChanged();

    // Whether the currently active buffer's loaded bounds happen to reach
    // the file's real, current end - i.e. whether scrolling past
    // MaxTopIndex() would need another disk read at all, or whether there
    // is genuinely nothing more that way right now. Always true in follow
    // mode (the follow window's end, by construction, IS the file's
    // current end). The symmetric "reached the real file START" question
    // needs no equivalent helper: ManualWindowPlanner::OnViewportChanged()
    // already refuses to reload toward an edge that is already offset 0
    // (see its own comment), so scrolling simply stops at index 0 of
    // whatever is loaded with no further action needed - there is no
    // "leave manual mode" policy tied to reaching the start the way there
    // is for reaching the end.
    bool LoadedReachesFileEnd() const;

    // Drops complete lines from the FRONT of followLines_ until its byte
    // span (last line's offset minus first line's offset) no longer
    // exceeds a small multiple of ManualWindowPlanner::Config::windowSize -
    // see AppendFollowLines()'s .cpp comment for why this only runs while
    // auto-scrolling (so it can never trim anything currently visible) and
    // why it exists at all (section 13's original AppendLines() had no
    // such bound and simply grew forever for the lifetime of a follow
    // session - see docs/Decisions.md #15).
    void TrimFollowLinesToBudget();

    std::vector<DisplayLine> followLines_;
    std::vector<DisplayLine> manualLines_;

    std::int64_t fileSize_ = 0;

    // Raw byte bounds of manualLines_ as last served by ProvideManualWindow() -
    // NOT necessarily manualLines_.front()/back().fileOffset (see that
    // method's comment). Only meaningful while manualWindowLoaded_ is true.
    std::int64_t manualWindowStart_ = 0;
    std::int64_t manualWindowEnd_ = 0;
    bool manualWindowLoaded_ = false;

    ManualWindowPlanner manualPlanner_;
    std::int64_t followLinesBudgetBytes_ = std::int64_t{4} << 20;
    ManualWindowRequestCallback manualWindowRequestCallback_;
    ManualWindowReleaseCallback manualWindowReleaseCallback_;
    ManualStallStatusChangedCallback manualStallStatusChangedCallback_;
    // See ReportManualStallStatusIfChanged() - the last value actually
    // delivered to manualStallStatusChangedCallback_, so it only fires on
    // an actual change.
    bool lastReportedManualStall_ = false;
    AutoScrollChangedCallback autoScrollChangedCallback_;
    bool lastReportedAutoScroll_ = true;
    // Set by SetAutoScroll(false) - the explicit "stop following" of the
    // toolbar: while set, reaching the file's end does NOT resume following
    // (unlike after plain scrolling). Cleared by any ResumeFollowing()
    // (SetAutoScroll(true), Ctrl+End) and by SetFollowLines() (fresh file).
    bool followLocked_ = false;
    const wchar_t* nextFollowCause_ = nullptr;
    // Whether the last entry of followLines_ is the pending (not yet
    // terminated) last line - see SetFollowLines()/AppendFollowLines().
    bool followHasPendingLine_ = false;

    // Set by JumpToOffset() for the duration of an outstanding manual-window
    // request that was triggered by a JUMP (as opposed to incremental
    // scrolling): ProvideManualWindow() re-centers on this offset rather
    // than on topLineIndex_'s current position, which - for a jump - points
    // at content the swap is specifically trying to get AWAY from (see
    // JumpToOffset()'s .cpp comment).
    std::optional<std::int64_t> pendingJumpOffset_;
    // F2 wartet auf das Manual-Fenster mit dieser Zeile (DeferEditMode());
    // ProvideManualWindow() beginnt dann den Edit-Modus. Hoechstens ein
    // Nachsprung, falls das erste Fenster die Zeile nicht enthielt.
    std::optional<std::int64_t> pendingEditOffset_;
    bool pendingEditJumped_ = false;
    // Der laufende Sprung kommt von ShowLineCentered(): die Zielzeile mittig
    // statt oben anzeigen.
    bool centerOnJump_ = false;
    // Der laufende Sprung kommt von ShowLineWithContext(): die Zielzeile mit
    // so vielen Zeilen darueber anzeigen.
    std::optional<int> contextOnJump_;

    bool autoScroll_ = true;
};

}  // namespace avtail
