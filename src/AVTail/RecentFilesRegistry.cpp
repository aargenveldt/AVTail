#include "RecentFilesRegistry.h"

#include <windows.h>
#include "RegistryValues.h"

namespace avtail::reg {

namespace {

constexpr wchar_t kRecentFilesKey[] = AVTAIL_REGISTRY_ROOT L"\\RecentFiles";

}  // namespace

std::vector<std::wstring> LoadRecentFiles() {
    std::vector<std::wstring> paths;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRecentFilesKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return paths;
    }
    // Werte "0", "1", ... bis zum ersten fehlenden - Reihenfolge ueber die
    // Namen, nicht ueber RegEnumValue (dessen Reihenfolge ist undefiniert).
    for (int index = 0;; ++index) {
        const std::wstring name = std::to_wstring(index);
        DWORD type = 0;
        DWORD bytes = 0;
        if (RegQueryValueExW(key, name.c_str(), nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
            type != REG_SZ) {
            break;
        }
        std::wstring value(bytes / sizeof(wchar_t) + 1, L'\0');
        bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
        if (RegQueryValueExW(key, name.c_str(), nullptr, &type, reinterpret_cast<BYTE*>(value.data()), &bytes) !=
            ERROR_SUCCESS) {
            break;
        }
        value.resize(wcsnlen(value.c_str(), value.size()));  // REG_SZ ist nicht garantiert nullterminiert.
        paths.push_back(std::move(value));
    }
    RegCloseKey(key);
    return paths;
}

void SaveRecentFiles(const std::vector<std::wstring>& paths) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRecentFilesKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    for (std::size_t i = 0; i < paths.size(); ++i) {
        const std::wstring name = std::to_wstring(i);
        RegSetValueExW(key, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(paths[i].c_str()),
                       static_cast<DWORD>((paths[i].size() + 1) * sizeof(wchar_t)));
    }
    // Ueberzaehlige Eintraege einer frueher laengeren Liste entfernen.
    for (std::size_t i = paths.size();; ++i) {
        if (RegDeleteValueW(key, std::to_wstring(i).c_str()) != ERROR_SUCCESS) {
            break;
        }
    }
    RegCloseKey(key);
}

}  // namespace avtail::reg
