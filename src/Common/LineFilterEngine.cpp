#include "LineFilterEngine.h"

#include <windows.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "LogText.h"
#include "Logging.h"

namespace avtail {

namespace {

bool IsCurrentFileActive(FilterPhaseState state) {
    return state == FilterPhaseState::Running || state == FilterPhaseState::Paused;
}

bool IsCurrentFileEnded(FilterPhaseState state) {
    return state == FilterPhaseState::Finished || state == FilterPhaseState::Stopped ||
           state == FilterPhaseState::Aborted;
}

const wchar_t* ModeText(FilterMode mode) {
    switch (mode) {
        case FilterMode::CurrentFile: return L"current file";
        case FilterMode::Tail: return L"tail";
        case FilterMode::CurrentFileAndTail: return L"current file + tail";
    }
    return L"?";
}

const wchar_t* PhaseText(FilterPhaseState state) {
    switch (state) {
        case FilterPhaseState::Inactive: return L"inactive";
        case FilterPhaseState::Running: return L"running";
        case FilterPhaseState::Paused: return L"paused";
        case FilterPhaseState::Finished: return L"finished";
        case FilterPhaseState::Stopped: return L"stopped";
        case FilterPhaseState::Aborted: return L"aborted (displaced by tail hits)";
    }
    return L"?";
}

std::wstring DescribeFilters(const std::vector<FilterExpression>& filters) {
    std::wstring text;
    for (std::size_t i = 0; i < filters.size(); ++i) {
        text += L"; #" + std::to_wstring(i + 1) + L" " + DescribeSearchPattern(filters[i].pattern) +
                (filters[i].invert ? L", invert" : L"");
    }
    return text;
}

}  // namespace

// --- CompiledFilterList ---

CompiledFilterList::CompiledFilterList(const std::vector<FilterExpression>& filters,
                                       const WordBoundaryConfig& wordBoundaries)
    : boundaries_(wordBoundaries) {
    // FilterHit::filterIndex hat 8 Bit ([16]: hoechstens 127 Ausdruecke) -
    // mehr waeren ohnehin absurd ([11]: "im Regelfall [...] nur einen oder
    // wenige"). Dialog und Import verhindern mehr bereits.
    const std::size_t limit = std::min<std::size_t>(filters.size(), kMaxFilterExpressions);
    if (limit < filters.size()) {
        AVTAIL_LOG_WRN(L"Filter list truncated to " + std::to_wstring(limit) + L" expressions");
    }
    matchers_.reserve(limit);
    for (std::size_t i = 0; i < limit; ++i) {
        matchers_.emplace_back(filters[i].pattern, L"Filter expression");
        invert_.push_back(filters[i].invert);
    }
}

int CompiledFilterList::FirstMatch(const std::wstring& line) const {
    for (std::size_t i = 0; i < matchers_.size(); ++i) {
        // Invertiert: trifft, wenn das Suchkriterium nicht vorkommt.
        if (matchers_[i].HasMatch(line, boundaries_) != invert_[i]) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// --- LineFilterEngine ---

LineFilterEngine::LineFilterEngine(FileViewManager& fileViewManager, WordBoundaryConfig wordBoundaries,
                                   FilterResultStore::Config storeConfig)
    : fileViewManager_(fileViewManager),
      wordBoundaries_(wordBoundaries),
      storeConfig_(storeConfig),
      runBoundaries_(std::move(wordBoundaries)),
      store_(storeConfig) {
    fileViewManager_.SetLineObserver([this](const LineChangeEvent& event) { OnLineChangeEvent(event); });
    worker_ = std::thread([this] { WorkerMain(); });
}

LineFilterEngine::~LineFilterEngine() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        shutdown_ = true;
    }
    wakeCv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void LineFilterEngine::SetEventCallback(EventCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    eventCallback_ = std::move(callback);
}

void LineFilterEngine::SetHitSink(std::shared_ptr<FilterHitSink> sink) {
    std::lock_guard<std::mutex> lock(mutex_);
    hitSink_ = std::move(sink);
}

void LineFilterEngine::SetConfig(WordBoundaryConfig wordBoundaries, FilterResultStore::Config storeConfig) {
    std::lock_guard<std::mutex> lock(mutex_);
    wordBoundaries_ = std::move(wordBoundaries);
    storeConfig_ = storeConfig;
}

void LineFilterEngine::SetLineCountPass(bool enabled) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lineCountPassEnabled_ = enabled;
    }
    wakeCv_.notify_all();
}

void LineFilterEngine::SetLogTag(std::wstring tag) {
    std::lock_guard<std::mutex> lock(mutex_);
    logTag_ = std::move(tag);
}

