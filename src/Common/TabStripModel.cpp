#include "TabStripModel.h"

#include <algorithm>

namespace avtail {
namespace tabstrip {

int TotalExtent(const std::vector<int>& extents) {
    int total = 0;
    for (int extent : extents) {
        total += extent;
    }
    return total;
}

int Offset(const std::vector<int>& extents, int first, int index) {
    int offset = 0;
    if (index >= first) {
        for (int i = first; i < index; ++i) {
            offset += extents[static_cast<std::size_t>(i)];
        }
    } else {
        for (int i = index; i < first; ++i) {
            offset -= extents[static_cast<std::size_t>(i)];
        }
    }
    return offset;
}

int MaxFirst(const std::vector<int>& extents, int available) {
    const int count = static_cast<int>(extents.size());
    int rest = 0;
    int first = count;
    // Von hinten: so lange Reiter dazunehmen, wie sie noch passen.
    for (int i = count - 1; i >= 0; --i) {
        rest += extents[static_cast<std::size_t>(i)];
        if (rest > available) {
            break;
        }
        first = i;
    }
    // Passt nicht einmal der letzte Reiter allein, ist er selbst der erste.
    return std::clamp(first, 0, std::max(0, count - 1));
}

bool IsFullyVisible(const std::vector<int>& extents, int first, int index, int available) {
    if (index < first) {
        return false;
    }
    return Offset(extents, first, index) + extents[static_cast<std::size_t>(index)] <= available;
}

int EnsureVisible(const std::vector<int>& extents, int first, int index, int available) {
    const int count = static_cast<int>(extents.size());
    if (index < 0 || index >= count) {
        return first;
    }
    if (index < first) {
        return index;
    }
    while (first < index && !IsFullyVisible(extents, first, index, available)) {
        ++first;
    }
    return std::min(first, MaxFirst(extents, available));
}

int CenterFirst(const std::vector<int>& extents, int index, int available) {
    const int count = static_cast<int>(extents.size());
    if (index < 0 || index >= count) {
        return 0;
    }
    const int target = std::max(0, (available - extents[static_cast<std::size_t>(index)]) / 2);
    int first = index;
    int before = 0;
    while (first > 0 && before + extents[static_cast<std::size_t>(first - 1)] <= target) {
        before += extents[static_cast<std::size_t>(first - 1)];
        --first;
    }
    return std::min(first, MaxFirst(extents, available));
}

int InsertionSlot(const std::vector<int>& extents, int first, int position) {
    const int count = static_cast<int>(extents.size());
    for (int i = 0; i < count; ++i) {
        const int start = Offset(extents, first, i);
        if (position < start + extents[static_cast<std::size_t>(i)] / 2) {
            return i;
        }
    }
    return count;
}

int MoveTarget(int from, int slot) {
    return slot > from ? slot - 1 : slot;
}

}  // namespace tabstrip
}  // namespace avtail
