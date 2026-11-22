#include "ConfigSet.h"

#include <algorithm>
#include <set>

#include "FavoriteList.h"
#include "Matcher.h"

namespace avtail {

namespace {

bool SameRules(const std::vector<HighlightRuleEntry>& a, const std::vector<HighlightRuleEntry>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || !a[i].SameContent(b[i])) {
            return false;
        }
    }
    return true;
}

bool SameFavorites(const std::vector<FilterGroup>& a, const std::vector<FilterGroup>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || !SameFavorite(a[i], b[i])) {
            return false;
        }
    }
    return true;
}

bool IsSeparator(wchar_t ch) { return ch == L'\\' || ch == L'/'; }

// "/" -> "\", Grossbuchstaben (Vergleich ohne Gross-/Kleinschreibung).
std::wstring NormalizeForGlob(const std::wstring& text) {
    std::wstring result = text;
    for (wchar_t& ch : result) {
        if (ch == L'/') {
            ch = L'\\';
        }
    }
    if (!result.empty()) {
        CharUpperBuffW(result.data(), static_cast<DWORD>(result.size()));
    }
    return result;
}

class GlobMatcher {
public:
    GlobMatcher(const std::wstring& pattern, const std::wstring& text)
        : p_(pattern), t_(text), memo_((p_.size() + 1) * (t_.size() + 1), -1) {}

    bool Match() { return Match(0, 0); }

private:
    bool Match(std::size_t pi, std::size_t ti) {
        signed char& cached = memo_[pi * (t_.size() + 1) + ti];
        if (cached < 0) {
            cached = Compute(pi, ti) ? 1 : 0;
        }
        return cached != 0;
    }

    bool Compute(std::size_t pi, std::size_t ti) {
        if (pi == p_.size()) {
            return ti == t_.size();
        }
        const wchar_t ch = p_[pi];
        if (ch == L'*' && pi + 1 < p_.size() && p_[pi + 1] == L'*') {
            std::size_t next = pi + 2;
            while (next < p_.size() && p_[next] == L'*') {
                ++next;
            }
            // "**\" auch auf kein Verzeichnis.
            if (next < p_.size() && p_[next] == L'\\' && Match(next + 1, ti)) {
                return true;
            }
            for (std::size_t k = ti; k <= t_.size(); ++k) {
                if (Match(next, k)) {
                    return true;
                }
            }
            return false;
        }
        if (ch == L'*') {
            for (std::size_t k = ti;; ++k) {
                if (Match(pi + 1, k)) {
                    return true;
                }
                if (k == t_.size() || t_[k] == L'\\') {
                    return false;
                }
            }
        }
        if (ti == t_.size()) {
            return false;
        }
        if (ch == L'?') {
            return t_[ti] != L'\\' && Match(pi + 1, ti + 1);
        }
        return ch == t_[ti] && Match(pi + 1, ti + 1);
    }

    const std::wstring& p_;
    const std::wstring& t_;
    std::vector<signed char> memo_;
};

std::wstring Trimmed(const std::wstring& text) {
    const std::size_t first = text.find_first_not_of(L" \t");
    if (first == std::wstring::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(L" \t");
    return text.substr(first, last - first + 1);
}

bool EqualIgnoreCase(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                TRUE) == CSTR_EQUAL;
}

}  // namespace

bool ConfigSet::SameContent(const ConfigSet& other) const {
    return name == other.name && description == other.description && visible == other.visible &&
           patternEnabled == other.patternEnabled && patternMode == other.patternMode &&
           pattern == other.pattern && display == other.display && SameRules(rules, other.rules) &&
           SameFavorites(favorites, other.favorites);
}

ConfigSet MakeDefaultConfigSet() {
    ConfigSet set;
    set.id = kDefaultConfigSetId;
    set.name = kDefaultConfigSetId;
    return set;
}

std::optional<PathPatternProblem> ValidatePathPattern(PatternMode mode, const std::wstring& pattern) {
    if (mode == PatternMode::Regex) {
        std::size_t offset = 0;
        std::optional<std::wstring> error = ValidateRegex(pattern, /*caseInsensitive=*/true, &offset);
        if (!error) {
            return std::nullopt;
        }
        PathPatternProblem problem;
        problem.kind = PathPatternProblem::Kind::Regex;
        problem.regexMessage = *error;
        problem.offset = offset;
        return problem;
    }
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const wchar_t ch = pattern[i];
        if (ch < 0x20 || ch == L'<' || ch == L'>' || ch == L'"' || ch == L'|') {
            PathPatternProblem problem;
            problem.kind = PathPatternProblem::Kind::InvalidCharacter;
            problem.character = ch;
            problem.offset = i;
            return problem;
        }
    }
    return std::nullopt;
}

