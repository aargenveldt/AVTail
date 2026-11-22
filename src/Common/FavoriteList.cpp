#include "FavoriteList.h"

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
    for (const FilterEntry& entry : group.entries) {
        if (!tip.empty()) {
            tip += L"\n";
        }
        tip += entry.text;
    }
    return tip;
}

}  // namespace avtail
