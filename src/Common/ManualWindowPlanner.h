#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace avtail {

// A half-open byte range [start, end) of the watched file - `end` is
// exclusive, same convention as FileWindowSnapshot::windowStart + data.size().
struct FileByteRange {
    std::int64_t start = 0;
    std::int64_t end = 0;

    std::int64_t Length() const { return end - start; }
};

// docs/Decisions.md #15 - "Manuelles Navigationsfenster & dateigroessen-
// orientierter Rollbalken". Read that section first; this class is the pure-
// logic half of that design (the half that can be unit-tested the same way
// as FileWindow/FileWatchHandler/TextDecoder/FileViewManager already are -
// see docs/Decisions.md #13's "Noch offen" on why TextViewControl's own
// scroll arithmetic could not get the same treatment). It never touches a
// file, a FileViewManager, or an HWND - it only ever computes byte ranges
// from byte ranges. All the actual I/O (calling
// FileViewManager::RequestDisplayWindow(), noticing when that request has
// been serviced - see below on why that needs polling) is the caller's job;
// see TextViewControl's ManualWindowRequestCallback/ProvideManualWindow()
// and main.cpp's wiring of both.
//
// --- The problem this solves ---
// Before this existed, AVTail's manual ("look around by hand") scrolling was
// not backed by its own data source at all: TextViewControl simply kept
// showing whatever the FOLLOW buffer (FileWatchHandler's tail-tracking
// window, docs/Decisions.md #11) happened to have accumulated. Two visible
// symptoms followed, both reported by the project owner after using a real,
// already-large file: (1) scrolling up eventually hit a line you could not
// scroll past that was NOT the file's actual first line, and that line's
// text visibly started mid-sentence (its true beginning was never read at
// all) - because the follow buffer's initial window starts at
// "file end - followWindowSize" for an already-large file, not at file
// offset 0, and (2) the vertical scrollbar reflected how many lines
// happened to be loaded, not the file's actual size, so it never grew or
// shrank as the file did. (2) is fixed at the TextViewControl/main.cpp
// layer (see docs/Decisions.md #15); this class exists for (1) and for the
// general requirement behind it: manual navigation needs its OWN buffer,
// independent of the follow buffer, that can actually reach every part of
// the file.
//
// --- The design ---
// A manual/display window is a client-chosen [offset, length) slice of the
// file, served via FileWatchHandler::RequestDisplayWindow() (already
// existed, unused by the GUI until now). Two requirements drive how this
// class decides when and where to request a new one:
//
// 1. "Not on every line": re-reading from disk on every single arrow-key
//    press would defeat the entire point of buffering - scrolling would
//    feel exactly as slow as issuing one disk read per line. Instead, a
//    window is requested generously (Config::windowSize, default 1 MiB -
//    the same size as FileWatchHandler's own follow window) CENTERED on
//    where the user currently is, so there is plenty of room to scroll
//    around in either direction before another read is needed at all.
//
// 2. "Reload before you run out, not after": OnViewportChanged() is cheap
//    to call on every scroll step precisely because most calls do nothing -
//    they just compare the current position against the already-known
//    loaded bounds. A reload is triggered once the *remaining* buffered
//    distance in the direction of travel drops below Config::reloadMarginBytes
//    (default 100 KB, a flat byte margin - the feature spec explicitly
//    allows starting with a flat KB figure rather than an exact "N screen
//    pages" estimate, which would need an average-bytes-per-line figure
//    that varies per file and is not tracked anywhere yet). Because the
//    window is much larger than the margin, ordinary scrolling crosses many
//    lines - typically a full screen's worth of PageUp/PageDown presses or
//    a long mouse-wheel scroll - between reloads, not one reload per line.
//
// --- "Invisible" reloads: why this class does not, by itself, make that
// happen ---
// A reload triggered by (2) above still takes time (a real ReadFile() on a
// background thread - typically well under the ~100ms poll interval, but
// never instantaneous). The class deliberately keeps reporting the OLD
// window from LoadedRange() for the entire time a new one is in flight
// (HasPendingRequest() is how a caller knows one is outstanding) - only
// OnWindowServiced() ever advances LoadedRange(). This is what makes the
// swap invisible on the TextViewControl side: the view keeps rendering the
// still-perfectly-valid old buffer's content right up until the new one has
// actually been read, then swaps to the new buffer while keeping the exact
// same file offset at the top of the viewport (so nothing visibly jumps) -
// see TextViewControl::ProvideManualWindow()'s comment for that half of the
// mechanism. This class only ever computes WHICH range to request and WHEN;
// it holds no data of its own.
//
// --- Why "polling" instead of an event ---
// FileWatchHandler::RequestDisplayWindow() is fire-and-forget by design
// (docs/Decisions.md #11): it hands the request to the background thread
// and returns immediately, and servicing it does not fire any
// FileChangeEvent (only the follow buffer's own changes do - see
// FileWatchHandler::ServiceManualWindowRequest(), which updates
// displaySnapshot_ but never calls Fire()). A caller therefore has to
// notice completion by checking FileViewManager's current display-window
// bounds against what it asked for. main.cpp does this cheaply by piggy-
// backing on the LineChangeEvent traffic that already arrives on the UI
// thread every ~100ms regardless (FileWatchHandler's Unchanged heartbeat
// guarantees at least one message per poll cycle even on an otherwise
// perfectly idle file) rather than adding a second, redundant timer.
class ManualWindowPlanner {
public:
    struct Config {
        // Total size of a manual/display window requested at once - see
        // class comment point 1. Default matches FileWatchHandler's own
        // followWindowSize default (1 MiB) purely for consistency; the two
        // are otherwise unrelated (this window is requested via
        // RequestDisplayWindow(), never touches the follow window).
        std::size_t windowSize = std::size_t{1} << 20;

