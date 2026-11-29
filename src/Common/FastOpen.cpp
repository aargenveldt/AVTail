#include "FastOpen.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>

#include "Glob.h"

namespace avtail {

namespace {

bool SameName(const std::wstring& a, const std::wstring& b) {
    const std::wstring left = TrimFastOpenName(a);
    const std::wstring right = TrimFastOpenName(b);
    return CompareStringOrdinal(left.c_str(), static_cast<int>(left.size()), right.c_str(),
                                static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
}

// Ordner: keine Wildcards und keine in Pfaden verbotenen Zeichen.
std::optional<PathPatternProblem> ValidateFolder(const std::wstring& folder) {
    for (std::size_t i = 0; i < folder.size(); ++i) {
        const wchar_t ch = folder[i];
        if (ch < 0x20 || std::wcschr(L"*?<>\"|", ch) != nullptr) {
            PathPatternProblem problem;
            problem.kind = PathPatternProblem::Kind::InvalidCharacter;
            problem.character = ch;
            problem.offset = i;
            return problem;
        }
    }
    return std::nullopt;
}

}  // namespace

std::wstring TrimFastOpenName(const std::wstring& name) {
    const std::size_t first = name.find_first_not_of(L" \t");
    if (first == std::wstring::npos) {
        return std::wstring();
    }
    const std::size_t last = name.find_last_not_of(L" \t");
    return name.substr(first, last - first + 1);
}

bool FastOpenNameTaken(const std::vector<FastOpenGroup>& groups, const std::wstring& name,
                       const std::wstring& exceptId) {
    for (const FastOpenGroup& group : groups) {
        if (group.id != exceptId && SameName(group.name, name)) {
            return true;
        }
    }
    return false;
}

std::wstring UniqueFastOpenName(const std::vector<FastOpenGroup>& groups,
                                const std::function<std::wstring(int)>& candidate) {
    for (int n = 1; n < 100000; ++n) {
        const std::wstring name = candidate(n);
        if (!FastOpenNameTaken(groups, name, std::wstring())) {
            return name;
        }
    }
    return candidate(100000);
}

int FindFastOpenGroupByName(const std::vector<FastOpenGroup>& groups, const std::wstring& name) {
    for (std::size_t i = 0; i < groups.size(); ++i) {
        if (SameName(groups[i].name, name)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int FindFastOpenGroupById(const std::vector<FastOpenGroup>& groups, const std::wstring& id) {
    for (std::size_t i = 0; i < groups.size(); ++i) {
        if (groups[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<int> FastOpenSortedOrder(const std::vector<FastOpenGroup>& groups, bool enabledOnly) {
    std::vector<int> order;
    for (std::size_t i = 0; i < groups.size(); ++i) {
        if (!enabledOnly || groups[i].enabled) {
            order.push_back(static_cast<int>(i));
        }
    }
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        const std::wstring left = TrimFastOpenName(groups[a].name);
        const std::wstring right = TrimFastOpenName(groups[b].name);
        if (glob::NaturalLess(left, right)) {
            return true;
        }
        if (glob::NaturalLess(right, left)) {
            return false;
        }
        return groups[a].id < groups[b].id;
    });
    return order;
}

FastOpenTextCheck CheckFastOpenPattern(FastOpenEntry::Kind kind, const std::wstring& pattern,
                                       const FILETIME& nowUtc) {
    FastOpenTextCheck check;
    const bool regex = kind == FastOpenEntry::Kind::Regex;
    macros::ExpandResult expanded =
        macros::Expand(pattern, regex ? macros::Target::Regex : macros::Target::Glob, nowUtc);
    if (expanded.problem) {
        check.macro = expanded.problem;
        return check;
    }
    check.expanded = std::move(expanded.text);
    check.syntax = ValidatePathPattern(regex ? PatternMode::Regex : PatternMode::Glob, check.expanded);
    return check;
}

FastOpenTextCheck CheckFastOpenFolder(const std::wstring& folder, const FILETIME& nowUtc) {
    FastOpenTextCheck check;
    macros::ExpandResult expanded = macros::Expand(folder, macros::Target::Plain, nowUtc);
    if (expanded.problem) {
        check.macro = expanded.problem;
        return check;
    }
    check.expanded = ExpandEnvironment(expanded.text);
    check.syntax = ValidateFolder(check.expanded);
    return check;
}

FastOpenResolution ResolveFastOpenGroup(const FastOpenGroup& group, const std::wstring& startDirectory,
                                        const FILETIME& nowUtc) {
    FastOpenResolution result;
    const FastOpenTextCheck base = CheckFastOpenFolder(group.baseFolder, nowUtc);
    if (!base.Ok()) {
        result.skipped.push_back(FastOpenSkipped{-1, FastOpenSkipped::Field::BaseFolder, base});
        return result;
    }
    const std::wstring baseDirectory =
        base.expanded.empty() ? startDirectory : glob::MakeAbsolute(base.expanded, startDirectory);

    for (std::size_t i = 0; i < group.entries.size(); ++i) {
        const FastOpenEntry& entry = group.entries[i];
        const int index = static_cast<int>(i);
        FastOpenTextCheck pattern = CheckFastOpenPattern(entry.kind, entry.pattern, nowUtc);
        if (!pattern.Ok() || pattern.expanded.empty()) {
            result.skipped.push_back(FastOpenSkipped{index, FastOpenSkipped::Field::Pattern, pattern});
            continue;
        }
        OpenSpec spec;
        if (entry.kind == FastOpenEntry::Kind::Glob) {
            spec = ClassifyArgument(ExpandEnvironment(pattern.expanded), false, baseDirectory);
        } else {
            const FastOpenTextCheck folder = CheckFastOpenFolder(entry.folder, nowUtc);
            if (!folder.Ok()) {
                result.skipped.push_back(FastOpenSkipped{index, FastOpenSkipped::Field::Folder, folder});
                continue;
            }
            spec.kind = OpenSpec::Kind::Regex;
            spec.text = pattern.expanded;
            spec.baseDirectory = baseDirectory;
            spec.folder = folder.expanded.empty() ? baseDirectory : folder.expanded;
            spec.recursive = entry.recursive;
        }
        spec.neverReopen = true;
        spec.view = entry.view == 2 ? 2 : 1;  // [17]
        result.specs.push_back(std::move(spec));
    }
    return result;
}

FastOpenTestResult TestFastOpenEntry(const FastOpenGroup& group, int entry, const std::wstring& path,
                                     const std::wstring& startDirectory, const FILETIME& nowUtc) {
    if (entry < 0 || entry >= static_cast<int>(group.entries.size())) {
        return FastOpenTestResult::Invalid;
    }
    FastOpenGroup single = group;
    single.entries = {group.entries[static_cast<std::size_t>(entry)]};
    const FastOpenResolution resolution = ResolveFastOpenGroup(single, startDirectory, nowUtc);
    if (resolution.specs.size() != 1) {
        return FastOpenTestResult::Invalid;
    }
    const OpenSpec& spec = resolution.specs.front();
    const std::wstring file = glob::MakeAbsolute(ExpandEnvironment(path), spec.baseDirectory);
    switch (spec.kind) {
        case OpenSpec::Kind::Path: {
            const std::wstring target = glob::MakeAbsolute(spec.text, spec.baseDirectory);
            return CompareStringOrdinal(file.c_str(), static_cast<int>(file.size()), target.c_str(),
                                        static_cast<int>(target.size()), TRUE) == CSTR_EQUAL
                       ? FastOpenTestResult::Match
                       : FastOpenTestResult::NoMatch;
        }
        case OpenSpec::Kind::Glob:
            return glob::Match(glob::MakeAbsolute(spec.text, spec.baseDirectory), file) ? FastOpenTestResult::Match
                                                                                       : FastOpenTestResult::NoMatch;
        case OpenSpec::Kind::Regex: {
            std::wstring folder = glob::MakeAbsolute(spec.folder, spec.baseDirectory);
            if (!folder.empty() && folder.back() != L'\\') {
                folder += L'\\';
            }
            if (file.size() <= folder.size() ||
                CompareStringOrdinal(file.c_str(), static_cast<int>(folder.size()), folder.c_str(),
                                     static_cast<int>(folder.size()), TRUE) != CSTR_EQUAL) {
                return FastOpenTestResult::OutsideFolder;
            }
            const std::wstring relative = file.substr(folder.size());
            if (!spec.recursive && relative.find(L'\\') !=std::wstring::npos) {
                return FastOpenTestResult::InSubfolder;
            }
            return PathPatternMatches(PatternMode::Regex, spec.text, relative) ? FastOpenTestResult::Match
                                                                               : FastOpenTestResult::NoMatch;
        }
    }
    return FastOpenTestResult::Invalid;
}

}  // namespace avtail
