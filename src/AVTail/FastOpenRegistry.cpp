#include "FastOpenRegistry.h"

#include <windows.h>

#include <set>
#include <string>

#include "FilterLibraryRegistry.h"
#include "RegistryValues.h"

namespace avtail::reg {

namespace {

constexpr wchar_t kFastOpenKey[] = AVTAIL_REGISTRY_ROOT L"\\FastOpen";

// Obergrenzen beim Lesen - schuetzen vor einem beschaedigten Schluessel.
constexpr std::size_t kMaxGroups = 1000;
constexpr std::size_t kMaxEntries = 10000;

FastOpenEntry ReadEntry(HKEY key) {
    FastOpenEntry entry;
    entry.kind = ReadString(key, L"Kind") == L"Regex" ? FastOpenEntry::Kind::Regex : FastOpenEntry::Kind::Glob;
    entry.pattern = ReadString(key, L"Pattern");
    entry.folder = ReadString(key, L"Folder");
    entry.recursive = ReadFlag(key, L"Recursive");
    entry.view = ReadDword(key, L"View").value_or(1) == 2 ? 2 : 1;  // [17]
    return entry;
}

FastOpenGroup ReadGroup(HKEY key) {
    FastOpenGroup group;
    group.id = ReadString(key, L"Id");
    group.name = ReadString(key, L"Name");
    group.description = ReadString(key, L"Description");
    group.baseFolder = ReadString(key, L"BaseFolder");
    group.enabled = !ValueExists(key, L"Enabled") || ReadFlag(key, L"Enabled");
    HKEY entries = nullptr;
    if (RegOpenKeyExW(key, L"Entries", 0, KEY_READ, &entries) == ERROR_SUCCESS) {
        for (std::size_t i = 0; i < kMaxEntries; ++i) {
            const HKEY sub = OpenSub(entries, i);
            if (!sub) {
                break;
            }
            group.entries.push_back(ReadEntry(sub));
            RegCloseKey(sub);
        }
        RegCloseKey(entries);
    }
    return group;
}

}  // namespace

std::vector<FastOpenGroup> LoadFastOpenGroups() {
    std::vector<FastOpenGroup> groups;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kFastOpenKey, 0, KEY_READ, &root) != ERROR_SUCCESS) {
        return groups;
    }
    std::set<std::wstring> ids;
    for (std::size_t i = 0; i < kMaxGroups; ++i) {
        const HKEY key = OpenSub(root, i);
        if (!key) {
            break;
        }
        FastOpenGroup group = ReadGroup(key);
        RegCloseKey(key);
        if (group.id.empty() || ids.count(group.id) != 0) {
            group.id = NewFilterGroupId();
        }
        ids.insert(group.id);
        groups.push_back(std::move(group));
    }
    RegCloseKey(root);
    return groups;
}

void SaveFastOpenGroups(const std::vector<FastOpenGroup>& groups) {
    RegDeleteTreeW(HKEY_CURRENT_USER, kFastOpenKey);
    const HKEY root = CreateSub(HKEY_CURRENT_USER, kFastOpenKey);
    if (!root) {
        return;
    }
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const FastOpenGroup& group = groups[i];
        const HKEY key = CreateSub(root, std::to_wstring(i));
        if (!key) {
            break;
        }
        WriteString(key, L"Id", group.id);
        WriteString(key, L"Name", group.name);
        WriteString(key, L"Description", group.description);
        WriteString(key, L"BaseFolder", group.baseFolder);
        WriteFlag(key, L"Enabled", group.enabled);
        const HKEY entries = CreateSub(key, L"Entries");
        if (entries) {
            for (std::size_t j = 0; j < group.entries.size(); ++j) {
                const FastOpenEntry& entry = group.entries[j];
                const HKEY sub = CreateSub(entries, std::to_wstring(j));
                if (!sub) {
                    break;
                }
                WriteString(sub, L"Kind", entry.kind == FastOpenEntry::Kind::Regex ? L"Regex" : L"Glob");
                WriteString(sub, L"Pattern", entry.pattern);
                WriteString(sub, L"Folder", entry.folder);
                WriteFlag(sub, L"Recursive", entry.recursive);
                WriteDword(sub, L"View", static_cast<DWORD>(entry.view == 2 ? 2 : 1));
                RegCloseKey(sub);
            }
            RegCloseKey(entries);
        }
        RegCloseKey(key);
    }
    RegCloseKey(root);
}

}  // namespace avtail::reg