bool PathPatternMatches(PatternMode mode, const std::wstring& pattern, const std::wstring& path) {
    if (pattern.empty() || ValidatePathPattern(mode, pattern)) {
        return false;
    }
    if (mode == PatternMode::Regex) {
        CompiledMatcher matcher(SearchPattern{SearchMode::Regex, pattern, /*caseInsensitive=*/true, false},
                                L"configuration set pattern");
        const WordBoundaryClassifier boundaries{WordBoundaryConfig{}};
        return matcher.IsValid() && matcher.HasMatch(path, boundaries);
    }
    const std::wstring glob = NormalizeForGlob(pattern);
    std::wstring text = NormalizeForGlob(path);
    if (glob.find(L'\\') == std::wstring::npos) {
        const std::size_t slash = text.find_last_of(L'\\');
        if (slash != std::wstring::npos) {
            text.erase(0, slash + 1);  // nur der Dateiname.
        }
    }
    return GlobMatcher(glob, text).Match();
}

int ChooseConfigSet(const std::vector<ConfigSet>& sets, const std::wstring& path) {
    for (std::size_t i = 0; i < sets.size(); ++i) {
        const ConfigSet& set = sets[i];
        if (!set.IsDefault() && set.patternEnabled && PathPatternMatches(set.patternMode, set.pattern, path)) {
            return static_cast<int>(i);
        }
    }
    const int fallback = FindConfigSet(sets, kDefaultConfigSetId);
    return fallback >= 0 ? fallback : 0;
}

std::vector<int> ConfigSetSelectionOrder(const std::vector<ConfigSet>& sets, const std::wstring& currentId) {
    std::vector<int> order;
    std::vector<int> others;
    for (std::size_t i = 0; i < sets.size(); ++i) {
        if (sets[i].IsDefault()) {
            order.push_back(static_cast<int>(i));
        } else if (sets[i].visible || sets[i].id == currentId) {
            others.push_back(static_cast<int>(i));
        }
    }
    std::stable_sort(others.begin(), others.end(), [&](int a, int b) {
        const std::wstring& na = sets[static_cast<std::size_t>(a)].name;
        const std::wstring& nb = sets[static_cast<std::size_t>(b)].name;
        return CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE, na.c_str(), static_cast<int>(na.size()),
                              nb.c_str(), static_cast<int>(nb.size())) == CSTR_LESS_THAN;
    });
    order.insert(order.end(), others.begin(), others.end());
    return order;
}

int FindConfigSet(const std::vector<ConfigSet>& sets, const std::wstring& id) {
    for (std::size_t i = 0; i < sets.size(); ++i) {
        if (sets[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool ConfigSetNameTaken(const std::vector<ConfigSet>& sets, const std::wstring& name,
                        const std::wstring& exceptId) {
    const std::wstring wanted = Trimmed(name);
    for (const ConfigSet& set : sets) {
        if (set.id != exceptId && EqualIgnoreCase(Trimmed(set.name), wanted)) {
            return true;
        }
    }
    return false;
}

std::wstring UniqueConfigSetName(const std::vector<ConfigSet>& sets,
                                 const std::function<std::wstring(int)>& candidate) {
    for (int n = 1;; ++n) {
        std::wstring name = candidate(n);
        if (!ConfigSetNameTaken(sets, name, std::wstring())) {
            return name;
        }
    }
}

namespace {

template <typename Entry>
bool DeduplicateIds(std::vector<Entry>& entries, std::set<std::wstring>& seen, const NewIdFunction& newId) {
    bool changed = false;
    for (Entry& entry : entries) {
        if (entry.IsReference()) {
            continue;  // nennt die Id des Originals.
        }
        if (entry.id.empty() || seen.count(entry.id) != 0) {
            std::wstring id = newId();
            if (id.empty()) {
                continue;
            }
            entry.id = std::move(id);
            changed = true;
        }
        seen.insert(entry.id);
    }
    return changed;
}

template <typename Entry>
void RenewIds(std::vector<Entry>& entries, const NewIdFunction& newId) {
    for (Entry& entry : entries) {
        if (entry.IsReference()) {
            continue;
        }
        std::wstring id = newId();
        if (!id.empty()) {
            entry.id = std::move(id);
        }
    }
}

}  // namespace

bool DeduplicateEntryIds(std::vector<ConfigSet>& sets, const NewIdFunction& newId) {
    std::set<std::wstring> rules;
    std::set<std::wstring> favorites;
    bool changed = false;
    for (ConfigSet& set : sets) {
        changed = DeduplicateIds(set.rules, rules, newId) || changed;
        changed = DeduplicateIds(set.favorites, favorites, newId) || changed;
    }
    return changed;
}

void RenewEntryIds(ConfigSet& set, const NewIdFunction& newId) {
    RenewIds(set.rules, newId);
    RenewIds(set.favorites, newId);
}

}  // namespace avtail
