#include "FilterResultView.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

#include "AppSettings.h"

namespace avtail {

namespace {

// Marker-Zeilen werden grau gezeichnet (Farbe: [14] Advanced), damit sie
// sich klar von echten Trefferzeilen abheben.

// Obergrenze fuer den (int-basierten) SCROLLINFO-Bereich - darueber wird
// skaliert, siehe scrollScale_.
constexpr std::size_t kMaxScrollRange = 1'000'000;

// Offsets der synthetischen Anfangs-/Ende-Marker: so gewaehlt, dass lines_
// nach fileOffset sortiert bleibt (FindLineIndexForOffset()).
constexpr std::int64_t kTopMarkerOffset = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t kBottomMarkerOffset = std::numeric_limits<std::int64_t>::max();

}  // namespace

FilterResultView::FilterResultView() = default;

FilterResultView::~FilterResultView() = default;

void FilterResultView::SetSource(Source* source) {
    source_ = source;
    lines_.clear();
    windowHits_.clear();
    windowHitFirst_ = 0;
    hasTopMarker_ = false;
    hasBottomMarker_ = false;
    totalCount_ = 0;
    evictedAtStart_ = false;
    missingAtEnd_ = false;
    SetTopPos({});
    following_ = followPolicy_ != FollowPolicy::Never;
    if (hwnd_) {
        OnResultsChanged(/*listReset=*/true);
    }
}

void FilterResultView::SetFollowPolicy(FollowPolicy policy) {
    if (policy == followPolicy_) {
        return;
    }
    followPolicy_ = policy;
    if (policy == FollowPolicy::Never) {
        following_ = false;
    } else if (policy == FollowPolicy::Always && source_ && hwnd_) {
        JumpToEnd();  // ans Ende springen, falls noch nicht sichtbar, und folgen.
    }
}

void FilterResultView::OnSelectionStarted() {
    // Auto: der Edit-Modus beendet das Folgen (wie Rollen nach oben).
    if (IsEditing() && followPolicy_ == FollowPolicy::Auto) {
        following_ = false;
    }
}

// ---------------------------------------------------------------------------
// Zeilenmodell
// ---------------------------------------------------------------------------

std::size_t FilterResultView::TotalRows() const {
    return TopRows() + totalCount_ + (missingAtEnd_ ? 1 : 0);
}

std::size_t FilterResultView::WindowFirstRow() const {
    return hasTopMarker_ ? 0 : TopRows() + windowHitFirst_;
}

bool FilterResultView::WindowReachesEnd() const {
    return WindowFirstRow() + lines_.size() >= TotalRows();
}

wchar_t FilterResultView::MarkerSymbol(const FilterResultEntry& hit) {
    return hit.filterIndex == kFilterMarkerTailGap ? kMarkerGap : kMarkerMissing;
}

TextViewBase::DisplayLine FilterResultView::MakeMarkerLine(std::int64_t offset, wchar_t symbol) {
    DisplayLine line;
    line.fileOffset = offset;
    line.text.assign(kMarkerLength, symbol);
    StyledSegment segment;
    segment.start = 0;
    segment.length = line.text.size();
    segment.style.foreground = CurrentSettings().hitMarkerColor;  // [14] Advanced.
    line.segments.push_back(segment);
    line.segmentsComputed = true;  // nicht durch die Highlighting-Regeln schicken.
    line.selectable = false;       // Marker sind nicht markierbar ([12] Phase 7).
    return line;
}

// ---------------------------------------------------------------------------
// Laden
// ---------------------------------------------------------------------------

void FilterResultView::LoadHits(std::size_t hitFirst, std::size_t count, std::size_t focusHit) {
    EnsureFont();
    if (!source_) {
        return;
    }
    Source::Window window = source_->CopyWindow(hitFirst, count);
    totalCount_ = window.totalCount;
    evictedAtStart_ = window.evictedAtStart;
    missingAtEnd_ = window.missingAtEnd;

    // Byte-Budget: bei sehr langen Zeilen das Fenster um den Fokus herum
    // verkleinern - jeweils von der Seite, die weiter vom Fokus entfernt ist.
    std::size_t lo = 0;
    std::size_t hi = window.hits.size();
    if (hi > 0) {
        const std::size_t focus =
            std::min(focusHit > window.first ? focusHit - window.first : 0, window.hits.size() - 1);
        std::size_t bytes = 0;
        for (const FilterResultEntry& hit : window.hits) {
            bytes += hit.lineLength;
        }
        while (bytes > windowTextBudgetBytes_ && hi - lo > 1) {
            if (focus - lo > hi - 1 - focus) {
                bytes -= window.hits[lo++].lineLength;
            } else {
                bytes -= window.hits[--hi].lineLength;
            }
        }
    }
    std::vector<FilterResultEntry> hits(window.hits.begin() + static_cast<std::ptrdiff_t>(lo),
                                window.hits.begin() + static_cast<std::ptrdiff_t>(hi));
    const std::size_t first = window.first + lo;

    // Bereits geladene Zeilen uebernehmen (beide Listen nach Offset sortiert -
    // ein gemeinsamer Durchlauf genuegt). `reuse[i]` = Index in lines_ oder -1.
    const std::size_t oldLineBase = hasTopMarker_ ? 1 : 0;
    std::vector<std::ptrdiff_t> reuse(hits.size(), -1);
    std::vector<FilterResultEntry> toRead;
    std::vector<std::size_t> toReadIndex;
    std::size_t oldIndex = 0;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const FilterResultEntry& hit = hits[i];
        if (hit.IsMarker()) {
            continue;
        }
        while (oldIndex < windowHits_.size() && windowHits_[oldIndex].fileOffset < hit.fileOffset) {
            ++oldIndex;
        }
        if (oldIndex < windowHits_.size() && windowHits_[oldIndex].fileOffset == hit.fileOffset &&
            windowHits_[oldIndex].lineLength == hit.lineLength && !windowHits_[oldIndex].IsMarker()) {
            reuse[i] = static_cast<std::ptrdiff_t>(oldLineBase + oldIndex);
        } else {
            toRead.push_back(hit);
            toReadIndex.push_back(i);
        }
    }
    std::vector<LineEnd> lineEnds;
    std::vector<std::wstring> texts =
        toRead.empty() ? std::vector<std::wstring>{} : source_->LoadTexts(toRead, &lineEnds);
    texts.resize(toRead.size());
    lineEnds.resize(toRead.size(), LineEnd::None);

