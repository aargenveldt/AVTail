#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace avtail {

// Gives bounded-memory, read-only access to an arbitrarily large text file
// by keeping only a "window" of it mapped into memory at a time
// (CreateFileMapping/MapViewOfFile), instead of loading the whole file. See
// docs/Decisions.md #6.
//
// Never restricts a concurrently writing process: opens with
// FILE_SHARE_READ|WRITE|DELETE, maps PAGE_READONLY, takes no locks
// (LockFile/LockFileEx are never used). A process writing to the file while
// it is mapped may be observed torn/partial by SetWindow() - callers must
// tolerate that; AVTail intentionally never blocks the writer to avoid it.
//
// Not thread-safe: a single FileWindow is meant to be driven by one caller
// at a time.
class FileWindow {
public:
    FileWindow() = default;
    ~FileWindow();

    FileWindow(const FileWindow&) = delete;
    FileWindow& operator=(const FileWindow&) = delete;

    // Opens `path` for shared read access. Does not map anything yet - call
    // SetWindow() afterwards. Returns false on failure; call GetLastError()
    // for the reason. Closes any previously open file first.
    bool Open(const std::wstring& path);

    void Close();
    bool IsOpen() const { return fileHandle_ != INVALID_HANDLE_VALUE; }

    // File size as observed at Open() time. Always accurate up to that
    // point; this class does not notice the file growing afterwards (see
    // docs/Decisions.md #6 - that is a separate, later step).
    std::int64_t FileSize() const { return fileSize_; }

    // Moves the mapped window to cover [offset, offset + desiredLength),
    // clamped to the file's extent. Always remaps, even if the previous
    // window already covered the request - deliberately simple, see
    // implementation notes. Returns false on failure (GetLastError()); the
    // previous window, if any, is unmapped regardless.
    //
    // `offset` is the file position and must handle files far larger than
    // 2/4 GiB, hence int64_t. `desiredLength` is the size of the window
    // itself, which is always small (viewport-sized) by design - that is
    // why it stays a plain size_t/SIZE_T even on the 32-bit build.
    bool SetWindow(std::int64_t offset, std::size_t desiredLength);

    // Start of the currently mapped window and its length in bytes. Both
    // null/zero if nothing is mapped (empty file, or SetWindow() not called
    // yet). Valid only until the next SetWindow()/Close()/destruction.
    const std::byte* Data() const { return data_; }
    std::size_t Size() const { return size_; }

    // File offset at which Data() begins. Rounded down from the offset
    // passed to SetWindow() to a multiple of the OS allocation granularity
    // (MapViewOfFile's requirement) - not necessarily equal to that offset.
    std::int64_t WindowStart() const { return windowStart_; }

private:
    void UnmapCurrent();

    HANDLE fileHandle_ = INVALID_HANDLE_VALUE;
    HANDLE mappingHandle_ = nullptr;
    const std::byte* data_ = nullptr;
    std::size_t size_ = 0;
    std::int64_t windowStart_ = 0;
    std::int64_t fileSize_ = 0;
};

}  // namespace avtail