bool LineFilterEngine::Start(FilterMode mode, std::vector<FilterExpression> filters) {
    if (filters.empty()) {
        AVTAIL_LOG_INF(logTag_ + L"Filter not started: empty filter list");
        return false;
    }
    AVTAIL_LOG_INF(logTag_ + L"Filter started: mode " + ModeText(mode) + L", " + std::to_wstring(filters.size()) +
                   L" expression(s)" + DescribeFilters(filters));
    WordBoundaryConfig boundaries;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        boundaries = wordBoundaries_;
    }
    std::shared_ptr<const CompiledFilterList> tailFilters;
    if (ModeHasTail(mode)) {
        tailFilters = std::make_shared<CompiledFilterList>(filters, boundaries);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++generation_;
        mode_ = mode;
        filters_ = std::move(filters);
        if (hitSink_) {
            hitSink_->OnFilterStarted(filters_);
        }
        runBoundaries_ = std::move(boundaries);
        store_.Reconfigure(storeConfig_, mode);

        currentFileState_ = ModeHasCurrentFile(mode) ? FilterPhaseState::Running : FilterPhaseState::Inactive;
        stopMarkerPending_ = false;
        currentFilePosition_ = 0;
        currentFileTarget_ = 0;

        tailState_ = ModeHasTail(mode) ? FilterPhaseState::Running : FilterPhaseState::Inactive;
        tailFilters_ = std::move(tailFilters);
        seamKnown_ = false;
        seam_ = 0;
        tailNextOffset_ = 0;
        tailSkippedLines_ = 0;
        currentFileResumeOffset_ = 0;
        tailUsed_ = ModeHasTail(mode);
        tailGapPending_ = false;
        tailOriginKnown_ = false;
        tailOrigin_ = 0;
        tailCountedTo_ = 0;
        tailLines_ = 0;
        currentFileCountExact_ = true;
        lineCountPassCancelled_ = false;
        startTime_ = std::chrono::steady_clock::now();
        evictionLogged_ = false;
    }
    wakeCv_.notify_all();
    return true;
}

bool LineFilterEngine::EnableTail() {
    std::vector<FilterExpression> filters;
    WordBoundaryConfig boundaries;
    std::uint64_t generation = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (tailState_ != FilterPhaseState::Inactive || filters_.empty()) {
            return false;
        }
        filters = filters_;
        boundaries = runBoundaries_;
        generation = generation_;
    }
    // Kompilieren ausserhalb des Locks.
    auto tailFilters = std::make_shared<CompiledFilterList>(filters, boundaries);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (generation != generation_ || tailState_ != FilterPhaseState::Inactive) {
            return false;  // inzwischen neu gestartet bzw. zugeschaltet.
        }
        const bool revive =
            currentFileState_ == FilterPhaseState::Finished && !tailUsed_ && !store_.MissingAtEnd();
        if (!IsCurrentFileActive(currentFileState_) && !revive) {
            // Keine aktive Suche ueber die Datei (gestoppt, abgebrochen, Liste
            // voll, oder T lief schon): nur T, ab dem naechsten Event - die
            // Liste bleibt. Lief T schon einmal bzw. fehlt das Ende, markiert
            // ein Luecken-Marker die nicht ausgewerteten Zeilen.
            tailGapPending_ = tailUsed_ || store_.MissingAtEnd();
            store_.ClearMissingAtEnd();
        }
        if (revive) {
            // CF setzt an seiner Position fort - bis zur neuen Nahtstelle.
            currentFileState_ = FilterPhaseState::Running;
            store_.ReopenCurrentFile();
        }
        mode_ = FilterMode::CurrentFileAndTail;
        store_.SwitchToTailMode();
        tailFilters_ = std::move(tailFilters);
        // Ein pausierter Lauf bleibt pausiert - "Fortsetzen" nimmt dann
        // beide Teile auf.
        tailState_ = currentFileState_ == FilterPhaseState::Paused ? FilterPhaseState::Paused
                                                                   : FilterPhaseState::Running;
        seamKnown_ = false;
        seam_ = 0;
        tailNextOffset_ = 0;
        tailSkippedLines_ = 0;
        tailUsed_ = true;
        AVTAIL_LOG_INF(logTag_ + L"Tail filtering switched on" +
                       (revive ? std::wstring(L", current-file search resumes up to the new seam")
                               : tailGapPending_ ? std::wstring(L", gap marker pending") : std::wstring()));
    }
    wakeCv_.notify_all();
    return true;
}

void LineFilterEngine::PauseCurrentFile() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (currentFileState_ != FilterPhaseState::Running) {
            return;
        }
        currentFileState_ = FilterPhaseState::Paused;
        AVTAIL_LOG_INF(logTag_ + L"Current-file search paused at offset " + std::to_wstring(currentFilePosition_));
    }
    wakeCv_.notify_all();
}

void LineFilterEngine::ResumeCurrentFile() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (currentFileState_ != FilterPhaseState::Paused) {
            return;
        }
        currentFileState_ = FilterPhaseState::Running;
        AVTAIL_LOG_INF(logTag_ + L"Current-file search resumed at offset " + std::to_wstring(currentFilePosition_));
    }
    wakeCv_.notify_all();
}

void LineFilterEngine::StopCurrentFile() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!IsCurrentFileActive(currentFileState_)) {
            return;
        }
        AVTAIL_LOG_INF(logTag_ + L"Current-file search stopped by the user at offset " +
                       std::to_wstring(currentFilePosition_));
        currentFileState_ = FilterPhaseState::Stopped;
        // Der Marker wird vom Worker gesetzt - nur er kennt die exakte
        // Position (Beginn der ersten nicht mehr ausgewerteten Zeile), und
        // ein gerade laufender Block soll vorher noch eingetragen werden.
        stopMarkerPending_ = true;
    }
    wakeCv_.notify_all();
}

