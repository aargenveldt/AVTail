#include "SettingsModel.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>

namespace avtail {

namespace {

std::wstring Lower(const std::wstring& text) {
    if (text.empty()) {
        return text;
    }
    std::wstring result(text);
    // Sprachneutral wie die uebrigen Vergleiche ohne Gross-/Kleinschreibung.
    LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, text.c_str(), static_cast<int>(text.size()), result.data(),
                  static_cast<int>(result.size()), nullptr, nullptr, 0);
    return result;
}

std::wstring Trim(const std::wstring& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::iswspace(text[begin])) {
        ++begin;
    }
    while (end > begin && std::iswspace(text[end - 1])) {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool EqualsIgnoreCase(const std::wstring& a, const wchar_t* b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b, -1, TRUE) == CSTR_EQUAL;
}

struct ItemInfo {
    ToolbarItem item;
    const wchar_t* name;
    ToolbarItemKind kind;
};

constexpr ItemInfo kItems[] = {
    {ToolbarItem::Open, L"Open", ToolbarItemKind::Button},
    {ToolbarItem::Close, L"Close", ToolbarItemKind::Button},
    {ToolbarItem::FollowTail, L"FollowTail", ToolbarItemKind::Button},
    {ToolbarItem::Filter, L"Filter", ToolbarItemKind::Button},
    {ToolbarItem::WordWrap, L"WordWrap", ToolbarItemKind::Button},
    {ToolbarItem::Highlighting, L"Highlighting", ToolbarItemKind::Button},
    {ToolbarItem::ConfigSet, L"ConfigSet", ToolbarItemKind::Combo},
    {ToolbarItem::Encoding, L"Encoding", ToolbarItemKind::Combo},
    {ToolbarItem::FontFace, L"FontFace", ToolbarItemKind::Combo},
    {ToolbarItem::FontSize, L"FontSize", ToolbarItemKind::Combo},
    {ToolbarItem::FontBigger, L"FontBigger", ToolbarItemKind::Button},
    {ToolbarItem::FontSmaller, L"FontSmaller", ToolbarItemKind::Button},
    {ToolbarItem::SpacingBigger, L"SpacingBigger", ToolbarItemKind::Button},
    {ToolbarItem::SpacingSmaller, L"SpacingSmaller", ToolbarItemKind::Button},
    {ToolbarItem::Reset, L"Reset", ToolbarItemKind::Button},
    {ToolbarItem::SpecialChars, L"SpecialChars", ToolbarItemKind::Button},
    {ToolbarItem::Path, L"Path", ToolbarItemKind::Path},
};

constexpr wchar_t kSeparatorName[] = L"|";
constexpr wchar_t kEmptyLayoutName[] = L"none";

}  // namespace

// --- Suchfilter --------------------------------------------------------------

std::vector<std::wstring> SearchTerms(const std::wstring& query, SettingsSearchMode mode) {
    std::vector<std::wstring> terms;
    if (mode == SettingsSearchMode::Exact) {
        // Die exakte Phrase - auch mit Leerzeichen am Rand? Nein: die zaehlen
        // nicht, sonst faende "Welt " nichts am Textende.
        const std::wstring trimmed = Trim(query);
        if (!trimmed.empty()) {
            terms.push_back(Lower(trimmed));
        }
        return terms;
    }
    std::size_t pos = 0;
    while (pos < query.size()) {
        while (pos < query.size() && std::iswspace(query[pos])) {
            ++pos;
        }
        std::size_t end = pos;
        while (end < query.size() && !std::iswspace(query[end])) {
            ++end;
        }
        if (end > pos) {
            std::wstring term = Lower(query.substr(pos, end - pos));
            if (std::find(terms.begin(), terms.end(), term) == terms.end()) {
                terms.push_back(std::move(term));
            }
        }
        pos = end;
    }
    return terms;
}

bool SearchMatches(const std::wstring& text, const std::vector<std::wstring>& terms, SettingsSearchMode mode) {
    if (terms.empty()) {
        return true;
    }
    const std::wstring lower = Lower(text);
    if (mode == SettingsSearchMode::AllWords) {
        return std::all_of(terms.begin(), terms.end(),
                           [&](const std::wstring& term) { return lower.find(term) != std::wstring::npos; });
    }
    return std::any_of(terms.begin(), terms.end(),
                       [&](const std::wstring& term) { return lower.find(term) != std::wstring::npos; });
}

const wchar_t* SearchModeName(SettingsSearchMode mode) {
    switch (mode) {
        case SettingsSearchMode::AllWords: return L"all";
        case SettingsSearchMode::Exact: return L"exact";
        case SettingsSearchMode::AnyWord: break;
    }
    return L"any";
}

