#include "FileWatchHandler.h"

#include <windows.h>

#include <cstring>

#include "Logging.h"

namespace avtail {

namespace {

// How many consecutive failed probes (see FileWindow::Refresh()) before
// FileWatchHandler decides the file is genuinely gone rather than just
// caught mid-rename. At the default 100ms poll interval this is a 300ms
// debounce - long enough to ride out a brief rename gap, short enough to
// still be a useful, timely signal.
constexpr int kConsecutiveErrorsBeforeDeletedEvent = 3;

}  // namespace

FileWatchHandler::FileWatchHandler(std::wstring path, std::chrono::milliseconds pollInterval,
                                    std::size_t followWindowSize)
    : path_(std::move(path)), pollInterval_(pollInterval), followWindowSize_(followWindowSize) {}

FileWatchHandler::~FileWatchHandler() {
    Stop();
}

void FileWatchHandler::SetEventCallback(EventCallback callback) {
    eventCallback_ = std::move(callback);
}

bool FileWatchHandler::Start() {
    if (thread_.joinable()) {
        return false;  // already started
    }
    if (!followWindow_.Open(path_)) {
        return false;
    }
    if (!displayWindow_.Open(path_)) {
        const DWORD lastError = GetLastError();
        followWindow_.Close();
        SetLastError(lastError);
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(requestMutex_);
        stopRequested_ = false;
    }
    thread_ = std::thread(&FileWatchHandler::ThreadMain, this);
    return true;
}

void FileWatchHandler::Stop() {
    {
        std::lock_guard<std::mutex> lock(requestMutex_);
        stopRequested_ = true;
    }
    requestCv_.notify_one();
    if (thread_.joinable()) {
        thread_.join();
    }
    followWindow_.Close();
    displayWindow_.Close();
}

std::shared_ptr<const FileWindowSnapshot> FileWatchHandler::FollowSnapshot() const {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    return followSnapshot_;
}

std::shared_ptr<const FileWindowSnapshot> FileWatchHandler::DisplaySnapshot() const {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    return displaySnapshot_;
}

bool FileWatchHandler::IsManualMode() const {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    return manualModeActive_;
}

bool FileWatchHandler::IsOverloaded() const {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    return overloaded_;
}

void FileWatchHandler::RequestDisplayWindow(std::int64_t offset, std::size_t length) {
    {
        std::lock_guard<std::mutex> lock(requestMutex_);
        pendingWindowRequest_ = std::make_pair(offset, length);
        pendingRelease_ = false;
    }
    requestCv_.notify_one();
}

void FileWatchHandler::ReleaseManualWindow() {
    {
        std::lock_guard<std::mutex> lock(requestMutex_);
        pendingRelease_ = true;
        pendingWindowRequest_.reset();
    }
    requestCv_.notify_one();
}

void FileWatchHandler::ThreadMain() {
    // Initial load, before entering the regular poll cycle - always fires
    // on this (the background) thread, same as every later event; no
    // special case for startup.
    try {
        const std::int64_t initialSize = followWindow_.FileSize();
        previousFileSize_ = initialSize;
        auto snapshot = ReadAndPublishFollowChunk(
            initialSize > static_cast<std::int64_t>(followWindowSize_)
                ? initialSize - static_cast<std::int64_t>(followWindowSize_)
                : 0,
            followWindowSize_);
        FileChangeEvent event;
        event.kind = FileChangeKind::Loaded;
        event.fileSize = initialSize;
        event.followSnapshot = snapshot;
        Fire(event);
    } catch (...) {
        AVTAIL_LOG_ERR(L"FileWatchHandler: exception during initial load");
    }

    for (;;) {
        bool stop = false;
        {
            std::unique_lock<std::mutex> lock(requestMutex_);
            requestCv_.wait_for(lock, pollInterval_, [this] {
                return stopRequested_ || pendingWindowRequest_.has_value() || pendingRelease_;
            });
            stop = stopRequested_;
        }
        if (stop) {
            break;
        }

        // A single misbehaving callback or an allocation failure must not
        // take the whole process down: an exception escaping a
        // std::thread's entry function calls std::terminate(), not just
        // stopping this thread.
        try {
            RunOneIteration();
        } catch (...) {
            AVTAIL_LOG_ERR(L"FileWatchHandler: exception during poll iteration");
        }
    }
}

void FileWatchHandler::RunOneIteration() {
    const Deadline deadline = std::chrono::steady_clock::now() + pollInterval_;

    std::optional<std::pair<std::int64_t, std::size_t>> request;
    bool release = false;
    {
        std::lock_guard<std::mutex> lock(requestMutex_);
        if (pendingWindowRequest_) {
            request = pendingWindowRequest_;
            pendingWindowRequest_.reset();
        }
        release = pendingRelease_;
        pendingRelease_ = false;
    }
    if (request) {
        ServiceManualWindowRequest(request->first, request->second);
    }
    if (release) {
        ServiceManualRelease();
    }

    // Keeps displayWindow_'s handle in sync with a rotation, without ever
    // moving its content on its own - only a client's RequestDisplayWindow()
    // does that. Result intentionally ignored: followWindow_'s Refresh()
    // below is the sole source of Rotated/Appended/... events, so this
    // would otherwise just double-report the same change.
    static_cast<void>(displayWindow_.Refresh());

    PollFollowBuffer(deadline);
}

void FileWatchHandler::PollFollowBuffer(Deadline deadline) {
    const RefreshResult result = followWindow_.Refresh();
    if (result != RefreshResult::Error) {
        consecutiveProbeErrors_ = 0;
        deletedEventFired_ = false;
    }

    switch (result) {
        case RefreshResult::Unchanged: {
            // FileWindow::Refresh() only reports SizeChanged on the
            // transition to a new size, not on every cycle the file stays
            // at that size - so a backlog left over from an earlier
            // Overload cutoff (previousFileSize_ < the file's actual
            // current size) would otherwise never get resumed once the
            // file stops growing further. Check for that here rather than
            // only reacting to SizeChanged.
            if (previousFileSize_ < followWindow_.FileSize()) {
                CatchUpGrowth(deadline);
                break;
            }
            // A heartbeat: without this, the client cannot tell "nothing
            // changed" apart from "the background thread died/is stuck" -
            // see FileChangeKind::Unchanged.
            FileChangeEvent event;
            event.kind = FileChangeKind::Unchanged;
            event.fileSize = followWindow_.FileSize();
            event.followSnapshot = FollowSnapshot();
            Fire(event);
            break;
        }
        case RefreshResult::SizeChanged:
            HandleSizeChanged(deadline);
            break;
        case RefreshResult::Rotated:
            HandleRotated();
            break;
        case RefreshResult::Error:
            HandleProbeError();
            break;
    }
}

void FileWatchHandler::HandleSizeChanged(Deadline deadline) {
    const std::int64_t newSize = followWindow_.FileSize();

    if (newSize <= previousFileSize_) {
        // Truncated in place - nothing to catch up on (content past the
        // new end is simply gone), a single tail read is enough. (Can't
        // combine with a pending growth backlog: a shrink always means
        // previousFileSize_ was already <= the old size, so there is
        // nothing left to resume.)
        FireTruncatedInPlace(newSize);
        return;
    }

    // The size alone says "grew", but that is not proof the bytes we
    // already published are still there unchanged - a writer's truncate-
    // then-rewrite that completes within a single poll interval AND ends up
    // net larger than before (e.g. an editor's whole-buffer save that added
    // several lines) never shows up as a shrink to Refresh() at all, since
    // it only ever compares the two poll snapshots' sizes (docs/Decisions.md
    // #11/#12). Left undetected, CatchUpGrowth()'s "only the genuinely new
    // tail matters" bookkeeping would go on trusting offsets into content
    // that quietly changed underneath it - see PreviousFollowWindowStillMatches()'s
    // comment for the exact failure this guards against (confirmed via
    // RunTruncateRewriteRaceSmokeTest, which reproduces it against a real
    // poll thread).
    if (!PreviousFollowWindowStillMatches()) {
        FireTruncatedInPlace(newSize);
        return;
    }

    CatchUpGrowth(deadline);
}

// See HandleSizeChanged()'s comment on why a size that only ever grew is not
// enough to trust that growth is a genuine append: re-reads exactly the byte
// range of the last published follow window from the file as it stands
// right now and compares it against what was last known. A real writer only
// ever adds bytes after what it already wrote, so for an ordinary append
// this always matches; a mismatch (or the range no longer being fully
// readable) means the file's identity is the same but its content is not a
// simple continuation of what was published before - handled exactly like
// an observed shrink, not as a discontinuity CatchUpGrowth() is ever
// expected to cope with.
bool FileWatchHandler::PreviousFollowWindowStillMatches() {
    const auto previous = FollowSnapshot();
    if (!previous || previous->data.empty()) {
        return true;  // nothing published yet to compare against.
    }
    if (!followWindow_.SetWindow(previous->windowStart, previous->data.size()) ||
        followWindow_.Size() != previous->data.size()) {
        return false;  // could not re-read the same range - assume a discontinuity rather than risk stale content.
    }
    return std::memcmp(followWindow_.Data(), previous->data.data(), previous->data.size()) == 0;
}

void FileWatchHandler::FireTruncatedInPlace(std::int64_t newSize) {
    const std::int64_t offset = newSize > static_cast<std::int64_t>(followWindowSize_)
                                     ? newSize - static_cast<std::int64_t>(followWindowSize_)
                                     : 0;
    auto snapshot = ReadAndPublishFollowChunk(offset, followWindowSize_);
    FileChangeEvent event;
    event.kind = FileChangeKind::TruncatedInPlace;
    event.fileSize = newSize;
    event.followSnapshot = snapshot;
    previousFileSize_ = newSize;
    {
        std::lock_guard<std::mutex> lock(snapshotMutex_);
        overloaded_ = false;
    }
    Fire(event);
}

// Reads/reports everything between previousFileSize_ and the file's actual
// current size. Called both right after Refresh() reports SizeChanged (a
// fresh detection) and, on a later Unchanged cycle, to resume a backlog an
// earlier call cut short (see PollFollowBuffer) - the two situations need
// identical handling once you know "how far behind are we", so this is the
// one place that logic lives.
void FileWatchHandler::CatchUpGrowth(Deadline deadline) {
    const std::int64_t newSize = followWindow_.FileSize();
    const std::int64_t oldSize = previousFileSize_;
    // newSize > oldSize is guaranteed by both callers.

    bool wasAlreadyOverloaded;
    {
        std::lock_guard<std::mutex> lock(snapshotMutex_);
        wasAlreadyOverloaded = overloaded_;
    }
    const std::int64_t growth = newSize - oldSize;
    // Once a backlog exists (this call is resuming one), every event until
    // it is fully drained is part of that same rapid-growth story, even if
    // what is left to read at this particular moment happens to be small.
    const bool rapid = wasAlreadyOverloaded || growth > static_cast<std::int64_t>(followWindowSize_);

    if (growth <= static_cast<std::int64_t>(followWindowSize_)) {
        // The whole remaining gap fits in one window - one read finishes
        // this catch-up (whether it is a fresh, ordinary small append, or
        // the last remaining bit of a backlog from an earlier Overload).
        const std::int64_t offset = newSize > static_cast<std::int64_t>(followWindowSize_)
                                         ? newSize - static_cast<std::int64_t>(followWindowSize_)
                                         : 0;
        auto snapshot = ReadAndPublishFollowChunk(offset, followWindowSize_);
        FileChangeEvent event;
        event.kind = FileChangeKind::Appended;
        event.fileSize = newSize;
        event.rapidGrowth = rapid;
        event.followSnapshot = snapshot;
        previousFileSize_ = newSize;
        {
            std::lock_guard<std::mutex> lock(snapshotMutex_);
            overloaded_ = false;
        }
        Fire(event);
        return;
    }

    // More than one window still outstanding. Tile the entire
    // [oldSize, newSize) gap in followWindowSize_-sized chunks and fire one
    // Appended event per chunk, in order - a future filter/search consumer
    // must see every appended byte exactly once, never skip a gap (see the
    // class comment). rapidGrowth = true on every chunk in this burst.
    //
    // Bounded in time, not in chunk count: if the deadline (one poll
    // interval from the start of this cycle) passes before the gap is
    // fully caught up, stop here rather than let one cycle run
    // indefinitely - the system is generally overloaded, or the poll
    // interval is set too short for the write rate. previousFileSize_ is
    // left at whatever was actually completed, so the next cycle resumes
    // exactly there via the Unchanged-but-behind check in
    // PollFollowBuffer() (FileWindow won't report SizeChanged again for a
    // size it already knows about) - nothing already read is re-read,
    // nothing is skipped, it just may take more than one cycle to catch up.
    std::int64_t chunkStart = oldSize;
    bool cutShort = false;
    while (chunkStart < newSize) {
        if (std::chrono::steady_clock::now() >= deadline) {
            cutShort = true;
            break;
        }
        const std::int64_t remaining = newSize - chunkStart;
        const std::size_t chunkLength = remaining < static_cast<std::int64_t>(followWindowSize_)
                                             ? static_cast<std::size_t>(remaining)
                                             : followWindowSize_;
        auto snapshot = ReadAndPublishFollowChunk(chunkStart, chunkLength);
        FileChangeEvent event;
        event.kind = FileChangeKind::Appended;
        event.fileSize = newSize;
        event.rapidGrowth = true;
        event.followSnapshot = snapshot;
        Fire(event);
        chunkStart += static_cast<std::int64_t>(chunkLength);
    }

    if (cutShort) {
        previousFileSize_ = chunkStart;
        {
            std::lock_guard<std::mutex> lock(snapshotMutex_);
            overloaded_ = true;
        }
        FileChangeEvent overloadEvent;
        overloadEvent.kind = FileChangeKind::Overload;
        overloadEvent.fileSize = newSize;  // true current size - followSnapshot lags behind it.
        overloadEvent.followSnapshot = FollowSnapshot();
        Fire(overloadEvent);
        return;
    }

    // Fully caught up - clear a previously set Overload status.
    {
        std::lock_guard<std::mutex> lock(snapshotMutex_);
        overloaded_ = false;
    }

    // The last tiled chunk may be shorter than a full window (whatever was
    // left over) - finish with one more read of the proper "last
    // followWindowSize_ bytes" so the published follow buffer ends up
    // display-sized, not just the tail end of the catch-up. No dedicated
    // event for this - it re-reads data already reported above, it does
    // not introduce anything new.
    const std::int64_t offset = newSize > static_cast<std::int64_t>(followWindowSize_)
                                     ? newSize - static_cast<std::int64_t>(followWindowSize_)
                                     : 0;
    ReadAndPublishFollowChunk(offset, followWindowSize_);
    previousFileSize_ = newSize;
}

void FileWatchHandler::HandleRotated() {
    const std::wstring rotatedFrom = followWindow_.RotatedFromPath();
    const std::int64_t newSize = followWindow_.FileSize();
    const std::int64_t offset = newSize > static_cast<std::int64_t>(followWindowSize_)
                                     ? newSize - static_cast<std::int64_t>(followWindowSize_)
                                     : 0;
    auto snapshot = ReadAndPublishFollowChunk(offset, followWindowSize_);

    FileChangeEvent event;
    event.kind = FileChangeKind::Rotated;
    event.fileSize = newSize;
    event.rotatedFromPath = rotatedFrom;
    event.followSnapshot = snapshot;
    previousFileSize_ = newSize;
    Fire(event);
}

void FileWatchHandler::HandleProbeError() {
    ++consecutiveProbeErrors_;
    if (!deletedEventFired_ && consecutiveProbeErrors_ >= kConsecutiveErrorsBeforeDeletedEvent) {
        deletedEventFired_ = true;
        FileChangeEvent event;
        event.kind = FileChangeKind::Deleted;
        event.fileSize = previousFileSize_;  // last known size
        Fire(event);
    }
}

void FileWatchHandler::ServiceManualWindowRequest(std::int64_t offset, std::size_t length) {
    if (!displayWindow_.SetWindow(offset, length)) {
        return;  // leave the previous display snapshot untouched on failure.
    }
    auto snapshot = std::make_shared<FileWindowSnapshot>();
    snapshot->data.assign(displayWindow_.Data(), displayWindow_.Data() + displayWindow_.Size());
    snapshot->windowStart = displayWindow_.WindowStart();
    snapshot->fileSize = displayWindow_.FileSize();

    std::lock_guard<std::mutex> lock(snapshotMutex_);
    displaySnapshot_ = snapshot;
    manualModeActive_ = true;
}

void FileWatchHandler::ServiceManualRelease() {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    manualModeActive_ = false;
    displaySnapshot_ = followSnapshot_;
}

std::shared_ptr<const FileWindowSnapshot> FileWatchHandler::ReadAndPublishFollowChunk(
    std::int64_t offset, std::size_t length) {
    followWindow_.SetWindow(offset, length);

    auto snapshot = std::make_shared<FileWindowSnapshot>();
    snapshot->data.assign(followWindow_.Data(), followWindow_.Data() + followWindow_.Size());
    snapshot->windowStart = followWindow_.WindowStart();
    snapshot->fileSize = followWindow_.FileSize();

    std::lock_guard<std::mutex> lock(snapshotMutex_);
    followSnapshot_ = snapshot;
    if (!manualModeActive_) {
        displaySnapshot_ = snapshot;
    }
    return snapshot;
}

void FileWatchHandler::Fire(const FileChangeEvent& event) {
    if (eventCallback_) {
        eventCallback_(event);
    }
}

}  // namespace avtail