void LineFilterEngine::StopTail() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (tailState_ != FilterPhaseState::Running && tailState_ != FilterPhaseState::Paused) {
            return;
        }
        tailState_ = FilterPhaseState::Inactive;
        tailSkippedLines_ = 0;
        // [16]: der Zaehldurchlauf endet mit dem Filter.
        if (!IsCurrentFileActive(currentFileState_)) {
            lineCountPassCancelled_ = true;
        }
        AVTAIL_LOG_INF(logTag_ + L"Tail filtering stopped, " + std::to_wstring(store_.Count()) + L" entries");
    }
    wakeCv_.notify_all();
}

void LineFilterEngine::PauseTail() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (tailState_ != FilterPhaseState::Running) {
            return;
        }
        tailState_ = FilterPhaseState::Paused;
        AVTAIL_LOG_INF(logTag_ + L"Tail filtering paused");
    }
    wakeCv_.notify_all();
}

void LineFilterEngine::ResumeTail() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (tailState_ != FilterPhaseState::Paused) {
            return;
        }
        tailState_ = FilterPhaseState::Running;
        AVTAIL_LOG_INF(logTag_ + L"Tail filtering resumed, " + std::to_wstring(tailSkippedLines_) +
                       L" line(s) written during the pause are not evaluated");
        if (tailSkippedLines_ > 0) {
            FilterResultEntry marker;
            marker.fileOffset = tailNextOffset_;
            marker.filterIndex = kFilterMarkerTailGap;
            if (store_.AppendTail(marker) == FilterResultStore::AppendOutcome::CurrentFileAborted &&
                IsCurrentFileActive(currentFileState_)) {
                currentFileState_ = FilterPhaseState::Aborted;
            }
            if (hitSink_) {
                hitSink_->OnTailEntries({marker}, {std::wstring()});
            }
            tailSkippedLines_ = 0;
        }
    }
    wakeCv_.notify_all();
}

void LineFilterEngine::ClearResults() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        AVTAIL_LOG_INF(logTag_ + L"Filter results cleared (" + std::to_wstring(store_.Count()) + L" entries)");
        store_.Clear();
        ++clearCount_;
        // [16]: "Clear" beendet den Zaehldurchlauf - spaetere T-Treffer
        // bleiben dann relativ, solange CF die Basis nicht liefert.
        if (lineCountRunning_ || LineCountPassWanted()) {
            lineCountPassCancelled_ = true;
        }
    }
    wakeCv_.notify_all();
}

FilterStatus LineFilterEngine::Status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return StatusLocked();
}

FilterStatus LineFilterEngine::StatusLocked() const {
    FilterStatus status;
    status.mode = mode_;
    status.currentFile = currentFileState_;
    status.tail = tailState_;
    status.currentFilePosition = currentFilePosition_;
    status.currentFileTarget = currentFileTarget_;
    if (currentFileState_ == FilterPhaseState::Finished) {
        status.currentFilePercent = 100.0;
    } else if (currentFileTarget_ > 0) {
        status.currentFilePercent =
            std::min(100.0, 100.0 * static_cast<double>(currentFilePosition_) / static_cast<double>(currentFileTarget_));
    }
    status.hitCount = store_.Count();
    status.lineBaseKnown = store_.TailLineBase().has_value();
    status.lineCountRunning = lineCountRunning_;
    status.evictedAtStart = store_.EvictedAtStart();
    status.missingAtEnd = store_.MissingAtEnd();
    status.evictedHitCount = store_.EvictedHitCount();
    return status;
}

std::vector<FilterResultEntry> LineFilterEngine::CopyHits(std::size_t first, std::size_t count) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return store_.CopyRange(first, count);
}

LineFilterEngine::HitWindow LineFilterEngine::CopyWindow(std::size_t first, std::size_t count) const {
    std::lock_guard<std::mutex> lock(mutex_);
    HitWindow window;
    window.totalCount = store_.Count();
    window.first = std::min(first, window.totalCount);
    window.hits = store_.CopyRange(window.first, count);
    window.evictedAtStart = store_.EvictedAtStart();
    window.missingAtEnd = store_.MissingAtEnd();
    window.generation = generation_;
    window.clearCount = clearCount_;
    window.evictedHitCount = store_.EvictedHitCount();
    return window;
}

std::size_t LineFilterEngine::LowerBound(std::int64_t fileOffset) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return store_.LowerBound(fileOffset);
}

std::wstring LineFilterEngine::DecodeForMatching(const TextLine& line, const DecoderConfig& config) {
    // DecodeLineText() haengt bei isLeftover/isTruncated eine sichtbare
    // Markierung an - die darf nicht mitgesucht werden. Kopie nur in diesem
    // (seltenen) Fall.
    if (line.isLeftover || line.isTruncated) {
        TextLine plain = line;
        plain.isLeftover = false;
        plain.isTruncated = false;
        return DecodeLineText(plain, config);
    }
    return DecodeLineText(line, config);
}

// --- T: laeuft auf FileWatchHandlers Hintergrund-Thread ---

