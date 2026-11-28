#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "FileWindow.h"

namespace avtail {

// What kind of change FileWatchHandler detected - see FileChangeEvent.
enum class FileChangeKind {
    Loaded,            // first successful read after Start().
    Unchanged,         // fired every cycle where nothing changed - a heartbeat. Without this,
                        // a client cannot tell "no change happened" apart from "the background
                        // thread has stopped running"; as long as events keep arriving on
                        // schedule, the thread is known to be alive.
    Appended,          // file grew (same identity). See FileChangeEvent::rapidGrowth.
    TruncatedInPlace,  // file shrank (same identity) - some loggers do that instead of rotating.
                        // Also fired for a same-identity size change that only ever looked like
                        // growth to Refresh() but whose previously-published content no longer
                        // matches (see FileWatchHandler::PreviousFollowWindowStillMatches()) - a
                        // truncate-then-rewrite that completed within one poll interval and ended
                        // up net larger than before looks exactly like an ordinary append unless
                        // this is checked for.
    Rotated,           // the path now points at a different file.
    Deleted,           // the file appears to be gone (debounced across several poll cycles).
    Overload,          // a rapid-growth catch-up (see rapidGrowth below) could not finish within
                        // one poll interval and was cut short - see FileWatchHandler::IsOverloaded().
};

// An immutable copy of what FileWindow had at some point - safe to hold
// onto indefinitely from any thread, unlike FileWindow's own Data()/Size(),
// which are only valid until FileWindow's next call. This is what makes
// "the GUI is still displaying older content" and "freeze the display"
// simple: a client just keeps its shared_ptr instead of asking for a new
// one; nothing needs to reach back and invalidate it.
struct FileWindowSnapshot {
    std::vector<std::byte> data;
    std::int64_t windowStart = 0;
    std::int64_t fileSize = 0;
};

struct FileChangeEvent {
    FileChangeKind kind = FileChangeKind::Loaded;
    std::int64_t fileSize = 0;

    // Only meaningful for Appended: true if this event is one chunk of a
    // multi-event catch-up burst because the file grew by more than the
    // follow-window size within a single poll cycle. See
    // FileWatchHandler's class comment for why growth is never skipped.
    bool rapidGrowth = false;

    // Only meaningful for Rotated: where the previous file can now be
    // found, if determinable (see FileWindow::RotatedFromPath()). May be
    // empty.
    std::wstring rotatedFromPath;

    // Only meaningful for Overload: fileSize is the file's true current
    // size, which followSnapshot has not caught up to yet - the backlog is
    // fileSize - followSnapshot->fileSize. Subsequent cycles resume exactly
    // where this one stopped (no bytes skipped, just deferred).

    // The follow buffer's content as of this event - null only for Deleted
    // (there is nothing to show).
    std::shared_ptr<const FileWindowSnapshot> followSnapshot;
};

// Watches one file on its own background thread, polling on a configurable
// interval (default 100ms), and reports changes to a client-supplied
// callback. Built on top of FileWindow (docs/Decisions.md #6); the client
// never touches FileWindow directly - FileWindow is explicitly not
// thread-safe, and FileWatchHandler is what makes it safe to use from a
// background thread while a client reads from other threads.
//
// Runs on a real background thread (not driven by the client's own message
// loop) so file watching keeps working even if the client's thread is
// stuck - deliberate, see docs/Decisions.md. Consequence: the event
// callback fires on FileWatchHandler's own thread, never the caller's.
// FileWatchHandler has no idea what a Win32 message loop or window handle
// is - if the client needs to touch UI objects in response to an event, it
// is the client's job to marshal onto its own thread (e.g. PostMessage).
//
// Always keeps a "follow" window at the tail of the file (for auto-mode
// display and, eventually, streaming filter/search - see
// docs/Decisions.md), and separately serves on-demand "display" windows
// for manual browsing, so looking around manually never causes the follow
// buffer to lose track of the tail, and vice versa. If the file grows by
// more than the follow-window size within a single poll cycle, the newly
// appended range is read back in successive window-sized chunks and
// reported as a burst of Appended events (rapidGrowth = true) rather than
// silently skipping the gap - nothing appended to the file is ever left
// unreported. That catch-up is bounded in time, not in chunk count: if it
// cannot finish within one poll interval (the system is generally
// overloaded, or the interval is set too short for the write rate), the
// cycle is cut short - already-read chunks stay reported, the remainder is
// deferred to later cycles rather than blocking this one indefinitely. See
// FileChangeKind::Overload / IsOverloaded().
class FileWatchHandler {
public:
    using EventCallback = std::function<void(const FileChangeEvent&)>;