    std::vector<DisplayLine> newLines;
    newLines.reserve(hits.size() + 2);
    const bool topMarker = first == 0 && evictedAtStart_;
    if (topMarker) {
        newLines.push_back(MakeMarkerLine(kTopMarkerOffset, kMarkerEvicted));
    }
    std::size_t readCursor = 0;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const FilterResultEntry& hit = hits[i];
        if (hit.IsMarker()) {
            newLines.push_back(MakeMarkerLine(hit.fileOffset, MarkerSymbol(hit)));
        } else if (reuse[i] >= 0) {
            newLines.push_back(std::move(lines_[static_cast<std::size_t>(reuse[i])]));
        } else {
            DisplayLine line;
            line.fileOffset = hit.fileOffset;
            line.text = std::move(texts[readCursor]);
            line.lineEnd = lineEnds[readCursor];  // [24] Phase 4
            newLines.push_back(std::move(line));
            ++readCursor;
        }
    }
    const bool bottomMarker = first + hits.size() == totalCount_ && missingAtEnd_;
    if (bottomMarker) {
        newLines.push_back(MakeMarkerLine(kBottomMarkerOffset, kMarkerMissing));
    }

    lines_ = std::move(newLines);
    windowHits_ = std::move(hits);
    windowHitFirst_ = first;
    hasTopMarker_ = topMarker;
    hasBottomMarker_ = bottomMarker;

    // Zellen nur fuer das geladene Fenster behalten ([16]: Gruppen werden
    // nicht gespeichert, nur fuer die angezeigten Zeilen ermittelt).
    for (auto it = cellCache_.begin(); it != cellCache_.end();) {
        const auto found = std::lower_bound(
            windowHits_.begin(), windowHits_.end(), it->first,
            [](const FilterResultEntry& entry, std::int64_t offset) { return entry.fileOffset < offset; });
        const bool loaded = found != windowHits_.end() && found->fileOffset == it->first;
        it = loaded ? std::next(it) : cellCache_.erase(it);
    }

    RecomputeMaxLineWidth();
    UpdateHorizontalScrollBar();
    GrowAutoWidths(/*relayout=*/false);
}