void LineFilterEngine::SetTailOrigin(std::int64_t origin, std::int64_t contentStart) {
    tailOriginKnown_ = true;
    tailOrigin_ = origin;
    tailCountedTo_ = origin;
    tailLines_ = 0;
    if (origin <= contentStart) {
        // Vor S liegt keine Zeile (leere Datei, Rollover auf eine neue
        // Datei) - die Nummern sind sofort absolut.
        store_.SetTailLineBase(0);
    }
}

std::uint64_t LineFilterEngine::CountTailLine(const TextLine& line) {
    if (!tailOriginKnown_ || line.fileOffset < tailCountedTo_) {
        return 0;  // vor S bzw. schon gezaehlt (erneut gelieferte Zeile).
    }
    tailCountedTo_ = line.fileOffset + 1;
    ++tailLines_;
    return tailLines_ > FilterHit::kLineNumberOverflow ? FilterHit::kLineNumberOverflow : tailLines_;
}

void LineFilterEngine::OnLineChangeEvent(const LineChangeEvent& event) {
    // Vor dem Lock: FileViewManager darf hier nicht unter mutex_ gerufen
    // werden.
    const DecoderConfig config = fileViewManager_.CurrentDecoderConfig();
    std::unique_lock<std::mutex> lock(mutex_);
    if (event.kind == FileChangeKind::Deleted) {
        return;
    }
    const bool rollover = event.kind == FileChangeKind::Rotated || event.kind == FileChangeKind::TruncatedInPlace;
    if (currentFileState_ == FilterPhaseState::Inactive && tailState_ == FilterPhaseState::Inactive) {
        // Nie gestartet bzw. alles gestoppt. Lief T schon, wird weiter
        // gezaehlt - ein spaeter wieder zugeschaltetes T nummeriert lueckenlos
        // weiter ([16]). Nach einem Rollover gilt die Zaehlung nicht mehr.
        if (rollover) {
            tailOriginKnown_ = false;
        } else {
            for (const TextLine& line : event.newLines) {
                CountTailLine(line);
            }
        }
        return;
    }
    bool wake = false;

    if (rollover) {
        // Rollover (docs/Decisions.md #20): die gespeicherten Offsets zeigen
        // auf eine Datei, die es so nicht mehr gibt - Liste verwerfen, ohne
        // "Anfang fehlt"-Merker (bezogen auf die neue Datei fehlt nichts).
        ++generation_;
        store_.Reset(mode_);
        if (hitSink_) {
            hitSink_->OnFileRollover(event.kind == FileChangeKind::TruncatedInPlace);
        }
        if (IsCurrentFileActive(currentFileState_)) {
            // [11]: "Bei einem Rollover wird die aktuell erreichte Position
            // auf 0 zurueckgesetzt."
            currentFilePosition_ = 0;
            currentFileTarget_ = 0;
        } else {
            store_.CloseCurrentFile();
        }
        stopMarkerPending_ = false;
        currentFileResumeOffset_ = 0;
        currentFileCountExact_ = true;
        // [16]: die neue Datei bekommt eine neue Startposition S (die erste
        // Nahtstelle nach dem Rollover) - beginnt sie dort, sind die Nummern
        // sofort absolut.
        tailOriginKnown_ = false;
        lineCountPassCancelled_ = false;
        if (tailState_ != FilterPhaseState::Inactive) {
            seamKnown_ = false;
            tailNextOffset_ = 0;
            tailSkippedLines_ = 0;
        }
        wake = true;
    }

    if (tailState_ == FilterPhaseState::Inactive) {
        for (const TextLine& line : event.newLines) {
            CountTailLine(line);
        }
        lock.unlock();
        if (wake) {
            wakeCv_.notify_all();
        }
        return;
    }

    if (!seamKnown_) {
        // Nahtstelle B: die erste Zeile, die T sieht. Alles davor ist Sache
        // von CF - siehe Klassenkommentar.
        seam_ = !event.newLines.empty()      ? event.newLines.front().fileOffset
                : event.pendingLeftover     ? event.pendingLeftover->fileOffset
                                            : event.fileSize;
        // Ein nachtraeglich zugeschaltetes T (EnableTail()): CF kann bereits
        // ueber diese Stelle hinaus ausgewertet haben - dann beginnt T erst
        // dort, wo CF aufgehoert hat (keine doppelten Treffer). Die Zeilen ab
        // dort stehen alle in diesem Event (es reicht bis zum Dateiende).
        if (ModeHasCurrentFile(mode_) && currentFileResumeOffset_ > seam_) {
            seam_ = currentFileResumeOffset_;
        }
        seamKnown_ = true;
        tailNextOffset_ = seam_;
        if (!tailOriginKnown_) {
            SetTailOrigin(seam_, static_cast<std::int64_t>(config.contentStartOffset));
        }
        if (tailGapPending_) {
            tailGapPending_ = false;
            FilterResultEntry marker;
            marker.fileOffset = seam_;
            marker.filterIndex = kFilterMarkerTailGap;
            store_.AppendTail(marker);
            if (hitSink_) {
                hitSink_->OnTailEntries({marker}, {std::wstring()});
            }
        }
        if (ModeHasCurrentFile(mode_)) {
            currentFileTarget_ = seam_;
        }
        wake = true;
    }

    std::vector<std::pair<const TextLine*, std::uint64_t>> candidates;
    for (const TextLine& line : event.newLines) {
        const std::uint64_t number = CountTailLine(line);
        if (line.fileOffset < tailNextOffset_) {
            continue;  // bereits gesehen (z.B. synthetisches Loaded nach Kodierungswechsel).
        }
        tailNextOffset_ = line.fileOffset + 1;
        if (tailState_ == FilterPhaseState::Paused) {
            ++tailSkippedLines_;
        } else {
            candidates.emplace_back(&line, number);
        }
    }

    if (!candidates.empty()) {
        const std::shared_ptr<const CompiledFilterList> filters = tailFilters_;
        const std::uint64_t generation = generation_;
        lock.unlock();

        // Erkennungszeitpunkt ([16] "Zeitstempel"): einer je Event, in UTC.
        FILETIME now{};
        GetSystemTimeAsFileTime(&now);
        const std::uint64_t detectedUtc = (std::uint64_t{now.dwHighDateTime} << 32) | now.dwLowDateTime;
        std::vector<FilterResultEntry> hits;
        std::vector<const TextLine*> hitLines;  // [18] Spool: Text der Treffer.
        for (const auto& [line, number] : candidates) {
            const int index = filters->FirstMatch(DecodeForMatching(*line, config));
            if (index >= 0) {
                hitLines.push_back(line);
                FilterResultEntry hit;
                hit.fileOffset = line->fileOffset;
                hit.lineLength = static_cast<std::uint32_t>(line->bytes.size());
                hit.filterIndex = index;
                hit.lineNumber = number;
                hit.timeUtc = detectedUtc;
                hits.push_back(hit);
            }
        }

        lock.lock();
        if (generation == generation_) {
            for (const FilterResultEntry& hit : hits) {
                if (store_.AppendTail(hit) == FilterResultStore::AppendOutcome::CurrentFileAborted &&
                    IsCurrentFileActive(currentFileState_)) {
                    currentFileState_ = FilterPhaseState::Aborted;
                    stopMarkerPending_ = false;
                }
            }
            if (hitSink_ && !hits.empty()) {
                // Wie die Anzeige (FilterViewSource::LoadTexts()): DecodeLineText().
                std::vector<std::wstring> texts;
                texts.reserve(hits.size());
                for (const TextLine* line : hitLines) {
                    texts.push_back(DecodeLineText(*line, config));
                }
                hitSink_->OnTailEntries(hits, texts);
            }
            wake = wake || !hits.empty();
        }
    }

    lock.unlock();
    if (wake) {
        wakeCv_.notify_all();
    }
}

