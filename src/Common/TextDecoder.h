#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace avtail {

// Kept deliberately small: AVTail's target files are plain text, so only the
// encodings a BOM can actually signal (docs/Decisions.md #12) plus a
// single-byte "Ansi" fallback (a configurable Windows code page, see
// EncodingConfig::ansiCodePage) are supported.
enum class Encoding {
    Utf8,
    Utf16LE,
    Utf16BE,
    Utf32LE,
    Utf32BE,
    Ansi,
};

// How many bytes make up one code unit of `encoding` - 1 for Utf8/Ansi (byte-
// oriented), 2 for Utf16*, 4 for Utf32*. Needed because line-terminator
// scanning must happen at code-unit granularity for multi-byte encodings -
// a lone byte value 0x0A can appear as half of an unrelated UTF-16 code unit
// (see docs/Decisions.md #12).
std::size_t CodeUnitSize(Encoding encoding);

// Which byte value(s) are treated as ending a line - a configuration value,
// not something AVTail detects (docs/Decisions.md #12). CrAndLf is also
// referred to as the "auto" mode: robust default that treats CR and LF as
// independent triggers rather than picking one dominant style.
//
// Regardless of mode, whenever LF is one of the active triggers (Lf or
// CrAndLf), a CR immediately preceding it is always stripped from the line
// content - Windows CRLF must never leave a trailing \r in displayed text,
// independent of which mode is configured (docs/Decisions.md #12). In
// CrAndLf mode specifically, a LF immediately *following* a triggering CR is
// treated as part of the same terminator (not a second, empty line) - the
// same CRLF pair, approached from the other side.
enum class LineEndingMode {
    Lf,
    Cr,
    CrAndLf,
};

// How FileViewManager should determine a watched file's encoding - see
// docs/Decisions.md #12.
struct EncodingConfig {
    enum class Mode {
        Auto,    // BOM, then a UTF-8-validity heuristic, then fallbackEncoding.
        Static,  // always exactly staticEncoding - no detection attempted at all.
    };
    Mode mode = Mode::Auto;
    Encoding fallbackEncoding = Encoding::Ansi;
    Encoding staticEncoding = Encoding::Utf8;
    // Which Windows code page "Ansi" means; 0 = the system default (CP_ACP).
    unsigned int ansiCodePage = 0;
};

// Result of a detection attempt (DetectEncoding()/RedetectEncodingOnRotation()).
struct DetectedEncoding {
    Encoding encoding = Encoding::Utf8;
    // How many leading bytes are the BOM itself (0 if none was found/used) -
    // real content begins here, not at file offset 0. See
    // StreamingTextDecoder/DecodeWindowedLines, which need this to align
    // multi-byte code-unit scanning correctly.
    std::size_t contentStartOffset = 0;
    // Wie es zu dieser Kodierung kam - nur fuer das Log.
    const wchar_t* reason = L"";
};

// Reads a small probe from the start of `path` (a dedicated, independent
// read - see docs/Decisions.md #12, this must not rely on
// FileWatchHandler's follow/display windows, which may not cover file
// offset 0 at all) and determines the encoding per `config`. Never fails
// outright: an unreadable/nonexistent file or an empty probe falls back to
// config.fallbackEncoding (Auto) / config.staticEncoding (Static) with
// contentStartOffset = 0, since Start() must not be blocked by a transient
// read problem.
DetectedEncoding DetectEncoding(const std::wstring& path, const EncodingConfig& config);

// Same as DetectEncoding(), but for re-detection after a Rotated or
// TruncatedInPlace event (docs/Decisions.md #12 - a same-identity in-place
// truncate is treated the same as a rotation for encoding purposes, since
// some loggers truncate-and-rewrite instead of renaming). If config.mode is
// Static, behaves identically to DetectEncoding(). Otherwise: a BOM is
// checked for as usual, but if none is found, `previousEncoding` is kept
// rather than re-running the heuristic or falling back - the file is
// assumed to still be the same kind of content unless a BOM says otherwise.
DetectedEncoding RedetectEncodingOnRotation(const std::wstring& path, const EncodingConfig& config,
                                             Encoding previousEncoding);

