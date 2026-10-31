#include "LineSelection.h"

#include <algorithm>

namespace avtail {

void LineSelection::Clear() {
    fixed_.clear();
    anchor_.reset();
    current_.reset();
    anchorDeselected_ = false;
}

void LineSelection::Select(Range line) {
    fixed_.clear();
    anchor_ = line;
    current_ = line;
    anchorDeselected_ = false;
}

void LineSelection::Add(Range line) {
    CommitRunning();
    anchor_ = line;
    current_ = line;
}

void LineSelection::Remove(Range line) {
    CommitRunning();
    std::vector<Range> rest;
    rest.reserve(fixed_.size() + 1);
    for (const Range& range : fixed_) {
        if (range.end <= line.start || range.start >= line.end) {
            rest.push_back(range);
            continue;
        }
        if (range.start < line.start) {
            rest.push_back(Range{range.start, line.start});
        }
        if (range.end > line.end) {
            rest.push_back(Range{line.end, range.end});
        }
    }
    fixed_ = std::move(rest);
    // Kein laufender Bereich mehr; ein folgender Shift-Klick beginnt bei
    // dieser Zeile (wie im Explorer).
    anchor_ = line;
    current_ = line;
    anchorDeselected_ = true;
}

void LineSelection::ExtendTo(Range line, bool keepOthers) {
    if (!anchor_) {
        Select(line);
        return;
    }
    if (!keepOthers) {
        fixed_.clear();
    }
    anchorDeselected_ = false;
    current_ = line;
}

void LineSelection::SelectSpan(Range from, Range to, bool keepOthers) {
    if (keepOthers) {
        CommitRunning();
    } else {
        fixed_.clear();
    }
    anchorDeselected_ = false;
    anchor_ = from;
    current_ = to;
}

bool LineSelection::Contains(std::int64_t lineStart) const {
    if (anchor_ && !anchorDeselected_) {
        const Range running = Span(*anchor_, *current_);
        if (lineStart >= running.start && lineStart < running.end) {
            return true;
        }
    }
    // fixed_ ist sortiert und ueberschneidungsfrei: der letzte Bereich, der
    // nicht hinter lineStart beginnt.
    auto it = std::upper_bound(fixed_.begin(), fixed_.end(), lineStart,
                               [](std::int64_t value, const Range& range) { return value < range.start; });
    if (it == fixed_.begin()) {
        return false;
    }
    --it;
    return lineStart < it->end;
}

std::vector<LineSelection::Range> LineSelection::Ranges() const {
    std::vector<Range> ranges = fixed_;
    if (anchor_ && !anchorDeselected_) {
        ranges.push_back(Span(*anchor_, *current_));
        Merge(ranges);
    }
    return ranges;
}

void LineSelection::CommitRunning() {
    if (anchor_ && !anchorDeselected_) {
        fixed_.push_back(Span(*anchor_, *current_));
        Merge(fixed_);
    }
    anchor_.reset();
    current_.reset();
    anchorDeselected_ = false;
}

LineSelection::Range LineSelection::Span(Range a, Range b) {
    return Range{std::min(a.start, b.start), std::max(a.end, b.end)};
}

void LineSelection::Merge(std::vector<Range>& ranges) {
    std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) { return a.start < b.start; });
    std::vector<Range> merged;
    merged.reserve(ranges.size());
    for (const Range& range : ranges) {
        // Ueberschneiden oder aneinandergrenzen ([12]: "immer verschmelzen").
        if (!merged.empty() && range.start <= merged.back().end) {
            merged.back().end = std::max(merged.back().end, range.end);
        } else {
            merged.push_back(range);
        }
    }
    ranges = std::move(merged);
}

}  // namespace avtail
