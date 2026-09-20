#include "ManualWindowPlanner.h"

#include <algorithm>

namespace avtail {

ManualWindowPlanner::ManualWindowPlanner(Config config) : config_(config) {}

// Centers a window of config_.windowSize bytes on centerOffset, then clamps
// it into [0, fileSize] - but clamps by SHIFTING the window first, not by
// independently clamping each edge. Independently clamping start to >= 0
// and end to <= fileSize would silently produce an undersized window near
// either end of the file (e.g. centering on offset 0 would clamp start to 0
// but leave end at only windowSize/2, throwing away the other half of the
// budget instead of using it to look further forward) - exactly the
// opposite of what centering near a file edge should do (use the FULL
// budget, just skewed toward the side that has room). Shifting first means
// a window near an edge is always as large as min(windowSize, fileSize)
// allows, never smaller just because it is near an edge.
FileByteRange ManualWindowPlanner::CenteredWindow(std::int64_t centerOffset, std::int64_t fileSize) const {
    fileSize = std::max<std::int64_t>(fileSize, 0);
    centerOffset = std::clamp<std::int64_t>(centerOffset, 0, fileSize);

    const std::int64_t half = static_cast<std::int64_t>(config_.windowSize / 2);
    std::int64_t start = centerOffset - half;
    std::int64_t end = start + static_cast<std::int64_t>(config_.windowSize);

    if (start < 0) {
        end -= start;  // shift right by the overshoot (end grows, start becomes 0 below).
        start = 0;
    }
    if (end > fileSize) {
        start -= (end - fileSize);  // shift left by the overshoot.
        end = fileSize;
    }
    // A file smaller than windowSize can still leave start negative after
    // the second shift (both edges pulled the window in opposite
    // directions) - final clamp covers that (the whole file is then one
    // window, which is exactly right).
    start = std::clamp<std::int64_t>(start, 0, fileSize);

    return FileByteRange{start, end};
}

FileByteRange ManualWindowPlanner::BeginAt(std::int64_t centerOffset, std::int64_t fileSize) {
    const FileByteRange window = CenteredWindow(centerOffset, fileSize);
    pendingRequest_ = window;
    // A fresh center position deserves a fresh set of attempts - see
    // IsStalled()'s comment (docs/Decisions.md #17).
    consecutiveEmptyReloads_ = 0;
    stalled_ = false;
    return window;
}

std::optional<FileByteRange> ManualWindowPlanner::OnViewportChanged(std::int64_t topOfViewOffset,
                                                                      std::int64_t bottomOfViewOffset,
                                                                      std::int64_t fileSize) {
    // A request is already outstanding - do not pile a second one on top of
    // it before the first has even landed. That request already reflects
    // the most recent position we knew about when it was issued; once
    // OnWindowServiced() lands, LoadedRange() advances and future calls
    // here resume evaluating the margin against the fresh window. Without
    // this guard, fast scrolling (or a scrollbar being dragged - see
    // TextViewControl::JumpToOffset()) could fire a new RequestDisplayWindow()
    // on every single call, most of which would be obsolete before they
    // even got serviced.
    if (pendingRequest_) {
        return std::nullopt;
    }
    // docs/Decisions.md #17 - gave up on this neighborhood of the file
    // after too many consecutive reloads that found no usable line at all
    // (see IsStalled()/OnWindowServiced()) - stay silent until a fresh
    // BeginAt() gives this planner a new position to try, rather than
    // requesting yet another reload that is very likely to fail the same
    // way.
    if (stalled_) {
        return std::nullopt;
    }

    // How much buffered room is left between the visible viewport and each
    // edge of the still-loaded window, in the direction that matters: how
    // much further the user could keep scrolling that way before running
    // out of already-read data. Deliberately asymmetric which offset is
    // used for which direction - see this method's header comment (the
    // "BOTH offsets matter" paragraph) for why: topOfViewOffset is the
    // leading edge when scrolling toward loadedRange_.start,
    // bottomOfViewOffset is the leading edge when scrolling toward
    // loadedRange_.end, and for long lines these can differ by far more
    // than the margin itself. A reload is only worth triggering once one of
    // these actually drops below the margin - see class comment point 2 on
    // why NOT reloading on every step is the entire point of this class
    // existing.
    const std::int64_t distanceToStart = topOfViewOffset - loadedRange_.start;
    const std::int64_t distanceToEnd = loadedRange_.end - bottomOfViewOffset;

    // No point reloading toward an edge that is already the true edge of
    // the file (loadedRange_.start == 0, or loadedRange_.end == fileSize) -
    // there is nothing more to fetch that way regardless of how close the
    // viewport gets to it. TextViewControl relies on exactly this to know
    // when it has genuinely reached the file's real start/end rather than
    // just the edge of one particular loaded chunk.
    const bool nearStart = distanceToStart < config_.reloadMarginBytes && loadedRange_.start > 0;
    const bool nearEnd = distanceToEnd < config_.reloadMarginBytes && loadedRange_.end < fileSize;
    if (!nearStart && !nearEnd) {
        return std::nullopt;
    }

    // Centered on the middle of the visible viewport, not just its top edge -
    // with short lines the two are close enough not to matter, but with very
    // long lines (see header comment) the viewport itself can span a
    // meaningful fraction of the window; centering on its middle instead of
    // its top gives the new window the best chance of comfortably covering
    // BOTH the top and the bottom of what is currently on screen, rather
    // than immediately needing another reload one step later.
    const std::int64_t viewportCenter = topOfViewOffset + (bottomOfViewOffset - topOfViewOffset) / 2;
    const FileByteRange window = CenteredWindow(viewportCenter, fileSize);
    // Degenerate case: recentering computed the exact same range we already
    // have loaded (e.g. the whole file already fits in one window, so
    // CenteredWindow() keeps returning [0, fileSize) no matter where the
    // viewport is) - requesting it again would just be a wasted round trip
    // through FileWatchHandler for no behavioral change.
    if (window.start == loadedRange_.start && window.end == loadedRange_.end) {
        return std::nullopt;
    }

    pendingRequest_ = window;
    return window;
}

void ManualWindowPlanner::OnWindowServiced(FileByteRange servedRange, bool containedAnyLines) {
    loadedRange_ = servedRange;
    pendingRequest_.reset();

    // docs/Decisions.md #17 - the consecutive-empty-reload circuit breaker.
    // A single successful reload (containedAnyLines) is proof this
    // neighborhood is navigable, so it resets the counter immediately
    // rather than requiring a run of successes to "undo" a run of
    // failures - the two are not meant to cancel out, one success is
    // simply conclusive.
    if (containedAnyLines) {
        consecutiveEmptyReloads_ = 0;
        stalled_ = false;
        return;
    }
    ++consecutiveEmptyReloads_;
    if (consecutiveEmptyReloads_ >= config_.maxConsecutiveEmptyReloads) {
        stalled_ = true;
    }
}

}  // namespace avtail
