#include "HighlightRulesRegistry.h"

#include <windows.h>

#include <optional>

#include "FilterLibraryRegistry.h"
#include "RegistryValues.h"

namespace avtail::reg {

namespace {

// Obergrenze beim Lesen - schuetzt vor einem beschaedigten Schluessel.
constexpr std::size_t kMaxRules = 10000;

std::optional<COLORREF> ReadColor(HKEY key, const wchar_t* name) {
    const std::optional<DWORD> value = ReadDword(key, name);
    if (!value) {
        return std::nullopt;
    }
    return static_cast<COLORREF>(*value & 0x00FFFFFF);
}

void WriteColor(HKEY key, const wchar_t* name, const std::optional<COLORREF>& color) {
    if (color) {
        WriteDword(key, name, *color);
    }
}

std::optional<HighlightRuleEntry> ReadRule(HKEY key) {
    HighlightRuleEntry entry;
    entry.refSet = ReadString(key, L"RefSet");
    if (entry.IsReference()) {
        // Phase 14: nur der Verweis - den Inhalt liefert das Original.
        entry.id = ReadString(key, L"Id");
        if (entry.id.empty()) {
            return std::nullopt;
        }
        return entry;
    }
    HighlightRule& rule = entry.rule;
    rule.pattern = ReadString(key, L"Text");
    if (rule.pattern.empty()) {
        return std::nullopt;  // eine Regel ohne Ausdruck ist unbrauchbar.
    }
    entry.id = ReadString(key, L"Id");
    if (entry.id.empty()) {
        entry.id = NewFilterGroupId();  // [A1]: jede Regel hat eine GUID.
    }
    rule.mode = ReadString(key, L"Mode") == L"Text" ? SearchMode::PlainText : SearchMode::Regex;
    rule.caseInsensitive = ReadFlag(key, L"IgnoreCase");
    rule.wholeWord = ReadFlag(key, L"WholeWord");
    rule.invert = ReadFlag(key, L"Invert");
    rule.highlightAlways = ReadFlag(key, L"HighlightAlways");
    rule.scope = ReadString(key, L"Scope") == L"Matches" ? RuleScope::Matches : RuleScope::WholeLine;
    rule.style.foreground = ReadColor(key, L"Foreground");
    rule.style.background = ReadColor(key, L"Background");
    entry.customForeground = ReadColor(key, L"CustomForeground");
    entry.customBackground = ReadColor(key, L"CustomBackground");
    if (ValueExists(key, L"FontFace")) {
        rule.style.fontFamily = ReadString(key, L"FontFace");
    }
    if (ValueExists(key, L"FontSize")) {
        rule.style.fontSize = ParseFontSizeText(ReadString(key, L"FontSize"));
    }
    if (const std::optional<DWORD> decoration = ReadDword(key, L"Decoration")) {
        rule.style.decoration = static_cast<Decoration>(*decoration & 0x3F);
    }
    return entry;
}

}  // namespace

std::vector<HighlightRuleEntry> LoadHighlightRules(const std::wstring& keyPath) {
    std::vector<HighlightRuleEntry> entries;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, KEY_READ, &root) != ERROR_SUCCESS) {
        return entries;
    }
    // "0", "1", ... bis zum ersten fehlenden - Reihenfolge ueber die Namen,
    // nicht ueber RegEnumKeyEx (dessen Reihenfolge ist undefiniert).
    for (std::size_t i = 0; i < kMaxRules; ++i) {
        const HKEY key = OpenSub(root, i);
        if (!key) {
            break;
        }
        std::optional<HighlightRuleEntry> entry = ReadRule(key);
        RegCloseKey(key);
        if (entry) {
            entries.push_back(std::move(*entry));
        }
    }
    RegCloseKey(root);
    return entries;
}

void SaveHighlightRules(const std::wstring& keyPath, const std::vector<HighlightRuleEntry>& entries) {
    // Komplett neu schreiben: ueberzaehlige Regeln einer frueher laengeren
    // Liste verschwinden so mit. Der Schluessel bleibt auch leer bestehen.
    RegDeleteTreeW(HKEY_CURRENT_USER, keyPath.c_str());
    const HKEY root = CreateSub(HKEY_CURRENT_USER, keyPath);
    if (!root) {
        return;
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const HighlightRuleEntry& entry = entries[i];
        const HighlightRule& rule = entry.rule;
        const HKEY key = CreateSub(root, std::to_wstring(i));
        if (!key) {
            break;
        }
        WriteString(key, L"Id", entry.id);
        if (entry.IsReference()) {
            WriteString(key, L"RefSet", entry.refSet);  // Phase 14: nur der Verweis.
            RegCloseKey(key);
            continue;
        }
        WriteString(key, L"Text", rule.pattern);
        WriteString(key, L"Mode", rule.mode == SearchMode::PlainText ? L"Text" : L"Regex");
        WriteFlag(key, L"IgnoreCase", rule.caseInsensitive);
        WriteFlag(key, L"WholeWord", rule.wholeWord);
        WriteFlag(key, L"Invert", rule.invert);
        WriteFlag(key, L"HighlightAlways", rule.highlightAlways);
        WriteString(key, L"Scope", rule.scope == RuleScope::Matches ? L"Matches" : L"WholeLine");
        WriteColor(key, L"Foreground", rule.style.foreground);
        WriteColor(key, L"Background", rule.style.background);
        WriteColor(key, L"CustomForeground", entry.customForeground);
        WriteColor(key, L"CustomBackground", entry.customBackground);
        if (rule.style.fontFamily) {
            WriteString(key, L"FontFace", *rule.style.fontFamily);
        }
        if (rule.style.fontSize) {
            WriteString(key, L"FontSize", FontSizeText(*rule.style.fontSize));
        }
        if (rule.style.decoration) {
            WriteDword(key, L"Decoration", static_cast<DWORD>(*rule.style.decoration));
        }
        RegCloseKey(key);
    }
    RegCloseKey(root);
}

}  // namespace avtail::reg
