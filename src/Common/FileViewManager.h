#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "FileWatchHandler.h"
#include "TextDecoder.h"

namespace avtail {

// Line-level counterpart of FileChangeEvent - reuses FileChangeKind as-is
// (the set of "what changed" cases is identical; only the payload becomes
// lines instead of bytes) rather than duplicating an equivalent enum.
//
// Unlike the old byte-window model, this is an incremental event: newLines
// is only the lines newly recognized *since the previous event* (or since
// Start(), for the first one) - FileViewManager itself does not retain a
// growing history of everything shown so far. A client that wants to keep
// a scrollback appends newLines to its own model; this also happens to be
// exactly the shape a future streaming search/filter consumer needs
// (docs/Decisions.md #12).
struct LineChangeEvent {
    FileChangeKind kind = FileChangeKind::Loaded;
    std::int64_t fileSize = 0;
    bool rapidGrowth = false;
    std::wstring rotatedFromPath;

    // Newly recognized complete lines, in file order - empty for Unchanged/
    // Overload/Deleted (they carry no new byte range - see
    // docs/Decisions.md #12), and also empty if this cycle's bytes did not
    // yet complete any line.
    std::vector<TextLine> newLines;

    // The in-progress trailing line (not yet terminated), if any - for live
    // display of the tail as it is being written; see
    // TextLine::isLeftover. Empty/nullopt for Deleted.
    std::optional<TextLine> pendingLeftover;

    // docs/Decisions.md #17 - "Robustheit bei extrem langen Zeilen" status/
    // diagnostics, mirrored from the follow-side StreamingTextDecoder on
    // EVERY event (including Unchanged) - not just when new lines arrive -
    // so a client always has an up-to-date value to show, and so a client
    // that only cares about these two fields does not have to also
    // understand `kind`/`newLines` to notice a change (comparing the
    // previous event's values against the current one is enough). See
    // StreamingTextDecoder::IsCurrentLineTruncated()/MaxObservedLineBytes()
    // for the exact semantics of each.
    bool followLineLengthCapped = false;
    std::int64_t maxObservedLineBytes = 0;
};

// Manages one watched file at the line/text level, on top of
// FileWatchHandler (docs/Decisions.md #11/#12), which remains the sole
// owner of the file handles and the background polling thread -
// FileViewManager only ever reads FileWatchHandler's published byte
// snapshots and feeds them through a StreamingTextDecoder. This is the
// "Management-Ebene" layer docs/Decisions.md #11 leaves open: raw bytes to
// text, so a future GUI/consumer never has to deal with encodings, line
// endings, or FileWatchHandler's threading directly.
//
// Same thread contract as FileWatchHandler: the line-change callback fires
// on FileWatchHandler's background thread (FileViewManager adds no thread
// of its own) - including the synthetic re-Loaded event fired after a
// runtime encoding change (SetEncodingOverride()/SetEncodingAuto()), which
// is deliberately deferred to that same thread rather than firing
// synchronously on the caller's thread, so a client never has to handle two
// different threads for the same callback. DisplayLines()/IsManualMode()/
// IsOverloaded()/RequestDisplayWindow()/ReleaseManualWindow()/
// CurrentEncoding() are safe to call from any thread.
class FileViewManager {
public:
    using LineChangeCallback = std::function<void(const LineChangeEvent&)>;

    // `maxLineBytes` bounds a single in-progress follow line's accumulated
    // size before StreamingTextDecoder forcibly truncates it - see
    // kDefaultMaxLineBytes's comment (docs/Decisions.md #17).
    FileViewManager(std::wstring path, EncodingConfig encodingConfig, LineEndingMode lineEndingMode,
                     std::chrono::milliseconds pollInterval = std::chrono::milliseconds(100),
                     std::size_t followWindowSize = std::size_t{1} << 20 /* 1 MiB */,
                     std::size_t maxLineBytes = kDefaultMaxLineBytes);
    ~FileViewManager();

    FileViewManager(const FileViewManager&) = delete;
    FileViewManager& operator=(const FileViewManager&) = delete;

    // Set before Start() - not safe to change afterwards. See
    // FileWatchHandler::SetEventCallback() - same contract.
    void SetLineChangeCallback(LineChangeCallback callback);

    // A second, independent consumer of exactly the same event stream -
    // for LineFilterEngine's Tail part (docs/Decisions.md #20), which must
    // see every follow-stream line regardless of what the display client
    // does. Invoked on the same background thread, right after the
    // line-change callback, with the identical event. Same contract as
    // SetLineChangeCallback(): set before Start(), never changed afterwards.
    void SetLineObserver(LineChangeCallback observer);

    const std::wstring& Path() const { return path_; }
    // Grenze, ab der der Follow-Decoder eine Zeile zerteilt - wer dieselben
    // Zeilen zaehlen muss (Zeilennummern der Filterung, [16]), benutzt sie
    // auch.
    std::size_t MaxLineBytes() const { return maxLineBytes_; }

    // Praefix der Logmeldungen (z.B. "[tab 3] "), auch fuer den
    // FileWatchHandler. Vor Start() setzen.
    void SetLogTag(std::wstring tag);
    // Siehe FileWatchHandler::SetDeletedThreshold(); vor Start() setzen.
    void SetDeletedThreshold(int cycles);