// --- CF + Events: Worker-Thread ---

void LineFilterEngine::WorkerMain() {
    // [00] Prämissen: moeglichst wenig CPU - der CF-Durchlauf einer grossen
    // Datei darf Anzeige/Verfolgung nicht ausbremsen.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

    CurrentFileScan scan;
    LineCountScan countScan;
    std::unique_lock<std::mutex> lock(mutex_);
    while (!shutdown_) {
        PlaceStopMarkerIfPending(scan);
        bool worked = false;
        if (currentFileState_ == FilterPhaseState::Running && (!ModeHasTail(mode_) || seamKnown_)) {
            worked = ProcessCurrentFileChunk(lock, scan);
        } else if (LineCountPassWanted()) {
            worked = ProcessLineCountChunk(lock, countScan);
        } else if (lineCountRunning_) {
            lineCountRunning_ = false;
            AVTAIL_LOG_DBG(logTag_ + L"Line count pass ended without a result");
        }
        PlaceStopMarkerIfPending(scan);
        MaybeFireEvent(lock, /*force=*/!worked);
        if (!worked && !shutdown_) {
            wakeCv_.wait_for(lock, kEventInterval);
        }
    }
}

void LineFilterEngine::PlaceStopMarkerIfPending(CurrentFileScan& scan) {
    if (!stopMarkerPending_) {
        return;
    }
    stopMarkerPending_ = false;
    const std::int64_t offset = scan.generation == generation_ ? scan.resumeOffset : 0;
    store_.MarkCurrentFileStopped(offset);
}

bool LineFilterEngine::LineCountPassWanted() const {
    if (!lineCountPassEnabled_ || lineCountPassCancelled_ || !tailOriginKnown_ || store_.TailLineBase()) {
        return false;
    }
    // Erreicht CF die Startposition S noch mit exakter Zaehlung, liefert es
    // die Basis selbst ([16]: der Durchlauf laeuft nur, "wenn die Basis nicht
    // anderweitig bekannt wird").
    const bool currentFileDelivers = IsCurrentFileActive(currentFileState_) && ModeHasTail(mode_) &&
                                     currentFileCountExact_ && seamKnown_ && seam_ == tailOrigin_;
    return !currentFileDelivers;
}

