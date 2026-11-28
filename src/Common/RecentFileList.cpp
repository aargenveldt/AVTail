#include "RecentFileList.h"

#include <windows.h>

#include <algorithm>

namespace avtail {

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                TRUE) == CSTR_EQUAL;
}

RecentFileList::RecentFileList(std::size_t capacity) : capacity_(capacity) {}

void RecentFileList::Add(const std::wstring& path) {
    if (path.empty()) {
        return;
    }
    items_.erase(std::remove_if(items_.begin(), items_.end(),
                                [&path](const std::wstring& item) { return SamePath(item, path); }),
                 items_.end());
    items_.insert(items_.begin(), path);
    if (items_.size() > capacity_) {
        items_.resize(capacity_);
    }
}

void RecentFileList::SetCapacity(std::size_t capacity) {
    capacity_ = capacity;
    if (items_.size() > capacity_) {
        items_.resize(capacity_);
    }
}

void RecentFileList::Assign(const std::vector<std::wstring>& paths) {
    items_.clear();
    for (const std::wstring& path : paths) {
        if (items_.size() >= capacity_) {
            break;
        }
        const bool duplicate = std::any_of(items_.begin(), items_.end(),
                                           [&path](const std::wstring& item) { return SamePath(item, path); });
        if (!path.empty() && !duplicate) {
            items_.push_back(path);
        }
    }
}

}  // namespace avtail
