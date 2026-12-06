#include "FindText.h"

#include <windows.h>

#include <algorithm>

#include "FilterProgram.h"

namespace avtail {

namespace {

SearchPattern PreparePattern(const FilterEntry& entry) {
    // [20]: Makros wie bei einer Filterung einmal beim Start expandieren.
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    return ExpandFilterMacros(entry.ToExpression().pattern, now, nullptr);
}

std::uint64_t KnownLineNumber(const FilterResultEntry& entry) {
    return entry.lineRelative || entry.lineOverflow ? 0 : entry.lineNumber;
}

}  // namespace

bool IsSingleExpression(const FilterGroup& group) {
    return group.entries.size() == 1 && !group.IsScoped() && !group.entries.front().text.empty();
}

std::vector<FilterGroup> SingleExpressionGroups(const std::vector<FilterGroup>& groups) {
    std::vector<FilterGroup> result;
    for (const FilterGroup& group : groups) {
        if (IsSingleExpression(group)) {
            result.push_back(group);
        }
    }
    return result;
}

FindMatcher::FindMatcher(const FilterEntry& entry, const WordBoundaryConfig& boundaries)
    : matcher_(PreparePattern(entry), L"Find"), boundaries_(boundaries), invert_(entry.invert) {}

bool FindMatcher::Matches(const wchar_t* text, std::size_t length) const {
    return matcher_.HasMatch(text, length, boundaries_) != invert_;
}

std::vector<MatchSpan> FindMatcher::Spans(const std::wstring& text) const {
    if (invert_) {
        return {};
    }
    return matcher_.FindMatches(text, false, boundaries_);
}

FindResult FindInFile(const FileFindParams& params, const FindMatcher& matcher, FindProgress& progress) {
    FileLineScanner scanner(params.path, params.config, params.blockBytes, params.maxLineBytes);
    const std::int64_t contentStart = static_cast<std::int64_t>(params.config.contentStartOffset);
    // Zeilennummer der Ausgangszeile; ab dem Dateianfang ist "Zeile 0" der
    // gedachte Ausgangspunkt vor der ersten Zeile.
    const std::uint64_t base = params.from ? params.fromLineNumber : 0;
    const bool numbered = !params.from || params.fromLineNumber != 0;
    FindResult result;
    std::wstring text;
    std::int64_t scanned = 0;

    if (params.direction == FindDirection::Forward) {
        const std::int64_t start = params.from ? *params.from : contentStart;
        const FileLineScanner::Status status = scanner.ForEachLine(
            start,
            [&](TextLine& line) {
                if (progress.cancel.load()) {
                    return false;
                }
                if (params.from && line.fileOffset <= *params.from) {
                    return true;  // die Ausgangszeile selbst.
                }
                ++scanned;
                const std::uint64_t lineNumber = numbered ? base + static_cast<std::uint64_t>(scanned) : 0;
                progress.scanned = scanned;
                progress.lineNumber = lineNumber;
                DecodeBytesToWide(line.bytes.data(), line.bytes.size(), params.config, text);
                if (matcher.Matches(text)) {
                    result.status = FindResult::Status::Found;
                    result.fileOffset = line.fileOffset;
                    result.lineNumber = lineNumber;
                    return false;
                }
                return true;
            },
            &progress.cancel);
        if (progress.cancel.load()) {
            result.status = FindResult::Status::Cancelled;
        } else if (status == FileLineScanner::Status::Failed) {
            result.status = FindResult::Status::Failed;
        }
        return result;
    }

    // Rueckwaerts in Abschnitten: Anfang des Abschnitts per SeekLines(),
    // dann vorwaerts bis zur bisherigen Grenze lesen und den letzten Treffer
    // darin nehmen.
    const bool numberedBackward = params.from && params.fromLineNumber != 0;
    std::int64_t end = params.from ? *params.from : params.endOffset;
    std::vector<std::int64_t> offsets;
    while (true) {
        if (progress.cancel.load()) {
            result.status = FindResult::Status::Cancelled;
            return result;
        }
        if (end <= contentStart) {
            return result;  // NotFound.
        }
        std::int64_t chunkStart = end;
        const FileLineScanner::Status seek = scanner.SeekLines(end, -std::max<std::int64_t>(params.backwardChunkLines, 1), chunkStart, &progress.cancel);
        if (seek == FileLineScanner::Status::Cancelled || progress.cancel.load()) {
            result.status = FindResult::Status::Cancelled;
            return result;
        }
        if (seek == FileLineScanner::Status::Failed) {
            result.status = FindResult::Status::Failed;
            return result;
        }
        if (chunkStart >= end) {
            return result;  // keine Zeile mehr davor.
        }
        offsets.clear();
        std::optional<std::size_t> lastMatch;
        const FileLineScanner::Status read = scanner.ForEachLine(
            chunkStart,
            [&](TextLine& line) {
                if (progress.cancel.load() || line.fileOffset >= end) {
                    return false;
                }
                offsets.push_back(line.fileOffset);
                DecodeBytesToWide(line.bytes.data(), line.bytes.size(), params.config, text);
                if (matcher.Matches(text)) {
                    lastMatch = offsets.size() - 1;
                }
                return true;
            },
            &progress.cancel);
        if (progress.cancel.load()) {
            result.status = FindResult::Status::Cancelled;
            return result;
        }
        if (read == FileLineScanner::Status::Failed) {
            result.status = FindResult::Status::Failed;
            return result;
        }
        const std::int64_t count = static_cast<std::int64_t>(offsets.size());
        if (lastMatch) {
            // Abstand des Treffers zur Grenze: 1 = die Zeile direkt davor.
            const std::int64_t distance = count - static_cast<std::int64_t>(*lastMatch);
            scanned += distance;
            result.status = FindResult::Status::Found;
            result.fileOffset = offsets[*lastMatch];
            if (numberedBackward && base > static_cast<std::uint64_t>(scanned)) {
                result.lineNumber = base - static_cast<std::uint64_t>(scanned);
            }
            progress.scanned = scanned;
            progress.lineNumber = result.lineNumber;
            return result;
        }
        if (count == 0) {
            return result;
        }
        scanned += count;
        progress.scanned = scanned;
        progress.lineNumber =
            numberedBackward && base > static_cast<std::uint64_t>(scanned) ? base - static_cast<std::uint64_t>(scanned) : 0;
        end = offsets.front();
    }
}

FindResult FindInHitList(const HitListAccess& access, FindDirection direction, std::optional<std::int64_t> from,
                         const FindMatcher& matcher, FindProgress& progress) {
    FindResult result;
    std::int64_t scanned = 0;
    std::optional<std::int64_t> anchor = from;  // exklusiv.
    std::size_t total = 0;

    auto check = [&](const FilterResultEntry& entry, const std::wstring& text) {
        ++scanned;
        progress.scanned = scanned;
        progress.lineNumber = KnownLineNumber(entry);
        if (entry.IsMarker() || !matcher.Matches(text)) {
            return false;
        }
        result.status = FindResult::Status::Found;
        result.fileOffset = entry.fileOffset;
        result.lineNumber = KnownLineNumber(entry);
        return true;
    };

    if (direction == FindDirection::Forward) {
        std::size_t index = anchor ? access.lowerBound(*anchor) : 0;
        while (true) {
            if (progress.cancel.load()) {
                result.status = FindResult::Status::Cancelled;
                return result;
            }
            const std::vector<FilterResultEntry> entries = access.copy(index, kHitListChunk, total);
            if (entries.empty()) {
                return result;  // NotFound.
            }
            const std::vector<std::wstring> texts = access.loadTexts(entries);
            bool advanced = false;
            for (std::size_t i = 0; i < entries.size(); ++i) {
                if (anchor && entries[i].fileOffset <= *anchor) {
                    continue;
                }
                advanced = true;
                if (check(entries[i], i < texts.size() ? texts[i] : std::wstring())) {
                    return result;
                }
                if (progress.cancel.load()) {
                    result.status = FindResult::Status::Cancelled;
                    return result;
                }
            }
            if (advanced) {
                anchor = entries.back().fileOffset;
                index = access.lowerBound(*anchor);
            } else {
                index += entries.size();  // nur Eintraege am Anker (Schutz vor einer Endlosschleife).
            }
        }
    }

    access.copy(0, 0, total);
    std::size_t endIndex = anchor ? access.lowerBound(*anchor) : total;
    while (true) {
        if (progress.cancel.load()) {
            result.status = FindResult::Status::Cancelled;
            return result;
        }
        if (endIndex == 0) {
            return result;  // NotFound.
        }
        const std::size_t first = endIndex > kHitListChunk ? endIndex - kHitListChunk : 0;
        const std::vector<FilterResultEntry> entries = access.copy(first, endIndex - first, total);
        if (entries.empty()) {
            return result;
        }
        const std::vector<std::wstring> texts = access.loadTexts(entries);
        for (std::size_t i = entries.size(); i-- > 0;) {
            if (anchor && entries[i].fileOffset >= *anchor) {
                continue;
            }
            if (check(entries[i], i < texts.size() ? texts[i] : std::wstring())) {
                return result;
            }
            if (progress.cancel.load()) {
                result.status = FindResult::Status::Cancelled;
                return result;
            }
        }
        anchor = entries.front().fileOffset;
        endIndex = std::min(first, access.lowerBound(*anchor));
    }
}

void FindHitCache::SetCapacity(std::size_t capacity) {
    capacity_ = capacity;
    while (hits_.size() > capacity_) {
        hits_.pop_front();
    }
}

std::optional<FindHit> FindHitCache::Next(std::int64_t from, FindDirection direction) const {
    if (hits_.size() < 2) {
        return std::nullopt;
    }
    if (direction == FindDirection::Forward) {
        if (from < hits_.front().fileOffset || from >= hits_.back().fileOffset) {
            return std::nullopt;
        }
        const auto it = std::upper_bound(hits_.begin(), hits_.end(), from,
                                         [](std::int64_t value, const FindHit& hit) { return value < hit.fileOffset; });
        return it == hits_.end() ? std::nullopt : std::optional<FindHit>(*it);
    }
    if (from <= hits_.front().fileOffset || from > hits_.back().fileOffset) {
        return std::nullopt;
    }
    const auto it = std::lower_bound(hits_.begin(), hits_.end(), from,
                                     [](const FindHit& hit, std::int64_t value) { return hit.fileOffset < value; });
    return it == hits_.begin() ? std::nullopt : std::optional<FindHit>(*std::prev(it));
}

std::optional<FindHit> FindHitCache::At(std::int64_t fileOffset) const {
    const auto it = std::lower_bound(hits_.begin(), hits_.end(), fileOffset,
                                     [](const FindHit& hit, std::int64_t value) { return hit.fileOffset < value; });
    if (it == hits_.end() || it->fileOffset != fileOffset) {
        return std::nullopt;
    }
    return *it;
}

void FindHitCache::Record(std::optional<std::int64_t> from, FindDirection direction, const FindHit& hit) {
    if (capacity_ == 0) {
        hits_.clear();
        return;
    }
    // Schon bekannt: hoechstens die Zeilennummer ergaenzen.
    const auto it = std::lower_bound(hits_.begin(), hits_.end(), hit.fileOffset,
                                     [](const FindHit& h, std::int64_t value) { return h.fileOffset < value; });
    if (it != hits_.end() && it->fileOffset == hit.fileOffset) {
        if (it->lineNumber == 0) {
            it->lineNumber = hit.lineNumber;
        }
        return;
    }
    if (direction == FindDirection::Forward && from && !hits_.empty() && *from == hits_.back().fileOffset &&
        hit.fileOffset > *from) {
        hits_.push_back(hit);
        Trim(/*dropFront=*/true);
        return;
    }
    if (direction == FindDirection::Backward && from && !hits_.empty() && *from == hits_.front().fileOffset &&
        hit.fileOffset < *from) {
        hits_.push_front(hit);
        Trim(/*dropFront=*/false);
        return;
    }
    // Schliesst nicht an: eine neue Folge.
    hits_.clear();
    hits_.push_back(hit);
}

void FindHitCache::Trim(bool dropFront) {
    while (hits_.size() > capacity_) {
        if (dropFront) {
            hits_.pop_front();
        } else {
            hits_.pop_back();
        }
    }
}

std::wstring GroupDigits(std::uint64_t value) {
    std::wstring digits = std::to_wstring(value);
    for (std::size_t pos = digits.size(); pos > 3;) {
        pos -= 3;
        digits.insert(pos, 1, L',');
    }
    return digits;
}

std::wstring FormatFindPosition(std::uint64_t lineNumber, std::int64_t scanned, FindDirection direction,
                                bool& absolute) {
    absolute = lineNumber != 0;
    if (absolute) {
        return GroupDigits(lineNumber);
    }
    return std::wstring(direction == FindDirection::Forward ? L"+" : L"-") +
           GroupDigits(static_cast<std::uint64_t>(std::max<std::int64_t>(scanned, 0)));
}

}  // namespace avtail