bool LineFilterEngine::ProcessLineCountChunk(std::unique_lock<std::mutex>& lock, LineCountScan& scan) {
    if (scan.generation != generation_) {
        // Neue Generation: eigenes Fenster und eigener Decoder - ausserhalb
        // des Locks (Datei-I/O).
        const std::uint64_t generation = generation_;
        const std::int64_t target = tailOrigin_;
        lock.unlock();

        const DecoderConfig config = fileViewManager_.CurrentDecoderConfig();
        const bool opened = scan.window.Open(fileViewManager_.Path());
        scan.decoder = StreamingTextDecoder(config, fileViewManager_.MaxLineBytes());
        scan.decoder.Reset(static_cast<std::int64_t>(config.contentStartOffset), config);
        scan.position = static_cast<std::int64_t>(config.contentStartOffset);
        scan.target = target;
        scan.unit = static_cast<std::int64_t>(CodeUnitSize(config.encoding));
        scan.lineCount = 0;
        scan.started = std::chrono::steady_clock::now();

        const DWORD openError = opened ? ERROR_SUCCESS : GetLastError();
        lock.lock();
        if (!opened) {
            AVTAIL_LOG_WRN(logTag_ + L"Cannot open the file for the line count pass, retrying: " +
                           log::ErrorText(openError));
            return false;
        }
        if (generation == generation_) {
            scan.generation = generation;
            lineCountRunning_ = true;
            AVTAIL_LOG_DBG(logTag_ + L"Line count pass started: up to offset " + std::to_wstring(target));
        }
        return true;
    }

    const std::uint64_t generation = generation_;
    lock.unlock();

    bool done = false;
    bool ioProblem = false;
    if (scan.window.Refresh() == RefreshResult::Error) {
        ioProblem = true;
    } else {
        // Wie CF: eine Code-Einheit ueber S hinaus lesen, gezaehlt werden nur
        // die Zeilen vor S.
        const std::int64_t readEnd =
            std::min<std::int64_t>(scan.target + scan.unit, std::max(scan.target, scan.window.FileSize()));
        if (scan.position >= readEnd) {
            done = true;
        } else {
            const std::size_t length = static_cast<std::size_t>(
                std::min<std::int64_t>(readEnd - scan.position, static_cast<std::int64_t>(kCurrentFileChunkBytes)));
            if (!scan.window.SetWindow(scan.position, length) || scan.window.Size() == 0) {
                ioProblem = true;
            } else {
                for (const TextLine& line :
                     scan.decoder.Feed(scan.window.WindowStart(), scan.window.Data(), scan.window.Size())) {
                    scan.lineCount += line.fileOffset < scan.target ? 1 : 0;
                }
                scan.position = scan.window.WindowStart() + static_cast<std::int64_t>(scan.window.Size());
                done = scan.position >= readEnd;
            }
        }
    }

    const DWORD ioError = ioProblem ? GetLastError() : ERROR_SUCCESS;
    lock.lock();
    if (generation != generation_ || !LineCountPassWanted()) {
        return true;  // neu gestartet bzw. nicht mehr gewollt - die Schleife raeumt auf.
    }
    if (ioProblem) {
        AVTAIL_LOG_DBG(logTag_ + L"Line count pass could not read at offset " + std::to_wstring(scan.position) +
                       L", retrying: " + log::ErrorText(ioError));
        return false;
    }
    if (done) {
        // Eine vor S noch offene Zeile endet an S und zaehlt mit (siehe CF).
        const std::optional<TextLine> leftover = scan.decoder.PendingLeftover();
        const std::uint64_t base = scan.lineCount + (leftover && leftover->fileOffset < scan.target ? 1 : 0);
        store_.SetTailLineBase(base);
        lineCountRunning_ = false;
        AVTAIL_LOG_INF(logTag_ + L"Line count pass finished: " + std::to_wstring(base) + L" line(s) in " +
                       std::to_wstring(scan.target) + L" bytes, " +
                       log::Millis(std::chrono::steady_clock::now() - scan.started));
    }
    return true;
}

