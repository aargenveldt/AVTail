#include "FilterResultStore.h"

#include <algorithm>

namespace avtail {

FilterResultStore::FilterResultStore(Config config)
    : entriesPerPage_(std::max<std::size_t>(1, config.pageBytes / sizeof(FilterHit))),
      maxPages_(std::max<std::size_t>(1, config.pageBytes ? config.maxBytes / config.pageBytes : 1)) {}

void FilterResultStore::Reconfigure(Config config, FilterMode mode) {
    entriesPerPage_ = std::max<std::size_t>(1, config.pageBytes / sizeof(FilterHit));
    maxPages_ = std::max<std::size_t>(1, config.pageBytes ? config.maxBytes / config.pageBytes : 1);
    Reset(mode);
}

void FilterResultStore::Reset(FilterMode mode) {
    mode_ = mode;
    pages_.clear();
    cfPageCount_ = 0;
    cfOpen_ = ModeHasCurrentFile(mode);
    totalCount_ = 0;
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
    const std::size_t evicted = pages_.front()->count;
    pages_.pop_front();
    if (cfPageCount_ > 0) {
        --cfPageCount_;
    }
    totalCount_ -= evicted;
    evictedHitCount_ += evicted;
    evictedAtStart_ = true;
}

FilterResultStore::AppendOutcome FilterResultStore::AppendCurrentFile(const FilterHit& hit) {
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
    page.entries[page.count++] = hit;
    ++totalCount_;
    ++changeSerial_;
    return AppendOutcome::Stored;
}

FilterResultStore::AppendOutcome FilterResultStore::AppendTail(const FilterHit& hit) {
    bool aborted = false;
    const bool backIsTailPage = pages_.size() > cfPageCount_;
    if (!backIsTailPage || pages_.back()->count >= entriesPerPage_) {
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
    }
    Page& page = *pages_.back();
    page.entries[page.count++] = hit;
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
    FilterHit marker;
    marker.fileOffset = atOffset;
    marker.filterIndex = kFilterMarkerCfStopped;
    if (AppendCurrentFile(marker) == AppendOutcome::Stored) {
        CloseCurrentFile();
    }
    // RejectedFull: MissingAtEnd() ist bereits gesetzt - gleiche Aussage.
    // CurrentFileAborted: T hat die Liste gefuellt, EvictedAtStart() zeigt
    // die Luecke bereits an.
}

void FilterResultStore::Locate(std::size_t index, std::size_t& pageIndex, std::size_t& inPage) const {
    for (pageIndex = 0; pageIndex < pages_.size(); ++pageIndex) {
        const std::size_t count = pages_[pageIndex]->count;
        if (index < count) {
            inPage = index;
            return;
        }
        index -= count;
    }
    inPage = 0;
}

FilterHit FilterResultStore::At(std::size_t index) const {
    if (index >= totalCount_) {
        return {};
    }
    std::size_t pageIndex = 0;
    std::size_t inPage = 0;
    Locate(index, pageIndex, inPage);
    return pages_[pageIndex]->entries[inPage];
}

std::vector<FilterHit> FilterResultStore::CopyRange(std::size_t first, std::size_t count) const {
    std::vector<FilterHit> result;
    if (first >= totalCount_) {
        return result;
    }
    count = std::min(count, totalCount_ - first);
    result.reserve(count);
    std::size_t pageIndex = 0;
    std::size_t inPage = 0;
    Locate(first, pageIndex, inPage);
    while (result.size() < count && pageIndex < pages_.size()) {
        const Page& page = *pages_[pageIndex];
        const std::size_t take = std::min(page.count - inPage, count - result.size());
        result.insert(result.end(), page.entries.get() + inPage, page.entries.get() + inPage + take);
        ++pageIndex;
        inPage = 0;
    }
    return result;
}

std::size_t FilterResultStore::LowerBound(std::int64_t offset) const {
    std::size_t base = 0;
    for (const auto& page : pages_) {
        if (page->count > 0 && page->entries[page->count - 1].fileOffset >= offset) {
            const FilterHit* begin = page->entries.get();
            const FilterHit* it = std::lower_bound(
                begin, begin + page->count, offset,
                [](const FilterHit& hit, std::int64_t value) { return hit.fileOffset < value; });
            return base + static_cast<std::size_t>(it - begin);
        }
        base += page->count;
    }
    return totalCount_;
}

}  // namespace avtail
