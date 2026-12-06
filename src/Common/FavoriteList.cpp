#include "FavoriteList.h"

#include "FilterProgram.h"

namespace avtail {

bool SameFavorite(const FilterGroup& a, const FilterGroup& b) {
    if (a.refSet != b.refSet) {
        return false;
    }
    if (a.IsReference()) {
        return true;  // der Inhalt einer Referenz zaehlt nicht (Phase 14).
    }
    if (!a.SameContent(b) || a.name != b.name || a.description != b.description) {
        return false;
    }
    for (std::size_t i = 0; i < a.entries.size(); ++i) {
        if (a.entries[i].description != b.entries[i].description) {
            return false;
        }
    }
    return true;
}

int FindSameFavorite(const std::vector<FilterGroup>& favorites, const FilterGroup& group,
                     const std::wstring& exceptId) {
    for (std::size_t i = 0; i < favorites.size(); ++i) {
        if (favorites[i].id != exceptId && favorites[i].SameContent(group)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::wstring FilterListTipText(const FilterGroup& group, bool favorite) {
    std::wstring tip;
    if (favorite) {
        if (!group.name.empty() && !group.description.empty()) {
            tip = group.name + L": " + group.description;
        } else {
            tip = group.name.empty() ? group.description : group.name;
        }
    }
    if (group.IsMulti()) {
        // [20]: Elemente mit Rolle und Optionen.
        if (!tip.empty()) {
            tip += L"\n";
        }
        tip += group.IsScoped() ? L"Scoped group:" : L"List of expressions:";
        tip += L"\n" + FilterGroupElementsText(group);
        return tip;
    }
    for (const FilterEntry& entry : group.entries) {
        if (!tip.empty()) {
            tip += L"\n";
        }
        tip += entry.text;
    }
    return tip;
}

std::wstring FilterGroupElementsText(const FilterGroup& group) {
    std::wstring text;
    const std::size_t count = group.entries.size();
    const bool scoped = group.IsScoped() && count >= 2;
    for (std::size_t i = 0; i < count; ++i) {
        const FilterEntry& entry = group.entries[i];
        std::wstring role;
        if (scoped) {
            switch (ScopedRoleOf(i, count, group.hasTerminator)) {
                case ScopedRole::Trigger: role = L"Trigger"; break;
                case ScopedRole::Terminator: role = L"Terminator"; break;
                case ScopedRole::General:
                    role = L"    " + (ScopedGeneralCount(count, group.hasTerminator) > 1 ? std::to_wstring(i)
                                                                                         : std::wstring(L"Expression"));
                    break;
            }
        } else {
            role = std::to_wstring(i + 1);
        }
        std::wstring options = entry.mode == SearchMode::Regex ? L"regex" : L"text";
        if (entry.caseInsensitive) {
            options += L", ignore case";
        }
        if (entry.mode == SearchMode::PlainText && entry.wholeWord) {
            options += L", whole word";
        }
        if (entry.invert) {
            options += L", invert";
        }
        if (!text.empty()) {
            text += L"\n";
        }
        text += role + L" (" + options + L"): " + entry.text;
    }
    return text;
}

}  // namespace avtail
