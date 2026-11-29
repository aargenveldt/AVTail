#include "ConfigMerge.h"

#include <algorithm>
#include <optional>

namespace avtail::merge {

namespace {

std::optional<std::wstring> ValueOf(const SettingsValues& values, const std::wstring& key) {
    const auto it = values.find(key);
    if (it == values.end()) {
        return std::nullopt;
    }
    return it->second;
}

template <typename T>
const T* FindById(const std::vector<T>& items, const std::wstring& id) {
    for (const T& item : items) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

template <typename T>
bool Same(const T* a, const T* b) {
    if (!a || !b) {
        return a == b;
    }
    return a->SameContent(*b);
}

template <typename T>
std::vector<T> MergeById(const std::vector<T>& base, const std::vector<T>& mine, const std::vector<T>& theirs,
                         const wchar_t* what, std::vector<std::wstring>& conflicts) {
    std::vector<T> result;
    for (const T& own : mine) {
        const T* original = FindById(base, own.id);
        const T* other = FindById(theirs, own.id);
        if (original && original->SameContent(own)) {
            // Hier unveraendert: der Stand der Datei gilt (auch geloescht).
            if (other) {
                result.push_back(*other);
            }
            continue;
        }
        // Hier neu oder geaendert.
        if (original && !Same(original, other) && !Same(other, &own)) {
            conflicts.push_back(std::wstring(what) + L" '" + own.name + L"' changed in both places - this one kept");
        }
        result.push_back(own);
    }
    // Hier geloescht: bleibt geloescht (auch wenn dort geaendert).
    for (const T& original : base) {
        if (FindById(mine, original.id)) {
            continue;
        }
        const T* other = FindById(theirs, original.id);
        if (other && !other->SameContent(original)) {
            conflicts.push_back(std::wstring(what) + L" '" + other->name +
                                L"' deleted here but changed elsewhere - deleted");
        }
    }
    // Nur dort hinzugefuegt: hinter ihrem Vorgaenger aus `theirs`.
    for (std::size_t i = 0; i < theirs.size(); ++i) {
        const T& other = theirs[i];
        if (FindById(mine, other.id) || FindById(base, other.id)) {
            continue;
        }
        std::size_t position = 0;
        for (std::size_t j = i; j > 0; --j) {
            const std::wstring& previous = theirs[j - 1].id;
            const auto it = std::find_if(result.begin(), result.end(),
                                         [&previous](const T& item) { return item.id == previous; });
            if (it != result.end()) {
                position = static_cast<std::size_t>(it - result.begin()) + 1;
                break;
            }
        }
        result.insert(result.begin() + static_cast<std::ptrdiff_t>(position), other);
    }
    return result;
}

}  // namespace

SettingsValues MergeOptions(const SettingsValues& base, const SettingsValues& mine, const SettingsValues& theirs,
                            std::vector<std::wstring>& conflicts) {
    SettingsValues result = theirs;
    auto apply = [&](const std::wstring& key) {
        const std::optional<std::wstring> original = ValueOf(base, key);
        const std::optional<std::wstring> own = ValueOf(mine, key);
        if (own == original) {
            return;  // hier unveraendert.
        }
        const std::optional<std::wstring> other = ValueOf(theirs, key);
        if (other != original && other != own) {
            conflicts.push_back(L"Option " + key + L" changed in both places - this value kept");
        }
        if (own) {
            result[key] = *own;
        } else {
            result.erase(key);
        }
    };
    for (const auto& [key, value] : mine) {
        apply(key);
    }
    for (const auto& [key, value] : base) {
        if (mine.find(key) == mine.end()) {
            apply(key);
        }
    }
    return result;
}

std::vector<ConfigSet> MergeConfigSets(const std::vector<ConfigSet>& base, const std::vector<ConfigSet>& mine,
                                       const std::vector<ConfigSet>& theirs, std::vector<std::wstring>& conflicts) {
    std::vector<ConfigSet> result = MergeById(base, mine, theirs, L"Configuration set", conflicts);
    const auto it = std::find_if(result.begin(), result.end(), [](const ConfigSet& set) { return set.IsDefault(); });
    if (it == result.end()) {
        result.insert(result.begin(), MakeDefaultConfigSet());
    } else if (it != result.begin()) {
        std::rotate(result.begin(), it, it + 1);
    }
    return result;
}

std::vector<FastOpenGroup> MergeFastOpenGroups(const std::vector<FastOpenGroup>& base,
                                               const std::vector<FastOpenGroup>& mine,
                                               const std::vector<FastOpenGroup>& theirs,
                                               std::vector<std::wstring>& conflicts) {
    return MergeById(base, mine, theirs, L"Fast Open group", conflicts);
}

}  // namespace avtail::merge