        // See class comment point 2. Deliberately a flat byte figure for
        // now (docs/Decisions.md #15) rather than a screen-page estimate.
        std::int64_t reloadMarginBytes = 100 * 1024;

        // docs/Decisions.md #17 - "Robustheit bei extrem langen Zeilen"
        // stability measure: how many consecutive reloads may come back
        // with NO usable line at all (see OnWindowServiced()'s
        // `containedAnyLines`) before this planner gives up and stops
        // requesting further ones (IsStalled() becomes true) rather than
        // continuing indefinitely. Exists for the case where a single line
        // is longer than windowSize itself (an out-of-control logging
        // process appending endless text with no line break, or a binary
        // file mistakenly opened as text) - without a cap, every such
        // reload keeps re-centering on the same empty window's start and
        // walking toward file offset 0 one windowSize/2 step at a time,
        // forever if the whole file has no line boundary at all. A handful
        // of attempts is enough to distinguish "temporarily near an
        // ordinary line, one more reload will find it" from "this
        // direction has no line boundary within reach at all".
        int maxConsecutiveEmptyReloads = 5;
    };

    explicit ManualWindowPlanner(Config config = {});

    // Call exactly once when manual navigation starts from scratch: either
    // the user just left auto-follow (centerOffset = the file offset that
    // was at the top of the viewport at that moment, so the freshly
    // requested window is guaranteed to cover it and nothing visibly
    // moves), or an arbitrary jump was requested (e.g. a scrollbar-thumb
    // drag straight to some far-away position, or a future "go to
    // offset"/search-hit feature) that lands outside whatever is currently
    // loaded. Always returns a window to request - there is no "nothing to
    // do" case for a fresh start. Overwrites any previously pending
    // request: a caller that decides to jump to a fresh unrelated position
    // has, by definition, made whatever was previously being fetched
    // obsolete (see TextViewControl::JumpToOffset()).
    //
    // Also clears IsStalled() - a fresh center position deserves a fresh
    // set of attempts, independent of whatever happened at wherever the
    // user was navigating before (docs/Decisions.md #17).
    FileByteRange BeginAt(std::int64_t centerOffset, std::int64_t fileSize);