bool LineFilterEngine::ProcessCurrentFileChunk(std::unique_lock<std::mutex>& lock, CurrentFileScan& scan) {
    if (scan.generation != generation_) {
        // Neuer Durchlauf (Start oder Rollover): eigenes Fenster/Decoder/
        // Filterliste frisch aufsetzen - ausserhalb des Locks (Datei-I/O,
        // Regex-Kompilierung).
        const std::uint64_t generation = generation_;
        const std::vector<FilterExpression> filters = filters_;
        const WordBoundaryConfig boundaries = runBoundaries_;
        lock.unlock();

        scan.config = fileViewManager_.CurrentDecoderConfig();
        const bool opened = scan.window.Open(fileViewManager_.Path());
        // Dieselbe Zerteilung ueberlanger Zeilen wie der Follow-Decoder -
        // sonst wichen die Zeilennummern ab ([16]).
        scan.decoder = StreamingTextDecoder(scan.config, fileViewManager_.MaxLineBytes());
        scan.decoder.Reset(static_cast<std::int64_t>(scan.config.contentStartOffset), scan.config);
        scan.lineCount = 0;
        scan.lineCountExact = true;
        scan.leftoverDoneAt = -1;
        scan.filters = std::make_unique<CompiledFilterList>(filters, boundaries);
        scan.position = static_cast<std::int64_t>(scan.config.contentStartOffset);
        scan.resumeOffset = scan.position;

        const DWORD openError = opened ? ERROR_SUCCESS : GetLastError();
        lock.lock();
        if (!opened) {
            AVTAIL_LOG_WRN(logTag_ + L"Cannot open the file for the current-file search, retrying: " +
                           log::ErrorText(openError));
            return false;
        }
        AVTAIL_LOG_DBG(logTag_ + L"Current-file search set up: from offset " + std::to_wstring(scan.position) +
                       L", encoding " + DescribeDecoderConfig(scan.config));
        if (generation == generation_) {
            scan.generation = generation;
            currentFilePosition_ = scan.position;
            currentFileResumeOffset_ = scan.resumeOffset;
            currentFileCountExact_ = true;
        }
        return true;
    }

    const std::uint64_t generation = generation_;
    const bool hasTail = ModeHasTail(mode_);
    const std::int64_t seam = seam_;
    lock.unlock();

    std::vector<FilterResultEntry> hits;
    std::int64_t target = 0;
    bool reachedEnd = false;
    bool ioProblem = false;
    std::int64_t lastLineOffset = -1;
    if (scan.window.Refresh() == RefreshResult::Error) {
        ioProblem = true;
    } else {
        // Das Ziel ist ein bewegliches: im Modus CF die jeweils aktuelle
        // Dateigroesse ([11]: "das Dateiende bei dessen Abschluss"), im
        // Modus CF+T die Nahtstelle zu T.
        target = hasTail ? seam : scan.window.FileSize();
        // Bis zur Nahtstelle wird eine Code-Einheit weiter gelesen (sofern
        // vorhanden): endet die Zeile davor mit einem einzelnen CR (Modus
        // CR/LF), erkennt der Decoder sie sonst nicht als abgeschlossen und
        // zerteilt sie ggf. anders als jeder Leser, der weiterliest ([16]:
        // gleiche Zeilen wie die Hauptansicht). Die Zeile bei S zaehlt nicht.
        const std::int64_t readEnd =
            hasTail ? std::min<std::int64_t>(seam + static_cast<std::int64_t>(CodeUnitSize(scan.config.encoding)),
                                             std::max(seam, scan.window.FileSize()))
                    : target;
        if (scan.position >= readEnd) {
            reachedEnd = true;
        } else {
            const std::size_t length = static_cast<std::size_t>(
                std::min<std::int64_t>(readEnd - scan.position, static_cast<std::int64_t>(kCurrentFileChunkBytes)));
            if (!scan.window.SetWindow(scan.position, length) || scan.window.Size() == 0) {
                ioProblem = true;
            } else {
                const std::vector<TextLine> lines =
                    scan.decoder.Feed(scan.window.WindowStart(), scan.window.Data(), scan.window.Size());
                auto evaluate = [&](const TextLine& line) {
                    ++scan.lineCount;
                    lastLineOffset = line.fileOffset;
                    const int index = scan.filters->FirstMatch(DecodeForMatching(line, scan.config));
                    if (index >= 0) {
                        FilterResultEntry hit;
                        hit.fileOffset = line.fileOffset;
                        hit.lineLength = static_cast<std::uint32_t>(line.bytes.size());
                        hit.filterIndex = index;
                        hit.lineNumber = scan.lineCount;
                        hits.push_back(hit);
                    }
                };
                for (const TextLine& line : lines) {
                    if (hasTail && line.fileOffset >= seam) {
                        break;
                    }
                    if (line.fileOffset != scan.leftoverDoneAt) {
                        evaluate(line);
                    }
                }
                scan.position = scan.window.WindowStart() + static_cast<std::int64_t>(scan.window.Size());
                std::optional<TextLine> leftover = scan.decoder.PendingLeftover();
                if (hasTail && scan.position >= seam && leftover && leftover->fileOffset < seam &&
                    leftover->fileOffset != scan.leftoverDoneAt) {
                    // Die Nahtstelle ist ein Zeilenanfang - eine hier noch
                    // offene Zeile ist also vollstaendig (z.B. ein einzelnes CR
                    // am Ende im Modus CR/LF, das der Decoder zurueckhaelt, weil
                    // ein LF folgen koennte). T wertet sie nicht aus, also CF.
                    scan.leftoverDoneAt = leftover->fileOffset;
                    evaluate(*leftover);
                }
                scan.resumeOffset = leftover ? leftover->fileOffset : scan.position;
            }
        }
    }

    const DWORD ioError = ioProblem ? GetLastError() : ERROR_SUCCESS;
    lock.lock();
    if (generation != generation_) {
        AVTAIL_LOG_DBG(logTag_ + L"Search restarted while reading a chunk, chunk discarded");
        return true;  // Rollover/Neustart waehrend des Lesens - Ergebnis verwerfen.
    }
    if (ioProblem) {
        AVTAIL_LOG_DBG(logTag_ + L"Current-file search could not read at offset " + std::to_wstring(scan.position) +
                       L", retrying: " + log::ErrorText(ioError));
        return false;  // kurz warten, dann erneut (z.B. Datei gerade nicht lesbar).
    }
    if (!reachedEnd) {
        AVTAIL_LOG_VBS(logTag_ + L"Chunk searched up to offset " + std::to_wstring(scan.position) + L" of " +
                       std::to_wstring(target) + L", " + std::to_wstring(hits.size()) + L" hit(s)");
    }
    if (!hasTail && ModeHasTail(mode_) && seamKnown_) {
        // T wurde waehrend dieses Blocks zugeschaltet und hat seine
        // Nahtstelle schon: was ab ihr liegt, wertet T aus.
        hits.erase(std::remove_if(hits.begin(), hits.end(),
                                  [this](const FilterResultEntry& hit) { return hit.fileOffset >= seam_; }),
                   hits.end());
        // Gezaehlt wurde dann ggf. ueber S hinaus - die Basis liefert der
        // Zaehldurchlauf.
        if (lastLineOffset >= seam_) {
            scan.lineCountExact = false;
        }
    }
    currentFileCountExact_ = scan.lineCountExact;
    currentFileTarget_ = target;
    currentFilePosition_ = scan.position;
    currentFileResumeOffset_ = scan.resumeOffset;
    if (reachedEnd) {
        if (currentFileState_ == FilterPhaseState::Running) {
            currentFileState_ = FilterPhaseState::Finished;
            store_.CloseCurrentFile();
        }
        // [16] "Die Basis wird bekannt: im Modus CF+T, sobald CF die Position
        // S erreicht." Eine vor S noch offene Zeile (z.B. ein einzelnes CR
        // am Ende im Modus CR/LF) endet an S und zaehlt mit.
        if (hasTail && tailOriginKnown_ && seam == tailOrigin_ && scan.lineCountExact && !store_.TailLineBase()) {
            const std::optional<TextLine> leftover = scan.decoder.PendingLeftover();
            const std::uint64_t base =
                scan.lineCount +
                (leftover && leftover->fileOffset < seam && leftover->fileOffset != scan.leftoverDoneAt ? 1 : 0);
            store_.SetTailLineBase(base);
            AVTAIL_LOG_DBG(logTag_ + L"Line number at the tail start known from the current-file search: " +
                           std::to_wstring(base) + L" line(s) before offset " + std::to_wstring(seam));
        }
        return true;
    }
    for (const FilterResultEntry& hit : hits) {
        const auto outcome = store_.AppendCurrentFile(hit);
        if (outcome == FilterResultStore::AppendOutcome::RejectedFull) {
            // [11]: Modus CF endet beim ersten Treffer, der nicht mehr passt.
            if (IsCurrentFileActive(currentFileState_)) {
                currentFileState_ = FilterPhaseState::Finished;
            }
            stopMarkerPending_ = false;
            break;
        }
        if (outcome == FilterResultStore::AppendOutcome::CurrentFileAborted) {
            if (IsCurrentFileActive(currentFileState_)) {
                currentFileState_ = FilterPhaseState::Aborted;
            }
            stopMarkerPending_ = false;
            break;
        }
    }
    return true;
}