// Bundles everything DecodeWindowedLines()/StreamingTextDecoder/
// DecodeLineText() need to turn raw bytes into lines/text - one value per
// watched file, changed only via FileViewManager's encoding-override API
// (docs/Decisions.md #12).
struct DecoderConfig {
    Encoding encoding = Encoding::Utf8;
    std::size_t contentStartOffset = 0;
    LineEndingMode lineEndingMode = LineEndingMode::CrAndLf;
    unsigned int ansiCodePage = 0;
};

// Englische Namen fuer Logmeldungen: "UTF-8", "ANSI (code page 1252)" ...
const wchar_t* EncodingName(Encoding encoding);
std::wstring DescribeDecoderConfig(const DecoderConfig& config);

// One recognized line - never owns a reference into someone else's buffer;
// `bytes` is always an owned copy. Lines are typically small (a log line),
// so copying them out of the ephemeral FileWindowSnapshot they were read
// from is cheap and, unlike referencing that snapshot directly, never pins
// an old snapshot in memory just because one of its lines is still held
// (docs/Decisions.md #12).
// [24] Phase 3: wie eine Zeile endete - fuer die Zeilenende-Marker der
// Anzeige. None: ohne Abschluss (Rest, abgeschnittene Zeile).
enum class LineEnd : std::uint8_t { None, Lf, Cr, CrLf };

struct TextLine {
    std::int64_t fileOffset = 0;    // absolute file offset where the content begins (terminator excluded).
    std::vector<std::byte> bytes;   // raw content bytes, in `encoding` - decode with DecodeLineText().

    // Only ever set on StreamingTextDecoder::PendingLeftover()'s result: this
    // is the in-progress trailing line (no terminator seen yet) shown live
    // while it is still being written - DecodeLineText() appends an
    // ellipsis for it. Never set for a DecodeWindowedLines() result or for
    // any line returned from StreamingTextDecoder::Feed() (those are always
    // confirmed-complete).
    bool isLeftover = false;
    LineEnd lineEnd = LineEnd::None;  // [24] Phase 3

    // Set only on a line StreamingTextDecoder::Feed() was forced to end
    // early because it grew past Config::maxLineBytes without ever finding
    // a real terminator (docs/Decisions.md #15/#17 - the "runaway line"
    // stability measure) - `bytes` holds exactly maxLineBytes bytes of
    // content, not the true (unknown, possibly still growing) line. Mutually
    // exclusive with isLeftover: a truncated line is a deliberate, final cut
    // AVTail made to bound memory, not an in-progress tail waiting for more
    // input - DecodeLineText() marks it distinctly for the same reason.
    bool isTruncated = false;
};

// Decodes one line's raw bytes to UTF-16 for display, per config.encoding -
// see docs/Decisions.md #12 on why the internal representation is always
// std::wstring regardless of source encoding (AVTail's own text control
// renders via the Win32 W-APIs), and why this happens on demand rather than
// eagerly for every recognized line. Never fails: an undecodable byte/code
// unit is replaced one-for-one with U+FFFD rather than aborting or throwing.
// Appends an ellipsis ("...") if line.isLeftover is set, or a distinct
// "...[gekuerzt]" marker if line.isTruncated is set instead (see TextLine).
std::wstring DecodeLineText(const TextLine& line, const DecoderConfig& config);

// [21] Ansatz 1: dekodiert nur die Bytes (ohne Markierung fuer isLeftover/
// isTruncated) in den Puffer des Aufrufers - wird er ueber viele Zeilen
// wiederverwendet, entsteht keine Allokation je Zeile. Dasselbe Ergebnis wie
// DecodeLineText() fuer eine Zeile ohne diese Flags.
void DecodeBytesToWide(const std::byte* data, std::size_t length, const DecoderConfig& config, std::wstring& out);