    // Detects the initial encoding (docs/Decisions.md #12 - a dedicated
    // probe read, independent of the follow/display windows) synchronously
    // on the calling thread, then starts FileWatchHandler.
    bool Start();
    void Stop();

    // Clean, current line list for the manual/display window (docs/Decisions.md
    // #12: a leading fragment and a trailing leftover are dropped, not
    // returned - a random-access window has no continuation that could ever
    // complete them). Empty if there is no display snapshot yet.
    std::vector<TextLine> DisplayLines() const;

    // The raw byte bounds of whatever DisplayLines() currently decodes from
    // (docs/Decisions.md #15) - `hasSnapshot` is false until the first
    // display snapshot exists at all. Needed alongside DisplayLines()
    // because a manual-window client (ManualWindowPlanner via
    // TextViewControl) has to notice, by polling, when a previously
    // requested RequestDisplayWindow() has actually been serviced:
    // FileWatchHandler::ServiceManualWindowRequest() updates its snapshot
    // silently, without firing any FileChangeEvent (see
    // FileWatchHandler.h's class comment) - comparing this window's bounds
    // against what was requested is how a caller tells "still showing the
    // old window" apart from "the new one just landed".
    struct DisplayWindowInfo {
        std::int64_t start = 0;
        std::int64_t end = 0;  // exclusive.
        std::int64_t fileSize = 0;
        bool hasSnapshot = false;
    };
    DisplayWindowInfo CurrentDisplayWindow() const;

    // Thin forwards to the underlying FileWatchHandler - see its
    // declarations for the exact contract.
    bool IsManualMode() const;
    bool IsOverloaded() const;
    void RequestDisplayWindow(std::int64_t offset, std::size_t length);
    void ReleaseManualWindow();

    // Runtime encoding control (docs/Decisions.md #12). Both are
    // asynchronous - handed to FileWatchHandler's background thread and
    // applied at the start of its next poll cycle, same latency contract as
    // RequestDisplayWindow(). Once applied, the follow buffer's current
    // window is re-decoded from scratch under the new encoding and
    // delivered via the line-change callback as a fresh Loaded event (a
    // client must treat this exactly like the original Loaded: discard
    // whatever it has shown so far from the follow stream and start over).
    //
    // SetEncodingOverride() also fixes the encoding for any future
    // Rotated/TruncatedInPlace re-detection (docs/Decisions.md #12) - it
    // behaves as if EncodingConfig::Mode::Static had been configured from
    // the start, with `encoding` as the static value. `ansiCodePage` is
    // only meaningful when `encoding` is Encoding::Ansi (0 = system default).
    void SetEncodingOverride(Encoding encoding, unsigned int ansiCodePage = 0);

    // Switches back to automatic detection and immediately re-probes the
    // file (BOM, then the UTF-8 heuristic, then the fallback/code page
    // originally passed to the constructor - same as a fresh Start()).
    void SetEncodingAuto();

    // Thread-safe snapshot of the encoding currently in effect.
    Encoding CurrentEncoding() const;

    // Thread-safe snapshot of the full decoder configuration currently in
    // effect - what a client needs to turn a LineChangeEvent's TextLine
    // entries into displayable text via DecodeLineText(), without having to
    // track encoding changes (SetEncodingOverride()/SetEncodingAuto()) itself.
    DecoderConfig CurrentDecoderConfig() const;

private:
    struct PendingEncodingChange {
        EncodingConfig config;
    };

    void OnFileChangeEvent(const FileChangeEvent& event);
    void ApplyPendingEncodingChangeIfAny();
    void FireLineChangeEvent(FileChangeKind kind, std::int64_t fileSize, bool rapidGrowth,
                              std::wstring rotatedFromPath, std::vector<TextLine> newLines,
                              std::optional<TextLine> pendingLeftover);

    std::wstring path_;
    std::size_t maxLineBytes_;
    std::wstring logTag_;
    LineEndingMode lineEndingMode_;
    // Nur Hintergrund-Thread: Zustand der letzten Meldung zur Zeilenlaenge.
    bool lineCapLogged_ = false;

    FileWatchHandler handler_;
    LineChangeCallback lineCallback_;
    LineChangeCallback lineObserver_;

    // Set once at construction, never mutated afterwards - safe to read
    // from any thread. What SetEncodingAuto() reverts to (its
    // fallback/code page, not whatever mode happened to be active most
    // recently).
    const EncodingConfig originalEncodingConfig_;

    // Touched only by FileWatchHandler's background thread (inside
    // OnFileChangeEvent()/ApplyPendingEncodingChangeIfAny() and their
    // callees) once Start() has handed off to it - no lock needed.
    EncodingConfig encodingConfig_;
    StreamingTextDecoder decoder_;

    // Mirrors decoder_'s current encoding/content-start for DisplayLines()/
    // CurrentEncoding(), which may be called from any thread - decoder_
    // itself is never touched outside the background thread.
    mutable std::mutex displayConfigMutex_;
    DecoderConfig displayConfig_;

    // Inbox for an encoding-change request from a client thread, applied on
    // FileWatchHandler's background thread (see SetEncodingOverride()'s
    // comment on why this is not applied synchronously).
    std::mutex requestMutex_;
    std::optional<PendingEncodingChange> pendingEncodingChange_;
};

}  // namespace avtail
