#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace avtail {

// Result of FileWindow::Refresh() - see its declaration below.
enum class RefreshResult {
    Unchanged,    // same file, same size - nothing to do.
    SizeChanged,  // same file identity, different size (grew, or was
                  // truncated in place - some loggers do that instead of
                  // rotating). The current window, if any, was cleared;
                  // call SetWindow() again to see the new extent.
    Rotated,      // the path now points at a different file (rename-and-
                  // recreate style rotation) - FileWindow has already
                  // transparently switched over to it.
    Error,        // Refresh failed (e.g. the file was momentarily
                  // unopenable, mid-rotation) - the previous state (handle,
                  // last read window) is left completely untouched; nothing
                  // is torn down on a transient failure.
};

// Gives bounded-memory, read-only access to an arbitrarily large text file
// by keeping only a "window" of it copied into an owned buffer at a time,
// filled via ReadFile at an explicit offset, instead of loading the whole
// file. See docs/Decisions.md #6.
//
// This used to be memory-mapped (CreateFileMapping/MapViewOfFile) but that
// was abandoned: any active view of a file - however small or short-lived -
// makes a concurrent writer's SetEndOfFile-based truncate fail with
// ERROR_USER_MAPPED_FILE, regardless of which process holds the view. That
// is a property of the mapping object itself, not of the view's size or
// duration, and no CreateFileMapping/MapViewOfFile variant avoids it -
// unacceptable given AVTail must never affect the writer, confirmed by a
// dedicated test (see docs/Decisions.md #6).
//
// Never restricts a concurrently writing process: opens with
// FILE_SHARE_READ|WRITE|DELETE and never calls LockFile/LockFileEx.
// ReadFile/WriteFile/SetEndOfFile do not block each other under those
// sharing flags, so there is no mechanism left by which FileWindow could
// interfere with a writer. A concurrent write may still be observed
// torn/partial by SetWindow() - callers must tolerate that.
//
// Not thread-safe: a single FileWindow is meant to be driven by one caller
// at a time.
class FileWindow {
public:
    FileWindow() = default;
    ~FileWindow();

    FileWindow(const FileWindow&) = delete;
    FileWindow& operator=(const FileWindow&) = delete;

    // Opens `path` for shared read access. Does not read anything yet -
    // call SetWindow() afterwards. Returns false on failure; call
    // GetLastError() for the reason. Closes any previously open file first.
    bool Open(const std::wstring& path);

    void Close();
    bool IsOpen() const { return fileHandle_ != INVALID_HANDLE_VALUE; }

    // File size as of the last Open()/Refresh() call.
    std::int64_t FileSize() const { return fileSize_; }

    // Checks whether the file has grown, shrunk, or been replaced since
    // Open()/the last Refresh(), and transparently reopens it if so (see
    // docs/Decisions.md #6). Pure polling - it is up to the caller to decide
    // when to call this; FileWindow has no timer/background thread of its
    // own. Does not re-read the window itself - call SetWindow() again
    // afterwards to actually see any new content.
    RefreshResult Refresh();

    // Reads [offset, offset + desiredLength) into an owned buffer, clamped
    // to the file's extent. Always re-reads, even if the previous window
    // already covered the request - deliberately simple. Returns false on
    // failure (GetLastError()); the previous window, if any, is cleared
    // regardless.
    //
    // `offset` is the file position and must handle files far larger than
    // 2/4 GiB, hence int64_t. `desiredLength` is the size of the window
    // itself, which is always small (viewport-sized) by design - that is
    // why it stays a plain size_t even on the 32-bit build. If a
    // concurrent writer has shrunk the file since the last Refresh(),
    // ReadFile simply delivers fewer bytes than requested (not an error) -
    // Size() reports what was actually read, not the request.
    bool SetWindow(std::int64_t offset, std::size_t desiredLength);

    // Start of the currently read window and its length in bytes. Both
    // null/zero if nothing has been read (empty file, or SetWindow() not
    // called yet). Valid only until the next SetWindow()/Close()/
    // destruction.
    const std::byte* Data() const { return buffer_.data(); }
    std::size_t Size() const { return size_; }

    // File offset at which Data() begins - exactly the (clamped) offset
    // passed to SetWindow(); unlike the earlier memory-mapped version,
    // ReadFile can start at any byte offset, so there is no alignment
    // rounding to account for.
    std::int64_t WindowStart() const { return windowStart_; }

private:
    bool ReadAt(std::int64_t offset, std::byte* destination, std::size_t length,
                std::size_t& bytesRead) const;

    HANDLE fileHandle_ = INVALID_HANDLE_VALUE;
    std::vector<std::byte> buffer_;
    std::size_t size_ = 0;
    std::int64_t windowStart_ = 0;
    std::int64_t fileSize_ = 0;
    // The \\?\-resolved path from Open(), kept so Refresh() can re-probe the
    // same path without needing it passed in again.
    std::wstring path_;
};

}  // namespace avtail