// [21] Ansatz 1: eine Zeile als Ansicht auf Bytes, die dem Aufrufer von
// StreamingTextDecoder::ScanLines() nicht gehoeren - gueltig nur waehrend des
// Visitor-Aufrufs.
struct TextLineView {
    std::int64_t fileOffset = 0;
    const std::byte* data = nullptr;
    std::size_t length = 0;
    bool isTruncated = false;  // wie TextLine::isTruncated.
    LineEnd lineEnd = LineEnd::None;  // [24] Phase 3, wie TextLine::lineEnd.
};

// Stateless: splits one standalone raw byte window - e.g.
// FileWatchHandler::DisplaySnapshot() for a manual/random-access view - into
// clean, complete lines. A leading fragment (the window did not start at a
// confirmed line boundary - i.e. windowStartOffset != config.contentStartOffset)
// and a trailing leftover (no terminator found before the end of `data`)
// are both dropped rather than returned: a manual window has no "next call"
// that could ever complete them (docs/Decisions.md #12). Also aligns the
// window's start to a valid code-unit boundary first, discarding any
// leading partial code unit - relevant only for multi-byte encodings.
// `endIsLineBoundary`: the caller knows a line starts right after `data`
// (e.g. FileLineScanner counting backwards from a line start) - then a
// trailing CR terminates the last line even in LineEndingMode::CrAndLf;
// otherwise it might be the first half of a CRLF and the line counts as an
// unterminated remainder (docs/Decisions.md #31).
// [24] Phase 4: Art des Zeilenendes aus den Bytes direkt hinter dem Inhalt
// einer Zeile (`data`, hoechstens zwei Code-Einheiten noetig) - dieselben
// Regeln wie der Zeilenscanner. None, wenn dort kein Zeilenende beginnt
// (Datei zu Ende, abgeschnittene Zeile).
LineEnd DetectLineEnd(const std::byte* data, std::size_t length, const DecoderConfig& config);

std::vector<TextLine> DecodeWindowedLines(std::int64_t windowStartOffset, const std::byte* data,
                                           std::size_t length, const DecoderConfig& config,
                                           bool endIsLineBoundary = false);

// Like DecodeWindowedLines(), but only the start offsets of the complete
// lines - no per-line byte copies (FileLineScanner counting millions of
// lines for "Goto Line", docs/Decisions.md #31). `startIsLineBoundary`: the
// window begins at a known line start, so its first line is complete rather
// than a fragment to drop. `remainderStart` is where the unterminated rest
// (the next line) begins - windowStartOffset + length if there is none.
struct LineStartScan {
    std::vector<std::int64_t> lineStarts;
    std::int64_t remainderStart = 0;
};
LineStartScan FindLineStarts(std::int64_t windowStartOffset, const std::byte* data, std::size_t length,
                             const DecoderConfig& config, bool startIsLineBoundary, bool endIsLineBoundary);

// Incremental, seam-aware line splitter for a strictly sequential byte
// stream (FileWatchHandler's follow buffer) - see docs/Decisions.md #12.
// Not thread-safe - same contract as FileWindow: driven by one thread at a
// time (FileViewManager only ever calls this from FileWatchHandler's
// background thread, inside its event callback).
//
// Leading-fragment handling (docs/Decisions.md #15): a Reset() base offset
// is not always a confirmed line start - the common case is
// FileWatchHandler's follow window starting at "file end - followWindowSize"
// for an already-large file, nowhere near config.contentStartOffset (the
// real, BOM-aware file start). The first line-terminator Feed() then finds
// does not end a real line, it ends a FRAGMENT whose true beginning lies
// before the window and will never be read. Feed() therefore drops exactly
// that first line rather than returning it - mirroring what
// DecodeWindowedLines() already does for a random-access window that does
// not start at a confirmed boundary (see its `dropFirst`). Before this was
// added, that fragment surfaced as a real line with a visibly missing
// beginning wherever a client scrolled back far enough through accumulated
// follow-buffer history to reach it - exactly the bug this fixes.
// docs/Decisions.md #15/#17 - "Robustheit bei extrem langen Zeilen". A
// single unterminated line has no inherent size limit in the source file -
// a runaway logging process that never emits a line break, or a binary
// file mistakenly opened as text (see StreamingTextDecoder's class comment
// below), would otherwise grow StreamingTextDecoder::pendingBytes_ without
// bound for as long as AVTail keeps following it. maxLineBytes is the hard
// cap on how large that in-progress accumulation may ever get before
// Feed() forcibly ends it as a TextLine with isTruncated set (see there) -
// this is a memory-safety measure, not a display-quality one: it exists so
// that "the tool must never accumulate memory" holds even for input no
// reasonable text file would ever contain, on a system that may be running
// AVTail unattended.
constexpr std::size_t kDefaultMaxLineBytes = std::size_t{8} << 20;  // 8 MiB.

