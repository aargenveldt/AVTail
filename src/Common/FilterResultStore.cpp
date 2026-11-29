#include "FilterResultStore.h"

#include <algorithm>

namespace avtail {

namespace {

// FILETIME zaehlt in 100 ns.
constexpr std::uint64_t kFileTimeTicksPerMs = 10'000;

std::size_t EntriesPerPageFor(const FilterResultStore::Config& config) {
    // Mindestens zwei: ein Anker und der Treffer, fuer den er steht.
    return std::max<std::size_t>(2, config.pageBytes / sizeof(FilterHit));
}

std::size_t MaxPagesFor(const FilterResultStore::Config& config) {
    return std::max<std::size_t>(1, config.pageBytes ? config.maxBytes / config.pageBytes : 1);
}

}  // namespace

// --- FilterHit ---

FilterHit FilterHit::Make(std::int64_t fileOffset, std::uint32_t lineLength, int filterIndex,
                          std::uint64_t lineNumber, std::uint32_t timeDelta) {
    const std::uint64_t offset = static_cast<std::uint64_t>(std::clamp<std::int64_t>(fileOffset, 0, kMaxFilterFileOffset));
    const std::uint64_t length = std::min<std::uint64_t>(lineLength, kMaxFilterLineBytes);
    const std::uint64_t index = static_cast<std::uint8_t>(static_cast<std::int8_t>(std::clamp(filterIndex, -128, 127)));
    const std::uint64_t number = std::min<std::uint64_t>(lineNumber, kLineNumberOverflow);
    const std::uint64_t delta = std::min<std::uint32_t>(timeDelta, kMaxTimeDelta);
    FilterHit hit;
    hit.lo = offset | ((length & 0xFFFFull) << 48);
    hit.hi = (length >> 16) | (index << 8) | (number << 16) | (delta << 48);
    return hit;
}

FilterHit FilterHit::MakeAnchor(std::uint64_t fileTimeUtc) {
    FilterHit hit;
    hit.lo = fileTimeUtc;
    hit.hi = static_cast<std::uint64_t>(static_cast<std::uint8_t>(static_cast<std::int8_t>(kFilterMarkerAnchor))) << 8;
    return hit;
}

// --- Page ---

std::size_t FilterResultStore::Page::ArrayIndex(std::size_t visible) const {
    std::size_t index = visible;
    for (std::uint32_t anchor : anchors) {
        if (anchor > index) {
            break;
        }
        ++index;
    }
    return index;
}

// --- FilterResultStore ---

FilterResultStore::FilterResultStore(Config config)
    : entriesPerPage_(EntriesPerPageFor(config)),
      maxPages_(MaxPagesFor(config)),
      timeStepMs_(std::max<std::uint32_t>(1, config.timeStepMs)) {}

void FilterResultStore::Reconfigure(Config config, FilterMode mode) {
    entriesPerPage_ = EntriesPerPageFor(config);
    maxPages_ = MaxPagesFor(config);
    timeStepMs_ = std::max<std::uint32_t>(1, config.timeStepMs);
    Reset(mode);
}

void FilterResultStore::Reset(FilterMode mode) {
    mode_ = mode;
    pages_.clear();
    cfPageCount_ = 0;
    cfOpen_ = ModeHasCurrentFile(mode);
    totalCount_ = 0;
    tailLineBase_.reset();
    evictedAtStart_ = false;
    missingAtEnd_ = false;
    evictedHitCount_ = 0;
    ++changeSerial_;
}

void FilterResultStore::Clear() {
    pages_.clear();
    cfPageCount_ = 0;
    totalCount_ = 0;
    // [11]: "Bei laufender CF Filterung wird die Filterung ab der erreichten
    // Position fortgesetzt [...] - aber es wird vermerkt, dass Eintraege am
    // Anfang der Liste fehlen." Bei reiner T-Filterung beginnt dagegen
    // einfach eine neue, vollstaendige Liste.
    evictedAtStart_ = cfOpen_;
    missingAtEnd_ = false;
    ++changeSerial_;
}

std::unique_ptr<FilterResultStore::Page> FilterResultStore::NewPage() const {
    auto page = std::make_unique<Page>();
    page->entries = std::make_unique<FilterHit[]>(entriesPerPage_);
    return page;
}

std::size_t FilterResultStore::PageLimit() const {
    return maxPages_ + (mode_ == FilterMode::CurrentFileAndTail ? 1 : 0);
}

void FilterResultStore::EvictFrontPage() {
    const std::size_t evicted = pages_.front()->Visible();
    pages_.pop_front();
    if (cfPageCount_ > 0) {
        --cfPageCount_;
    }
    totalCount_ -= evicted;
    evictedHitCount_ += evicted;
    evictedAtStart_ = true;
}

FilterResultStore::AppendOutcome FilterResultStore::AppendCurrentFile(const FilterResultEntry& entry) {
    if (!cfOpen_) {
        return AppendOutcome::CurrentFileAborted;
    }
    if (cfPageCount_ == 0 || pages_[cfPageCount_ - 1]->count >= entriesPerPage_) {
        while (pages_.size() >= PageLimit()) {
            if (mode_ == FilterMode::CurrentFile) {
                missingAtEnd_ = true;
                CloseCurrentFile();
                ++changeSerial_;
                return AppendOutcome::RejectedFull;
            }
            if (cfPageCount_ == 0) {
                // Die erste Page ist eine T-Page - sie fuer einen (aelteren)
                // CF-Treffer zu opfern, waere in einem Tail-Modus genau
                // falsch herum. CF kann nichts mehr beitragen.
                CloseCurrentFile();
                ++changeSerial_;
                return AppendOutcome::CurrentFileAborted;
            }
            EvictFrontPage();
        }
        pages_.insert(pages_.begin() + static_cast<std::ptrdiff_t>(cfPageCount_), NewPage());
        ++cfPageCount_;
    }
    Page& page = *pages_[cfPageCount_ - 1];
    page.entries[page.count++] = FilterHit::Make(entry.fileOffset, entry.lineLength, entry.filterIndex,
                                                 entry.IsMarker() ? 0 : entry.lineNumber);
    ++totalCount_;
    ++changeSerial_;
    return AppendOutcome::Stored;
}

std::optional<std::uint32_t> FilterResultStore::DeltaToAnchor(const Page& page, std::uint64_t timeUtc) const {
    if (page.anchors.empty()) {
        return std::nullopt;
    }
    const std::uint64_t anchorTime = page.entries[page.anchors.back()].AnchorTime();
    if (timeUtc < anchorTime) {
        return std::nullopt;  // Uhr zurueckgestellt - neuer Anker.
    }
    const std::uint64_t steps = (timeUtc - anchorTime) / (kFileTimeTicksPerMs * timeStepMs_);
    if (steps > FilterHit::kMaxTimeDelta) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(steps);
}

bool FilterResultStore::EnsureTailRoom(std::size_t slots) {
    bool aborted = false;
    const bool backIsTailPage = pages_.size() > cfPageCount_;
    if (backIsTailPage && pages_.back()->count + slots <= entriesPerPage_) {
        return false;
    }
    while (pages_.size() >= PageLimit()) {
        if (cfOpen_ && cfPageCount_ == 0) {
            // Es muesste eine T-Page verdraengt werden, waehrend CF noch
            // Treffer VOR ihr liefern koennte - die laegen dann vor
            // bereits verdraengten Treffern. CF abbrechen ([11],
            // Diskussion "Page Verwaltung": "kann eine laufende CF
            // Filterung abgebrochen werden").
            CloseCurrentFile();
            aborted = true;
        }
        EvictFrontPage();
    }
    pages_.push_back(NewPage());
    return aborted;
}

FilterResultStore::AppendOutcome FilterResultStore::AppendTail(const FilterResultEntry& entry) {
    bool aborted = false;
    if (entry.IsMarker()) {
        aborted = EnsureTailRoom(1);
        Page& page = *pages_.back();
        page.entries[page.count++] = FilterHit::Make(entry.fileOffset, 0, entry.filterIndex);
    } else {
        // Passt der Treffer samt Abstand in die letzte T-Page, genuegt ein
        // Eintrag; sonst braucht er einen Anker davor - ggf. in einer neuen
        // Page, die dann ohnehin einen Anker braucht.
        const bool backIsTailPage = pages_.size() > cfPageCount_;
        std::optional<std::uint32_t> delta;
        if (backIsTailPage && pages_.back()->count < entriesPerPage_) {
            delta = DeltaToAnchor(*pages_.back(), entry.timeUtc);
        }
        aborted = EnsureTailRoom(delta ? 1 : 2);
        Page& page = *pages_.back();
        if (page.count == 0 || !delta) {
            delta = DeltaToAnchor(page, entry.timeUtc);
        }
        if (!delta) {
            page.anchors.push_back(static_cast<std::uint32_t>(page.count));
            page.entries[page.count++] = FilterHit::MakeAnchor(entry.timeUtc);
            delta = 0;
        }
        page.entries[page.count++] =
            FilterHit::Make(entry.fileOffset, entry.lineLength, entry.filterIndex, entry.lineNumber, *delta);
    }
    ++totalCount_;
    ++changeSerial_;
    return aborted ? AppendOutcome::CurrentFileAborted : AppendOutcome::Stored;
}

void FilterResultStore::CloseCurrentFile() {
    if (!cfOpen_) {
        return;
    }
    cfOpen_ = false;
    // Ab jetzt gibt es keinen getrennten CF-Bereich mehr - die (ggf.
    // teilgefuellte) letzte CF-Page bleibt stehen, wie sie ist; neue
    // T-Treffer gehen an das Ende der Gesamtfolge.
    cfPageCount_ = 0;
    ++changeSerial_;
}

void FilterResultStore::SwitchToTailMode() {
    mode_ = FilterMode::CurrentFileAndTail;
    ++changeSerial_;
}

void FilterResultStore::ReopenCurrentFile() {
    if (cfOpen_) {
        return;
    }
    cfOpen_ = true;
    cfPageCount_ = pages_.size();
    ++changeSerial_;
}

void FilterResultStore::ClearMissingAtEnd() {
    if (missingAtEnd_) {
        missingAtEnd_ = false;
        ++changeSerial_;
    }
}

void FilterResultStore::MarkCurrentFileStopped(std::int64_t atOffset) {
    if (!cfOpen_) {
        return;
    }
    FilterResultEntry marker;
    marker.fileOffset = atOffset;
    marker.filterIndex = kFilterMarkerCfStopped;
    if (AppendCurrentFile(marker) == AppendOutcome::Stored) {
        CloseCurrentFile();
    }
    // RejectedFull: MissingAtEnd() ist bereits gesetzt - gleiche Aussage.
    // CurrentFileAborted: T hat die Liste gefuellt, EvictedAtStart() zeigt
    // die Luecke bereits an.
}

void FilterResultStore::SetTailLineBase(std::uint64_t linesBeforeStart) {
    if (tailLineBase_ != linesBeforeStart) {
        tailLineBase_ = linesBeforeStart;
        ++changeSerial_;
    }
}

std::size_t FilterResultStore::AnchorCount() const {
    std::size_t count = 0;
    for (const auto& page : pages_) {
        count += page->anchors.size();
    }
    return count;
}

void FilterResultStore::Locate(std::size_t index, std::size_t& pageIndex, std::size_t& arrayIndex) const {
    for (pageIndex = 0; pageIndex < pages_.size(); ++pageIndex) {
        const std::size_t visible = pages_[pageIndex]->Visible();
        if (index < visible) {
            arrayIndex = pages_[pageIndex]->ArrayIndex(index);
            return;
        }
        index -= visible;
    }
    arrayIndex = 0;
}

FilterResultEntry FilterResultStore::Unpack(const Page& page, std::size_t arrayIndex) const {
    const FilterHit& hit = page.entries[arrayIndex];
    FilterResultEntry entry;
    entry.fileOffset = hit.FileOffset();
    entry.lineLength = hit.LineLength();
    entry.filterIndex = hit.FilterIndex();
    if (entry.IsMarker()) {
        return entry;
    }
    // Der letzte Anker vor dem Eintrag - gibt es einen, ist es ein T-Treffer.
    const auto anchor = std::lower_bound(page.anchors.begin(), page.anchors.end(),
                                         static_cast<std::uint32_t>(arrayIndex));
    const bool tail = anchor != page.anchors.begin();
    const std::uint32_t number = hit.LineNumber();
    if (number == FilterHit::kLineNumberOverflow) {
        entry.lineOverflow = true;
    } else if (number != 0) {
        entry.lineNumber = number;
        if (tail) {
            if (tailLineBase_) {
                entry.lineNumber += *tailLineBase_;
                entry.lineOverflow = entry.lineNumber >= FilterHit::kLineNumberOverflow;
            } else {
                entry.lineRelative = true;
            }
        }
    }
    if (tail) {
        const std::uint64_t anchorTime = page.entries[*(anchor - 1)].AnchorTime();
        entry.timeUtc = anchorTime + std::uint64_t{hit.TimeDelta()} * kFileTimeTicksPerMs * timeStepMs_;
    }
    return entry;
}

FilterResultEntry FilterResultStore::At(std::size_t index) const {
    if (index >= totalCount_) {
        return {};
    }
    std::size_t pageIndex = 0;
    std::size_t arrayIndex = 0;
    Locate(index, pageIndex, arrayIndex);
    return Unpack(*pages_[pageIndex], arrayIndex);
}

std::vector<FilterResultEntry> FilterResultStore::CopyRange(std::size_t first, std::size_t count) const {
    std::vector<FilterResultEntry> result;
    if (first >= totalCount_) {
        return result;
    }
    count = std::min(count, totalCount_ - first);
    result.reserve(count);
    std::size_t pageIndex = 0;
    std::size_t arrayIndex = 0;
    Locate(first, pageIndex, arrayIndex);
    while (result.size() < count && pageIndex < pages_.size()) {
        const Page& page = *pages_[pageIndex];
        for (; arrayIndex < page.count && result.size() < count; ++arrayIndex) {
            if (!page.entries[arrayIndex].IsAnchor()) {
                result.push_back(Unpack(page, arrayIndex));
            }
        }
        ++pageIndex;
        arrayIndex = 0;
    }
    return result;
}

std::size_t FilterResultStore::LowerBound(std::int64_t offset) const {
    std::size_t base = 0;
    for (const auto& page : pages_) {
        const std::size_t visible = page->Visible();
        if (visible > 0 && page->entries[page->ArrayIndex(visible - 1)].FileOffset() >= offset) {
            // Binaersuche ueber die sichtbaren Positionen der Page.
            std::size_t lo = 0;
            std::size_t hi = visible;
            while (lo < hi) {
                const std::size_t mid = lo + (hi - lo) / 2;
                if (page->entries[page->ArrayIndex(mid)].FileOffset() < offset) {
                    lo = mid + 1;
                } else {
                    hi = mid;
                }
            }
            return base + lo;
        }
        base += visible;
    }
    return totalCount_;
}

}  // namespace avtail
