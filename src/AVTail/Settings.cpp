#include "Settings.h"

#include <windows.h>

#include <string>

#include "Logging.h"

namespace avtail {

namespace {

constexpr wchar_t kSettingsKey[] = L"Software\\Aargenveldt\\AVTail\\Settings";
constexpr wchar_t kTabPositionValue[] = L"TabPosition";
constexpr wchar_t kOpenKey[] = L"Software\\Aargenveldt\\AVTail\\Open";

struct PositionName {
    TabStrip::Position position;
    const wchar_t* name;
};
constexpr PositionName kPositionNames[] = {
    {TabStrip::Position::Top, L"Top"},
    {TabStrip::Position::Bottom, L"Bottom"},
    {TabStrip::Position::Left, L"Left"},
    {TabStrip::Position::Right, L"Right"},
};

}  // namespace

TabStrip::Position LoadTabPosition() {
    wchar_t value[32] = {};
    DWORD bytes = sizeof(value) - sizeof(wchar_t);  // Platz fuer die Nullterminierung lassen.
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, kTabPositionValue, RRF_RT_REG_SZ, &type, value, &bytes) !=
        ERROR_SUCCESS) {
        return TabStrip::Position::Top;  // [12]: Standard, auch ohne gespeicherten Wert.
    }
    for (const PositionName& entry : kPositionNames) {
        if (CompareStringOrdinal(value, -1, entry.name, -1, TRUE) == CSTR_EQUAL) {
            return entry.position;
        }
    }
    return TabStrip::Position::Top;
}

void SaveTabPosition(TabStrip::Position position) {
    for (const PositionName& entry : kPositionNames) {
        if (entry.position == position) {
            const std::wstring name = entry.name;
            RegSetKeyValueW(HKEY_CURRENT_USER, kSettingsKey, kTabPositionValue, REG_SZ, name.c_str(),
                            static_cast<DWORD>((name.size() + 1) * sizeof(wchar_t)));
            return;
        }
    }
}

OpenSettings LoadOpenSettings() {
    OpenSettings settings;
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kOpenKey, L"AskForDuplicates", RRF_RT_REG_DWORD, nullptr, &value, &bytes) ==
        ERROR_SUCCESS) {
        settings.askForDuplicates = value != 0;
    }
    bytes = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kOpenKey, L"ConfirmThreshold", RRF_RT_REG_DWORD, nullptr, &value, &bytes) ==
        ERROR_SUCCESS) {
        settings.confirmThreshold = value;
    }
    AVTAIL_LOG_DBG(std::wstring(L"Open settings: ask for duplicates ") + (settings.askForDuplicates ? L"on" : L"off") +
                   L", confirm threshold " + std::to_wstring(settings.confirmThreshold));
    return settings;
}

}  // namespace avtail
