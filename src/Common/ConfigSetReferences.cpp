#include "ConfigSetReferences.h"

#include <windows.h>

#include <algorithm>
#include <set>

#include "FavoriteList.h"

namespace avtail {

namespace {

bool LessIgnoreCase(const std::wstring& a, const std::wstring& b) {
    return CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE, a.c_str(), static_cast<int>(a.size()), b.c_str(),
                          static_cast<int>(b.size())) == CSTR_LESS_THAN;
}

bool EqualIgnoreCase(const std::wstring& a, const std::wstring& b) {
    return CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE, a.c_str(), static_cast<int>(a.size()), b.c_str(),
                          static_cast<int>(b.size())) == CSTR_EQUAL;
}

void SortNames(std::vector<std::wstring>& names) {
    std::stable_sort(names.begin(), names.end(), LessIgnoreCase);
    names.erase(std::unique(names.begin(), names.end(), EqualIgnoreCase), names.end());
}

// Inhalt von `original` in die Referenz `reference` (Id und refSet bleiben).
template <typename Entry>
void CopyContent(Entry& reference, const Entry& original) {
    const std::wstring id = reference.id;
    const std::wstring refSet = reference.refSet;
    reference = original;
    reference.id = id;
    reference.refSet = refSet;
}

bool Contains(const std::vector<std::wstring>& ids, const std::wstring& id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

}  // namespace

template <typename Entry>
const Entry* FindOriginal(const std::vector<ConfigSet>& sets, const std::wstring& setId, const std::wstring& id) {
    const int index = FindConfigSet(sets, setId);
    if (index < 0) {
        return nullptr;
    }
    for (const Entry& entry : SetEntries<Entry>::Of(sets[static_cast<std::size_t>(index)])) {
        if (entry.id == id && !entry.IsReference()) {
            return &entry;
        }
    }
    return nullptr;
}

template <typename Entry>
Entry MakeReference(const Entry& entry, const std::wstring& sourceSetId) {
    Entry reference = entry;
    if (!reference.IsReference()) {
        reference.refSet = sourceSetId;
    }
    return reference;
}

template <typename Entry>
Entry MakeLocalCopy(Entry entry, std::wstring newId) {
    entry.refSet.clear();
    entry.id = std::move(newId);
    return entry;
}

template <typename Entry>
ReferenceUsage FindReferences(const std::vector<ConfigSet>& sets, const std::wstring& setId,
                              const std::vector<std::wstring>& ids) {
    ReferenceUsage usage;
    for (const ConfigSet& set : sets) {
        if (set.id == setId) {
            continue;
        }
        bool uses = false;
        for (const Entry& entry : SetEntries<Entry>::Of(set)) {
            if (entry.refSet == setId && Contains(ids, entry.id)) {
                ++usage.count;
                uses = true;
            }
        }
        if (uses) {
            usage.setNames.push_back(set.name);
        }
    }
    SortNames(usage.setNames);
    return usage;
}

namespace {

template <typename Entry>
std::vector<std::wstring> LocalIds(const ConfigSet& set) {
    std::vector<std::wstring> ids;
    for (const Entry& entry : SetEntries<Entry>::Of(set)) {
        if (!entry.IsReference()) {
            ids.push_back(entry.id);
        }
    }
    return ids;
}

}  // namespace

ReferenceUsage FindReferencesToSet(const std::vector<ConfigSet>& sets, const std::wstring& setId) {
    const int index = FindConfigSet(sets, setId);
    if (index < 0) {
        return {};
    }
    const ConfigSet& set = sets[static_cast<std::size_t>(index)];
    ReferenceUsage rules = FindReferences<HighlightRuleEntry>(sets, setId, LocalIds<HighlightRuleEntry>(set));
    const ReferenceUsage favorites = FindReferences<FilterGroup>(sets, setId, LocalIds<FilterGroup>(set));
    rules.count += favorites.count;
    rules.setNames.insert(rules.setNames.end(), favorites.setNames.begin(), favorites.setNames.end());
    SortNames(rules.setNames);
    return rules;
}