void LineFilterEngine::MaybeFireEvent(std::unique_lock<std::mutex>& lock, bool force) {
    FilterEvent event;
    event.status = StatusLocked();
    event.listReset = generation_ != lastFired_.generation || clearCount_ != lastFired_.clearCount;
    event.resultsChanged = store_.ChangeSerial() != lastFired_.changeSerial;
    event.evicted = store_.EvictedHitCount() != lastFired_.evictedHitCount && store_.EvictedHitCount() > 0;
    event.stateChanged =
        currentFileState_ != lastFired_.currentFile || tailState_ != lastFired_.tail;
    event.currentFileFinished = currentFileState_ != lastFired_.currentFile && IsCurrentFileEnded(currentFileState_);
    event.progress = currentFilePosition_ != lastFired_.currentFilePosition;

    if (event.currentFileFinished) {
        AVTAIL_LOG_INF(logTag_ + L"Current-file search " + PhaseText(currentFileState_) + L": " +
                       std::to_wstring(event.status.hitCount) + L" entries, searched up to offset " +
                       std::to_wstring(currentFilePosition_) + L", " +
                       log::Millis(std::chrono::steady_clock::now() - startTime_) +
                       (store_.MissingAtEnd() ? L", result list full (later hits missing)" : L""));
    }
    if (event.evicted && !evictionLogged_) {
        evictionLogged_ = true;
        AVTAIL_LOG_INF(logTag_ + L"Result list full: oldest entries are being evicted (" +
                       std::to_wstring(store_.EvictedHitCount()) + L" so far)");
    }
    const bool edge = event.listReset || event.stateChanged;
    if (!edge && !event.resultsChanged && !event.evicted && !event.progress) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (!edge && !force && now - lastFired_.time < kEventInterval) {
        return;
    }

    lastFired_.generation = generation_;
    lastFired_.clearCount = clearCount_;
    lastFired_.changeSerial = store_.ChangeSerial();
    lastFired_.evictedHitCount = store_.EvictedHitCount();
    lastFired_.evictedAtStart = store_.EvictedAtStart();
    lastFired_.currentFile = currentFileState_;
    lastFired_.tail = tailState_;
    lastFired_.currentFilePosition = currentFilePosition_;
    lastFired_.time = now;

    if (!eventCallback_) {
        return;
    }
    const EventCallback callback = eventCallback_;
    lock.unlock();
    callback(event);
    lock.lock();
}

}  // namespace avtail
