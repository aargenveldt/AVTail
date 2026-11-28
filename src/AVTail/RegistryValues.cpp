#include "RegistryValues.h"

#include "LogText.h"
#include "Logging.h"

namespace avtail {

namespace {

// Schreibfehler bleiben fuer den Benutzer still (wie bisher), aber nicht
// fuer das Log: eine nicht gespeicherte Einstellung ist sonst kaum zu
// erklaeren.
void CheckWrite(LSTATUS status, const wchar_t* name) {
    if (status != ERROR_SUCCESS) {
        AVTAIL_LOG_ERR(L"Registry value " + log::Quote(name ? name : L"") + L" could not be written: " +
                       log::ErrorText(static_cast<DWORD>(status)));
    }
}

}  // namespace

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

std::optional<DWORD> ReadDword(HKEY key, const wchar_t* name) {
    DWORD type = 0;
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &bytes) != ERROR_SUCCESS ||
        type != REG_DWORD) {
        return std::nullopt;
    }
    return value;
}

bool ValueExists(HKEY key, const wchar_t* name) {
    return RegQueryValueExW(key, name, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void WriteString(HKEY key, const wchar_t* name, const std::wstring& value) {
    CheckWrite(RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                              static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))),
               name);
}

void WriteFlag(HKEY key, const wchar_t* name, bool value) {
    const DWORD data = value ? 1 : 0;
    CheckWrite(RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&data), sizeof(data)), name);
}

void WriteDword(HKEY key, const wchar_t* name, DWORD value) {
    CheckWrite(RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)), name);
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
    const LSTATUS status = RegCreateKeyExW(parent, name.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                                           KEY_READ | KEY_WRITE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        AVTAIL_LOG_ERR(L"Registry key " + log::Quote(name) + L" could not be created: " +
                       log::ErrorText(static_cast<DWORD>(status)));
        return nullptr;
    }
    return key;
}

}  // namespace avtail