template <typename Entry>
void BreakReferences(std::vector<ConfigSet>& sets, const std::wstring& setId, const std::wstring& id,
                     const Entry& content, const NewIdFunction& newId) {
    for (ConfigSet& set : sets) {
        if (set.id == setId) {
            continue;
        }
        for (Entry& entry : SetEntries<Entry>::Of(set)) {
            if (entry.refSet == setId && entry.id == id) {
                std::wstring fresh = newId();
                if (!fresh.empty()) {
                    entry = MakeLocalCopy(content, std::move(fresh));
                }
            }
        }
    }
}

namespace {

template <typename Entry>
void BreakAllOf(std::vector<ConfigSet>& sets, const std::wstring& setId, const NewIdFunction& newId) {
    const int index = FindConfigSet(sets, setId);
    if (index < 0) {
        return;
    }
    const std::vector<Entry> originals = SetEntries<Entry>::Of(sets[static_cast<std::size_t>(index)]);
    for (const Entry& original : originals) {
        if (!original.IsReference()) {
            BreakReferences(sets, setId, original.id, original, newId);
        }
    }
}

}  // namespace

void BreakReferencesToSet(std::vector<ConfigSet>& sets, const std::wstring& setId, const NewIdFunction& newId) {
    BreakAllOf<HighlightRuleEntry>(sets, setId, newId);
    BreakAllOf<FilterGroup>(sets, setId, newId);
}

template <typename Entry>
void DeleteReferences(std::vector<ConfigSet>& sets, const std::wstring& setId,
                      const std::vector<std::wstring>& ids) {
    for (ConfigSet& set : sets) {
        std::vector<Entry>& entries = SetEntries<Entry>::Of(set);
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [&](const Entry& entry) {
                                         return entry.refSet == setId && Contains(ids, entry.id);
                                     }),
                      entries.end());
    }
}

template <typename Entry>
bool UpdateOriginal(std::vector<ConfigSet>& sets, const Entry& reference) {
    const int index = FindConfigSet(sets, reference.refSet);
    if (index < 0) {
        return false;
    }
    for (Entry& entry : SetEntries<Entry>::Of(sets[static_cast<std::size_t>(index)])) {
        if (entry.id == reference.id && !entry.IsReference()) {
            entry = reference;
            entry.refSet.clear();
            return true;
        }
    }
    return false;
}

template <typename Entry>
int RefreshReferenceCopies(std::vector<Entry>& entries, const std::wstring& ownSetId,
                           const std::vector<ConfigSet>& sets) {
    int dropped = 0;
    for (auto it = entries.begin(); it != entries.end();) {
        if (!it->IsReference()) {
            ++it;
            continue;
        }
        const Entry* original =
            it->refSet == ownSetId ? nullptr : FindOriginal<Entry>(sets, it->refSet, it->id);
        if (!original) {
            it = entries.erase(it);
            ++dropped;
            continue;
        }
        CopyContent(*it, *original);
        ++it;
    }
    return dropped;
}

int RefreshReferences(std::vector<ConfigSet>& sets) {
    // Originale sind lokal und aendern sich hier nicht - die Reihenfolge
    // der Saetze spielt keine Rolle.
    int dropped = 0;
    for (ConfigSet& set : sets) {
        std::vector<HighlightRuleEntry> rules = set.rules;
        dropped += RefreshReferenceCopies(rules, set.id, sets);
        std::vector<FilterGroup> favorites = set.favorites;
        dropped += RefreshReferenceCopies(favorites, set.id, sets);
        set.rules = std::move(rules);
        set.favorites = std::move(favorites);
    }
    return dropped;
}

template <typename Entry>
std::vector<Entry> NewReferences(const std::vector<Entry>& target, const std::wstring& targetSetId,
                                 const ConfigSet& source, const std::vector<std::wstring>& ids) {
    std::set<std::wstring> present;
    for (const Entry& entry : target) {
        present.insert(entry.id);
    }
    std::vector<Entry> added;
    for (const Entry& entry : SetEntries<Entry>::Of(source)) {
        if (!Contains(ids, entry.id)) {
            continue;
        }
        Entry reference = MakeReference(entry, source.id);
        if (reference.refSet == targetSetId || present.count(reference.id) != 0) {
            continue;
        }
        present.insert(reference.id);
        added.push_back(std::move(reference));
    }
    return added;
}

