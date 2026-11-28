#include "FilterLibraryRegistry.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <iterator>
#include <optional>

#include "AppSettings.h"
#include "RegistryValues.h"

namespace avtail {

namespace {

constexpr wchar_t kHistoryKey[] = L"Software\\Aargenveldt\\AVTail\\FilterHistory";
constexpr wchar_t kHighlightHistoryKey[] = L"Software\\Aargenveldt\\AVTail\\HighlightHistory";

// Obergrenzen beim Lesen - schuetzen vor einem beschaedigten oder fremd
// geschriebenen Schluessel.
constexpr int kMaxEntriesPerGroup = 1000;
constexpr int kMaxFavorites = 10000;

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

std::optional<FilterGroup> ReadGroup(HKEY key, bool references) {
    FilterGroup group;
    group.id = ReadString(key, L"Id");
    if (references) {
        group.refSet = ReadString(key, L"RefSet");
        if (group.IsReference()) {
            // Phase 14: nur der Verweis - den Inhalt liefert das Original.
            return group.id.empty() ? std::nullopt : std::optional<FilterGroup>(group);
        }
    }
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
// `references`: Favoriten eines Konfigurationssatzes (Phase 14), nicht der
// Verlauf.
std::vector<FilterGroup> LoadGroups(const wchar_t* path, std::size_t maxGroups, bool references = false) {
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
        std::optional<FilterGroup> group = ReadGroup(groupKey, references);
        RegCloseKey(groupKey);
        if (group) {
            groups.push_back(std::move(*group));
        }
    }
    RegCloseKey(root);
    return groups;
}

void SaveGroups(const wchar_t* path, const std::vector<FilterGroup>& groups, bool references = false) {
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
        if (references && group.IsReference()) {
            WriteString(groupKey, L"RefSet", group.refSet);  // Phase 14: nur der Verweis.
            RegCloseKey(groupKey);
            continue;
        }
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

// Die Laenge der Verlaeufe ist eine Konfigurationsoption ([14]).
std::size_t FilterHistoryCapacity() {
    return static_cast<std::size_t>(std::max(0, CurrentSettings().filterHistorySize));
}

std::size_t HighlightHistoryCapacity() {
    return static_cast<std::size_t>(std::max(0, CurrentSettings().highlightHistorySize));
}

std::vector<FilterGroup> LoadFilterHistory() {
    return LoadGroups(kHistoryKey, FilterHistoryCapacity());
}

void SaveFilterHistory(const std::vector<FilterGroup>& groups) { SaveGroups(kHistoryKey, groups); }

std::vector<FilterGroup> LoadHighlightHistory() {
    return LoadGroups(kHighlightHistoryKey, HighlightHistoryCapacity());
}

void SaveHighlightHistory(const std::vector<FilterGroup>& groups) { SaveGroups(kHighlightHistoryKey, groups); }

void UseInHighlightHistory(FilterLibrary& library, const FilterGroup& group) {
    library.history.SetCapacity(HighlightHistoryCapacity());
    library.history.SetEntries(LoadHighlightHistory());
    library.history.Use(group);
    SaveHighlightHistory(library.history.Entries());
}

std::vector<FilterGroup> LoadFilterFavorites(const std::wstring& favoritesKey) {
    return LoadGroups(favoritesKey.c_str(), kMaxFavorites, /*references=*/true);
}

void SaveFilterFavorites(const std::wstring& favoritesKey, const std::vector<FilterGroup>& groups) {
    SaveGroups(favoritesKey.c_str(), groups, /*references=*/true);
}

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

void LoadFilterLibrary(FilterLibrary& library, const std::wstring& favoritesKey) {
    library.history.SetCapacity(FilterHistoryCapacity());
    library.history.SetEntries(LoadFilterHistory());
    library.favorites = LoadFilterFavorites(favoritesKey);
}

void UseInFilterHistory(FilterLibrary& library, const FilterGroup& group) {
    library.history.SetCapacity(FilterHistoryCapacity());
    library.history.SetEntries(LoadFilterHistory());
    library.history.Use(group);
    SaveFilterHistory(library.history.Entries());
}

bool AddToFilterFavorites(FilterLibrary& library, const std::wstring& favoritesKey, FilterGroup group) {
    if (group.id.empty()) {
        group.id = NewFilterGroupId();
    }
    // library.favorites sind die (aufgeloesten) Favoriten des Satzes - frisch
    // gelesen fehlte Referenzen der Inhalt fuer den Dublettenvergleich.
    if (!AddFavorite(library.favorites, group)) {
        return false;
    }
    SaveFilterFavorites(favoritesKey, library.favorites);
    return true;
}

}  // namespace avtail