class StreamingTextDecoder {
public:
    // `maxLineBytes` bounds a single in-progress (unterminated) line's
    // accumulated size - see kDefaultMaxLineBytes's comment. Deliberately a
    // constructor-only parameter, not part of DecoderConfig/Reset(): it is
    // an operational safety bound tied to the decoder instance's lifetime
    // (like FileWatchHandler's followWindowSize), not a per-file encoding
    // property that legitimately changes at runtime.
    explicit StreamingTextDecoder(DecoderConfig config = {}, std::size_t maxLineBytes = kDefaultMaxLineBytes);

    // Feeds the next raw-byte chunk. `fileOffset` is normally expected to
    // continue exactly where the previous Feed() left off, but this is not
    // required: a `fileOffset` at or before what has already been consumed
    // is reconciled by only processing the genuinely new tail beyond it -
    // this is the common case for an ordinary (non-rapid-growth) follow
    // update, whose window is almost entirely a repeat of the previous one
    // (docs/Decisions.md #12). A `fileOffset` *past* what was expected (a
    // gap) should not happen given FileWatchHandler's gap-free design, but
    // is recovered from defensively: any pending leftover is discarded (it
    // can never be completed now) and processing resumes fresh at
    // `fileOffset`, rather than staying permanently mis-aligned.
    //
    // Returns every newly recognized complete line, in file order.
    std::vector<TextLine> Feed(std::int64_t fileOffset, const std::byte* data, std::size_t length);

    // [21] Ansatz 1: wie Feed() - dieselben Zeilen in derselben Reihenfolge,
    // derselbe Zustand danach -, aber ohne TextLine je Zeile: `visitor` bekommt
    // jede Zeile als Ansicht, in der Regel direkt auf `data`. Zwischengespeichert
    // wird nur die angefangene Zeile am Ende (wie bei Feed()); die Zeile, die
    // sie im naechsten Aufruf fortsetzt, wird dafuer bis zu ihrem Ende kopiert.
    // Fuer Leser, die Zeilen nur einmal ansehen (CF-Suche, Zaehldurchlauf).
    void ScanLines(std::int64_t fileOffset, const std::byte* data, std::size_t length,
                   const std::function<void(const TextLineView&)>& visitor);

    // The in-progress trailing line (bytes since the last complete line,
    // not yet terminated), if any - see TextLine::isLeftover. Recomputed
    // cheaply from the retained pending bytes on each call, not cached.
    std::optional<TextLine> PendingLeftover() const;

    // Hard reset for Loaded/Rotated/TruncatedInPlace (docs/Decisions.md
    // #12) and for a runtime encoding change: discards all pending/leftover
    // state and re-bases at `newBaseOffset` (normally the current follow
    // window's start) under `newConfig`. Also resets MaxObservedLineBytes()
    // back to 0 and IsCurrentLineTruncated() back to false - Loaded/Rotated/
    // TruncatedInPlace genuinely are a different file's content as far as
    // this decoder is concerned (docs/Decisions.md #15), so starting the
    // running statistic over is correct there; an encoding-only change
    // resets it too purely for implementation simplicity (Reset() does not
    // distinguish why it was called) - it will simply be re-established
    // from the current point in the stream again, which happens quickly.
    void Reset(std::int64_t newBaseOffset, DecoderConfig newConfig);

