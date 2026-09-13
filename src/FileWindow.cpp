#include "FileWindow.h"

#include "LongPath.h"

namespace avtail {

namespace {

void SplitInt64(std::int64_t value, DWORD& high, DWORD& low) {
    const auto unsignedValue = static_cast<std::uint64_t>(value);
    high = static_cast<DWORD>(unsignedValue >> 32);
    low = static_cast<DWORD>(unsignedValue & 0xFFFFFFFFu);
}

// MapViewOfFile requires the offset to be a multiple of this - not just
// page-aligned. Constant for the process lifetime, so cached once.
std::int64_t AllocationGranularity() {
    static const std::int64_t granularity = [] {
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        return static_cast<std::int64_t>(info.dwAllocationGranularity);
    }();
    return granularity;
}

}  // namespace

FileWindow::~FileWindow() {
    Close();
}

bool FileWindow::Open(const std::wstring& path) {
    Close();

    const std::wstring extendedPath = ToExtendedLengthPath(path);
    fileHandle_ = CreateFileW(
        extendedPath.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fileHandle_ == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(fileHandle_, &size)) {
        const DWORD lastError = GetLastError();
        CloseHandle(fileHandle_);
        fileHandle_ = INVALID_HANDLE_VALUE;
        SetLastError(lastError);
        return false;
    }
    fileSize_ = size.QuadPart;

    if (fileSize_ > 0) {
        // 0,0 for the max size means "use the file's current size" - avoids
        // a second source of truth alongside fileSize_.
        mappingHandle_ = CreateFileMappingW(fileHandle_, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!mappingHandle_) {
            const DWORD lastError = GetLastError();
            CloseHandle(fileHandle_);
            fileHandle_ = INVALID_HANDLE_VALUE;
            fileSize_ = 0;
            SetLastError(lastError);
            return false;
        }
    }
    // fileSize_ == 0: mappingHandle_ stays null. CreateFileMappingW fails on
    // empty files - that's a valid, well-defined state here, not an error.

    return true;
}

void FileWindow::Close() {
    UnmapCurrent();
    if (mappingHandle_) {
        CloseHandle(mappingHandle_);
        mappingHandle_ = nullptr;
    }
    if (fileHandle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(fileHandle_);
        fileHandle_ = INVALID_HANDLE_VALUE;
    }
    fileSize_ = 0;
    windowStart_ = 0;
}

void FileWindow::UnmapCurrent() {
    if (data_) {
        UnmapViewOfFile(data_);
        data_ = nullptr;
    }
    size_ = 0;
}

bool FileWindow::SetWindow(std::int64_t offset, std::size_t desiredLength) {
    if (fileHandle_ == INVALID_HANDLE_VALUE) {
        SetLastError(ERROR_INVALID_HANDLE);
        return false;
    }

    // Clamp to the file's extent, as observed at Open() time - growth/
    // shrink detection is a separate, later step (docs/Decisions.md #6).
    std::int64_t clampedOffset = offset;
    if (clampedOffset < 0) {
        clampedOffset = 0;
    }
    if (clampedOffset > fileSize_) {
        clampedOffset = fileSize_;
    }
    std::int64_t end = clampedOffset + static_cast<std::int64_t>(desiredLength);
    if (end > fileSize_ || end < clampedOffset /* overflow from an absurd desiredLength */) {
        end = fileSize_;
    }

    UnmapCurrent();

    if (mappingHandle_ == nullptr || end == clampedOffset) {
        // Empty file, or the requested range is empty (e.g. offset at EOF).
        windowStart_ = clampedOffset;
        return true;
    }

    const std::int64_t granularity = AllocationGranularity();
    const std::int64_t alignedStart = (clampedOffset / granularity) * granularity;
    const std::size_t windowLength = static_cast<std::size_t>(end - alignedStart);

    DWORD offsetHigh = 0;
    DWORD offsetLow = 0;
    SplitInt64(alignedStart, offsetHigh, offsetLow);

    void* mapped = MapViewOfFile(mappingHandle_, FILE_MAP_READ, offsetHigh, offsetLow, windowLength);
    if (!mapped) {
        return false;
    }

    data_ = static_cast<const std::byte*>(mapped);
    size_ = windowLength;
    windowStart_ = alignedStart;
    return true;
}

}  // namespace avtail
