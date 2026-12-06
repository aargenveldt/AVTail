#include "FilterInputModel.h"

#include <windows.h>

#include <algorithm>

namespace avtail {

namespace {

std::wstring Fold(const std::wstring& text) {
    std::wstring folded = text;
    if (!folded.empty()) {
        CharUpperBuffW(folded.data(), static_cast<DWORD>(folded.size()));
    }
    return folded;
}

bool StartsWithCaseless(const std::wstring& text, const std::wstring& prefix) {
    return text.size() >= prefix.size() && Fold(text.substr(0, prefix.size())) == Fold(prefix);
}

}  // namespace

bool FilterEntry::SameAs(const FilterEntry& other) const {
    // "Ganzes Wort" wirkt nur bei Textsuche - bei Regex zaehlt es nicht.
    const bool wholeWordEffective = mode == SearchMode::PlainText && wholeWord;
    const bool otherWholeWordEffective = other.mode == SearchMode::PlainText && other.wholeWord;
    return text == other.text && mode == other.mode && caseInsensitive == other.caseInsensitive &&
           wholeWordEffective == otherWholeWordEffective && invert == other.invert;
}

FilterExpression FilterEntry::ToExpression() const {
    return FilterExpression{SearchPattern{mode, text, caseInsensitive, mode == SearchMode::PlainText && wholeWord},
                            invert};
}

bool FilterGroup::SameContent(const FilterGroup& other) const {
    if (entries.size() != other.entries.size() || kind != other.kind) {
        return false;
    }
    if (IsScoped() && (hasTerminator != other.hasTerminator || maxLines != other.maxLines ||
                       singleOpen != other.singleOpen)) {
        return false;
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (!entries[i].SameAs(other.entries[i])) {
            return false;
        }
    }
    return true;
}

std::wstring FilterGroup::ListText() const {
    if (entries.empty()) {
        return {};
    }
    return IsMulti() ? L"[" + std::to_wstring(entries.size()) + L"] " + entries.front().text : entries.front().text;
}

std::wstring FilterGroup::AddressText() const {
    if (!name.empty()) {
        return name;
    }
    return entries.empty() ? std::wstring() : entries.front().text;
}

void FilterGroup::CopySettingsFrom(const FilterGroup& other) {
    kind = other.kind;
    hasTerminator = other.hasTerminator;
    maxLines = other.maxLines;
    singleOpen = other.singleOpen;
}

FilterProgram FilterGroup::ToProgram(std::uint32_t defaultMaxLines, std::uint32_t maxOpenGroups) const {
    FilterProgram program;
    program.kind = kind;
    program.expressions = ToExpressions();
    if (IsScoped()) {
        program.hasTerminator = hasTerminator && entries.size() >= 2;
        program.maxLines = maxLines > 0 ? maxLines : defaultMaxLines;
        program.singleOpen = singleOpen;
    }
    program.maxOpenGroups = maxOpenGroups;
    return program;
}

std::vector<FilterExpression> FilterGroup::ToExpressions() const {
    std::vector<FilterExpression> expressions;
    expressions.reserve(entries.size());
    for (const FilterEntry& entry : entries) {
        expressions.push_back(entry.ToExpression());
    }
    return expressions;
}

void FilterHistory::Use(const FilterGroup& group) {
    if (group.entries.empty()) {
        return;
    }
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const FilterGroup& existing) { return existing.SameContent(group); }),
                   entries_.end());
    entries_.insert(entries_.begin(), group);
    entries_.front().refSet.clear();  // der Verlauf haelt den Inhalt selbst.
    if (entries_.size() > capacity_) {
        entries_.resize(capacity_);
    }
}

void FilterHistory::SetCapacity(std::size_t capacity) {
    capacity_ = capacity;
    if (entries_.size() > capacity_) {
        entries_.resize(capacity_);
    }
}

void FilterHistory::SetEntries(std::vector<FilterGroup> entries) {
    entries_ = std::move(entries);
    if (entries_.size() > capacity_) {
        entries_.resize(capacity_);
    }
}

bool AddFavorite(std::vector<FilterGroup>& favorites, const FilterGroup& group) {
    if (group.entries.empty()) {
        return false;
    }
    for (const FilterGroup& existing : favorites) {
        if (existing.SameContent(group)) {
            return false;
        }
    }
    favorites.push_back(group);
    return true;
}

std::optional<Completion> AutoComplete(const std::wstring& typed, const std::vector<FilterGroup>& favorites,
                                       const std::vector<FilterGroup>& history) {
    if (typed.empty()) {
        return std::nullopt;
    }
    auto search = [&](const std::vector<FilterGroup>& groups, bool favorite) -> std::optional<Completion> {
        for (const FilterGroup& group : groups) {
            // Bezeichner zuerst ([12]: "Bei benannten Eintraegen geht auch
            // der Bezeichner ein"), dann der (erste) Ausdruck.
            for (const std::wstring& candidate :
                 {group.name, group.entries.empty() ? std::wstring() : group.entries.front().text}) {
                if (candidate.size() > typed.size() && StartsWithCaseless(candidate, typed)) {
                    return Completion{candidate, group, favorite};
                }
            }
        }
        return std::nullopt;
    };
    if (std::optional<Completion> fromFavorites = search(favorites, true)) {
        return fromFavorites;
    }
    return search(history, false);
}

