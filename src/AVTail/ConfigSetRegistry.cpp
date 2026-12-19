#include "ConfigSetRegistry.h"

#include <windows.h>

#include <cwchar>
#include <iterator>
#include <set>

#include "FilterLibraryRegistry.h"
#include "HighlightRulesRegistry.h"
#include "Logging.h"
#include "RegistryValues.h"

namespace avtail::reg {

namespace {

constexpr const wchar_t* kRootKey = kRegistryRootKey;
constexpr wchar_t kSetsKey[] = AVTAIL_REGISTRY_ROOT L"\\ConfigSets";
// Vor Phase 13.
constexpr wchar_t kOldRulesKey[] = AVTAIL_REGISTRY_ROOT L"\\HighlightRules\\[default]";
constexpr wchar_t kOldRulesParentKey[] = AVTAIL_REGISTRY_ROOT L"\\HighlightRules";
constexpr wchar_t kOldFavoritesKey[] = AVTAIL_REGISTRY_ROOT L"\\FilterFavorites\\[default]";
constexpr wchar_t kOldFavoritesParentKey[] = AVTAIL_REGISTRY_ROOT L"\\FilterFavorites";

// Obergrenze beim Lesen - schuetzt vor einem beschaedigten Schluessel.
constexpr std::size_t kMaxSets = 1000;

bool KeyExists(const std::wstring& path) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(key);
    return true;
}

// Uebernimmt einen Schluessel von vor Phase 13: lesen und im neuen Schema
// schreiben (gleiches Format), dann loeschen - nur, wenn `to` noch fehlt.
template <typename Load, typename Save>
void MoveOldKey(const wchar_t* from, const std::wstring& to, Load load, Save save) {
    if (!KeyExists(from)) {
        return;
    }
    if (!KeyExists(to)) {
        save(to, load(std::wstring(from)));
        if (!KeyExists(to)) {
            AVTAIL_LOG_ERR(L"Registry migration failed, old key kept: " + std::wstring(from) + L" -> " + to);
            return;  // nicht geschrieben (keine Rechte) - alte Daten behalten.
        }
        AVTAIL_LOG_INF(L"Registry key migrated: " + std::wstring(from) + L" -> " + to);
    } else {
        AVTAIL_LOG_INF(L"Old registry key removed, new key already exists: " + std::wstring(from));
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, from);
    RegDeleteKeyW(HKEY_CURRENT_USER, from);
}

std::optional<COLORREF> ReadColor(HKEY key, const wchar_t* name) {
    const std::optional<DWORD> value = ReadDword(key, name);
    if (!value) {
        return std::nullopt;
    }
    return static_cast<COLORREF>(*value & 0x00FFFFFF);
}

std::vector<std::wstring> ReadMultiString(HKEY key, const wchar_t* name) {
    std::vector<std::wstring> values;
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS || type != REG_MULTI_SZ) {
        return values;
    }
    std::wstring data(bytes / sizeof(wchar_t) + 2, L'\0');
    bytes = static_cast<DWORD>(data.size() * sizeof(wchar_t));
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(data.data()), &bytes) !=
        ERROR_SUCCESS) {
        return values;
    }
    std::size_t start = 0;
    while (start < data.size() && data[start] != L'\0') {
        const std::size_t end = data.find(L'\0', start);
        values.push_back(data.substr(start, end - start));
        start = end + 1;
    }
    return values;
}

void WriteMultiString(HKEY key, const wchar_t* name, const std::vector<std::wstring>& values) {
    std::wstring data;
    for (const std::wstring& value : values) {
        data += value;
        data += L'\0';
    }
    data += L'\0';
    RegSetValueExW(key, name, 0, REG_MULTI_SZ, reinterpret_cast<const BYTE*>(data.c_str()),
                   static_cast<DWORD>(data.size() * sizeof(wchar_t)));
}