void FilterResultView::LoadAroundRow(std::size_t row) {
    const std::size_t centerHit = row > TopRows() ? row - TopRows() : 0;
    const std::size_t half = maxWindowHits_ / 2;
    std::size_t hitFirst = centerHit > half ? centerHit - half : 0;
    if (hitFirst + maxWindowHits_ > totalCount_) {
        hitFirst = totalCount_ > maxWindowHits_ ? totalCount_ - maxWindowHits_ : 0;
    }
    LoadHits(hitFirst, maxWindowHits_, centerHit);
}

void FilterResultView::LoadEndWindow() {
    if (!source_) {
        return;
    }
    // Erst den aktuellen Gesamtstand holen - die Liste kann seit dem letzten
    // Laden beliebig gewachsen sein.
    const std::size_t total = source_->CopyWindow(0, 0).totalCount;
    const std::size_t hitFirst = total > maxWindowHits_ ? total - maxWindowHits_ : 0;
    LoadHits(hitFirst, maxWindowHits_, total > 0 ? total - 1 : 0);
}

// ---------------------------------------------------------------------------
// Aenderungen der Liste
// ---------------------------------------------------------------------------

void FilterResultView::ReloadTexts() {
    if (!source_) {
        return;
    }
    const ListPos previous = CurrentListPos();
    const std::size_t previousRow = previous.first;
    // Ohne die bisher geladenen Treffer findet LoadHits() nichts zum
    // Wiederverwenden und liest alles neu (mit der dann gueltigen Kodierung).
    windowHits_.clear();
    if (following_) {
        LoadEndWindow();
        ApplyTop(MaxTopPos(), previous);
        return;
    }
    LoadAroundRow(previousRow);
    const std::size_t windowFirstRow = WindowFirstRow();
    ApplyTop({static_cast<int>(previousRow > windowFirstRow ? previousRow - windowFirstRow : 0), previous.second},
             previous);
}

