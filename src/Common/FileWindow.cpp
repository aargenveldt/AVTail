#include "FileWindow.h"

#include <iterator>

#include "LongPath.h"

namespace avtail {

namespace {

void SplitInt64(std::int64_t value, DWORD& high, DWORD& low) {
    const auto unsignedValue = static_cast<std::uint64_t>(value);
    high = static_cast<DWORD>(unsignedValue >> 32);
    low = static_cast<DWORD>(unsignedValue & 0xFFFFFFFFu);
}

std::int64_t CombineHighLow(DWORD high, DWORD low) {
    return static_cast<std::int64_t>((static_cast<std::uint64_t>(high) << 32) | low);
}

bool SameFile(const BY_HANDLE_FILE_INFORMATION& a, const BY_HANDLE_FILE_INFORMATION& b) {
    return a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
}

// Asks Windows where the file behind `handle` currently lives in the
// filesystem namespace - reflects a rename that happened while the handle
// was open, unlike the path it was originally opened with. Available since
// Windows Vista, so no version-gating needed even for the Windows 7 x86
// build (docs/Decisions.md #7). Returns an empty string if it cannot be
// determined (e.g. the file was deleted outright rather than renamed).
std::wstring QueryCurrentPath(HANDLE handle) {
    wchar_t buffer[32768];  // \\?\ paths max out at ~32,767 chars.
    const DWORD length = GetFinalPathNameByHandleW(
        handle, buffer, static_cast<DWORD>(std::size(buffer)),
        FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (length == 0 || length >= std::size(buffer)) {
        return std::wstring();
    }
    return std::wstring(buffer, length);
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
    path_ = extendedPath;
    return true;
}

void FileWindow::Close() {
    if (fileHandle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(fileHandle_);
        fileHandle_ = INVALID_HANDLE_VALUE;
    }
    buffer_.clear();
    size_ = 0;
    windowStart_ = 0;
    fileSize_ = 0;
    path_.clear();
    rotatedFromPath_.clear();
}

// Windows' equivalent of POSIX pread: passing an OVERLAPPED that carries
// only Offset/OffsetHigh to ReadFile on a handle that was NOT opened with
// FILE_FLAG_OVERLAPPED makes ReadFile perform a normal, synchronous read
// starting at that absolute offset - without moving/depending on the
// handle's current file position, and without a separate SetFilePointerEx
// call. This is what lets SetWindow() below address any 64-bit offset
// directly.
bool FileWindow::ReadAt(std::int64_t offset, std::byte* destination, std::size_t length,
                         std::size_t& bytesRead) const {
    OVERLAPPED overlapped{};
    SplitInt64(offset, overlapped.OffsetHigh, overlapped.Offset);

    DWORD read = 0;
    if (!ReadFile(fileHandle_, destination, static_cast<DWORD>(length), &read, &overlapped)) {
        if (GetLastError() == ERROR_HANDLE_EOF) {
            // The start offset is at/beyond the current end of file (e.g. a
            // concurrent writer shrank it) - nothing to read, not an error.
            bytesRead = 0;
            return true;
        }
        return false;
    }
    bytesRead = read;
    return true;
}

bool FileWindow::SetWindow(std::int64_t offset, std::size_t desiredLength) {
    if (fileHandle_ == INVALID_HANDLE_VALUE) {
        SetLastError(ERROR_INVALID_HANDLE);
        return false;
    }

    // Clamp to the file's extent, as observed at Open()/the last
    // Refresh() - growth/rotation between Refresh() calls is handled by
    // ReadFile's own defensive short-read behavior below, not here.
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
    const std::size_t wantLength = static_cast<std::size_t>(end - clampedOffset);

    windowStart_ = clampedOffset;

    if (wantLength == 0) {
        size_ = 0;
        return true;
    }

    buffer_.resize(wantLength);
    std::size_t bytesRead = 0;
    if (!ReadAt(clampedOffset, buffer_.data(), wantLength, bytesRead)) {
        size_ = 0;
        return false;
    }

    // Defensive: trust what ReadFile actually delivered, not the (possibly
    // now stale, if a writer shrank the file since the last Refresh())
    // request - see the class comment on never restricting the writer.
    size_ = bytesRead;
    return true;
}

RefreshResult FileWindow::Refresh() {
    if (fileHandle_ == INVALID_HANDLE_VALUE) {
        return RefreshResult::Error;
    }

    // Cleared unconditionally so a stale value never lingers from an
    // earlier Rotated result - only the Rotated branch below sets it again.
    rotatedFromPath_.clear();

    // Probe-open the same path again rather than re-querying fileHandle_:
    // fileHandle_ always describes the file it was opened against, even if
    // that file has since been renamed/deleted out from under the path
    // (Windows keeps the handle valid) - only a fresh open of the path can
    // reveal whether something else now lives there.
    HANDLE probeHandle = CreateFileW(
        path_.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (probeHandle == INVALID_HANDLE_VALUE) {
        // Transient (e.g. mid-rename) or genuinely gone - leave the current
        // handle/window exactly as they are and let the caller retry later;
        // never tear down still-good state on a hiccup.
        return RefreshResult::Error;
    }

    BY_HANDLE_FILE_INFORMATION probeInfo{};
    BY_HANDLE_FILE_INFORMATION currentInfo{};
    if (!GetFileInformationByHandle(probeHandle, &probeInfo) ||
        !GetFileInformationByHandle(fileHandle_, &currentInfo)) {
        CloseHandle(probeHandle);
        return RefreshResult::Error;
    }

    if (!SameFile(probeInfo, currentInfo)) {
        // Rotated: the path now points at a different file (e.g. rename
        // the old one aside, create a new one in its place). Find out
        // where the old file went *before* closing its handle - once
        // closed, that information is gone.
        rotatedFromPath_ = QueryCurrentPath(fileHandle_);

        // Switch fileHandle_/fileSize_ over to the new file so the next
        // SetWindow() reads from it - but deliberately leave the current
        // window (Data()/Size()/WindowStart()) untouched, so a caller that
        // wants to keep showing the old content (now in rotatedFromPath_)
        // still can; the return value is the caller's cue that it may want
        // to do something, not FileWindow forcing a particular reaction.
        CloseHandle(fileHandle_);
        fileHandle_ = probeHandle;
        fileSize_ = CombineHighLow(probeInfo.nFileSizeHigh, probeInfo.nFileSizeLow);
        return RefreshResult::Rotated;
    }

    // Same file - the probe handle was only needed for the identity check.
    CloseHandle(probeHandle);

    const std::int64_t newSize = CombineHighLow(currentInfo.nFileSizeHigh, currentInfo.nFileSizeLow);
    if (newSize == fileSize_) {
        return RefreshResult::Unchanged;
    }

    // Grew, or was truncated in place (some loggers do that instead of
    // rotating) - fileSize_ reflects the new extent now, but the current
    // window is deliberately left as-is; call SetWindow() again to see it.
    fileSize_ = newSize;
    return RefreshResult::SizeChanged;
}

}  // namespace avtail