ConfigSet ReadSet(HKEY key, const std::wstring& id) {
    ConfigSet set;
    set.id = id;
    set.description = ReadString(key, L"Description");
    if (set.IsDefault()) {
        set.name = kDefaultConfigSetId;
    } else {
        set.name = ReadString(key, L"Name");
        set.visible = !ValueExists(key, L"Visible") || ReadFlag(key, L"Visible");
        set.patternEnabled = ReadFlag(key, L"PatternEnabled");
        set.patternMode = ReadString(key, L"PatternMode") == L"Regex" ? PatternMode::Regex : PatternMode::Glob;
        set.pattern = ReadString(key, L"Pattern");
        DisplayDefaults& display = set.display;
        if (ValueExists(key, L"FontFace")) {
            display.fontFace = ReadString(key, L"FontFace");
        }
        if (const std::optional<DWORD> size = ReadDword(key, L"FontSize")) {
            if (*size >= 4 && *size <= 99) {
                display.fontPointSize = static_cast<int>(*size);
            }
        }
        if (const std::optional<DWORD> decoration = ReadDword(key, L"Decoration")) {
            display.decoration = static_cast<Decoration>(*decoration & 0x3F);
        }
        display.foreground = ReadColor(key, L"Foreground");
        display.background = ReadColor(key, L"Background");
        if (ValueExists(key, L"Encoding")) {
            display.encoding = ParseEncodingChoice(ReadString(key, L"Encoding"));
        }
        // [24] Phase 2
        if (ValueExists(key, L"ControlChars")) {
            display.controlChars = specialchars::ParseModeName(ReadString(key, L"ControlChars"));
        }
        if (ValueExists(key, L"ControlCharReplacement")) {
            const std::wstring replacement = ReadString(key, L"ControlCharReplacement");
            if (specialchars::IsValidReplacement(replacement)) {
                display.controlCharReplacement = replacement;
            }
        }
        auto optionalFlag = [key](const wchar_t* name) -> std::optional<bool> {
            return ValueExists(key, name) ? std::optional<bool>(ReadFlag(key, name)) : std::nullopt;
        };
        display.showUnicodeFormatChars = optionalFlag(L"ShowUnicodeFormatChars");
        display.showTabArrows = optionalFlag(L"ShowTabArrows");
        display.showLineEnds = optionalFlag(L"ShowLineEnds");
    }
    set.rules = LoadHighlightRules(ConfigSetRulesKey(id));
    set.favorites = LoadFilterFavorites(ConfigSetFavoritesKey(id));
    return set;
}

void WriteSet(const ConfigSet& set) {
    const std::wstring path = ConfigSetKey(set.id);
    RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
    const HKEY key = CreateSub(HKEY_CURRENT_USER, path);
    if (!key) {
        return;
    }
    WriteString(key, L"Description", set.description);
    if (!set.IsDefault()) {
        WriteString(key, L"Name", set.name);
        WriteFlag(key, L"Visible", set.visible);
        WriteFlag(key, L"PatternEnabled", set.patternEnabled);
        WriteString(key, L"PatternMode", set.patternMode == PatternMode::Regex ? L"Regex" : L"Glob");
        WriteString(key, L"Pattern", set.pattern);
        const DisplayDefaults& display = set.display;
        if (display.fontFace) {
            WriteString(key, L"FontFace", *display.fontFace);
        }
        if (display.fontPointSize) {
            WriteDword(key, L"FontSize", static_cast<DWORD>(*display.fontPointSize));
        }
        if (display.decoration) {
            WriteDword(key, L"Decoration", static_cast<DWORD>(*display.decoration));
        }
        if (display.foreground) {
            WriteDword(key, L"Foreground", *display.foreground);
        }
        if (display.background) {
            WriteDword(key, L"Background", *display.background);
        }
        if (display.encoding) {
            WriteString(key, L"Encoding", EncodingChoiceLabel(*display.encoding));
        }
        if (display.controlChars) {
            WriteString(key, L"ControlChars", specialchars::ModeName(*display.controlChars));
        }
        if (display.controlCharReplacement) {
            WriteString(key, L"ControlCharReplacement", *display.controlCharReplacement);
        }
        if (display.showUnicodeFormatChars) {
            WriteFlag(key, L"ShowUnicodeFormatChars", *display.showUnicodeFormatChars);
        }
        if (display.showTabArrows) {
            WriteFlag(key, L"ShowTabArrows", *display.showTabArrows);
        }
        if (display.showLineEnds) {
            WriteFlag(key, L"ShowLineEnds", *display.showLineEnds);
        }
    }
    RegCloseKey(key);
    SaveHighlightRules(ConfigSetRulesKey(set.id), set.rules);
    SaveFilterFavorites(ConfigSetFavoritesKey(set.id), set.favorites);
}