void FilterResultView::OnResultsChanged(bool listReset) {
    if (!source_) {
        return;
    }
    if (followPolicy_ == FollowPolicy::Always) {
        following_ = true;  // neue Treffer holen die Ansicht ans Ende.
    }
    if (listReset) {
        ResetCellCache();
        following_ = followPolicy_ != FollowPolicy::Never;
        // Neue Liste - die markierten Treffer gehoeren zur alten ([12]
        // Phase 7, Rueckfrage 11).
        ClearSelection();
    }
    if (following_) {
        LoadEndWindow();
        const ListPos previous = CurrentListPos();
        ApplyTop(MaxTopPos(), previous);
        return;
    }

    // Manuelle Navigation: sichtbare Position ueber den Datei-Offset halten.
    if (windowHits_.empty()) {
        if (followPolicy_ == FollowPolicy::Never) {
            // Ohne Folgen: die Ergebnisse von Anfang an zeigen.
            LoadHits(0, maxWindowHits_, 0);
            ApplyTop({}, CurrentListPos());
            return;
        }
        LoadEndWindow();
        ApplyTop(TopPos(), CurrentListPos());
        return;
    }
    // Hat sich am geladenen Ausschnitt nur seine Position in der Liste
    // verschoben (CF hat davor eingefuegt), genuegt es, den Index
    // nachzufuehren - kein Neuladen, kein Lesen.
    const std::size_t newFirst = source_->LowerBound(windowHits_.front().fileOffset);
    const Source::Window window = source_->CopyWindow(newFirst, windowHits_.size());
    bool unchanged = window.first == newFirst && window.hits.size() == windowHits_.size();
    // Ein noch nicht volles Fenster muss neu hinzugekommene Treffer hinter
    // sich aufnehmen - sonst erschienen sie ohne Folgen nicht.
    if (windowHits_.size() < maxWindowHits_ && newFirst + windowHits_.size() < window.totalCount) {
        unchanged = false;
    }
    for (std::size_t i = 0; unchanged && i < window.hits.size(); ++i) {
        unchanged = window.hits[i].fileOffset == windowHits_[i].fileOffset &&
                    window.hits[i].filterIndex == windowHits_[i].filterIndex;
    }
    const bool topMarker = newFirst == 0 && window.evictedAtStart;
    const bool bottomMarker = newFirst + windowHits_.size() == window.totalCount && window.missingAtEnd;
    if (unchanged && topMarker == hasTopMarker_ && bottomMarker == hasBottomMarker_) {
        // Die Eintraege selbst koennen sich geaendert haben: wird die Basis
        // der T-Zeilennummern bekannt, liefert die Liste sie jetzt absolut
        // ([16] "Zeilennummer").
        bool numbersChanged = false;
        for (std::size_t i = 0; i < window.hits.size(); ++i) {
            if (window.hits[i].lineNumber != windowHits_[i].lineNumber ||
                window.hits[i].lineRelative != windowHits_[i].lineRelative) {
                numbersChanged = true;
                break;
            }
        }
        if (numbersChanged) {
            windowHits_ = window.hits;
            ResetCellCache();
            InvalidateRect(hwnd_, nullptr, FALSE);
            GrowAutoWidths(/*relayout=*/true);
        }
        windowHitFirst_ = newFirst;
        totalCount_ = window.totalCount;
        evictedAtStart_ = window.evictedAtStart;
        missingAtEnd_ = window.missingAtEnd;
        UpdateVerticalScrollBar();
        return;
    }

    // Sonst um die bisher oberste sichtbare Zeile herum neu laden.
    const std::int64_t anchorOffset =
        lines_.empty() ? kTopMarkerOffset : OffsetAtClampedIndex(lines_, topLineIndex_);
    const ListPos previous = CurrentListPos();
    std::size_t anchorRow = 0;
    if (anchorOffset != kTopMarkerOffset) {
        // Liste-Position des Ankers (bzw. des naechsten noch vorhandenen
        // Eintrags) - die Zeilennummer dafuer kennt erst der neue Stand.
        const std::size_t anchorHit = anchorOffset == kBottomMarkerOffset ? window.totalCount
                                                                          : source_->LowerBound(anchorOffset);
        anchorRow = (window.evictedAtStart ? 1 : 0) + anchorHit;
    }
    totalCount_ = window.totalCount;
    evictedAtStart_ = window.evictedAtStart;
    missingAtEnd_ = window.missingAtEnd;
    LoadAroundRow(anchorRow);
    const std::size_t windowFirstRow = WindowFirstRow();
    ApplyTop({static_cast<int>(anchorRow > windowFirstRow ? anchorRow - windowFirstRow : 0), topRow_}, previous);
}

// ---------------------------------------------------------------------------
// Navigation
// ---------------------------------------------------------------------------

