#include "FilterGroupColumns.h"

#include <algorithm>
#include <map>

#include "FilterResultStore.h"

namespace avtail {

FilterGroupLayout BuildFilterGroupLayout(const std::vector<CompiledMatcher>& matchers,
                                         const std::vector<bool>& invert, FilterGroupScope scope,
                                         std::size_t maxColumns) {
    std::vector<FilterGroupColumn> all;
    std::map<std::wstring, std::size_t> byKey;
    std::size_t count = std::min<std::size_t>(matchers.size(), kMaxFilterExpressions);
    if (scope == FilterGroupScope::MainExpression) {
        count = std::min<std::size_t>(count, 1);
    }
    for (std::size_t e = 0; e < count; ++e) {
        if (e < invert.size() && invert[e]) {
            continue;
        }
        for (const CompiledMatcher::CaptureGroup& group : matchers[e].CaptureGroups()) {
            const bool named = !group.name.empty();
            const std::wstring key =
                named ? group.name : std::to_wstring(e + 1) + L"." + std::to_wstring(group.number);
            auto it = byKey.find(key);
            if (it == byKey.end()) {
                it = byKey.emplace(key, all.size()).first;
                FilterGroupColumn column;
                column.key = key;
                column.named = named;
                all.push_back(std::move(column));
            }
            all[it->second].sources.push_back(FilterGroupSource{static_cast<int>(e), group.number});
        }
    }
    FilterGroupLayout layout;
    if (all.size() > maxColumns) {
        layout.omittedColumns = all.size() - maxColumns;
        all.resize(maxColumns);
    }
    layout.columns = std::move(all);
    return layout;
}

FilterGroupExtractor::FilterGroupExtractor(const std::vector<FilterExpression>& filters, FilterGroupScope scope,
                                           std::size_t maxColumns) {
    const std::size_t count = std::min<std::size_t>(filters.size(), kMaxFilterExpressions);
    matchers_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        // Gueltigkeit wurde schon beim Filterstart protokolliert - hier nur
        // die Gruppen; ungueltige Regex liefern keine.
        matchers_.emplace_back(filters[i].pattern, L"Filter group columns");
        invert_.push_back(filters[i].invert);
    }
    layout_ = BuildFilterGroupLayout(matchers_, invert_, scope, maxColumns);
    perExpression_.resize(count);
    for (std::size_t c = 0; c < layout_.columns.size(); ++c) {
        for (const FilterGroupSource& source : layout_.columns[c].sources) {
            auto& mappings = perExpression_[static_cast<std::size_t>(source.expression)];
            if (mappings.empty() || mappings.back().column != c) {
                mappings.push_back(Mapping{c, {}});
            }
            mappings.back().groups.push_back(source.group);
        }
    }
}

const std::wstring& FilterGroupExtractor::ExpressionPattern(int expression) const {
    static const std::wstring empty;
    if (expression < 0 || static_cast<std::size_t>(expression) >= matchers_.size()) {
        return empty;
    }
    return matchers_[static_cast<std::size_t>(expression)].Pattern().pattern;
}

std::vector<std::wstring> FilterGroupExtractor::Extract(int filterIndex, const std::wstring& line) const {
    std::vector<std::wstring> cells(layout_.columns.size());
    if (filterIndex < 0 || static_cast<std::size_t>(filterIndex) >= perExpression_.size()) {
        return cells;
    }
    const auto& mappings = perExpression_[static_cast<std::size_t>(filterIndex)];
    if (mappings.empty()) {
        return cells;
    }
    const auto groups = matchers_[static_cast<std::size_t>(filterIndex)].FirstMatchGroups(line);
    if (groups.empty()) {
        return cells;
    }
    for (const Mapping& mapping : mappings) {
        for (int number : mapping.groups) {
            const auto n = static_cast<std::size_t>(number);
            if (n < groups.size() && groups[n]) {
                cells[mapping.column] = line.substr(groups[n]->start, groups[n]->length);
                break;  // (?J): die erste beteiligte Gruppe zaehlt.
            }
        }
    }
    return cells;
}

}  // namespace avtail