std::vector<std::wstring> SubkeyNames(HKEY key) {
    std::vector<std::wstring> names;
    for (DWORD index = 0; index < kMaxSets + 1; ++index) {
        wchar_t name[256]{};
        DWORD length = static_cast<DWORD>(std::size(name));
        if (RegEnumKeyExW(key, index, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
            break;
        }
        names.emplace_back(name, length);
    }
    return names;
}

}  // namespace

std::wstring ConfigSetKey(const std::wstring& id) { return std::wstring(kSetsKey) + L"\\" + id; }

std::wstring ConfigSetRulesKey(const std::wstring& id) { return ConfigSetKey(id) + L"\\HighlightRules"; }

std::wstring ConfigSetFavoritesKey(const std::wstring& id) { return ConfigSetKey(id) + L"\\FilterFavorites"; }

void MigrateConfigSetRegistry() {
    MoveOldKey(kOldRulesKey, ConfigSetRulesKey(kDefaultConfigSetId), LoadHighlightRules, SaveHighlightRules);
    MoveOldKey(kOldFavoritesKey, ConfigSetFavoritesKey(kDefaultConfigSetId), LoadFilterFavorites,
               SaveFilterFavorites);
    // Die Elternschluessel nur, wenn sie leer sind (RegDeleteKey loescht
    // keinen Schluessel mit Unterschluesseln).
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRootKey, 0, KEY_READ | KEY_WRITE, &root) == ERROR_SUCCESS) {
        for (const wchar_t* parent : {kOldRulesParentKey, kOldFavoritesParentKey}) {
            const wchar_t* name = parent + std::wcslen(kRootKey) + 1;
            HKEY key = nullptr;
            if (RegOpenKeyExW(root, name, 0, KEY_READ, &key) == ERROR_SUCCESS) {
                const bool empty = SubkeyNames(key).empty();
                RegCloseKey(key);
                if (empty) {
                    RegDeleteKeyW(root, name);
                }
            }
        }
        RegCloseKey(root);
    }
}

std::vector<ConfigSet> LoadConfigSets() {
    MigrateConfigSetRegistry();
    std::vector<ConfigSet> sets;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSetsKey, 0, KEY_READ, &root) != ERROR_SUCCESS) {
        sets.push_back(MakeDefaultConfigSet());
        return sets;
    }
    std::vector<std::wstring> order = ReadMultiString(root, L"Order");
    // Saetze, die (z.B. nach einem Abbruch) in Order fehlen, ans Ende.
    const std::vector<std::wstring> present = SubkeyNames(root);
    const std::set<std::wstring> ordered(order.begin(), order.end());
    for (const std::wstring& name : present) {
        if (ordered.count(name) == 0) {
            order.push_back(name);
        }
    }
    const std::set<std::wstring> existing(present.begin(), present.end());
    sets.push_back(MakeDefaultConfigSet());
    std::set<std::wstring> seen = {kDefaultConfigSetId};
    for (const std::wstring& id : order) {
        if (sets.size() > kMaxSets || seen.count(id) != 0 || existing.count(id) == 0) {
            continue;
        }
        seen.insert(id);
        HKEY key = nullptr;
        if (RegOpenKeyExW(root, id.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
            continue;
        }
        ConfigSet set = ReadSet(key, id);
        RegCloseKey(key);
        if (!set.name.empty()) {
            sets.push_back(std::move(set));
        }
    }
    HKEY defaultKey = nullptr;
    if (RegOpenKeyExW(root, kDefaultConfigSetId, 0, KEY_READ, &defaultKey) == ERROR_SUCCESS) {
        sets.front() = ReadSet(defaultKey, kDefaultConfigSetId);
        RegCloseKey(defaultKey);
    }
    RegCloseKey(root);
    return sets;
}

void SaveConfigSets(const std::vector<ConfigSet>& sets) {
    const HKEY root = CreateSub(HKEY_CURRENT_USER, kSetsKey);
    if (!root) {
        return;
    }
    std::set<std::wstring> kept;
    std::vector<std::wstring> order;
    for (const ConfigSet& set : sets) {
        kept.insert(set.id);
        if (!set.IsDefault()) {
            order.push_back(set.id);
        }
        WriteSet(set);
    }
    WriteMultiString(root, L"Order", order);
    for (const std::wstring& name : SubkeyNames(root)) {
        if (kept.count(name) == 0) {
            RegDeleteTreeW(root, name.c_str());
            RegDeleteKeyW(root, name.c_str());
        }
    }
    RegCloseKey(root);
}

}  // namespace avtail::reg