void FilterResultView::ApplyTop(ScrollPos newTop, ListPos previous) {
    SetTopPos(ClampTopPos(newTop));
    // Standard-Policy wie in der Hauptansicht (#13): weg vom Ende nach oben
    // verlaesst das Folgen, das Erreichen des Endes nimmt es wieder auf.
    if (CurrentListPos() < previous) {
        following_ = false;
    }
    if (followPolicy_ != FollowPolicy::Never && TopPos() >= MaxTopPos() && WindowReachesEnd()) {
        following_ = true;
    }
    UpdateVerticalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void FilterResultView::ScrollVerticalTo(ScrollPos target) {
    const ListPos previous = CurrentListPos();
    int newTopIndex = target.line;
    if (!source_ || lines_.empty()) {
        SetTopPos({});
        UpdateVerticalScrollBar();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    // Ziel als globale Zeile (newTopIndex darf ausserhalb des Fensters liegen,
    // z.B. vom Rollbalken-Schieber).
    const std::int64_t totalRows = static_cast<std::int64_t>(TotalRows());
    const std::int64_t targetRow = std::clamp<std::int64_t>(
        static_cast<std::int64_t>(WindowFirstRow()) + newTopIndex, 0, std::max<std::int64_t>(totalRows - 1, 0));

    const std::int64_t margin = static_cast<std::int64_t>(reloadMarginRows_);
    const std::int64_t windowSize = static_cast<std::int64_t>(lines_.size());
    const bool nearTop = newTopIndex < margin && WindowFirstRow() > 0;
    const bool nearBottom = newTopIndex + VisibleLineCount() + margin > windowSize && !WindowReachesEnd();
    if (nearTop || nearBottom || newTopIndex < 0 || newTopIndex >= windowSize) {
        LoadAroundRow(static_cast<std::size_t>(targetRow));
        newTopIndex = static_cast<int>(targetRow - static_cast<std::int64_t>(WindowFirstRow()));
    }
    ApplyTop({newTopIndex, target.row}, previous);
}

void FilterResultView::ShowHitCentered(std::size_t hitIndex) {
    if (!source_) {
        return;
    }
    const std::size_t row = TopRows() + hitIndex;
    bool reloaded = false;
    if (row < WindowFirstRow() || row >= WindowFirstRow() + lines_.size()) {
        LoadAroundRow(row);
        reloaded = true;
    }
    if (row < WindowFirstRow() || row >= WindowFirstRow() + lines_.size()) {
        return;  // Liste inzwischen kuerzer.
    }
    const int index = static_cast<int>(row - WindowFirstRow());
    if (!reloaded && IsLineVisible(index)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    ApplyTop(CenteredTopPos(index), CurrentListPos());
}

void FilterResultView::ShowHitAtTop(std::size_t hitIndex) {
    if (!source_) {
        return;
    }
    const std::size_t row = TopRows() + hitIndex;
    bool reloaded = false;
    if (row < WindowFirstRow() || row >= WindowFirstRow() + lines_.size()) {
        LoadAroundRow(row);
        reloaded = true;
    }
    if (row < WindowFirstRow() || row >= WindowFirstRow() + lines_.size()) {
        return;  // Liste inzwischen kuerzer.
    }
    const int index = static_cast<int>(row - WindowFirstRow());
    if (!reloaded && IsLineVisible(index)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    ApplyTop(ContextTopPos(index, 0), CurrentListPos());
}

void FilterResultView::JumpToStart() {
    const ListPos previous = CurrentListPos();
    LoadHits(0, maxWindowHits_, 0);
    ApplyTop({}, previous);
}

void FilterResultView::JumpToEnd() {
    following_ = followPolicy_ != FollowPolicy::Never;
    LoadEndWindow();
    ApplyTop(MaxTopPos(), CurrentListPos());
}

void FilterResultView::OnVerticalThumb(int trackPos) {
    const std::size_t row = static_cast<std::size_t>(std::max(trackPos, 0)) * scrollScale_;
    ScrollVerticalTo({static_cast<int>(static_cast<std::int64_t>(row) - static_cast<std::int64_t>(WindowFirstRow())), 0});
}

void FilterResultView::ForEachLineBuffer(const std::function<void(std::vector<DisplayLine>&)>& visit) {
    visit(lines_);
}

void FilterResultView::OnLayoutChanged() {
    if (following_) {
        ApplyTop(MaxTopPos(), CurrentListPos());
    } else {
        ScrollVerticalTo(TopPos());
    }
}

void FilterResultView::UpdateVerticalScrollBar() {
    if (!hwnd_) {
        return;
    }
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    const std::size_t total = TotalRows();
    if (total == 0) {
        si.nMin = 0;
        si.nMax = 0;
        si.nPage = 1;
        si.nPos = 0;
        SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
        return;
    }
    scrollScale_ = (total + kMaxScrollRange - 1) / kMaxScrollRange;
    if (scrollScale_ == 0) {
        scrollScale_ = 1;
    }
    si.nMin = 0;
    si.nMax = static_cast<int>((total - 1) / scrollScale_);
    si.nPage = static_cast<UINT>(std::max<std::size_t>(1, static_cast<std::size_t>(VisibleLineCount()) / scrollScale_));
    si.nPos = static_cast<int>(CurrentTopRow() / scrollScale_);
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void FilterResultView::SetWindowConfig(std::size_t maxHits, std::size_t textBudgetBytes, std::size_t reloadMarginRows) {
    maxWindowHits_ = std::max<std::size_t>(1, maxHits);
    windowTextBudgetBytes_ = std::max<std::size_t>(1, textBudgetBytes);
    reloadMarginRows_ = reloadMarginRows;
}

}  // namespace avtail
