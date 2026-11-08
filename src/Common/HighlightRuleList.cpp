#include "HighlightRuleList.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <map>

namespace avtail {

const std::vector<NamedColor>& NamedHighlightColors() {
    // [12] Phase 10: Black, White, Red, Green, Blue, Yellow, Cyan, Magenta,
    // die dunklen Fassungen und Gray1 (dunkel) bis Gray7 (hell) in
    // gleichmaessigen Stufen.
    static const std::vector<NamedColor> colors = {
        {L"Black", RGB(0, 0, 0)},           {L"White", RGB(255, 255, 255)},
        {L"Red", RGB(255, 0, 0)},           {L"Green", RGB(0, 255, 0)},
        {L"Blue", RGB(0, 0, 255)},          {L"Yellow", RGB(255, 255, 0)},
        {L"Cyan", RGB(0, 255, 255)},        {L"Magenta", RGB(255, 0, 255)},
        {L"Dark Red", RGB(128, 0, 0)},      {L"Dark Green", RGB(0, 128, 0)},
        {L"Dark Blue", RGB(0, 0, 128)},     {L"Dark Yellow", RGB(128, 128, 0)},
        {L"Dark Cyan", RGB(0, 128, 128)},   {L"Dark Magenta", RGB(128, 0, 128)},
        {L"Gray1", RGB(32, 32, 32)},        {L"Gray2", RGB(64, 64, 64)},
        {L"Gray3", RGB(96, 96, 96)},        {L"Gray4", RGB(128, 128, 128)},
        {L"Gray5", RGB(160, 160, 160)},     {L"Gray6", RGB(192, 192, 192)},
        {L"Gray7", RGB(224, 224, 224)},
    };
    return colors;
}

int FindNamedColor(COLORREF color) {
    const std::vector<NamedColor>& colors = NamedHighlightColors();
    for (std::size_t i = 0; i < colors.size(); ++i) {
        if (colors[i].color == color) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::wstring FontSizeText(const FontSizeSpec& size) {
    if (size.kind == FontSizeSpec::Kind::RelativeSteps) {
        const int percent = size.relativeSteps * 10;
        return (percent > 0 ? L"+" : L"") + std::to_wstring(percent) + L"%";
    }
    const float points = size.absolutePoints;
    if (std::floor(points) == points) {
        return std::to_wstring(static_cast<int>(points));
    }
    wchar_t text[32]{};
    std::swprintf(text, 32, L"%.1f", static_cast<double>(points));
    return text;
}

std::optional<FontSizeSpec> ParseFontSizeText(const std::wstring& raw) {
    std::wstring text;
    for (wchar_t c : raw) {
        if (!std::iswspace(c)) {
            text.push_back(c);
        }
    }
    if (text.empty()) {
        return std::nullopt;
    }
    if (text.back() == L'%') {
        text.pop_back();
        if (text.empty() || (text[0] != L'+' && text[0] != L'-')) {
            return std::nullopt;
        }
        const wchar_t* begin = text.c_str() + 1;
        wchar_t* end = nullptr;
        const long percent = std::wcstol(begin, &end, 10);
        if (end == begin || *end != L'\0' || percent % 10 != 0 || percent < 10 || percent > 30) {
            return std::nullopt;
        }
        FontSizeSpec size;
        size.kind = FontSizeSpec::Kind::RelativeSteps;
        size.relativeSteps = static_cast<int>(percent / 10) * (text[0] == L'-' ? -1 : 1);
        return size;
    }
    wchar_t* end = nullptr;
    const double points = std::wcstod(text.c_str(), &end);
    if (end == text.c_str() || *end != L'\0' || !(points >= 4.0 && points <= 99.0)) {
        return std::nullopt;
    }
    FontSizeSpec size;
    size.kind = FontSizeSpec::Kind::Absolute;
    size.absolutePoints = static_cast<float>(std::round(points * 2.0) / 2.0);  // halbe Punkte.
    return size;
}

std::vector<std::wstring> FontSizeChoices() {
    return {L"+10%", L"+20%", L"+30%", L"-10%", L"-20%", L"-30%", L"8",  L"9",  L"10", L"11", L"12",
            L"14",   L"16",   L"18",   L"20",   L"22",   L"24",   L"26", L"28", L"36", L"48", L"72"};
}

bool SameHighlightRule(const HighlightRule& a, const HighlightRule& b) {
    const HighlightStyle& x = a.style;
    const HighlightStyle& y = b.style;
    return a.scope == b.scope && a.mode == b.mode && a.pattern == b.pattern &&
           a.caseInsensitive == b.caseInsensitive && a.wholeWord == b.wholeWord && a.invert == b.invert &&
           a.highlightAlways == b.highlightAlways && x.foreground == y.foreground &&
           x.background == y.background && x.fontFamily == y.fontFamily && x.fontSize == y.fontSize &&
           x.decoration == y.decoration;
}

bool HighlightRuleEntry::SameContent(const HighlightRuleEntry& other) const {
    return SameHighlightRule(rule, other.rule) && customForeground == other.customForeground &&
           customBackground == other.customBackground;
}

void HighlightRuleList::Reset(std::vector<HighlightRuleEntry> entries) {
    baseline_ = entries;
    entries_ = std::move(entries);
    moved_.clear();
    current_ = -1;
}

void HighlightRuleList::SetCurrent(int index) {
    current_ = index < 0 || entries_.empty() ? -1 : std::min(index, static_cast<int>(entries_.size()) - 1);
}

const HighlightRuleEntry* HighlightRuleList::CurrentEntry() const {
    return current_ >= 0 ? &entries_[static_cast<std::size_t>(current_)] : nullptr;
}

void HighlightRuleList::Add(HighlightRuleEntry entry) {
    if (!CanAdd(entry)) {
        return;
    }
    const std::size_t at = current_ >= 0 ? static_cast<std::size_t>(current_) + 1 : entries_.size();
    entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(at), std::move(entry));
    current_ = static_cast<int>(at);
}

void HighlightRuleList::Apply(const HighlightRuleEntry& entry) {
    if (!CanApply(entry)) {
        return;
    }
    HighlightRuleEntry& target = entries_[static_cast<std::size_t>(current_)];
    target.rule = entry.rule;
    target.customForeground = entry.customForeground;
    target.customBackground = entry.customBackground;
}

void HighlightRuleList::Delete() {
    if (!CanDelete()) {
        return;
    }
    entries_.erase(entries_.begin() + current_);
    if (current_ >= static_cast<int>(entries_.size())) {
        current_ = static_cast<int>(entries_.size()) - 1;  // kein folgender: der davor (oder keiner).
    }
}

void HighlightRuleList::Clear() {
    entries_.clear();
    current_ = -1;
}

void HighlightRuleList::MoveUp() {
    if (!CanMoveUp()) {
        return;
    }
    const auto index = static_cast<std::size_t>(current_);
    moved_.insert(entries_[index].id);
    std::swap(entries_[index], entries_[index - 1]);
    --current_;
}

void HighlightRuleList::MoveDown() {
    if (!CanMoveDown()) {
        return;
    }
    const auto index = static_cast<std::size_t>(current_);
    moved_.insert(entries_[index].id);
    std::swap(entries_[index], entries_[index + 1]);
    ++current_;
}

int HighlightRuleList::CountChanges() const {
    std::map<std::wstring, const HighlightRuleEntry*> original;
    for (const HighlightRuleEntry& entry : baseline_) {
        original[entry.id] = &entry;
    }
    // Reihenfolge der noch vorhandenen urspruenglichen Regeln - vorher und
    // jetzt.
    std::vector<std::wstring> before;
    std::vector<std::wstring> after;
    std::set<std::wstring> present;
    for (const HighlightRuleEntry& entry : entries_) {
        present.insert(entry.id);
        if (original.count(entry.id) != 0) {
            after.push_back(entry.id);
        }
    }
    for (const HighlightRuleEntry& entry : baseline_) {
        if (present.count(entry.id) != 0) {
            before.push_back(entry.id);
        }
    }
    const bool reordered = before != after;

    int changes = 0;
    for (const HighlightRuleEntry& entry : entries_) {
        const auto it = original.find(entry.id);
        if (it == original.end()) {
            ++changes;  // hinzugefuegt.
        } else if (!entry.SameContent(*it->second)) {
            ++changes;  // veraendert.
        } else if (reordered && moved_.count(entry.id) != 0) {
            ++changes;  // verschoben.
        }
    }
    for (const HighlightRuleEntry& entry : baseline_) {
        if (present.count(entry.id) == 0) {
            ++changes;  // geloescht.
        }
    }
    return changes;
}

std::vector<HighlightRule> HighlightRuleList::Rules() const {
    std::vector<HighlightRule> rules;
    rules.reserve(entries_.size());
    for (const HighlightRuleEntry& entry : entries_) {
        rules.push_back(entry.rule);
    }
    return rules;
}

}  // namespace avtail
