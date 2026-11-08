#include "FilterLibraryRegistry.h"

#include <windows.h>

#include <objbase.h>

#include <iterator>
#include <optional>

namespace avtail {

namespace {

constexpr wchar_t kHistoryKey[] = L"Software\\Aargenveldt\\AVTail\\FilterHistory";
constexpr wchar_t kFavoritesKey[] = L"Software\\Aargenveldt\\AVTail\\FilterFavorites\\[default]";

// Obergrenzen beim Lesen - schuetzen vor einem beschaedigten oder fremd
// geschriebenen Schluessel.
constexpr int kMaxEntriesPerGroup = 1000;
constexpr int kMaxFavorites = 10000;

std::wstring ReadString(HKEY key, const wchar_t* name) {
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS || type != REG_SZ) {
        return {};
    }
    std::wstring value(bytes / sizeof(wchar_t) + 1, L'\0');
    bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(value.data()), &bytes) !=
        ERROR_SUCCESS) {
        return {};
    }
    value.resize(wcsnlen(value.c_str(), value.size()));  // REG_SZ ist nicht garantiert nullterminiert.
    return value;
}

bool ReadFlag(HKEY key, const wchar_t* name) {
    DWORD type = 0;
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    return RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &bytes) ==
               ERROR_SUCCESS &&
           type == REG_DWORD && value != 0;
}

bool ValueExists(HKEY key, const wchar_t* name) {
    return RegQueryValueExW(key, name, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void WriteString(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

void WriteFlag(HKEY key, const wchar_t* name, bool value) {
    const DWORD data = value ? 1 : 0;
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&data), sizeof(data));
}

HKEY OpenSub(HKEY parent, std::size_t index) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(parent, std::to_wstring(index).c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return nullptr;
    }
    return key;
}

HKEY CreateSub(HKEY parent, const std::wstring& name) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(parent, name.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return nullptr;
    }
    return key;
}

std::optional<FilterEntry> ReadEntry(HKEY key) {
    if (!ValueExists(key, L"Text")) {
        return std::nullopt;
    }
    FilterEntry entry;
    entry.text = ReadString(key, L"Text");
    entry.mode = ReadString(key, L"Mode") == L"Text" ? SearchMode::PlainText : SearchMode::Regex;
    entry.caseInsensitive = ReadFlag(key, L"IgnoreCase");
    entry.wholeWord = ReadFlag(key, L"WholeWord");
    entry.invert = ReadFlag(key, L"Invert");
    entry.description = ReadString(key, L"Description");
    return entry;
}

std::optional<FilterGroup> ReadGroup(HKEY key) {
    FilterGroup group;
    group.id = ReadString(key, L"Id");
    group.name = ReadString(key, L"Name");
    group.description = ReadString(key, L"Description");
    for (std::size_t i = 0; i < kMaxEntriesPerGroup; ++i) {
        const HKEY entryKey = OpenSub(key, i);
        if (!entryKey) {
            break;
        }
        std::optional<FilterEntry> entry = ReadEntry(entryKey);
        RegCloseKey(entryKey);
        if (!entry) {
            break;
        }
        group.entries.push_back(std::move(*entry));
    }
    if (group.entries.empty() || group.entries.front().text.empty()) {
        return std::nullopt;  // eine Gruppe ohne Ausdruck ist unbrauchbar.
    }
    return group;
}

// Gruppen "0", "1", ... bis zur ersten fehlenden - Reihenfolge ueber die
// Namen, nicht ueber RegEnumKeyEx (dessen Reihenfolge ist undefiniert).
std::vector<FilterGroup> LoadGroups(const wchar_t* path, std::size_t maxGroups) {
    std::vector<FilterGroup> groups;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &root) != ERROR_SUCCESS) {
        return groups;
    }
    for (std::size_t i = 0; i < maxGroups; ++i) {
        const HKEY groupKey = OpenSub(root, i);
        if (!groupKey) {
            break;
        }
        std::optional<FilterGroup> group = ReadGroup(groupKey);
        RegCloseKey(groupKey);
        if (group) {
            groups.push_back(std::move(*group));
        }
    }
    RegCloseKey(root);
    return groups;
}

void SaveGroups(const wchar_t* path, const std::vector<FilterGroup>& groups) {
    // Komplett neu schreiben: ueberzaehlige Gruppen und Eintraege einer
    // frueher laengeren Liste verschwinden so mit.
    RegDeleteTreeW(HKEY_CURRENT_USER, path);
    const HKEY root = CreateSub(HKEY_CURRENT_USER, path);
    if (!root) {
        return;
    }
    for (std::size_t g = 0; g < groups.size(); ++g) {
        const FilterGroup& group = groups[g];
        const HKEY groupKey = CreateSub(root, std::to_wstring(g));
        if (!groupKey) {
            break;
        }
        WriteString(groupKey, L"Id", group.id);
        WriteString(groupKey, L"Name", group.name);
        WriteString(groupKey, L"Description", group.description);
        for (std::size_t e = 0; e < group.entries.size(); ++e) {
            const FilterEntry& entry = group.entries[e];
            const HKEY entryKey = CreateSub(groupKey, std::to_wstring(e));
            if (!entryKey) {
                break;
            }
            WriteString(entryKey, L"Text", entry.text);
            WriteString(entryKey, L"Mode", entry.mode == SearchMode::PlainText ? L"Text" : L"Regex");
            WriteFlag(entryKey, L"IgnoreCase", entry.caseInsensitive);
            WriteFlag(entryKey, L"WholeWord", entry.wholeWord);
            WriteFlag(entryKey, L"Invert", entry.invert);
            WriteString(entryKey, L"Description", entry.description);
            RegCloseKey(entryKey);
        }
        RegCloseKey(groupKey);
    }
    RegCloseKey(root);
}

}  // namespace

std::vector<FilterGroup> LoadFilterHistory() {
    return LoadGroups(kHistoryKey, FilterLibrary::kDefaultHistoryCapacity);
}

void SaveFilterHistory(const std::vector<FilterGroup>& groups) { SaveGroups(kHistoryKey, groups); }

std::vector<FilterGroup> LoadFilterFavorites() { return LoadGroups(kFavoritesKey, kMaxFavorites); }

void SaveFilterFavorites(const std::vector<FilterGroup>& groups) { SaveGroups(kFavoritesKey, groups); }

std::wstring NewFilterGroupId() {
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid))) {
        return {};
    }
    wchar_t text[40]{};
    if (StringFromGUID2(guid, text, static_cast<int>(std::size(text))) == 0) {
        return {};
    }
    return text;
}

void LoadFilterLibrary(FilterLibrary& library) {
    library.history.SetEntries(LoadFilterHistory());
    library.favorites = LoadFilterFavorites();
}

void UseInFilterHistory(FilterLibrary& library, const FilterGroup& group) {
    library.history.SetEntries(LoadFilterHistory());
    library.history.Use(group);
    SaveFilterHistory(library.history.Entries());
}

bool AddToFilterFavorites(FilterLibrary& library, FilterGroup group) {
    if (group.id.empty()) {
        group.id = NewFilterGroupId();
    }
    library.favorites = LoadFilterFavorites();
    if (!AddFavorite(library.favorites, group)) {
        return false;
    }
    SaveFilterFavorites(library.favorites);
    return true;
}

}  // namespace avtail
