#include "ConfigSet.h"

#include <algorithm>
#include <cwchar>
#include <set>

#include "FavoriteList.h"
#include "Glob.h"
#include "Logging.h"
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
    const std::optional<glob::Problem> globProblem = glob::Validate(pattern);
    if (!globProblem) {
        return std::nullopt;
    }
    PathPatternProblem problem;
    problem.kind = globProblem->kind == glob::Problem::Kind::UnclosedClass ? PathPatternProblem::Kind::UnclosedClass
                                                                           : PathPatternProblem::Kind::InvalidCharacter;
    problem.character = globProblem->character;
    problem.offset = globProblem->offset;
    return problem;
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
    std::wstring text = path;
    if (pattern.find_first_of(L"\\/") == std::wstring::npos) {
        const std::size_t slash = text.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            text.erase(0, slash + 1);  // nur der Dateiname.
        }
    }
    return glob::Match(pattern, text);
}

std::wstring DescribeConfigSetPattern(const ConfigSet& set) {
    if (set.IsDefault()) {
        return L"default set";
    }
    std::wstring text = set.patternMode == PatternMode::Regex ? L"regex " : L"glob ";
    text += L"\"" + set.pattern + L"\"";
    if (!set.patternEnabled) {
        text += L" (disabled)";
    }
    return text;
}

std::wstring DescribeConfigSet(const ConfigSet& set) {
    std::size_t ruleRefs = 0;
    for (const HighlightRuleEntry& rule : set.rules) {
        ruleRefs += rule.refSet.empty() ? 0 : 1;
    }
    std::size_t favoriteRefs = 0;
    for (const FilterGroup& favorite : set.favorites) {
        favoriteRefs += favorite.refSet.empty() ? 0 : 1;
    }
    std::wstring text = L"\"" + set.name + L"\" (id " + set.id + L"), " + DescribeConfigSetPattern(set) + L", " +
                        std::to_wstring(set.rules.size()) + L" rule(s) (" + std::to_wstring(ruleRefs) +
                        L" referenced), " + std::to_wstring(set.favorites.size()) + L" favorite(s) (" +
                        std::to_wstring(favoriteRefs) + L" referenced)" + (set.visible ? L"" : L", hidden");
    const DisplayDefaults& display = set.display;
    if (display.Empty()) {
        return text + L", no display defaults";
    }
    text += L", display defaults:";
    if (display.fontFace) text += L" font \"" + *display.fontFace + L"\"";
    if (display.fontPointSize) text += L" size " + std::to_wstring(*display.fontPointSize) + L" pt";
    if (display.decoration) text += L" decoration " + std::to_wstring(static_cast<int>(*display.decoration));
    wchar_t color[16];
    if (display.foreground) {
        swprintf_s(color, L"#%06X", static_cast<unsigned>(*display.foreground) & 0xFFFFFFu);
        text += L" text " + std::wstring(color);
    }
    if (display.background) {
        swprintf_s(color, L"#%06X", static_cast<unsigned>(*display.background) & 0xFFFFFFu);
        text += L" background " + std::wstring(color);
    }
    if (display.encoding) text += L" encoding " + EncodingChoiceLabel(*display.encoding);
    if (display.controlChars) text += std::wstring(L" control chars ") + specialchars::ModeName(*display.controlChars);
    if (display.controlCharReplacement) text += L" replacement \"" + *display.controlCharReplacement + L"\"";
    if (display.showUnicodeFormatChars) text += *display.showUnicodeFormatChars ? L" format chars on" : L" format chars off";
    if (display.showTabArrows) text += *display.showTabArrows ? L" tab arrows on" : L" tab arrows off";
    if (display.showLineEnds) text += *display.showLineEnds ? L" line ends on" : L" line ends off";
    return text;
}

int ChooseConfigSet(const std::vector<ConfigSet>& sets, const std::wstring& path) {
    for (std::size_t i = 0; i < sets.size(); ++i) {
        const ConfigSet& set = sets[i];
        if (set.IsDefault()) {
            continue;
        }
        if (!set.patternEnabled || set.pattern.empty()) {
            AVTAIL_LOG_VBS(L"Config set \"" + set.name + L"\" skipped: name pattern " +
                           (set.pattern.empty() ? L"empty" : L"disabled"));
            continue;
        }
        if (PathPatternMatches(set.patternMode, set.pattern, path)) {
            AVTAIL_LOG_DBG(L"Config set \"" + set.name + L"\" chosen for " + path + L": " +
                           DescribeConfigSetPattern(set) + L" matches");
            return static_cast<int>(i);
        }
        AVTAIL_LOG_VBS(L"Config set \"" + set.name + L"\": " + DescribeConfigSetPattern(set) + L" does not match");
    }
    const int fallback = FindConfigSet(sets, kDefaultConfigSetId);
    AVTAIL_LOG_DBG(L"No name pattern matches " + path + L", default config set used");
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
