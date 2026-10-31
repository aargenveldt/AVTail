#include "TextWrap.h"

#include <algorithm>

namespace avtail {
namespace textwrap {

namespace {

bool IsHighSurrogate(wchar_t c) {
    return c >= 0xD800 && c <= 0xDBFF;
}

bool IsLowSurrogate(wchar_t c) {
    return c >= 0xDC00 && c <= 0xDFFF;
}

}  // namespace

std::vector<std::size_t> ComputeBreaks(const std::wstring& text, const std::vector<int>& charWidths, int firstRowWidth,
                                       int continuationRowWidth) {
    std::vector<std::size_t> breaks;
    const std::size_t count = std::min(text.size(), charWidths.size());
    std::size_t i = 0;
    int rowWidth = firstRowWidth;
    while (i < count) {
        const std::size_t rowStart = i;
        int used = 0;
        while (i < count) {
            const std::size_t unit = IsHighSurrogate(text[i]) && i + 1 < count && IsLowSurrogate(text[i + 1]) ? 2 : 1;
            int width = charWidths[i];
            if (unit == 2) {
                width += charWidths[i + 1];
            }
            if (i > rowStart && used + width > rowWidth) {
                break;
            }
            used += width;
            i += unit;
        }
        if (i >= count) {
            break;
        }
        breaks.push_back(i);
        rowWidth = continuationRowWidth;
    }
    return breaks;
}

}  // namespace textwrap
}  // namespace avtail