std::vector<std::pair<std::size_t, std::size_t>> FindAllCaseless(const std::wstring& haystack,
                                                                 const std::wstring& needle) {
    std::vector<std::pair<std::size_t, std::size_t>> spans;
    if (needle.empty()) {
        return spans;
    }
    const std::wstring foldedHaystack = Fold(haystack);
    const std::wstring foldedNeedle = Fold(needle);
    for (std::size_t pos = foldedHaystack.find(foldedNeedle); pos != std::wstring::npos;
         pos = foldedHaystack.find(foldedNeedle, pos + foldedNeedle.size())) {
        spans.emplace_back(pos, foldedNeedle.size());
    }
    return spans;
}

std::vector<FilterListRow> BuildFilterListRows(const std::vector<FilterGroup>& favorites,
                                               const std::vector<FilterGroup>& history, bool favoritesCollapsed,
                                               const std::wstring& filter) {
    std::vector<FilterListRow> rows;
    auto add = [&](FilterListRow::Kind kind, const std::vector<FilterGroup>& groups) {
        for (std::size_t i = 0; i < groups.size(); ++i) {
            FilterListRow row;
            row.kind = kind;
            row.index = i;
            if (!filter.empty()) {
                row.nameSpans = FindAllCaseless(groups[i].name, filter);
                row.textSpans = FindAllCaseless(groups[i].ListText(), filter);
                if (row.nameSpans.empty() && row.textSpans.empty()) {
                    continue;
                }
            }
            rows.push_back(std::move(row));
        }
    };
    if (!favorites.empty()) {
        rows.push_back(FilterListRow{FilterListRow::Kind::FavoritesHeader});
        if (!favoritesCollapsed) {
            add(FilterListRow::Kind::Favorite, favorites);
            rows.push_back(FilterListRow{FilterListRow::Kind::Separator});
        }
    }
    add(FilterListRow::Kind::Recent, history);
    return rows;
}

std::wstring FilterStatusText(const FilterStatusLine& line) {
    const FilterStatus& status = line.status;
    auto active = [](FilterPhaseState state) {
        return state == FilterPhaseState::Running || state == FilterPhaseState::Paused;
    };
    const bool currentFileActive = active(status.currentFile);
    const bool tailActive = active(status.tail);
    // [12]: "die wahre Gesamtanzahl - nicht nur die Anzahl der Filtertreffer
    // im internen Puffer".
    const std::uint64_t total = status.hitCount + status.evictedHitCount;
    const bool anything = currentFileActive || tailActive || total > 0 || line.stopped ||
                          status.currentFile == FilterPhaseState::Finished;
    if (line.rolledOver && total == 0) {
        return L"File rolled over or is deleted - filter results are discarded";
    }
    if (!anything) {
        return {};
    }
    std::wstring text;
    if (currentFileActive) {
        text = L"[" + std::to_wstring(static_cast<int>(status.currentFilePercent)) + L"%] ";
    }
    text += L"Found " + std::to_wstring(total) + L" matching line" + (total == 1 ? L"" : L"s");
    if (tailActive) {
        text += L" so far...";
    } else if (currentFileActive) {
        text += L"...";
    }
    if (status.evictedAtStart || status.evictedHitCount > 0) {
        text += L" (Search results were evicted)";
    }
    if (line.paused) {
        text += L" (paused)";
    } else if (line.stopped) {
        text += L" (stopped)";
    }
    if (line.rolledOver) {
        text += L" (rolled over or deleted)";
    }
    return text;
}

bool EditState::operator==(const EditState& other) const {
    return text == other.text && selectionStart == other.selectionStart && selectionEnd == other.selectionEnd &&
           options.mode == other.options.mode && options.caseInsensitive == other.options.caseInsensitive &&
           options.wholeWord == other.options.wholeWord && options.invert == other.options.invert;
}

void EditUndoStack::Begin(const EditState& initial) {
    initial_ = initial;
    steps_.clear();
}

void EditUndoStack::Push(const EditState& before) {
    if (!steps_.empty() && steps_.back() == before) {
        return;
    }
    steps_.push_back(before);
    if (steps_.size() > kMaxSteps) {
        steps_.erase(steps_.begin());
    }
}

std::optional<EditState> EditUndoStack::Undo() {
    if (steps_.empty()) {
        return std::nullopt;
    }
    EditState state = std::move(steps_.back());
    steps_.pop_back();
    return state;
}

}  // namespace avtail