    explicit FileWatchHandler(std::wstring path,
                               std::chrono::milliseconds pollInterval = std::chrono::milliseconds(100),
                               std::size_t followWindowSize = std::size_t{1} << 20 /* 1 MiB */);
    ~FileWatchHandler();

    FileWatchHandler(const FileWatchHandler&) = delete;
    FileWatchHandler& operator=(const FileWatchHandler&) = delete;

    // Set before Start() - not safe to change afterwards. Always invoked on
    // FileWatchHandler's background thread, including the very first
    // (Loaded) event; there is no special case for startup.
    void SetEventCallback(EventCallback callback);

    // Praefix der Logmeldungen (z.B. "[tab 3] "), damit sie sich einer
    // Ansicht zuordnen lassen. Vor Start() setzen; ohne Angabe der Pfad.
    void SetLogTag(std::wstring tag);

    // So viele fehlgeschlagene Pruefungen in Folge, bis "geloescht" gemeldet
    // wird (Standard 3; [14] Advanced). Vor Start() setzen.
    void SetDeletedThreshold(int cycles) { deletedThreshold_ = cycles < 1 ? 1 : cycles; }

    // Opens the file (synchronously, on the calling thread) and starts the
    // background thread. Returns false if the initial open fails
    // (GetLastError()). Not safe to call twice without an intervening
    // Stop().
    bool Start();

    // Stops and joins the background thread. Safe to call even if Start()
    // was never called, or more than once. Also called by the destructor.
    void Stop();

    // Thread-safe, callable at any time. Null until the first Loaded event
    // has been produced.
    std::shared_ptr<const FileWindowSnapshot> FollowSnapshot() const;

    // Thread-safe. Mirrors FollowSnapshot() unless a manual display window
    // is active (see RequestDisplayWindow()), in which case it holds that
    // window's content instead. Null until the first snapshot exists.
    std::shared_ptr<const FileWindowSnapshot> DisplaySnapshot() const;

    // Thread-safe.
    bool IsManualMode() const;

    // Thread-safe. True from the moment a rapid-growth catch-up first gets
    // cut short until a later cycle fully catches up again - see
    // FileChangeKind::Overload.
    bool IsOverloaded() const;

    // Thread-safe, asynchronous: hands the request to the background
    // thread rather than reading immediately on the calling thread (only
    // the background thread ever touches the underlying FileWindow
    // instances). Switches to manual mode - DisplaySnapshot() will reflect
    // this request once serviced (poll DisplaySnapshot() or watch for the
    // next event). The follow buffer/its events are unaffected.
    void RequestDisplayWindow(std::int64_t offset, std::size_t length);

    // Thread-safe, asynchronous. Switches back to auto mode: DisplaySnapshot()
    // resumes mirroring FollowSnapshot().
    void ReleaseManualWindow();

private:
    using Deadline = std::chrono::steady_clock::time_point;

    void ThreadMain();
    void RunOneIteration();
    void PollFollowBuffer(Deadline deadline);
    void HandleSizeChanged(Deadline deadline);
    bool PreviousFollowWindowStillMatches();
    void FireTruncatedInPlace(std::int64_t newSize);
    void CatchUpGrowth(Deadline deadline);
    void HandleRotated();
    void HandleProbeError();
    void ServiceManualWindowRequest(std::int64_t offset, std::size_t length);
    void ServiceManualRelease();
    std::shared_ptr<const FileWindowSnapshot> ReadAndPublishFollowChunk(std::int64_t offset,
                                                                         std::size_t length);
    void Fire(const FileChangeEvent& event);

    std::wstring path_;
    std::wstring logTag_;
    std::chrono::milliseconds pollInterval_;
    std::size_t followWindowSize_;
    EventCallback eventCallback_;

    // Only ever touched by the background thread - FileWindow is not
    // thread-safe (see FileWindow.h).
    FileWindow followWindow_;
    FileWindow displayWindow_;
    std::int64_t previousFileSize_ = 0;
    int consecutiveProbeErrors_ = 0;
    int deletedThreshold_ = 3;
    bool deletedEventFired_ = false;

    std::thread thread_;

    // Inbox for requests from client threads to the background thread.
    std::mutex requestMutex_;
    std::condition_variable requestCv_;
    bool stopRequested_ = false;
    std::optional<std::pair<std::int64_t, std::size_t>> pendingWindowRequest_;
    bool pendingRelease_ = false;

    // Published state client threads read.
    mutable std::mutex snapshotMutex_;
    std::shared_ptr<const FileWindowSnapshot> followSnapshot_;
    std::shared_ptr<const FileWindowSnapshot> displaySnapshot_;
    bool manualModeActive_ = false;
    bool overloaded_ = false;
};

}  // namespace avtail