std::optional<SettingsSearchMode> ParseSearchMode(const std::wstring& text) {
    for (SettingsSearchMode mode : {SettingsSearchMode::AnyWord, SettingsSearchMode::AllWords, SettingsSearchMode::Exact}) {
        if (EqualsIgnoreCase(Trim(text), SearchModeName(mode))) {
            return mode;
        }
    }
    return std::nullopt;
}

// --- Zahlen und Farben ---------------------------------------------------------

std::optional<std::int64_t> ParseIntInRange(const std::wstring& text, std::int64_t minValue, std::int64_t maxValue) {
    const std::wstring trimmed = Trim(text);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    std::size_t pos = 0;
    const bool negative = trimmed[0] == L'-';
    if (negative) {
        pos = 1;
    }
    if (pos >= trimmed.size() || trimmed.size() - pos > 18) {
        return std::nullopt;
    }
    std::int64_t value = 0;
    for (; pos < trimmed.size(); ++pos) {
        const wchar_t c = trimmed[pos];
        if (c < L'0' || c > L'9') {
            return std::nullopt;
        }
        value = value * 10 + (c - L'0');
    }
    if (negative) {
        value = -value;
    }
    if (value < minValue || value > maxValue) {
        return std::nullopt;
    }
    return value;
}

std::optional<std::uint32_t> ParseColorText(const std::wstring& text) {
    const std::wstring trimmed = Trim(text);
    if (trimmed.size() != 7 || trimmed[0] != L'#') {
        return std::nullopt;
    }
    std::uint32_t rgb = 0;
    for (std::size_t i = 1; i < trimmed.size(); ++i) {
        const wchar_t c = static_cast<wchar_t>(std::towlower(trimmed[i]));
        int digit = 0;
        if (c >= L'0' && c <= L'9') {
            digit = c - L'0';
        } else if (c >= L'a' && c <= L'f') {
            digit = 10 + (c - L'a');
        } else {
            return std::nullopt;
        }
        rgb = rgb * 16 + static_cast<std::uint32_t>(digit);
    }
    const std::uint32_t r = (rgb >> 16) & 0xFF;
    const std::uint32_t g = (rgb >> 8) & 0xFF;
    const std::uint32_t b = rgb & 0xFF;
    return r | (g << 8) | (b << 16);
}

std::wstring ColorText(std::uint32_t colorRef) {
    wchar_t buffer[8] = {};
    swprintf_s(buffer, L"#%02X%02X%02X", colorRef & 0xFF, (colorRef >> 8) & 0xFF, (colorRef >> 16) & 0xFF);
    return buffer;
}

// --- Symbolleiste ---------------------------------------------------------------

ToolbarItemKind KindOf(ToolbarItem item) {
    for (const ItemInfo& info : kItems) {
        if (info.item == item) {
            return info.kind;
        }
    }
    return ToolbarItemKind::Separator;
}

const std::vector<ToolbarItem>& AllToolbarItems() {
    static const std::vector<ToolbarItem> items = [] {
        std::vector<ToolbarItem> result;
        for (const ItemInfo& info : kItems) {
            result.push_back(info.item);
        }
        return result;
    }();
    return items;
}

const wchar_t* ToolbarItemName(ToolbarItem item) {
    for (const ItemInfo& info : kItems) {
        if (info.item == item) {
            return info.name;
        }
    }
    return kSeparatorName;
}

std::optional<ToolbarItem> ParseToolbarItemName(const std::wstring& name) {
    const std::wstring trimmed = Trim(name);
    if (trimmed == kSeparatorName) {
        return ToolbarItem::Separator;
    }
    for (const ItemInfo& info : kItems) {
        if (EqualsIgnoreCase(trimmed, info.name)) {
            return info.item;
        }
    }
    return std::nullopt;
}

const wchar_t* ButtonLabelName(ButtonLabel label) {
    switch (label) {
        case ButtonLabel::Icon: return L"icon";
        case ButtonLabel::Text: return L"text";
        case ButtonLabel::IconAndText: break;
    }
    return L"both";
}

std::optional<ButtonLabel> ParseButtonLabel(const std::wstring& text) {
    for (ButtonLabel label : {ButtonLabel::Icon, ButtonLabel::Text, ButtonLabel::IconAndText}) {
        if (EqualsIgnoreCase(Trim(text), ButtonLabelName(label))) {
            return label;
        }
    }
    return std::nullopt;
}

ButtonLabel NextButtonLabel(ButtonLabel label) {
    switch (label) {
        case ButtonLabel::Icon: return ButtonLabel::Text;
        case ButtonLabel::Text: return ButtonLabel::IconAndText;
        case ButtonLabel::IconAndText: break;
    }
    return ButtonLabel::Icon;
}