std::vector<int> ReferenceSourceOrder(const std::vector<ConfigSet>& sets, const std::wstring& exceptId) {
    std::vector<int> order;
    std::vector<int> others;
    for (std::size_t i = 0; i < sets.size(); ++i) {
        if (sets[i].id == exceptId) {
            continue;
        }
        (sets[i].IsDefault() ? order : others).push_back(static_cast<int>(i));
    }
    std::stable_sort(others.begin(), others.end(), [&](int a, int b) {
        return LessIgnoreCase(sets[static_cast<std::size_t>(a)].name, sets[static_cast<std::size_t>(b)].name);
    });
    order.insert(order.end(), others.begin(), others.end());
    return order;
}

namespace {

bool SameEntry(const HighlightRuleEntry& a, const HighlightRuleEntry& b) { return a.SameContent(b); }
bool SameEntry(const FilterGroup& a, const FilterGroup& b) { return SameFavorite(a, b); }

}  // namespace

template <typename Entry>
int CountOtherChanges(const std::vector<ConfigSet>& before, const std::vector<ConfigSet>& after,
                      const std::wstring& exceptId) {
    int changes = 0;
    for (const ConfigSet& set : after) {
        if (set.id == exceptId) {
            continue;
        }
        const int index = FindConfigSet(before, set.id);
        static const std::vector<Entry> kNone;
        const std::vector<Entry>& old =
            index >= 0 ? SetEntries<Entry>::Of(before[static_cast<std::size_t>(index)]) : kNone;
        const std::vector<Entry>& now = SetEntries<Entry>::Of(set);
        for (const Entry& entry : now) {
            const auto it = std::find_if(old.begin(), old.end(), [&entry](const Entry& e) { return e.id == entry.id; });
            if (it == old.end() || !SameEntry(entry, *it)) {
                ++changes;
            }
        }
        for (const Entry& entry : old) {
            if (std::none_of(now.begin(), now.end(), [&entry](const Entry& e) { return e.id == entry.id; })) {
                ++changes;
            }
        }
    }
    return changes;
}

#define AVTAIL_REFERENCES_INSTANTIATE(Entry)                                                                    \
    template const Entry* FindOriginal<Entry>(const std::vector<ConfigSet>&, const std::wstring&,             \
                                              const std::wstring&);                                           \
    template Entry MakeReference<Entry>(const Entry&, const std::wstring&);                                   \
    template Entry MakeLocalCopy<Entry>(Entry, std::wstring);                                                 \
    template ReferenceUsage FindReferences<Entry>(const std::vector<ConfigSet>&, const std::wstring&,         \
                                                  const std::vector<std::wstring>&);                          \
    template void BreakReferences<Entry>(std::vector<ConfigSet>&, const std::wstring&, const std::wstring&,   \
                                         const Entry&, const NewIdFunction&);                                 \
    template void DeleteReferences<Entry>(std::vector<ConfigSet>&, const std::wstring&,                       \
                                          const std::vector<std::wstring>&);                                  \
    template bool UpdateOriginal<Entry>(std::vector<ConfigSet>&, const Entry&);                               \
    template int RefreshReferenceCopies<Entry>(std::vector<Entry>&, const std::wstring&,                      \
                                               const std::vector<ConfigSet>&);                                \
    template std::vector<Entry> NewReferences<Entry>(const std::vector<Entry>&, const std::wstring&,          \
                                                     const ConfigSet&, const std::vector<std::wstring>&);    \
    template int CountOtherChanges<Entry>(const std::vector<ConfigSet>&, const std::vector<ConfigSet>&,       \
                                          const std::wstring&);

AVTAIL_REFERENCES_INSTANTIATE(HighlightRuleEntry)
AVTAIL_REFERENCES_INSTANTIATE(FilterGroup)

#undef AVTAIL_REFERENCES_INSTANTIATE

}  // namespace avtail
