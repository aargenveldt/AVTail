#include "LineCaret.h"

#include <algorithm>

namespace avtail {

namespace linecaret {

namespace {

bool IsHighSurrogate(wchar_t c) {
    return c >= 0xD800 && c <= 0xDBFF;
}

bool IsLowSurrogate(wchar_t c) {
    return c >= 0xDC00 && c <= 0xDFFF;
}

}  // namespace

std::size_t NextChar(const std::wstring& text, std::size_t pos) {
    if (pos >= text.size()) {
        return text.size();
    }
    if (IsHighSurrogate(text[pos]) && pos + 1 < text.size() && IsLowSurrogate(text[pos + 1])) {
        return pos + 2;
    }
    return pos + 1;
}

std::size_t PrevChar(const std::wstring& text, std::size_t pos) {
    pos = std::min(pos, text.size());
    if (pos == 0) {
        return 0;
    }
    if (pos >= 2 && IsLowSurrogate(text[pos - 1]) && IsHighSurrogate(text[pos - 2])) {
        return pos - 2;
    }
    return pos - 1;
}

std::size_t NextWordStart(const std::wstring& text, std::size_t pos, const SeparatorTest& isSeparator) {
    pos = std::min(pos, text.size());
    while (pos < text.size() && !isSeparator(text[pos])) {
        pos = NextChar(text, pos);
    }
    while (pos < text.size() && isSeparator(text[pos])) {
        pos = NextChar(text, pos);
    }
    return pos;
}

std::pair<std::size_t, std::size_t> WordRangeAt(const std::wstring& text, std::size_t pos,
                                                const SeparatorTest& isSeparator) {
    pos = std::min(pos, text.size());
    if (text.empty()) {
        return {0, 0};
    }
    // Das Zeichen, zu dem der Klick gehoert: rechts, wenn es ein Wortzeichen
    // ist, sonst links, wenn das eines ist, sonst wieder rechts.
    std::size_t at = pos < text.size() ? pos : PrevChar(text, pos);
    if (pos < text.size() && isSeparator(text[pos]) && pos > 0 && !isSeparator(text[PrevChar(text, pos)])) {
        at = PrevChar(text, pos);
    }
    const bool separator = isSeparator(text[at]);
    std::size_t start = at;
    while (start > 0 && isSeparator(text[PrevChar(text, start)]) == separator) {
        start = PrevChar(text, start);
    }
    std::size_t end = NextChar(text, at);
    while (end < text.size() && isSeparator(text[end]) == separator) {
        end = NextChar(text, end);
    }
    return {start, end};
}

std::size_t PrevWordStart(const std::wstring& text, std::size_t pos, const SeparatorTest& isSeparator) {
    pos = std::min(pos, text.size());
    while (pos > 0 && isSeparator(text[PrevChar(text, pos)])) {
        pos = PrevChar(text, pos);
    }
    while (pos > 0 && !isSeparator(text[PrevChar(text, pos)])) {
        pos = PrevChar(text, pos);
    }
    return pos;
}

std::size_t RowOf(const std::vector<std::size_t>& breaks, std::size_t pos) {
    // Anzahl der Umbruchstellen <= pos.
    return static_cast<std::size_t>(std::upper_bound(breaks.begin(), breaks.end(), pos) - breaks.begin());
}

std::size_t RowStart(const std::vector<std::size_t>& breaks, std::size_t row) {
    return row == 0 ? 0 : breaks[std::min(row, breaks.size()) - 1];
}

std::size_t RowLastPos(const std::vector<std::size_t>& breaks, std::size_t row, std::size_t textSize) {
    if (row >= breaks.size()) {
        return textSize;
    }
    // Vor dem letzten Zeichen dieser dargestellten Zeile; mindestens ihr
    // Anfang (eine Zeile mit genau einem Zeichen).
    return std::max(RowStart(breaks, row), breaks[row] - 1);
}

}  // namespace linecaret

void CharSelection::Reset(std::size_t caret) {
    fixed_.clear();
    anchor_ = caret;
    caret_ = caret;
}

void CharSelection::MoveCaret(std::size_t caret, bool extend) {
    if (!extend) {
        Reset(caret);
        return;
    }
    caret_ = caret;
}

void CharSelection::BeginAdditional(std::size_t caret) {
    if (anchor_ != caret_) {
        fixed_.push_back(Range{std::min(anchor_, caret_), std::max(anchor_, caret_)});
    }
    anchor_ = caret;
    caret_ = caret;
}

void CharSelection::SelectAll(std::size_t textSize) {
    fixed_.clear();
    anchor_ = 0;
    caret_ = textSize;
}

std::vector<CharSelection::Range> CharSelection::Ranges() const {
    std::vector<Range> ranges = fixed_;
    if (anchor_ != caret_) {
        ranges.push_back(Range{std::min(anchor_, caret_), std::max(anchor_, caret_)});
    }
    std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) { return a.start < b.start; });
    std::vector<Range> merged;
    for (const Range& range : ranges) {
        if (range.start >= range.end) {
            continue;
        }
        if (!merged.empty() && range.start <= merged.back().end) {
            merged.back().end = std::max(merged.back().end, range.end);
        } else {
            merged.push_back(range);
        }
    }
    return merged;
}

}  // namespace avtail