    // docs/Decisions.md #17 - status/diagnostics for the extreme-line-length
    // stability measures. Both are read on every FileViewManager event (see
    // LineChangeEvent::followLineLengthCapped/maxObservedLineBytes), from
    // the same background thread that drives Feed() - no extra
    // synchronization needed, same contract as the rest of this class.

    // True from the moment Feed() has forcibly truncated the CURRENTLY
    // in-progress line (see kDefaultMaxLineBytes) until that line eventually
    // finds a real terminator on its own - i.e. "the line being written
    // right now has already been cut at least once for being too long",
    // not a historical/sticky-forever flag. False whenever nothing is
    // currently being force-truncated, including right after a genuine
    // (non-forced) line completes normally.
    bool IsCurrentLineTruncated() const { return currentLineTruncated_; }

    // The largest single line length (in bytes of raw content, i.e. after
    // BOM/terminator handling but before decoding) Feed() has observed for
    // the current file since the last Reset() - both genuinely terminated
    // lines and forced-truncation cuts count. 0 until the first line (of
    // either kind) is observed; capped at maxLineBytes (a forced cut's
    // length is, by construction, never more than that, and a genuine line
    // longer than maxLineBytes would itself have been force-cut before it
    // could ever complete - see Feed()) - so reaching exactly maxLineBytes
    // is itself informative: it means at least one line has hit the cap,
    // complementing IsCurrentLineTruncated() (which only reflects the line
    // CURRENTLY being written) with "has this ever happened at all for this
    // file". Deliberately NOT fed by DecodeWindowedLines() (the manual/
    // display-window path) - only the continuously-scanning follow stream
    // contributes, since that is the scenario this statistic exists for
    // (docs/Decisions.md #17); a manual excursion elsewhere in the file is
    // a separate, sporadic sample that would make this number harder to
    // interpret, not easier.
    std::int64_t MaxObservedLineBytes() const { return maxObservedLineBytes_; }

private:
    // Gemeinsamer Anfang von Feed() und ScanLines(): gleicht `fileOffset` mit
    // dem bisher Verarbeiteten ab (Luecke bzw. Ueberlappung) - false, wenn
    // nichts Neues bleibt.
    bool ReconcileOffset(std::int64_t& fileOffset, const std::byte*& data, std::size_t& length);

    DecoderConfig config_;
    std::vector<std::byte> pendingBytes_;
    std::int64_t pendingStartOffset_ = 0;
    bool aligned_ = false;

    // Set once, the moment `aligned_` first becomes true after a Reset()
    // (or after a gap-recovery inside Feed() - both are "resume at an
    // arbitrary offset" events): true unless the aligned pendingStartOffset_
    // lands exactly on config_.contentStartOffset (a confirmed real line
    // start). While true, the first line Feed() completes is discarded
    // instead of returned (see class comment) and this flag is cleared;
    // PendingLeftover() also reports nothing while it is set, since the
    // accumulated bytes so far are an unconfirmed fragment, not a genuine
    // in-progress trailing line.
    bool discardLeadingFragment_ = false;

    // See kDefaultMaxLineBytes's comment - fixed for this instance's
    // lifetime, not touched by Reset().
    std::size_t maxLineBytes_;

    // See IsCurrentLineTruncated()/MaxObservedLineBytes()'s comments. Reset
    // to false/0 by Reset() (a fresh file/re-decode), never by the forced-
    // truncation mechanism itself finishing one cut (currentLineTruncated_
    // is cleared only once a line completes via a REAL terminator - see
    // Feed()).
    bool currentLineTruncated_ = false;
    std::int64_t maxObservedLineBytes_ = 0;
};

}  // namespace avtail