bool ToolbarEntry::operator==(const ToolbarEntry& other) const {
    if (item != other.item) {
        return false;
    }
    switch (KindOf(item)) {
        case ToolbarItemKind::Button: return label == other.label;
        case ToolbarItemKind::Path: return spring == other.spring && (spring || widthPx == other.widthPx);
        default: return true;
    }
}

ToolbarLayout DefaultToolbarLayout() {
    auto button = [](ToolbarItem item, ButtonLabel label) {
        ToolbarEntry entry;
        entry.item = item;
        entry.label = label;
        return entry;
    };
    auto plain = [](ToolbarItem item) {
        ToolbarEntry entry;
        entry.item = item;
        return entry;
    };
    const ToolbarEntry separator = plain(ToolbarItem::Separator);
    return {
        button(ToolbarItem::Open, ButtonLabel::IconAndText),
        button(ToolbarItem::Close, ButtonLabel::IconAndText),
        separator,
        button(ToolbarItem::FollowTail, ButtonLabel::IconAndText),
        separator,
        button(ToolbarItem::Filter, ButtonLabel::IconAndText),
        button(ToolbarItem::Highlighting, ButtonLabel::IconAndText),
        separator,
        plain(ToolbarItem::ConfigSet),
        plain(ToolbarItem::Encoding),
        button(ToolbarItem::WordWrap, ButtonLabel::Icon),
        button(ToolbarItem::SpecialChars, ButtonLabel::Icon),
        button(ToolbarItem::FontBigger, ButtonLabel::Icon),
        button(ToolbarItem::FontSmaller, ButtonLabel::Icon),
        button(ToolbarItem::SpacingBigger, ButtonLabel::Icon),
        button(ToolbarItem::SpacingSmaller, ButtonLabel::Icon),
        button(ToolbarItem::Reset, ButtonLabel::Icon),
        separator,
        plain(ToolbarItem::Path),
    };
}

std::wstring SerializeToolbarLayout(const ToolbarLayout& layout) {
    if (layout.empty()) {
        return kEmptyLayoutName;  // leer gespeichert hiesse "Standard".
    }
    std::wstring text;
    for (const ToolbarEntry& entry : layout) {
        if (!text.empty()) {
            text += L';';
        }
        text += ToolbarItemName(entry.item);
        switch (KindOf(entry.item)) {
            case ToolbarItemKind::Button:
                text += L':';
                text += ButtonLabelName(entry.label);
                break;
            case ToolbarItemKind::Path:
                text += L':';
                text += entry.spring ? std::wstring(L"spring") : std::to_wstring(entry.widthPx);
                break;
            default:
                break;
        }
    }
    return text;
}

std::optional<ToolbarLayout> ParseToolbarLayout(const std::wstring& text) {
    ToolbarLayout layout;
    if (EqualsIgnoreCase(Trim(text), kEmptyLayoutName)) {
        return layout;
    }
    bool any = false;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find(L';', pos);
        if (end == std::wstring::npos) {
            end = text.size();
        }
        const std::wstring part = text.substr(pos, end - pos);
        pos = end + 1;
        if (Trim(part).empty()) {
            continue;
        }
        const std::size_t colon = part.find(L':');
        const std::wstring name = colon == std::wstring::npos ? part : part.substr(0, colon);
        const std::wstring option = colon == std::wstring::npos ? std::wstring() : part.substr(colon + 1);
        const std::optional<ToolbarItem> item = ParseToolbarItemName(name);
        if (!item) {
            continue;
        }
        any = true;
        if (*item != ToolbarItem::Separator &&
            std::any_of(layout.begin(), layout.end(), [&](const ToolbarEntry& e) { return e.item == *item; })) {
            continue;
        }
        ToolbarEntry entry;
        entry.item = *item;
        if (KindOf(*item) == ToolbarItemKind::Button) {
            entry.label = ParseButtonLabel(option).value_or(ButtonLabel::IconAndText);
        } else if (KindOf(*item) == ToolbarItemKind::Path) {
            if (const auto width = ParseIntInRange(option, kMinPathWidthPx, kMaxPathWidthPx)) {
                entry.spring = false;
                entry.widthPx = static_cast<int>(*width);
            }
        }
        layout.push_back(entry);
    }
    if (!any) {
        return std::nullopt;
    }
    return layout;
}

std::vector<ToolbarItem> ToolbarPool(const ToolbarLayout& layout) {
    std::vector<ToolbarItem> pool;
    for (ToolbarItem item : AllToolbarItems()) {
        if (std::none_of(layout.begin(), layout.end(), [&](const ToolbarEntry& e) { return e.item == item; })) {
            pool.push_back(item);
        }
    }
    return pool;
}

}  // namespace avtail