    // Call on every manual scroll step, however small (a single line, a
    // page, a mouse-wheel notch), with the file offsets currently at the
    // TOP and BOTTOM of the visible viewport and the file's current size
    // (which the caller must keep up to date even during manual browsing -
    // see docs/Decisions.md #15 on why the scrollbar, and therefore this
    // margin check, has to track a file that keeps growing/shrinking even
    // while the user is looking at an unrelated, unmoving part of it).
    // Returns the window to request if a reload is now warranted (see class
    // comment point 2); std::nullopt on the (overwhelmingly common) call
    // that needs no reload. Never issues a second request while one is
    // already outstanding - see HasPendingRequest(). Also returns
    // std::nullopt once IsStalled() has become true (docs/Decisions.md
    // #17) - a caller that keeps calling this after that point gets
    // silence, by design, rather than an endless string of reloads.
    //
    // BOTH offsets matter, not just the top one - this was the source of a
    // real, asymmetric bug (docs/Decisions.md #15, "Nachtrag: sehr lange
    // Zeilen"): the margin has to be measured from whichever edge of the
    // *visible screen* is actually approaching the loaded window's edge.
    // For upward scrolling that is the TOP line (moving toward
    // loadedRange_.start), which is why an earlier version of this method
    // that only took a single "top of view" offset happened to work
    // correctly for that direction. For DOWNWARD scrolling, though, the
    // relevant edge is the BOTTOM of the screen (moving toward
    // loadedRange_.end) - with short lines the difference between "top of
    // screen" and "bottom of screen" is a few hundred bytes at most, small
    // enough next to a 100 KB margin to never matter in practice. With very
    // long lines (tens of KB each - a real file the project owner tested
    // with had 10,000-30,000 characters per line), a full screen's worth of
    // visible rows can itself span hundreds of KB, comparable to or larger
    // than the margin itself: checking only the top line's offset could
    // report "plenty of room left" while the bottom of the screen had
    // already run past the loaded window's end - stalling downward
    // scrolling permanently once the caller's own array-index clamp (no
    // more loaded lines to advance into) was reached, since by then it was
    // too late for THIS check to still trigger a reload.
    std::optional<FileByteRange> OnViewportChanged(std::int64_t topOfViewOffset,
                                                     std::int64_t bottomOfViewOffset, std::int64_t fileSize);

    // Call once the window most recently requested (via BeginAt() or a
    // reload from OnViewportChanged()) has actually been read back - i.e.
    // once the caller has confirmed, by polling FileViewManager (see class
    // comment "why polling"), that its display window now matches what was
    // requested. Until this is called, LoadedRange() keeps reporting the
    // *previous* window - the mechanism that keeps a pending reload
    // invisible (see class comment).
    //
    // `containedAnyLines` (docs/Decisions.md #17): whether the caller
    // actually got at least one usable line out of this window (in
    // TextViewControl terms: `!lines.empty()` for what was just decoded).
    // false resets nothing by itself except advancing a consecutive-miss
    // counter - once that counter reaches Config::maxConsecutiveEmptyReloads,
    // IsStalled() becomes true and OnViewportChanged() stops requesting
    // further reloads (see its comment). true (the overwhelmingly common
    // case) resets the counter and clears IsStalled() immediately - a
    // single successful reload is enough to prove this neighborhood of the
    // file is navigable again.
    void OnWindowServiced(FileByteRange servedRange, bool containedAnyLines);

    // The window this planner currently considers authoritative: the
    // previous one while a reload is in flight, the new one right after
    // OnWindowServiced(). {0, 0} until the first BeginAt().
    FileByteRange LoadedRange() const { return loadedRange_; }

    // Whether a request made via BeginAt()/OnViewportChanged() is still
    // waiting for its matching OnWindowServiced() call.
    bool HasPendingRequest() const { return pendingRequest_.has_value(); }
    std::optional<FileByteRange> PendingRequest() const { return pendingRequest_; }

    // docs/Decisions.md #17 - true once Config::maxConsecutiveEmptyReloads
    // consecutive OnWindowServiced(..., /*containedAnyLines=*/false) calls
    // have happened without an intervening successful one: this planner has
    // given up trying to find a line boundary in the current direction of
    // travel (a single line spans at least
    // maxConsecutiveEmptyReloads * windowSize/2 bytes with no terminator
    // anywhere in it - the "runaway line" scenario the whole measure exists
    // for) and will not request further reloads (see OnViewportChanged())
    // until a fresh BeginAt() gives it a new position to try. A caller
    // (TextViewControl) surfaces this as a status the application can
    // display - see its ManualStallStatusChangedCallback.
    bool IsStalled() const { return stalled_; }

    // Neue Grenzen ([14] Advanced: Buffers) - gelten ab der naechsten
    // Anfrage; ein laufender Zustand bleibt.
    void SetConfig(const Config& config) { config_ = config; }
    const Config& GetConfig() const { return config_; }

private:
    FileByteRange CenteredWindow(std::int64_t centerOffset, std::int64_t fileSize) const;

    Config config_;
    FileByteRange loadedRange_{0, 0};
    std::optional<FileByteRange> pendingRequest_;

    // docs/Decisions.md #17 - see IsStalled()/Config::maxConsecutiveEmptyReloads.
    int consecutiveEmptyReloads_ = 0;
    bool stalled_ = false;
};

}  // namespace avtail
