#include "SmokeTests.h"

#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>

#include "FileViewManager.h"
#include "FileWatchHandler.h"
#include "FileWindow.h"
#include "Highlighting.h"
#include "Logging.h"
#include "LongPath.h"
#include "ManualWindowPlanner.h"
#include "TextDecoder.h"

namespace avtail {

namespace {

void Report(std::vector<std::wstring>& log, bool ok, const wchar_t* what) {
    log.push_back((ok ? L"PASS - " : L"FAIL - ") + std::wstring(what));
}

bool BytesEqual(const std::byte* data, std::size_t availableLength, std::string_view expected) {
    return availableLength >= expected.size() &&
           std::memcmp(data, expected.data(), expected.size()) == 0;
}

bool ReadFileFully(const std::wstring& path, std::string& contents) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size)) {
        CloseHandle(handle);
        return false;
    }
    contents.resize(static_cast<std::size_t>(size.QuadPart));
    bool ok = true;
    if (!contents.empty()) {
        DWORD bytesRead = 0;
        ok = ReadFile(handle, contents.data(), static_cast<DWORD>(contents.size()), &bytesRead,
                       nullptr) &&
             bytesRead == contents.size();
    }
    CloseHandle(handle);
    return ok;
}

bool AppendToFile(const std::wstring& path, std::string_view content) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    SetFilePointer(handle, 0, nullptr, FILE_END);
    DWORD written = 0;
    const bool ok = WriteFile(handle, content.data(), static_cast<DWORD>(content.size()), &written,
                               nullptr) != 0 &&
                     written == content.size();
    CloseHandle(handle);
    return ok;
}

// Collects FileChangeEvents fired from FileWatchHandler's background
// thread, so the (test) thread calling into it can wait for and inspect
// them without a fixed Sleep().
class EventCollector {
public:
    void operator()(const FileChangeEvent& event) {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back(event);
        cv_.notify_all();
    }

    std::vector<FileChangeEvent> WaitForAtLeast(std::size_t count,
                                                 std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, timeout, [&] { return events_.size() >= count; });
        return events_;
    }

    std::vector<FileChangeEvent> WaitForKind(FileChangeKind kind, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, timeout, [&] {
            return std::any_of(events_.begin(), events_.end(),
                                [&](const FileChangeEvent& e) { return e.kind == kind; });
        });
        return events_;
    }

    // Unchanged fires every poll cycle as a heartbeat (see
    // FileChangeKind::Unchanged) and can land anywhere, including between a
    // triggered action and its actual event - waiting for a raw event
    // *count* is therefore unreliable. This waits until at least `count`
    // events with kind != Unchanged exist at or after index `from`.
    std::vector<FileChangeEvent> WaitForAtLeastNonUnchanged(std::size_t from, std::size_t count,
                                                             std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, timeout, [&] {
            std::size_t nonUnchanged = 0;
            for (std::size_t i = from; i < events_.size(); ++i) {
                if (events_[i].kind != FileChangeKind::Unchanged) {
                    ++nonUnchanged;
                }
            }
            return nonUnchanged >= count;
        });
        return events_;
    }

    std::vector<FileChangeEvent> Snapshot() {
        std::lock_guard<std::mutex> lock(mutex_);
        return events_;
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<FileChangeEvent> events_;
};

// Events from index `from` onward, with heartbeat Unchanged events (see
// FileChangeKind::Unchanged) dropped - for tests that check a specific
// sequence of *meaningful* changes without caring how many heartbeats
// happened to land in between.
std::vector<FileChangeEvent> DropUnchanged(const std::vector<FileChangeEvent>& events,
                                            std::size_t from) {
    std::vector<FileChangeEvent> result;
    for (std::size_t i = from; i < events.size(); ++i) {
        if (events[i].kind != FileChangeKind::Unchanged) {
            result.push_back(events[i]);
        }
    }
    return result;
}

// Structural check for a "yyyy-MM-dd HH:mm:ss,fff" prefix, without a regex
// dependency - the smoke-test console target doesn't link PCRE2.
bool LooksLikeTimestampPrefix(std::string_view text) {
    constexpr std::string_view kPattern = "dddd-dd-dd dd:dd:dd,ddd";
    if (text.size() < kPattern.size()) {
        return false;
    }
    for (std::size_t i = 0; i < kPattern.size(); ++i) {
        const char expected = kPattern[i];
        const char actual = text[i];
        if (expected == 'd') {
            if (actual < '0' || actual > '9') {
                return false;
            }
        } else if (actual != expected) {
            return false;
        }
    }
    return true;
}

std::vector<std::byte> BytesOf(std::initializer_list<unsigned char> values) {
    std::vector<std::byte> result;
    result.reserve(values.size());
    for (unsigned char v : values) {
        result.push_back(std::byte{v});
    }
    return result;
}

std::vector<std::byte> StrBytes(std::string_view s) {
    std::vector<std::byte> result;
    result.reserve(s.size());
    for (char c : s) {
        result.push_back(std::byte{static_cast<unsigned char>(c)});
    }
    return result;
}

void AppendBytesVec(std::vector<std::byte>& dst, const std::vector<std::byte>& src) {
    dst.insert(dst.end(), src.begin(), src.end());
}

std::vector<std::byte> AsciiToUtf16Bytes(std::string_view ascii, bool bigEndian) {
    std::vector<std::byte> result;
    result.reserve(ascii.size() * 2);
    for (char c : ascii) {
        const auto b = static_cast<unsigned char>(c);
        if (bigEndian) {
            result.push_back(std::byte{0});
            result.push_back(std::byte{b});
        } else {
            result.push_back(std::byte{b});
            result.push_back(std::byte{0});
        }
    }
    return result;
}

std::vector<std::byte> AsciiToUtf32Bytes(std::string_view ascii, bool bigEndian) {
    std::vector<std::byte> result;
    result.reserve(ascii.size() * 4);
    for (char c : ascii) {
        const auto b = static_cast<unsigned char>(c);
        if (bigEndian) {
            result.push_back(std::byte{0});
            result.push_back(std::byte{0});
            result.push_back(std::byte{0});
            result.push_back(std::byte{b});
        } else {
            result.push_back(std::byte{b});
            result.push_back(std::byte{0});
            result.push_back(std::byte{0});
            result.push_back(std::byte{0});
        }
    }
    return result;
}

bool WriteAllBytes(const std::wstring& path, const std::vector<std::byte>& bytes) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    bool ok = true;
    if (!bytes.empty()) {
        DWORD written = 0;
        ok = WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) != 0 &&
             written == bytes.size();
    }
    CloseHandle(handle);
    return ok;
}

// Collects LineChangeEvents from FileViewManager's background-thread
// callback - analogous to EventCollector above, for tests that need to wait
// for a specific number of (non-heartbeat) events.
class LineEventCollector {
public:
    void operator()(const LineChangeEvent& event) {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back(event);
        cv_.notify_all();
    }

    std::vector<LineChangeEvent> WaitForAtLeast(std::size_t count, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, timeout, [&] { return events_.size() >= count; });
        return events_;
    }

    std::vector<LineChangeEvent> WaitForAtLeastNonUnchanged(std::size_t from, std::size_t count,
                                                             std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, timeout, [&] {
            std::size_t nonUnchanged = 0;
            for (std::size_t i = from; i < events_.size(); ++i) {
                if (events_[i].kind != FileChangeKind::Unchanged) {
                    ++nonUnchanged;
                }
            }
            return nonUnchanged >= count;
        });
        return events_;
    }

    // Waits until an event of exactly `kind` exists at or after index `from`
    // - needed because a stray heartbeat (Unchanged) can otherwise satisfy a
    // plain "at least N events" wait before the awaited kind has actually
    // arrived (e.g. a client-triggered encoding change is only applied on
    // the background thread's *next* cycle, which may race with one already
    // in flight).
    std::vector<LineChangeEvent> WaitForKind(std::size_t from, FileChangeKind kind,
                                              std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, timeout, [&] {
            for (std::size_t i = from; i < events_.size(); ++i) {
                if (events_[i].kind == kind) {
                    return true;
                }
            }
            return false;
        });
        return events_;
    }

    std::vector<LineChangeEvent> Snapshot() {
        std::lock_guard<std::mutex> lock(mutex_);
        return events_;
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<LineChangeEvent> events_;
};

// Mirrors main.cpp's kLineChangeMessage handler (docs/Decisions.md #14):
// Loaded/Rotated/TruncatedInPlace replace the displayed follow lines
// wholesale, Appended/Overload append to them. Used by
// RunTruncateRewriteRaceSmokeTest() to reconstruct what a real client would
// end up showing from a whole session's worth of LineChangeEvents, the same
// way main.cpp does.
std::vector<TextLine> ReplayDisplayedFollowLines(const std::vector<LineChangeEvent>& events) {
    std::vector<TextLine> displayed;
    for (const auto& event : events) {
        switch (event.kind) {
            case FileChangeKind::Loaded:
            case FileChangeKind::Rotated:
            case FileChangeKind::TruncatedInPlace:
                displayed = event.newLines;
                break;
            case FileChangeKind::Appended:
            case FileChangeKind::Overload:
                displayed.insert(displayed.end(), event.newLines.begin(), event.newLines.end());
                break;
            default:
                break;
        }
    }
    return displayed;
}

}  // namespace

bool RunLongPathSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;

    // Already absolute and already normalized (no . or .. segments) -
    // GetFullPathNameW should return it unchanged, just prefixed.
    {
        const bool ok = ToExtendedLengthPath(L"C:\\AVTailTest\\file.txt") ==
                         L"\\\\?\\C:\\AVTailTest\\file.txt";
        Report(log, ok, L"LongPath: plain absolute path gets \\\\?\\ prefix");
        allPassed &= ok;
    }

    // Absolute but with a redundant ..\ segment - proves resolution actually
    // happens, not just prefix-and-pass-through.
    {
        const bool ok = ToExtendedLengthPath(L"C:\\AVTailTest\\sub\\..\\file.txt") ==
                         L"\\\\?\\C:\\AVTailTest\\file.txt";
        Report(log, ok, L"LongPath: redundant ..\\ segment is resolved before prefixing");
        allPassed &= ok;
    }

    // UNC path needs \\?\UNC\ instead of a plain \\?\ glued onto the \\.
    {
        const bool ok = ToExtendedLengthPath(L"\\\\server\\share\\file.txt") ==
                         L"\\\\?\\UNC\\server\\share\\file.txt";
        Report(log, ok, L"LongPath: UNC path gets the \\\\?\\UNC\\ form");
        allPassed &= ok;
    }

    // Already prefixed (e.g. read back from a config file) must not be
    // prefixed a second time.
    {
        const std::wstring alreadyPrefixed = L"\\\\?\\C:\\AVTailTest\\file.txt";
        const bool ok = ToExtendedLengthPath(alreadyPrefixed) == alreadyPrefixed;
        Report(log, ok, L"LongPath: already-prefixed path is left unchanged");
        allPassed &= ok;
    }

    return allPassed;
}

bool RunFileWindowSmokeTest(std::vector<std::wstring>& log) {
    constexpr std::string_view kHeadMarker = "HEAD-MARKER";
    constexpr std::string_view kTailMarker = "TAIL-MARKER-AT-6GB";
    constexpr std::int64_t kTailOffset = 6'000'000'000ll;  // well past the 4 GiB / 32-bit line.

    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength =
        GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"FileWindow: could not determine a temp directory");
        return false;
    }
    const std::wstring tempPath =
        std::wstring(tempDirBuffer, tempDirLength) + L"AVTail_FileWindow_SmokeTest.tmp";

    bool allPassed = true;
    bool sparseSupported = false;
    std::int64_t expectedFileSize = static_cast<std::int64_t>(kHeadMarker.size());

    {
        HANDLE writeHandle = CreateFileW(
            tempPath.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (writeHandle == INVALID_HANDLE_VALUE) {
            Report(log, false, L"FileWindow: could not create temp test file");
            return false;
        }

        DWORD written = 0;
        WriteFile(writeHandle, kHeadMarker.data(), static_cast<DWORD>(kHeadMarker.size()),
                   &written, nullptr);

        DWORD bytesReturned = 0;
        sparseSupported = DeviceIoControl(writeHandle, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0,
                                           &bytesReturned, nullptr) != 0;
        if (sparseSupported) {
            LARGE_INTEGER tailPos{};
            tailPos.QuadPart = kTailOffset;
            SetFilePointerEx(writeHandle, tailPos, nullptr, FILE_BEGIN);
            WriteFile(writeHandle, kTailMarker.data(), static_cast<DWORD>(kTailMarker.size()),
                       &written, nullptr);
            expectedFileSize = kTailOffset + static_cast<std::int64_t>(kTailMarker.size());
        } else {
            log.push_back(
                L"NOTE - sparse files unsupported on this volume; skipping the >4GiB offset check");
        }

        CloseHandle(writeHandle);
    }

    {
        FileWindow fileWindow;
        if (!fileWindow.Open(tempPath)) {
            Report(log, false, L"FileWindow: Open() failed on the temp test file");
            allPassed = false;
        } else {
            const bool sizeOk = fileWindow.FileSize() == expectedFileSize;
            Report(log, sizeOk, L"FileWindow: FileSize() matches what was written");
            allPassed &= sizeOk;

            const bool headOk = fileWindow.SetWindow(0, kHeadMarker.size()) &&
                                 BytesEqual(fileWindow.Data(), fileWindow.Size(), kHeadMarker);
            Report(log, headOk, L"FileWindow: window at offset 0 reads the head marker");
            allPassed &= headOk;

            if (sparseSupported) {
                const bool moved = fileWindow.SetWindow(kTailOffset, kTailMarker.size());
                const std::int64_t relativeOffset = kTailOffset - fileWindow.WindowStart();
                const bool tailOk =
                    moved && relativeOffset >= 0 &&
                    static_cast<std::size_t>(relativeOffset) <= fileWindow.Size() &&
                    BytesEqual(fileWindow.Data() + relativeOffset,
                               fileWindow.Size() - static_cast<std::size_t>(relativeOffset),
                               kTailMarker);
                Report(log, tailOk,
                       L"FileWindow: window at a >4GiB offset reads the tail marker "
                       L"(no silent 32-bit truncation)");
                allPassed &= tailOk;
            }

            fileWindow.Close();
        }
    }

    if (!DeleteFileW(tempPath.c_str())) {
        log.push_back(L"NOTE - could not delete the temp test file (" + tempPath + L")");
    }

    return allPassed;
}

bool RunFileWindowRefreshSmokeTest(std::vector<std::wstring>& log) {
    constexpr std::string_view kInitialContent = "AAAAAAAA";
    constexpr std::string_view kAppendedContent = "BBBB";
    constexpr std::string_view kRotatedContent = "ROTATED-CONTENT";

    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength =
        GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"FileWindow::Refresh: could not determine a temp directory");
        return false;
    }
    const std::wstring tempDir(tempDirBuffer, tempDirLength);
    const std::wstring path = tempDir + L"AVTail_FileWindow_RefreshSmokeTest.tmp";
    const std::wstring rotatedAsidePath =
        tempDir + L"AVTail_FileWindow_RefreshSmokeTest.rotated.tmp";

    bool allPassed = true;

    {
        HANDLE writeHandle = CreateFileW(
            path.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (writeHandle == INVALID_HANDLE_VALUE) {
            Report(log, false, L"FileWindow::Refresh: could not create temp test file");
            return false;
        }
        DWORD written = 0;
        WriteFile(writeHandle, kInitialContent.data(), static_cast<DWORD>(kInitialContent.size()),
                   &written, nullptr);
        CloseHandle(writeHandle);
    }

    FileWindow fileWindow;
    if (!fileWindow.Open(path)) {
        Report(log, false, L"FileWindow::Refresh: Open() failed on the temp test file");
        DeleteFileW(path.c_str());
        return false;
    }

    const bool initialOk = fileWindow.SetWindow(0, kInitialContent.size()) &&
                            BytesEqual(fileWindow.Data(), fileWindow.Size(), kInitialContent);
    Report(log, initialOk, L"FileWindow::Refresh: initial content reads back correctly");
    allPassed &= initialOk;

    // Nothing changed yet - Refresh() should say so and touch nothing.
    const bool unchangedOk = fileWindow.Refresh() == RefreshResult::Unchanged;
    Report(log, unchangedOk, L"FileWindow::Refresh: reports Unchanged when nothing changed");
    allPassed &= unchangedOk;

    // Growth: append via a second handle, simulating the actual writer.
    {
        HANDLE appendHandle = CreateFileW(
            path.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (appendHandle != INVALID_HANDLE_VALUE) {
            SetFilePointer(appendHandle, 0, nullptr, FILE_END);
            DWORD written = 0;
            WriteFile(appendHandle, kAppendedContent.data(),
                       static_cast<DWORD>(kAppendedContent.size()), &written, nullptr);
            CloseHandle(appendHandle);
        }
    }

    const RefreshResult growthResult = fileWindow.Refresh();
    const bool growthOk =
        growthResult == RefreshResult::SizeChanged &&
        fileWindow.FileSize() ==
            static_cast<std::int64_t>(kInitialContent.size() + kAppendedContent.size());
    Report(log, growthOk, L"FileWindow::Refresh: reports SizeChanged and the new size after growth");
    allPassed &= growthOk;

    const std::int64_t appendOffset = static_cast<std::int64_t>(kInitialContent.size());
    const bool growthWindowMoved = fileWindow.SetWindow(appendOffset, kAppendedContent.size());
    const std::int64_t appendRelativeOffset = appendOffset - fileWindow.WindowStart();
    const bool growthReadOk =
        growthWindowMoved && appendRelativeOffset >= 0 &&
        static_cast<std::size_t>(appendRelativeOffset) <= fileWindow.Size() &&
        BytesEqual(fileWindow.Data() + appendRelativeOffset,
                   fileWindow.Size() - static_cast<std::size_t>(appendRelativeOffset),
                   kAppendedContent);
    Report(log, growthReadOk,
           L"FileWindow::Refresh: appended content reads back correctly after growth");
    allPassed &= growthReadOk;

    // In-place shrink (some loggers truncate-and-rewrite instead of
    // rotating) via SetEndOfFile through a second handle, while fileWindow
    // still has a window read from the pre-shrink content (from the growth
    // check above). This must succeed for the writer: an earlier,
    // memory-mapped version of FileWindow made exactly this SetEndOfFile
    // call fail with ERROR_USER_MAPPED_FILE as long as any view was mapped
    // - see docs/Decisions.md #6. Proving it now succeeds is the direct
    // counter-test to that finding.
    bool truncateSucceeded = false;
    {
        HANDLE truncateHandle = CreateFileW(
            path.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (truncateHandle != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER truncatedSize{};
            truncatedSize.QuadPart = static_cast<LONGLONG>(kInitialContent.size());
            SetFilePointerEx(truncateHandle, truncatedSize, nullptr, FILE_BEGIN);
            truncateSucceeded = SetEndOfFile(truncateHandle) != 0;
            CloseHandle(truncateHandle);
        }
    }
    Report(log, truncateSucceeded,
           L"FileWindow::Refresh: a writer's in-place SetEndOfFile shrink succeeds while "
           L"FileWindow has a window open (no ERROR_USER_MAPPED_FILE - see Decisions.md #6)");
    allPassed &= truncateSucceeded;

    const RefreshResult shrinkResult = fileWindow.Refresh();
    const bool shrinkOk = shrinkResult == RefreshResult::SizeChanged &&
                           fileWindow.FileSize() == static_cast<std::int64_t>(kInitialContent.size());
    Report(log, shrinkOk, L"FileWindow::Refresh: reports SizeChanged after an in-place shrink");
    allPassed &= shrinkOk;

    // Graceful degradation: delete the file outright (no replacement) -
    // Refresh() must report Error and leave the existing state untouched.
    const std::int64_t sizeBeforeDeletion = fileWindow.FileSize();
    if (!DeleteFileW(path.c_str())) {
        log.push_back(L"NOTE - could not delete the temp test file to exercise the missing-file case");
    }
    const RefreshResult missingResult = fileWindow.Refresh();
    const bool missingOk = missingResult == RefreshResult::Error &&
                            fileWindow.FileSize() == sizeBeforeDeletion;
    Report(log, missingOk,
           L"FileWindow::Refresh: reports Error and leaves state untouched when the file is gone");
    allPassed &= missingOk;

    fileWindow.Close();

    // Rotation: recreate the file (fileWindow above deleted it), open a
    // fresh FileWindow against it ("already watching"), then rename that
    // file aside and create a new one with different content at the same
    // path - the classic rename-and-recreate log rotation.
    {
        HANDLE recreateHandle = CreateFileW(
            path.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (recreateHandle != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(recreateHandle, kInitialContent.data(),
                       static_cast<DWORD>(kInitialContent.size()), &written, nullptr);
            CloseHandle(recreateHandle);
        }
    }

    constexpr std::wstring_view kRotatedAsideFileName =
        L"AVTail_FileWindow_RefreshSmokeTest.rotated.tmp";

    FileWindow rotationWindow;
    bool rotationOk = false;
    bool staleWindowKeptOk = false;
    bool rotatedFromPathOk = false;
    if (rotationWindow.Open(path) &&
        rotationWindow.SetWindow(0, kInitialContent.size()) &&
        BytesEqual(rotationWindow.Data(), rotationWindow.Size(), kInitialContent)) {
        MoveFileExW(path.c_str(), rotatedAsidePath.c_str(), MOVEFILE_REPLACE_EXISTING);

        HANDLE newFileHandle = CreateFileW(
            path.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (newFileHandle != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(newFileHandle, kRotatedContent.data(),
                       static_cast<DWORD>(kRotatedContent.size()), &written, nullptr);
            CloseHandle(newFileHandle);
        }

        const RefreshResult rotationResult = rotationWindow.Refresh();

        // Refresh() must leave the pre-rotation window exactly as it was -
        // it's the caller's choice whether to keep showing it.
        staleWindowKeptOk =
            BytesEqual(rotationWindow.Data(), rotationWindow.Size(), kInitialContent);

        const std::wstring rotatedFromPath = rotationWindow.RotatedFromPath();
        rotatedFromPathOk =
            rotatedFromPath.size() >= kRotatedAsideFileName.size() &&
            rotatedFromPath.compare(rotatedFromPath.size() - kRotatedAsideFileName.size(),
                                     kRotatedAsideFileName.size(), kRotatedAsideFileName) == 0;

        rotationOk = rotationResult == RefreshResult::Rotated &&
                     rotationWindow.FileSize() == static_cast<std::int64_t>(kRotatedContent.size()) &&
                     rotationWindow.SetWindow(0, kRotatedContent.size()) &&
                     BytesEqual(rotationWindow.Data(), rotationWindow.Size(), kRotatedContent);
        rotationWindow.Close();
    }
    Report(log, rotationOk,
           L"FileWindow::Refresh: reports Rotated and reads the new file's content after rotation");
    allPassed &= rotationOk;
    Report(log, staleWindowKeptOk,
           L"FileWindow::Refresh: leaves the pre-rotation window untouched instead of clearing it");
    allPassed &= staleWindowKeptOk;
    Report(log, rotatedFromPathOk,
           L"FileWindow::RotatedFromPath: reports where the renamed-aside file now lives");
    allPassed &= rotatedFromPathOk;

    if (!DeleteFileW(path.c_str())) {
        log.push_back(L"NOTE - could not delete " + path);
    }
    if (!DeleteFileW(rotatedAsidePath.c_str())) {
        log.push_back(L"NOTE - could not delete " + rotatedAsidePath);
    }

    return allPassed;
}

bool RunFileWatchHandlerSmokeTest(std::vector<std::wstring>& log) {
    constexpr std::string_view kInitialContent = "INIT";
    constexpr std::string_view kNormalAppend = "XY";
    constexpr std::string_view kRotatedContent = "ROTATED-CONTENT";
    constexpr std::size_t kFollowWindowSize = 16;
    constexpr auto kPollInterval = std::chrono::milliseconds(20);
    constexpr auto kEventTimeout = std::chrono::milliseconds(3000);

    // 50 bytes, deterministic per-position content ("ABCD...XYZABCD...") so
    // rapid-growth chunk boundaries can be checked byte-for-byte.
    std::string rapidContent(50, '\0');
    for (std::size_t i = 0; i < rapidContent.size(); ++i) {
        rapidContent[i] = static_cast<char>('A' + (i % 26));
    }

    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength =
        GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"FileWatchHandler: could not determine a temp directory");
        return false;
    }
    const std::wstring tempDir(tempDirBuffer, tempDirLength);
    const std::wstring path = tempDir + L"AVTail_FileWatchHandler_SmokeTest.tmp";
    const std::wstring rotatedAsidePath =
        tempDir + L"AVTail_FileWatchHandler_SmokeTest.rotated.tmp";
    DeleteFileW(rotatedAsidePath.c_str());  // in case a previous run left it behind.

    {
        HANDLE writeHandle = CreateFileW(
            path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (writeHandle == INVALID_HANDLE_VALUE) {
            Report(log, false, L"FileWatchHandler: could not create temp test file");
            return false;
        }
        DWORD written = 0;
        WriteFile(writeHandle, kInitialContent.data(), static_cast<DWORD>(kInitialContent.size()),
                   &written, nullptr);
        CloseHandle(writeHandle);
    }

    bool allPassed = true;
    EventCollector collector;
    FileWatchHandler handler(path, kPollInterval, kFollowWindowSize);
    handler.SetEventCallback(std::ref(collector));

    const bool startOk = handler.Start();
    Report(log, startOk, L"FileWatchHandler: Start() succeeds");
    allPassed &= startOk;

    if (startOk) {
        // 1. Loaded.
        auto events = collector.WaitForAtLeast(1, kEventTimeout);
        const bool loadedOk =
            !events.empty() && events[0].kind == FileChangeKind::Loaded &&
            events[0].followSnapshot != nullptr &&
            BytesEqual(events[0].followSnapshot->data.data(), events[0].followSnapshot->data.size(),
                       kInitialContent);
        Report(log, loadedOk, L"FileWatchHandler: Start() produces a Loaded event with initial content");
        allPassed &= loadedOk;

        // 2. Normal append (well under the follow window).
        std::size_t base = events.size();
        AppendToFile(path, kNormalAppend);
        events = collector.WaitForAtLeastNonUnchanged(base, 1, kEventTimeout);
        auto meaningful = DropUnchanged(events, base);
        const bool appendedOk =
            !meaningful.empty() && meaningful[0].kind == FileChangeKind::Appended &&
            !meaningful[0].rapidGrowth && meaningful[0].followSnapshot != nullptr &&
            BytesEqual(meaningful[0].followSnapshot->data.data() +
                           meaningful[0].followSnapshot->data.size() - kNormalAppend.size(),
                       kNormalAppend.size(), kNormalAppend);
        Report(log, appendedOk, L"FileWatchHandler: a normal append produces one Appended event");
        allPassed &= appendedOk;

        // 3. Rapid growth: must tile the whole gap losslessly, in order.
        base = events.size();
        const std::int64_t sizeBeforeRapidGrowth =
            static_cast<std::int64_t>(kInitialContent.size() + kNormalAppend.size());
        AppendToFile(path, rapidContent);
        const std::size_t expectedChunks =
            (rapidContent.size() + kFollowWindowSize - 1) / kFollowWindowSize;
        events = collector.WaitForAtLeastNonUnchanged(base, expectedChunks, kEventTimeout);
        meaningful = DropUnchanged(events, base);

        bool rapidOk = meaningful.size() >= expectedChunks;
        for (std::size_t i = 0; rapidOk && i < expectedChunks; ++i) {
            const FileChangeEvent& event = meaningful[i];
            const std::size_t chunkStart = i * kFollowWindowSize;
            const std::size_t chunkLength =
                (std::min)(kFollowWindowSize, rapidContent.size() - chunkStart);
            rapidOk = event.kind == FileChangeKind::Appended && event.rapidGrowth &&
                      event.followSnapshot != nullptr &&
                      BytesEqual(event.followSnapshot->data.data(), event.followSnapshot->data.size(),
                                 std::string_view(rapidContent).substr(chunkStart, chunkLength));
        }
        Report(log, rapidOk,
               L"FileWatchHandler: rapid growth is reported as a gap-free, in-order chunk sequence");
        allPassed &= rapidOk;

        // The handler publishes the display-sized tail window only AFTER it
        // fired the last chunk event (no event of its own) - so wait for it
        // instead of reading once: on a slow machine (CI runner) this thread
        // can wake up and read before the handler thread got there.
        const std::int64_t sizeAfterRapidGrowth =
            sizeBeforeRapidGrowth + static_cast<std::int64_t>(rapidContent.size());
        const auto isFinalWindow = [&](const std::shared_ptr<const FileWindowSnapshot>& snapshot) {
            return snapshot != nullptr && snapshot->data.size() == kFollowWindowSize &&
                   BytesEqual(snapshot->data.data(), snapshot->data.size(),
                              std::string_view(rapidContent)
                                  .substr(rapidContent.size() - kFollowWindowSize, kFollowWindowSize));
        };
        auto followAfterRapid = handler.FollowSnapshot();
        const auto finalWindowDeadline = std::chrono::steady_clock::now() + kEventTimeout;
        while (!isFinalWindow(followAfterRapid) && std::chrono::steady_clock::now() < finalWindowDeadline) {
            Sleep(10);
            followAfterRapid = handler.FollowSnapshot();
        }
        const bool finalWindowOk = isFinalWindow(followAfterRapid);
        Report(log, finalWindowOk,
               L"FileWatchHandler: after rapid growth, FollowSnapshot() is a proper display-sized "
               L"tail window, not just the last catch-up chunk");
        allPassed &= finalWindowOk;

        // 4. In-place shrink - and the writer must still not be hindered.
        base = events.size();
        HANDLE truncateHandle = CreateFileW(
            path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        bool truncateSucceeded = false;
        if (truncateHandle != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER truncatedSize{};
            truncatedSize.QuadPart = static_cast<LONGLONG>(kInitialContent.size());
            SetFilePointerEx(truncateHandle, truncatedSize, nullptr, FILE_BEGIN);
            truncateSucceeded = SetEndOfFile(truncateHandle) != 0;
            CloseHandle(truncateHandle);
        }
        Report(log, truncateSucceeded,
               L"FileWatchHandler: a writer's in-place shrink still succeeds while the handler is "
               L"watching (no ERROR_USER_MAPPED_FILE regression)");
        allPassed &= truncateSucceeded;

        events = collector.WaitForAtLeastNonUnchanged(base, 1, kEventTimeout);
        meaningful = DropUnchanged(events, base);
        const bool truncatedOk =
            !meaningful.empty() && meaningful[0].kind == FileChangeKind::TruncatedInPlace &&
            meaningful[0].fileSize == static_cast<std::int64_t>(kInitialContent.size());
        Report(log, truncatedOk, L"FileWatchHandler: an in-place shrink produces a TruncatedInPlace event");
        allPassed &= truncatedOk;

        // 5. Rotation.
        base = events.size();
        MoveFileExW(path.c_str(), rotatedAsidePath.c_str(), MOVEFILE_REPLACE_EXISTING);
        {
            HANDLE newFileHandle = CreateFileW(
                path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (newFileHandle != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(newFileHandle, kRotatedContent.data(),
                           static_cast<DWORD>(kRotatedContent.size()), &written, nullptr);
                CloseHandle(newFileHandle);
            }
        }
        events = collector.WaitForAtLeastNonUnchanged(base, 1, kEventTimeout);
        meaningful = DropUnchanged(events, base);
        constexpr std::wstring_view kRotatedAsideFileName =
            L"AVTail_FileWatchHandler_SmokeTest.rotated.tmp";
        const bool rotatedOk =
            !meaningful.empty() && meaningful[0].kind == FileChangeKind::Rotated &&
            meaningful[0].followSnapshot != nullptr &&
            BytesEqual(meaningful[0].followSnapshot->data.data(), meaningful[0].followSnapshot->data.size(),
                       kRotatedContent) &&
            meaningful[0].rotatedFromPath.size() >= kRotatedAsideFileName.size() &&
            meaningful[0].rotatedFromPath.compare(
                meaningful[0].rotatedFromPath.size() - kRotatedAsideFileName.size(),
                kRotatedAsideFileName.size(), kRotatedAsideFileName) == 0;
        Report(log, rotatedOk,
               L"FileWatchHandler: a rename-based rotation produces a Rotated event with the new "
               L"content and correct rotatedFromPath");
        allPassed &= rotatedOk;

        // 6. Deleted (debounced, fires once).
        base = events.size();
        DeleteFileW(path.c_str());
        events = collector.WaitForAtLeast(base + 1, kEventTimeout);
        const bool deletedOk = events.size() >= base + 1 && events[base].kind == FileChangeKind::Deleted;
        Report(log, deletedOk, L"FileWatchHandler: a deleted file produces a debounced Deleted event");
        allPassed &= deletedOk;

        // Give it several more poll cycles - must not fire Deleted again.
        const auto afterExtraWait = collector.WaitForAtLeast(base + 2, kPollInterval * 10);
        const std::size_t deletedCount = static_cast<std::size_t>(std::count_if(
            afterExtraWait.begin() + static_cast<std::ptrdiff_t>(base), afterExtraWait.end(),
            [](const FileChangeEvent& e) { return e.kind == FileChangeKind::Deleted; }));
        const bool deletedOnceOk = deletedCount == 1;
        Report(log, deletedOnceOk, L"FileWatchHandler: Deleted fires only once, not every poll cycle");
        allPassed &= deletedOnceOk;

        // 7. Recreate the file (picked up as Rotated - the old handle's
        // identity differs from the new file's), then exercise the manual
        // display window independently of the follow buffer.
        base = afterExtraWait.size();
        {
            HANDLE recreateHandle = CreateFileW(
                path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (recreateHandle != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(recreateHandle, kInitialContent.data(),
                           static_cast<DWORD>(kInitialContent.size()), &written, nullptr);
                CloseHandle(recreateHandle);
            }
        }
        collector.WaitForAtLeast(base + 1, kEventTimeout);

        handler.RequestDisplayWindow(0, kInitialContent.size());
        bool manualOk = false;
        for (int attempt = 0; attempt < 50 && !manualOk; ++attempt) {
            Sleep(20);
            const auto display = handler.DisplaySnapshot();
            manualOk = handler.IsManualMode() && display != nullptr &&
                       BytesEqual(display->data.data(), display->data.size(), kInitialContent);
        }
        Report(log, manualOk, L"FileWatchHandler: RequestDisplayWindow() switches to manual mode");
        allPassed &= manualOk;

        // The follow buffer must keep tracking the tail independently of
        // the manual display window.
        AppendToFile(path, kNormalAppend);
        bool followStillMovingOk = false;
        for (int attempt = 0; attempt < 50 && !followStillMovingOk; ++attempt) {
            Sleep(20);
            const auto follow = handler.FollowSnapshot();
            followStillMovingOk =
                follow != nullptr &&
                BytesEqual(follow->data.data() + follow->data.size() - kNormalAppend.size(),
                           kNormalAppend.size(), kNormalAppend);
        }
        const bool displayUnaffectedOk =
            handler.IsManualMode() && handler.DisplaySnapshot() != nullptr &&
            BytesEqual(handler.DisplaySnapshot()->data.data(), handler.DisplaySnapshot()->data.size(),
                       kInitialContent);
        Report(log, followStillMovingOk && displayUnaffectedOk,
               L"FileWatchHandler: the follow buffer keeps advancing while a manual display window "
               L"is active, unaffected by it");
        allPassed &= followStillMovingOk && displayUnaffectedOk;

        handler.ReleaseManualWindow();
        bool releasedOk = false;
        for (int attempt = 0; attempt < 50 && !releasedOk; ++attempt) {
            Sleep(20);
            releasedOk = !handler.IsManualMode() && handler.DisplaySnapshot() == handler.FollowSnapshot();
        }
        Report(log, releasedOk, L"FileWatchHandler: ReleaseManualWindow() returns to mirroring the follow buffer");
        allPassed &= releasedOk;

        // 8. Stop() must join cleanly (this call itself would hang the test
        // process if it did not).
        handler.Stop();
    }

    if (!DeleteFileW(path.c_str())) {
        log.push_back(L"NOTE - could not delete " + path);
    }
    if (!DeleteFileW(rotatedAsidePath.c_str())) {
        log.push_back(L"NOTE - could not delete " + rotatedAsidePath);
    }

    // 9. Overload: a rapid-growth catch-up too large for one poll interval.
    //
    // NON-DETERMINISTIC BY NATURE - unlike every other check in this file,
    // this one depends on real wall-clock timing (whether ~31,000 chunk
    // reads/publishes/callback-dispatches complete within 5ms), not just on
    // program logic. Sized deliberately generously (tiny poll interval,
    // huge chunk count) so it reliably exceeds the budget on any
    // realistically fast machine, but on unusual hardware or under heavy
    // system load it could in principle pass through the "fast" path
    // without ever triggering Overload, or (far less likely) fail to fully
    // catch up within the test's own generous timeout. If this specific
    // check ever flakes, that is why - see docs/Decisions.md.
    {
        const std::wstring overloadPath = tempDir + L"AVTail_FileWatchHandler_SmokeTest_Overload.tmp";
        {
            HANDLE createHandle = CreateFileW(
                overloadPath.c_str(), GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL, nullptr);
            if (createHandle != INVALID_HANDLE_VALUE) {
                CloseHandle(createHandle);
            }
        }

        constexpr std::size_t kTinyWindow = 16;
        constexpr auto kTinyPollInterval = std::chrono::milliseconds(5);
        // ~6,250 chunks at 16 bytes each - comfortably more than a 5ms
        // budget can process in one cycle even in an optimized build, but
        // still small enough that full catch-up (across many capped
        // cycles) finishes within this test's own timeout even in an
        // unoptimized Debug build with checked-iterator overhead, where
        // this was empirically found to be roughly 5x slower per chunk.
        constexpr std::size_t kHugeAppendSize = 100'000;

        std::string hugeContent(kHugeAppendSize, '\0');
        for (std::size_t i = 0; i < hugeContent.size(); ++i) {
            hugeContent[i] = static_cast<char>('a' + (i % 26));
        }

        EventCollector overloadCollector;
        FileWatchHandler overloadHandler(overloadPath, kTinyPollInterval, kTinyWindow);
        overloadHandler.SetEventCallback(std::ref(overloadCollector));

        const bool overloadStartOk = overloadHandler.Start();
        Report(log, overloadStartOk, L"FileWatchHandler: overload-test handler starts");
        allPassed &= overloadStartOk;

        if (overloadStartOk) {
            overloadCollector.WaitForAtLeast(1, kEventTimeout);  // initial Loaded, empty file.
            AppendToFile(overloadPath, hugeContent);

            const auto withOverload =
                overloadCollector.WaitForKind(FileChangeKind::Overload, kEventTimeout);
            const bool overloadFiredOk = std::any_of(
                withOverload.begin(), withOverload.end(),
                [](const FileChangeEvent& e) { return e.kind == FileChangeKind::Overload; });
            Report(log, overloadFiredOk,
                   L"FileWatchHandler: a catch-up too large for one poll interval produces an "
                   L"Overload event");
            allPassed &= overloadFiredOk;

            // Overload defers work, it never drops it - the whole backlog
            // must eventually still arrive.
            const auto finalSize = static_cast<std::int64_t>(hugeContent.size());
            bool caughtUpOk = false;
            for (int attempt = 0; attempt < 300 && !caughtUpOk; ++attempt) {
                Sleep(50);
                const auto follow = overloadHandler.FollowSnapshot();
                caughtUpOk = follow != nullptr && follow->fileSize == finalSize &&
                             !overloadHandler.IsOverloaded();
            }
            Report(log, caughtUpOk,
                   L"FileWatchHandler: eventually fully catches up after an Overload and clears the "
                   L"status");
            allPassed &= caughtUpOk;

            if (caughtUpOk) {
                // Reconstruct the appended content from every Appended
                // event's snapshot, in order - must match exactly, proving
                // nothing was skipped or duplicated across the cycles it
                // took to catch up.
                std::string reconstructed;
                for (const FileChangeEvent& event : overloadCollector.Snapshot()) {
                    if (event.kind == FileChangeKind::Appended && event.followSnapshot) {
                        reconstructed.append(
                            reinterpret_cast<const char*>(event.followSnapshot->data.data()),
                            event.followSnapshot->data.size());
                    }
                }
                const bool losslessOk = reconstructed == hugeContent;
                Report(log, losslessOk,
                       L"FileWatchHandler: the full appended content is recoverable from Appended "
                       L"events despite the Overload cutoff (deferred, not lost)");
                allPassed &= losslessOk;
            }

            overloadHandler.Stop();
        }

        if (!DeleteFileW(overloadPath.c_str())) {
            log.push_back(L"NOTE - could not delete " + overloadPath);
        }
    }

    return allPassed;
}

namespace {

// A local class so __FUNCTION__ at the AVTAIL_LOG_* call sites below yields
// a "Class::Method"-shaped signature, exercising Logging's class/method
// split the same way real call sites would.
class LoggingProbe {
public:
    void Run() {
        AVTAIL_LOG_ERR(L"err message");
        AVTAIL_LOG_WRN(L"wrn message");
        AVTAIL_LOG_INF(L"inf message");
        AVTAIL_LOG_DBG(L"dbg message");
        AVTAIL_LOG_VBS(L"vbs message");
        Traced();
    }

    void Traced() { AVTAIL_LOG_TRC_SCOPE(); }
};

}  // namespace

bool RunLoggingSmokeTest(std::vector<std::wstring>& log) {
    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength =
        GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"Logging: could not determine a temp directory");
        return false;
    }
    const std::wstring tempDir(tempDirBuffer, tempDirLength);
    const std::wstring allLevelsPath = tempDir + L"AVTail_Logging_SmokeTest_AllLevels.tmp";
    const std::wstring filteredPath = tempDir + L"AVTail_Logging_SmokeTest_Filtered.tmp";

    bool allPassed = true;

    {
        const bool initOk = avtail::log::Initialize(allLevelsPath, avtail::log::Level::Vbs);
        Report(log, initOk, L"Logging: Initialize() succeeds with minLevel Vbs");
        allPassed &= initOk;

        if (initOk) {
            LoggingProbe probe;
            probe.Run();
            avtail::log::Shutdown();

            std::string contents;
            const bool readOk = ReadFileFully(allLevelsPath, contents);
            Report(log, readOk, L"Logging: log file can be read back");
            allPassed &= readOk;

            if (readOk) {
                const bool timestampOk = LooksLikeTimestampPrefix(contents);
                Report(log, timestampOk, L"Logging: line starts with yyyy-MM-dd HH:mm:ss,fff");
                allPassed &= timestampOk;

                const bool errOk =
                    contents.find("| ERR | ") != std::string::npos &&
                    contents.find("LoggingProbe | Run | err message") != std::string::npos;
                Report(log, errOk, L"Logging: ERR line has level, class/method and text");
                allPassed &= errOk;

                const bool wrnOk =
                    contents.find("| WRN | ") != std::string::npos &&
                    contents.find("LoggingProbe | Run | wrn message") != std::string::npos;
                Report(log, wrnOk, L"Logging: WRN line present");
                allPassed &= wrnOk;

                const bool infOk =
                    contents.find("| INF | ") != std::string::npos &&
                    contents.find("LoggingProbe | Run | inf message") != std::string::npos;
                Report(log, infOk, L"Logging: INF line present");
                allPassed &= infOk;

                const bool dbgOk =
                    contents.find("| DBG | ") != std::string::npos &&
                    contents.find("LoggingProbe | Run | dbg message") != std::string::npos;
                Report(log, dbgOk, L"Logging: DBG line present");
                allPassed &= dbgOk;

                const bool vbsOk =
                    contents.find("| VBS | ") != std::string::npos &&
                    contents.find("LoggingProbe | Run | vbs message") != std::string::npos;
                Report(log, vbsOk, L"Logging: VBS line present");
                allPassed &= vbsOk;

                const bool traceOk =
                    contents.find("| TRC | ") != std::string::npos &&
                    contents.find("LoggingProbe | Traced | Enter") != std::string::npos &&
                    contents.find("LoggingProbe | Traced | Exit") != std::string::npos;
                Report(log, traceOk, L"Logging: AVTAIL_LOG_TRC_SCOPE() logs both Enter and Exit");
                allPassed &= traceOk;
            }
        }
    }

    {
        const bool initOk = avtail::log::Initialize(filteredPath, avtail::log::Level::Wrn);
        Report(log, initOk, L"Logging: Initialize() succeeds with minLevel Wrn");
        allPassed &= initOk;

        if (initOk) {
            AVTAIL_LOG_INF(L"should be filtered out");
            avtail::log::Shutdown();

            std::string contents;
            const bool readOk = ReadFileFully(filteredPath, contents);
            allPassed &= readOk;

            const bool filteredOk =
                readOk && contents.find("should be filtered out") == std::string::npos;
            Report(log, filteredOk, L"Logging: minLevel Wrn filters out an INF message");
            allPassed &= filteredOk;
        }
    }

    if (!DeleteFileW(allLevelsPath.c_str())) {
        log.push_back(L"NOTE - could not delete " + allLevelsPath);
    }
    if (!DeleteFileW(filteredPath.c_str())) {
        log.push_back(L"NOTE - could not delete " + filteredPath);
    }

    return allPassed;
}

bool RunTextDecoderSmokeTest(std::vector<std::wstring>& log) {
    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength =
        GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"TextDecoder: could not determine a temp directory");
        return false;
    }
    const std::wstring tempDir(tempDirBuffer, tempDirLength);
    const std::wstring path = tempDir + L"AVTail_TextDecoder_SmokeTest.tmp";

    bool allPassed = true;

    // --- BOM detection, longest pattern first (UTF-32LE's BOM has UTF-16LE's as a prefix) ---
    {
        std::vector<std::byte> content = BytesOf({0xFF, 0xFE, 0x00, 0x00});
        AppendBytesVec(content, AsciiToUtf32Bytes("hi", /*bigEndian=*/false));
        WriteAllBytes(path, content);
        const DetectedEncoding detected = DetectEncoding(path, EncodingConfig{});
        const bool ok = detected.encoding == Encoding::Utf32LE && detected.contentStartOffset == 4;
        Report(log, ok, L"TextDecoder: UTF-32LE BOM is not misdetected as UTF-16LE (prefix collision)");
        allPassed &= ok;
    }
    {
        WriteAllBytes(path, BytesOf({0xFF, 0xFE}));
        const DetectedEncoding detected = DetectEncoding(path, EncodingConfig{});
        const bool ok = detected.encoding == Encoding::Utf16LE && detected.contentStartOffset == 2;
        Report(log, ok, L"TextDecoder: plain UTF-16LE BOM is detected correctly");
        allPassed &= ok;
    }
    {
        WriteAllBytes(path, BytesOf({0xFE, 0xFF}));
        const DetectedEncoding detected = DetectEncoding(path, EncodingConfig{});
        const bool ok = detected.encoding == Encoding::Utf16BE && detected.contentStartOffset == 2;
        Report(log, ok, L"TextDecoder: UTF-16BE BOM is detected correctly");
        allPassed &= ok;
    }
    {
        WriteAllBytes(path, BytesOf({0x00, 0x00, 0xFE, 0xFF}));
        const DetectedEncoding detected = DetectEncoding(path, EncodingConfig{});
        const bool ok = detected.encoding == Encoding::Utf32BE && detected.contentStartOffset == 4;
        Report(log, ok, L"TextDecoder: UTF-32BE BOM is detected correctly");
        allPassed &= ok;
    }
    {
        std::vector<std::byte> content = BytesOf({0xEF, 0xBB, 0xBF});
        AppendBytesVec(content, StrBytes("hi"));
        WriteAllBytes(path, content);
        const DetectedEncoding detected = DetectEncoding(path, EncodingConfig{});
        const bool ok = detected.encoding == Encoding::Utf8 && detected.contentStartOffset == 3;
        Report(log, ok, L"TextDecoder: UTF-8 BOM is detected correctly");
        allPassed &= ok;
    }

    // --- No BOM: UTF-8 heuristic, then fallback ---
    {
        WriteAllBytes(path, StrBytes("plain ascii utf-8 content\nline2\n"));
        const DetectedEncoding detected = DetectEncoding(path, EncodingConfig{});
        const bool ok = detected.encoding == Encoding::Utf8 && detected.contentStartOffset == 0;
        Report(log, ok, L"TextDecoder: no BOM, valid UTF-8 content -> heuristic picks UTF-8");
        allPassed &= ok;
    }
    {
        WriteAllBytes(path, BytesOf({0x41, 0x80, 0x42}));  // 'A', stray continuation byte, 'B' - invalid UTF-8.
        EncodingConfig config;
        config.fallbackEncoding = Encoding::Ansi;
        const DetectedEncoding detected = DetectEncoding(path, config);
        const bool ok = detected.encoding == Encoding::Ansi && detected.contentStartOffset == 0;
        Report(log, ok, L"TextDecoder: no BOM, invalid UTF-8 -> falls back to the configured encoding");
        allPassed &= ok;
    }
    {
        std::vector<std::byte> content = BytesOf({0xEF, 0xBB, 0xBF});
        AppendBytesVec(content, StrBytes("hi"));
        WriteAllBytes(path, content);
        EncodingConfig config;
        config.mode = EncodingConfig::Mode::Static;
        config.staticEncoding = Encoding::Utf16BE;
        const DetectedEncoding detected = DetectEncoding(path, config);
        const bool ok = detected.encoding == Encoding::Utf16BE && detected.contentStartOffset == 0;
        Report(log, ok, L"TextDecoder: Static mode ignores content entirely, even a BOM");
        allPassed &= ok;
    }

    // --- Rotation re-detection: BOM found -> new encoding; no BOM -> keep previous ---
    {
        WriteAllBytes(path, BytesOf({0xFE, 0xFF}));
        const DetectedEncoding redetected =
            RedetectEncodingOnRotation(path, EncodingConfig{}, Encoding::Utf8);
        const bool ok = redetected.encoding == Encoding::Utf16BE;
        Report(log, ok, L"TextDecoder: rotation re-detection picks up a new BOM");
        allPassed &= ok;
    }
    {
        WriteAllBytes(path, StrBytes("plain ascii, would heuristically be UTF-8\n"));
        const DetectedEncoding redetected =
            RedetectEncodingOnRotation(path, EncodingConfig{}, Encoding::Ansi);
        const bool ok = redetected.encoding == Encoding::Ansi;
        Report(log, ok,
               L"TextDecoder: rotation re-detection without a BOM keeps the previous encoding "
               L"(no heuristic re-attempt)");
        allPassed &= ok;
    }
    DeleteFileW(path.c_str());

    // --- Line-ending modes, via the stateless windowed decoder (windowStart == 0, so no
    // leading-fragment drop interferes with reading the boundaries) ---
    {
        const std::string content = "line1\r\nline2\rstillline2\nline3";
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        const auto lines = DecodeWindowedLines(0, reinterpret_cast<const std::byte*>(content.data()),
                                                content.size(), config);
        const bool ok =
            lines.size() == 2 &&
            BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "line1") &&
            BytesEqual(lines[1].bytes.data(), lines[1].bytes.size(), "line2\rstillline2");
        Report(log, ok,
               L"TextDecoder: Lf mode strips a CRLF's \\r, leaves a lone \\r as literal content");
        allPassed &= ok;
    }
    {
        const std::string content = "line1\r\nline2\rstillline2\nline3";
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Cr, 0};
        const auto lines = DecodeWindowedLines(0, reinterpret_cast<const std::byte*>(content.data()),
                                                content.size(), config);
        const bool ok = lines.size() == 2 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "line1") &&
                        BytesEqual(lines[1].bytes.data(), lines[1].bytes.size(), "\nline2");
        Report(log, ok, L"TextDecoder: Cr mode triggers only on \\r, LF is not special-cased");
        allPassed &= ok;
    }
    {
        const std::string content = "line1\r\nline2\rstillline2\nline3";
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::CrAndLf, 0};
        const auto lines = DecodeWindowedLines(0, reinterpret_cast<const std::byte*>(content.data()),
                                                content.size(), config);
        const bool ok = lines.size() == 3 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "line1") &&
                        BytesEqual(lines[1].bytes.data(), lines[1].bytes.size(), "line2") &&
                        BytesEqual(lines[2].bytes.data(), lines[2].bytes.size(), "stillline2");
        Report(log, ok,
               L"TextDecoder: CrAndLf mode treats CR and LF as independent triggers, pairs CRLF "
               L"into one terminator (no empty line)");
        allPassed &= ok;
    }

    // --- DecodeWindowedLines: leading fragment and trailing leftover are dropped ---
    {
        const std::string content = "fragment\nclean line\ntrailing partial";
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        // windowStartOffset = 5 (> contentStartOffset 0) - the window does not begin at a
        // confirmed line start, so the leading fragment must be dropped, and the trailing
        // unterminated remainder must be dropped too.
        const auto lines = DecodeWindowedLines(5, reinterpret_cast<const std::byte*>(content.data()) + 5,
                                                content.size() - 5, config);
        const bool ok = lines.size() == 1 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "clean line");
        Report(log, ok,
               L"TextDecoder: DecodeWindowedLines() drops a leading fragment and a trailing "
               L"leftover, keeping only confirmed complete lines");
        allPassed &= ok;
    }
    {
        // A window starting exactly at file offset 0 (== contentStartOffset) must NOT have its
        // first line dropped - it is a genuine, confirmed line start.
        const std::string content = "first\nsecond\n";
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        const auto lines = DecodeWindowedLines(0, reinterpret_cast<const std::byte*>(content.data()),
                                                content.size(), config);
        const bool ok = lines.size() == 2 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "first") &&
                        BytesEqual(lines[1].bytes.data(), lines[1].bytes.size(), "second");
        Report(log, ok, L"TextDecoder: a window starting at the true file start keeps its first line");
        allPassed &= ok;
    }
    {
        // A window that starts before a multi-byte BOM's end (e.g. a display window jumped to
        // file offset 0) must not leak the BOM bytes into the first line's content.
        std::vector<std::byte> content = BytesOf({0xEF, 0xBB, 0xBF});
        AppendBytesVec(content, StrBytes("first\nsecond\n"));
        const DecoderConfig config{Encoding::Utf8, /*contentStartOffset=*/3, LineEndingMode::Lf, 0};
        const auto lines = DecodeWindowedLines(0, content.data(), content.size(), config);
        const bool ok = lines.size() == 2 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "first") &&
                        BytesEqual(lines[1].bytes.data(), lines[1].bytes.size(), "second");
        Report(log, ok, L"TextDecoder: a window overlapping a BOM never leaks BOM bytes into a line");
        allPassed &= ok;
    }

    // --- StreamingTextDecoder: seam continuity across Feed() calls ---
    {
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(0, config);

        const std::string chunk1 = "hello wor";
        const std::string chunk2 = "ld\nsecond line\nthir";
        const auto lines1 =
            decoder.Feed(0, reinterpret_cast<const std::byte*>(chunk1.data()), chunk1.size());
        const auto lines2 = decoder.Feed(static_cast<std::int64_t>(chunk1.size()),
                                          reinterpret_cast<const std::byte*>(chunk2.data()), chunk2.size());
        const auto leftover = decoder.PendingLeftover();

        const bool ok = lines1.empty() && lines2.size() == 2 && lines2[0].fileOffset == 0 &&
                        BytesEqual(lines2[0].bytes.data(), lines2[0].bytes.size(), "hello world") &&
                        BytesEqual(lines2[1].bytes.data(), lines2[1].bytes.size(), "second line") &&
                        leftover.has_value() && leftover->isLeftover &&
                        BytesEqual(leftover->bytes.data(), leftover->bytes.size(), "thir");
        Report(log, ok,
               L"TextDecoder: StreamingTextDecoder completes a line split across two Feed() calls "
               L"and exposes the trailing remainder as a leftover");
        allPassed &= ok;

        if (leftover) {
            const std::wstring leftoverText = DecodeLineText(*leftover, config);
            const bool ellipsisOk = leftoverText == L"thir...";
            Report(log, ellipsisOk, L"TextDecoder: DecodeLineText() appends an ellipsis for a leftover line");
            allPassed &= ellipsisOk;
        }
    }

    // --- StreamingTextDecoder: a chunk boundary splitting a UTF-16 code unit ---
    {
        const DecoderConfig config{Encoding::Utf16LE, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(0, config);

        const std::vector<std::byte> allBytes = AsciiToUtf16Bytes("ab\ncd\n", /*bigEndian=*/false);
        const auto lines1 = decoder.Feed(0, allBytes.data(), 3);  // splits 'b's code unit in half.
        const auto lines2 = decoder.Feed(3, allBytes.data() + 3, allBytes.size() - 3);

        const bool ok = lines1.empty() && lines2.size() == 2 &&
                        DecodeLineText(lines2[0], config) == L"ab" &&
                        DecodeLineText(lines2[1], config) == L"cd";
        Report(log, ok,
               L"TextDecoder: a Feed() chunk boundary splitting a UTF-16 code unit is handled "
               L"correctly (no corruption, no false line break)");
        allPassed &= ok;
    }

    // --- StreamingTextDecoder: initial alignment when the base offset is not code-unit-aligned ---
    {
        const DecoderConfig config{Encoding::Utf16LE, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        // Offset 5 relative to contentStartOffset 0 is both code-unit-
        // misaligned AND not a confirmed line start (0 != 5) - this single
        // Feed() call therefore exercises both AlignmentSkip() (the stray
        // byte before "x" must be dropped so scanning of "x\ny\n" lines up
        // correctly) and the leading-fragment discard fixed alongside this
        // test (docs/Decisions.md #15): the resulting first *line*, "x", is
        // itself an unconfirmed fragment (its true start, if any, lies
        // before offset 5) and must not be reported either. "y" - the next,
        // fully confirmed line - is what proves both mechanisms worked:
        // wrong alignment would corrupt or miss it, and a missing discard
        // would additionally report "x".
        decoder.Reset(5, config);

        std::vector<std::byte> buffer = BytesOf({0x00});  // one stray byte to be skipped.
        AppendBytesVec(buffer, AsciiToUtf16Bytes("x\ny\n", /*bigEndian=*/false));
        const auto lines = decoder.Feed(5, buffer.data(), buffer.size());

        const bool ok = lines.size() == 1 && lines[0].fileOffset == 10 &&
                        DecodeLineText(lines[0], config) == L"y";
        Report(log, ok,
               L"TextDecoder: Feed() re-aligns to a code-unit boundary AND drops the resulting "
               L"leading fragment when the base offset is not a confirmed line start");
        allPassed &= ok;
    }

    // --- StreamingTextDecoder: leading-fragment discard (docs/Decisions.md #15) ---
    {
        // Mirrors the "FileWatchHandler follow window starts mid-file"
        // scenario directly: Reset() at an arbitrary byte offset deep past
        // contentStartOffset. The bytes up to the first terminator are a
        // fragment whose true beginning was never read - Feed() must not
        // report them as a line, only "second" (a fully bracketed, genuine
        // line) should come back.
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(1000, config);

        const std::string chunk = "fragmentTail\nsecond\nthird partial";
        const auto lines =
            decoder.Feed(1000, reinterpret_cast<const std::byte*>(chunk.data()), chunk.size());
        const auto leftover = decoder.PendingLeftover();

        const bool ok = lines.size() == 1 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "second") &&
                        leftover.has_value() &&
                        BytesEqual(leftover->bytes.data(), leftover->bytes.size(), "third partial");
        Report(log, ok,
               L"TextDecoder: StreamingTextDecoder drops a leading fragment after Reset() at a "
               L"non-confirmed offset, same policy as DecodeWindowedLines()'s dropFirst");
        allPassed &= ok;
    }
    {
        // The pathological case: the very first Feed() after a non-
        // confirmed Reset() does not even contain one full line yet (an
        // extremely long first line, or simply a small follow window still
        // catching up). PendingLeftover() must stay silent rather than
        // display the fragment as if it were a legitimate, growing live-tail
        // line - its true beginning is still missing.
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(1000, config);

        const std::string chunk = "still no terminator here";
        const auto lines =
            decoder.Feed(1000, reinterpret_cast<const std::byte*>(chunk.data()), chunk.size());

        const bool ok = lines.empty() && !decoder.PendingLeftover().has_value();
        Report(log, ok,
               L"TextDecoder: an unterminated leading fragment is not exposed via "
               L"PendingLeftover() either, until a real line boundary confirms where content starts");
        allPassed &= ok;
    }
    {
        // Reset() exactly at contentStartOffset (the real, BOM-aware file
        // start) must NOT drop the first line - it is genuinely confirmed,
        // not a fragment. Regression guard for the "hello world" streaming
        // test above, stated as its own explicit case.
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(0, config);

        const std::string chunk = "first\nsecond\n";
        const auto lines =
            decoder.Feed(0, reinterpret_cast<const std::byte*>(chunk.data()), chunk.size());

        const bool ok = lines.size() == 2 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "first") &&
                        BytesEqual(lines[1].bytes.data(), lines[1].bytes.size(), "second");
        Report(log, ok,
               L"TextDecoder: Reset() at the true confirmed file start keeps its first line");
        allPassed &= ok;
    }

    // --- StreamingTextDecoder: runaway-line memory bound (docs/Decisions.md
    // #17, "Robustheit bei extrem langen Zeilen") - a line with no
    // terminator must never make pendingBytes_ grow without limit. ---
    {
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config, /*maxLineBytes=*/10);
        decoder.Reset(0, config);

        // 25 bytes, no terminator at all - must be force-cut into
        // maxLineBytes_(10)-sized pieces rather than accumulated whole.
        const std::string chunk1(25, 'a');
        const auto lines1 = decoder.Feed(0, reinterpret_cast<const std::byte*>(chunk1.data()), chunk1.size());
        const bool ok1 = lines1.size() == 2 && lines1[0].fileOffset == 0 && lines1[0].isTruncated &&
                         BytesEqual(lines1[0].bytes.data(), lines1[0].bytes.size(), "aaaaaaaaaa") &&
                         lines1[1].fileOffset == 10 && lines1[1].isTruncated &&
                         BytesEqual(lines1[1].bytes.data(), lines1[1].bytes.size(), "aaaaaaaaaa") &&
                         decoder.IsCurrentLineTruncated() && decoder.MaxObservedLineBytes() == 10;
        Report(log, ok1,
               L"TextDecoder: a 25-byte unterminated run with maxLineBytes=10 is force-cut into two "
               L"10-byte truncated lines, never accumulated whole");
        allPassed &= ok1;

        // The remaining 5 pending bytes ("aaaaa") now get a real terminator,
        // completing that segment as a genuine (non-truncated) line -
        // IsCurrentLineTruncated() must clear the moment a real line
        // boundary is found, even though the line it completes started out
        // truncated.
        const std::string chunk2 = "\nshort\n";
        const auto lines2 = decoder.Feed(25, reinterpret_cast<const std::byte*>(chunk2.data()), chunk2.size());
        const bool ok2 = lines2.size() == 2 && !lines2[0].isTruncated && lines2[0].fileOffset == 20 &&
                         BytesEqual(lines2[0].bytes.data(), lines2[0].bytes.size(), "aaaaa") &&
                         !lines2[1].isTruncated && lines2[1].fileOffset == 26 &&
                         BytesEqual(lines2[1].bytes.data(), lines2[1].bytes.size(), "short") &&
                         !decoder.IsCurrentLineTruncated() && decoder.MaxObservedLineBytes() == 10;
        Report(log, ok2,
               L"TextDecoder: a previously-truncated line's tail, once it finally gets a real "
               L"terminator, completes as a genuine (non-truncated) line and clears IsCurrentLineTruncated()");
        allPassed &= ok2;
    }
    {
        // A single Feed() call delivering far more than maxLineBytes at
        // once (not just a little over) must still be cut into exact
        // maxLineBytes_-sized pieces, not one oversized piece - the bound
        // must hold regardless of how the caller chunks its input.
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config, /*maxLineBytes=*/10);
        decoder.Reset(0, config);

        // 1001 bytes: 100 full 10-byte cuts plus a 1-byte remainder still
        // within the cap (== maxLineBytes_ is allowed to keep accumulating -
        // only *exceeding* it triggers a cut, so a 1000-byte input would
        // stop at 99 cuts with exactly 10 bytes left pending; 1001 bytes
        // gives a clean, unambiguous "100 full cuts" expectation instead).
        const std::string chunk(1001, 'x');
        const auto lines = decoder.Feed(0, reinterpret_cast<const std::byte*>(chunk.data()), chunk.size());
        bool allExactlyTen = lines.size() == 100;
        for (std::size_t i = 0; allExactlyTen && i < lines.size(); ++i) {
            allExactlyTen = lines[i].isTruncated && lines[i].bytes.size() == 10 &&
                             lines[i].fileOffset == static_cast<std::int64_t>(i * 10);
        }
        const bool leftoverOk = decoder.PendingLeftover().has_value() &&
                                 decoder.PendingLeftover()->bytes.size() == 1;
        const bool ok = allExactlyTen && leftoverOk;
        Report(log, ok,
               L"TextDecoder: a single Feed() call 100x over maxLineBytes is cut into exactly "
               L"100 maxLineBytes-sized truncated lines in one pass, not one oversized line, with "
               L"the still-within-budget remainder left pending");
        allPassed &= ok;
    }
    {
        // Interaction with the leading-fragment discard (docs/Decisions.md
        // #15): an oversized UNCONFIRMED fragment (Reset() at a non-
        // confirmed offset) must still be bounded, but silently - no
        // TextLine is emitted for it (it was always going to be dropped
        // regardless of size), and it must not pollute the "how long was
        // the longest real line" statistic.
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config, /*maxLineBytes=*/10);
        decoder.Reset(1000, config);  // 1000 != contentStartOffset 0 - unconfirmed.

        const std::string garbage(50, 'z');  // no terminator - an oversized unconfirmed fragment.
        const auto lines = decoder.Feed(1000, reinterpret_cast<const std::byte*>(garbage.data()), garbage.size());
        const bool ok = lines.empty() && !decoder.IsCurrentLineTruncated() && decoder.MaxObservedLineBytes() == 0 &&
                        !decoder.PendingLeftover().has_value();
        Report(log, ok,
               L"TextDecoder: an oversized unconfirmed leading fragment is bounded silently - no "
               L"truncated line reported, and it does not affect MaxObservedLineBytes()/IsCurrentLineTruncated()");
        allPassed &= ok;
    }
    {
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        TextLine line;
        line.bytes = StrBytes("partial-too-long");
        line.isTruncated = true;
        const bool ok = DecodeLineText(line, config) == L"partial-too-long...[gekuerzt]";
        Report(log, ok, L"TextDecoder: DecodeLineText() marks a truncated line distinctly from a leftover one");
        allPassed &= ok;
    }
    {
        // Reset() (Loaded/Rotated/TruncatedInPlace - a fresh file) clears
        // both statistics, same as it clears every other running state.
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config, /*maxLineBytes=*/10);
        decoder.Reset(0, config);
        const std::string chunk(20, 'a');
        decoder.Feed(0, reinterpret_cast<const std::byte*>(chunk.data()), chunk.size());
        const bool hadStateBefore = decoder.IsCurrentLineTruncated() && decoder.MaxObservedLineBytes() > 0;

        decoder.Reset(0, config);
        const bool ok = hadStateBefore && !decoder.IsCurrentLineTruncated() && decoder.MaxObservedLineBytes() == 0;
        Report(log, ok, L"TextDecoder: Reset() clears IsCurrentLineTruncated()/MaxObservedLineBytes() for the new file");
        allPassed &= ok;
    }

    // --- StreamingTextDecoder: a CRLF split across two Feed() calls is one
    // terminator, not CR + an extra empty line (docs/Decisions.md #31). ---
    {
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::CrAndLf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(0, config);
        const std::string first = "aaa\r";
        const auto firstLines = decoder.Feed(0, reinterpret_cast<const std::byte*>(first.data()), first.size());
        const auto pending = decoder.PendingLeftover();
        const std::string second = "\nbbb\r\n";
        const auto secondLines = decoder.Feed(4, reinterpret_cast<const std::byte*>(second.data()), second.size());
        const bool ok = firstLines.empty() && pending &&
                        BytesEqual(pending->bytes.data(), pending->bytes.size(), "aaa") && secondLines.size() == 2 &&
                        BytesEqual(secondLines[0].bytes.data(), secondLines[0].bytes.size(), "aaa") &&
                        secondLines[0].fileOffset == 0 &&
                        BytesEqual(secondLines[1].bytes.data(), secondLines[1].bytes.size(), "bbb") &&
                        secondLines[1].fileOffset == 5;
        Report(log, ok, L"TextDecoder: a CRLF split across two Feed() calls ends exactly one line");
        allPassed &= ok;
    }

    // --- StreamingTextDecoder: overlap and gap recovery ---
    {
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(0, config);

        const std::string full = "aaa\nbbb\n";
        decoder.Feed(0, reinterpret_cast<const std::byte*>(full.data()), full.size());

        // Ordinary (non-rapid-growth) follow updates overlap heavily with what was already
        // processed - re-delivering "bbb\n" (already consumed) plus "ccc\n" (new) must not
        // duplicate "bbb".
        const std::string overlapping = "bbb\nccc\n";
        const auto lines =
            decoder.Feed(4, reinterpret_cast<const std::byte*>(overlapping.data()), overlapping.size());
        const bool ok =
            lines.size() == 1 && BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "ccc");
        Report(log, ok, L"TextDecoder: an overlapping Feed() only yields the genuinely new tail");
        allPassed &= ok;
    }
    {
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        StreamingTextDecoder decoder(config);
        decoder.Reset(0, config);

        const std::string partial = "no newline yet";
        decoder.Feed(0, reinterpret_cast<const std::byte*>(partial.data()), partial.size());
        const bool hadLeftoverBefore = decoder.PendingLeftover().has_value();

        // A gap (fileOffset far beyond what was expected) should not happen given
        // FileWatchHandler's gap-free design, but must be recovered from rather than corrupt
        // state forever. Offset 1000 is exactly as "unconfirmed" as a fresh Reset() at an
        // arbitrary offset would be (docs/Decisions.md #15) - the recovery has no more idea
        // whether it lands on a real line boundary than the original Reset() did, so the same
        // leading-fragment discard applies: "freshline" (the first line found after resuming) is
        // consumed but not reported, "secondline" (fully bracketed within the recovered stream)
        // is what proves the recovery itself still works correctly.
        const std::string freshContent = "freshline\nsecondline\n";
        const auto lines = decoder.Feed(1000, reinterpret_cast<const std::byte*>(freshContent.data()),
                                         freshContent.size());
        const bool ok = hadLeftoverBefore && lines.size() == 1 && lines[0].fileOffset == 1010 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "secondline") &&
                        !decoder.PendingLeftover().has_value();
        Report(log, ok,
               L"TextDecoder: a gap in Feed() offsets is recovered from (old leftover dropped, "
               L"resumes fresh at an unconfirmed offset - so its own first line is dropped too) "
               L"instead of staying permanently mis-aligned");
        allPassed &= ok;
    }

    // --- Decoding: replacement character on error, and each supported encoding round-trips ---
    {
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        TextLine line;
        line.bytes = BytesOf({0x41, 0x80, 0x42});
        const std::wstring text = DecodeLineText(line, config);
        const bool ok = text.size() == 3 && text[0] == L'A' &&
                        text[1] == static_cast<wchar_t>(0xFFFD) && text[2] == L'B';
        Report(log, ok, L"TextDecoder: an invalid UTF-8 byte decodes to one U+FFFD, not an abort");
        allPassed &= ok;
    }
    {
        const DecoderConfig config{Encoding::Utf16BE, 0, LineEndingMode::Lf, 0};
        TextLine line;
        line.bytes = AsciiToUtf16Bytes("hey", /*bigEndian=*/true);
        const bool ok = DecodeLineText(line, config) == L"hey";
        Report(log, ok, L"TextDecoder: UTF-16BE round-trips correctly");
        allPassed &= ok;
    }
    {
        const DecoderConfig config{Encoding::Utf32LE, 0, LineEndingMode::Lf, 0};
        TextLine line;
        line.bytes = AsciiToUtf32Bytes("yo", /*bigEndian=*/false);
        const bool ok = DecodeLineText(line, config) == L"yo";
        Report(log, ok, L"TextDecoder: UTF-32LE round-trips correctly");
        allPassed &= ok;
    }
    {
        const DecoderConfig config{Encoding::Utf32BE, 0, LineEndingMode::Lf, 0};
        TextLine line;
        line.bytes = AsciiToUtf32Bytes("zz", /*bigEndian=*/true);
        const bool ok = DecodeLineText(line, config) == L"zz";
        Report(log, ok, L"TextDecoder: UTF-32BE round-trips correctly");
        allPassed &= ok;
    }
    {
        // Windows-1252: 0xE9 is 'é' (U+00E9) - independent of the system's default ANSI code
        // page, since an explicit code page is configured here.
        const DecoderConfig config{Encoding::Ansi, 0, LineEndingMode::Lf, 1252};
        TextLine line;
        line.bytes = BytesOf({0x41, 0xE9, 0x42});
        const std::wstring text = DecodeLineText(line, config);
        const bool ok = text.size() == 3 && text[0] == L'A' &&
                        text[1] == static_cast<wchar_t>(0x00E9) && text[2] == L'B';
        Report(log, ok, L"TextDecoder: Ansi decoding uses the configured code page (1252, byte 0xE9)");
        allPassed &= ok;
    }
    {
        TextLine line;
        line.bytes = StrBytes("partial");
        line.isLeftover = true;
        const DecoderConfig config{Encoding::Utf8, 0, LineEndingMode::Lf, 0};
        const bool ok = DecodeLineText(line, config) == L"partial...";
        Report(log, ok, L"TextDecoder: DecodeLineText() marks a leftover line with an ellipsis");
        allPassed &= ok;
    }

    return allPassed;
}

bool RunFileViewManagerSmokeTest(std::vector<std::wstring>& log) {
    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength =
        GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"FileViewManager: could not determine a temp directory");
        return false;
    }
    const std::wstring tempDir(tempDirBuffer, tempDirLength);
    const std::wstring path = tempDir + L"AVTail_FileViewManager_SmokeTest.tmp";
    const std::wstring rotatedAsidePath = tempDir + L"AVTail_FileViewManager_SmokeTest.rotated.tmp";
    DeleteFileW(rotatedAsidePath.c_str());

    constexpr auto kPollInterval = std::chrono::milliseconds(20);
    constexpr auto kEventTimeout = std::chrono::milliseconds(3000);

    // UTF-8 BOM + two lines, so auto-detection has a real BOM to find.
    std::vector<std::byte> initialContent = BytesOf({0xEF, 0xBB, 0xBF});
    AppendBytesVec(initialContent, StrBytes("line1\nline2\n"));
    if (!WriteAllBytes(path, initialContent)) {
        Report(log, false, L"FileViewManager: could not create temp test file");
        return false;
    }

    bool allPassed = true;
    LineEventCollector collector;
    EncodingConfig encodingConfig;  // Auto, Ansi fallback.
    FileViewManager manager(path, encodingConfig, LineEndingMode::CrAndLf, kPollInterval,
                             /*followWindowSize=*/64);
    manager.SetLineChangeCallback(std::ref(collector));

    const bool startOk = manager.Start();
    Report(log, startOk, L"FileViewManager: Start() succeeds");
    allPassed &= startOk;

    if (startOk) {
        // 1. Loaded, with the BOM correctly detected and stripped from the content.
        auto events = collector.WaitForAtLeast(1, kEventTimeout);
        const bool encodingOk = manager.CurrentEncoding() == Encoding::Utf8;
        const bool loadedOk =
            !events.empty() && events[0].kind == FileChangeKind::Loaded && encodingOk &&
            events[0].newLines.size() == 2 &&
            BytesEqual(events[0].newLines[0].bytes.data(), events[0].newLines[0].bytes.size(), "line1") &&
            BytesEqual(events[0].newLines[1].bytes.data(), events[0].newLines[1].bytes.size(), "line2");
        Report(log, loadedOk,
               L"FileViewManager: Start() detects the UTF-8 BOM and produces a Loaded event with "
               L"the BOM stripped from the decoded lines");
        allPassed &= loadedOk;

        // 2. Append -> a new line arrives via the callback.
        std::size_t base = events.size();
        AppendToFile(path, "line3\n");
        events = collector.WaitForAtLeastNonUnchanged(base, 1, kEventTimeout);
        bool appendedOk = false;
        for (std::size_t i = base; i < events.size(); ++i) {
            if (events[i].kind == FileChangeKind::Appended && events[i].newLines.size() == 1 &&
                BytesEqual(events[i].newLines[0].bytes.data(), events[i].newLines[0].bytes.size(),
                           "line3")) {
                appendedOk = true;
                break;
            }
        }
        Report(log, appendedOk, L"FileViewManager: an append is translated into a new decoded line");
        allPassed &= appendedOk;

        // 3. Manual display window - independent of the follow stream, drops fragments.
        manager.RequestDisplayWindow(0, 30);
        bool displayOk = false;
        for (int attempt = 0; attempt < 50 && !displayOk; ++attempt) {
            Sleep(20);
            const auto lines = manager.DisplayLines();
            displayOk = manager.IsManualMode() && lines.size() >= 2 &&
                        BytesEqual(lines[0].bytes.data(), lines[0].bytes.size(), "line1") &&
                        BytesEqual(lines[1].bytes.data(), lines[1].bytes.size(), "line2");
        }
        Report(log, displayOk,
               L"FileViewManager: RequestDisplayWindow()/DisplayLines() decode the manual window, "
               L"BOM excluded, without needing the follow stream");
        allPassed &= displayOk;
        manager.ReleaseManualWindow();

        // 4. Runtime encoding override - re-syncs the follow stream as a fresh Loaded event.
        base = events.size();
        manager.SetEncodingOverride(Encoding::Ansi);
        auto overrideEvents = collector.WaitForKind(base, FileChangeKind::Loaded, kEventTimeout);
        bool overrideOk = false;
        for (std::size_t i = base; i < overrideEvents.size(); ++i) {
            if (overrideEvents[i].kind == FileChangeKind::Loaded) {
                overrideOk = manager.CurrentEncoding() == Encoding::Ansi;
                break;
            }
        }
        Report(log, overrideOk,
               L"FileViewManager: SetEncodingOverride() fires a fresh Loaded event and switches "
               L"CurrentEncoding()");
        allPassed &= overrideOk;

        // 5. Back to automatic detection - required before the rotation test below: a static
        // override (like Ansi just above) also pins the encoding for future rotations
        // (docs/Decisions.md #12), so without switching back to Auto here, the upcoming rotation
        // would deliberately keep using Ansi instead of re-detecting the new file's BOM.
        base = overrideEvents.size();
        manager.SetEncodingAuto();
        auto autoEvents = collector.WaitForKind(base, FileChangeKind::Loaded, kEventTimeout);
        bool autoOk = false;
        for (std::size_t i = base; i < autoEvents.size(); ++i) {
            if (autoEvents[i].kind == FileChangeKind::Loaded) {
                autoOk = manager.CurrentEncoding() == Encoding::Utf8;
                break;
            }
        }
        Report(log, autoOk,
               L"FileViewManager: SetEncodingAuto() re-probes the file and restores UTF-8 detection");
        allPassed &= autoOk;

        // 6. Rotation with a new BOM re-detects the encoding.
        base = autoEvents.size();
        MoveFileExW(path.c_str(), rotatedAsidePath.c_str(), MOVEFILE_REPLACE_EXISTING);
        std::vector<std::byte> rotatedContent = BytesOf({0xFE, 0xFF});
        AppendBytesVec(rotatedContent, AsciiToUtf16Bytes("rotated\n", /*bigEndian=*/true));
        WriteAllBytes(path, rotatedContent);
        auto rotatedEvents = collector.WaitForAtLeastNonUnchanged(base, 1, kEventTimeout);
        bool rotatedOk = false;
        for (std::size_t i = base; i < rotatedEvents.size(); ++i) {
            if (rotatedEvents[i].kind == FileChangeKind::Rotated) {
                rotatedOk = manager.CurrentEncoding() == Encoding::Utf16BE &&
                            rotatedEvents[i].newLines.size() == 1 &&
                            DecodeLineText(rotatedEvents[i].newLines[0],
                                           DecoderConfig{Encoding::Utf16BE, 0, LineEndingMode::CrAndLf, 0}) ==
                                L"rotated";
                break;
            }
        }
        Report(log, rotatedOk,
               L"FileViewManager: a rotation with a new BOM re-detects the encoding and decodes "
               L"the new file's content correctly");
        allPassed &= rotatedOk;

        manager.Stop();
    }

    if (!DeleteFileW(path.c_str())) {
        log.push_back(L"NOTE - could not delete " + path);
    }
    if (!DeleteFileW(rotatedAsidePath.c_str())) {
        log.push_back(L"NOTE - could not delete " + rotatedAsidePath);
    }

    return allPassed;
}

// Reproduces a real display bug reported against an already-tracked file,
// unrelated to Text-Highlighting (docs/Decisions.md, "Text-Highlighting:
// Engine + Rendering" entry): saving it in a text editor (observed:
// Notepad++) that saves by truncating and rewriting the whole file in place
// (CreateFileW(CREATE_ALWAYS) + WriteFile on the same path), not by
// appending, occasionally made a newly added line lose its leading
// character or produced a spurious extra blank line that shifted everything
// below it down by one.
//
// FileWatchHandler::HandleSizeChanged() (docs/Decisions.md #11) classifies a
// size change as TruncatedInPlace purely from "is the new size <= the size
// I last knew", comparing only the two poll snapshots - if a writer's
// truncate-then-rewrite completes within a single poll interval AND the
// file ends up net larger than before (the common case: the edit added
// lines), the shrink is never independently observed and the whole change
// is reported as an ordinary Appended growth instead. FileViewManager only
// resets its StreamingTextDecoder for Loaded/Rotated/TruncatedInPlace (see
// OnFileChangeEvent()), so a misclassified Appended leaves the decoder's
// offset bookkeeping from the OLD content in place while it is fed bytes
// read fresh from a file that was, for a moment, something else entirely.
//
// Driven through real file I/O and FileWatchHandler's real poll thread
// (not hand-crafted FileChangeEvents) - the race is specifically about what
// a poll can and cannot observe of a writer's truncate+rewrite, which is
// the thing under test. Splits every save into two WriteFile calls with a
// short sleep in between, at a different split point each cycle, so across
// many cycles the poll thread is overwhelmingly likely to catch at least
// one save markedly mid-rewrite without needing to hit an exact instant.
bool RunTruncateRewriteRaceSmokeTest(std::vector<std::wstring>& log) {
    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength =
        GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"Truncate+rewrite race: could not determine a temp directory");
        return false;
    }
    const std::wstring tempDir(tempDirBuffer, tempDirLength);
    const std::wstring path = tempDir + L"AVTail_TruncateRewriteRace_SmokeTest.tmp";

    constexpr auto kPollInterval = std::chrono::milliseconds(5);
    constexpr auto kEventTimeout = std::chrono::milliseconds(5000);
    constexpr int kSaveCycles = 60;

    auto joinContent = [](const std::vector<std::string>& lines) {
        std::string content;
        for (const auto& line : lines) {
            content += line;
            content += '\n';
        }
        return content;
    };

    std::vector<std::string> expectedLines{"line000", "line001", "line002"};
    std::string content = joinContent(expectedLines);
    // Static/no-BOM encoding: isolates this race from the separate (BOM-
    // detection-probe) concern noted in FileViewManager::OnFileChangeEvent -
    // this test is only about the truncation-vs-growth misclassification.
    EncodingConfig encodingConfig;
    encodingConfig.mode = EncodingConfig::Mode::Static;
    encodingConfig.staticEncoding = Encoding::Utf8;

    if (!WriteAllBytes(path, StrBytes(content))) {
        Report(log, false, L"Truncate+rewrite race: could not create temp test file");
        return false;
    }

    LineEventCollector collector;
    FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval,
                             /*followWindowSize=*/8192);
    manager.SetLineChangeCallback(std::ref(collector));

    const bool startOk = manager.Start();
    Report(log, startOk, L"Truncate+rewrite race: Start() succeeds");
    bool allPassed = startOk;

    if (startOk) {
        collector.WaitForAtLeast(1, kEventTimeout);

        for (int cycle = 0; cycle < kSaveCycles; ++cycle) {
            // Also edits an earlier line sometimes (not just appends at the
            // end) - a full-buffer rewrite makes no distinction between the
            // two, and a real edit is not restricted to the tail either.
            if (cycle % 5 == 0 && expectedLines.size() > 1) {
                expectedLines[1] = "edit" + std::to_string(cycle);
            }
            char buf[32];
            std::snprintf(buf, sizeof(buf), "line%03d", cycle + 3);
            expectedLines.push_back(buf);
            content = joinContent(expectedLines);

            HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (handle == INVALID_HANDLE_VALUE) {
                Report(log, false,
                       L"Truncate+rewrite race: could not reopen the temp test file for a save cycle");
                allPassed = false;
                break;
            }
            const std::size_t splitPoint = (content.size() * static_cast<std::size_t>(cycle % 11)) / 11;
            DWORD written = 0;
            WriteFile(handle, content.data(), static_cast<DWORD>(splitPoint), &written, nullptr);
            Sleep(3);  // straddles the 5ms poll interval at a different phase each cycle.
            WriteFile(handle, content.data() + splitPoint, static_cast<DWORD>(content.size() - splitPoint),
                       &written, nullptr);
            CloseHandle(handle);
            Sleep(2);
        }

        // Let the follow stream fully settle: wait until a non-Unchanged
        // event reports the final expected size, then a bit longer so any
        // trailing catch-up also lands.
        const std::int64_t expectedFinalSize = static_cast<std::int64_t>(content.size());
        bool settledOk = false;
        for (int attempt = 0; attempt < 250 && !settledOk; ++attempt) {
            Sleep(20);
            const auto events = collector.Snapshot();
            for (auto it = events.rbegin(); it != events.rend(); ++it) {
                if (it->kind != FileChangeKind::Unchanged && it->fileSize == expectedFinalSize) {
                    settledOk = true;
                    break;
                }
            }
        }
        Report(log, settledOk, L"Truncate+rewrite race: the follow stream catches up to the final file size");
        allPassed &= settledOk;

        Sleep(50);  // drain a few more heartbeats so nothing is still in flight.

        const std::vector<TextLine> displayed = ReplayDisplayedFollowLines(collector.Snapshot());
        bool contentOk = displayed.size() == expectedLines.size();
        for (std::size_t i = 0; contentOk && i < expectedLines.size(); ++i) {
            contentOk = displayed[i].bytes.size() == expectedLines[i].size() &&
                        BytesEqual(displayed[i].bytes.data(), displayed[i].bytes.size(), expectedLines[i]);
        }
        Report(log, contentOk,
               L"Truncate+rewrite race: repeated in-place truncate+rewrite saves under varied timing "
               L"never corrupt a line (no missing leading character, no spurious blank line, no shift)");
        allPassed &= contentOk;

        manager.Stop();
    }

    if (!DeleteFileW(path.c_str())) {
        log.push_back(L"NOTE - could not delete " + path);
    }

    return allPassed;
}

bool RunManualWindowPlannerSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;

    // Deliberately small, scaled-down Config values rather than the 1 MiB/
    // 100 KB real-world defaults - keeps the arithmetic in this test small
    // and legible; the policy under test (centering, margin-triggered
    // reload, edge-of-file guards) does not depend on the absolute scale.
    ManualWindowPlanner::Config config;
    config.windowSize = 1000;
    config.reloadMarginBytes = 100;

    // --- BeginAt(): centers, and clamps by shifting (not independently
    // clamping each edge) so a window near either end of the file still
    // gets the full budget - see ManualWindowPlanner::CenteredWindow(). ---
    {
        ManualWindowPlanner planner(config);
        const FileByteRange window = planner.BeginAt(5000, 10000);
        const bool ok = window.start == 4500 && window.end == 5500 && planner.HasPendingRequest() &&
                        planner.PendingRequest().has_value() && planner.PendingRequest()->start == 4500;
        Report(log, ok, L"ManualWindowPlanner: BeginAt() centers a full-size window away from any edge");
        allPassed &= ok;
    }
    {
        ManualWindowPlanner planner(config);
        // Naively clamping [centerOffset-500, centerOffset+500) independently
        // at each edge would yield [0, 700) here (500 bytes short of the
        // full 1000-byte budget) - CenteredWindow() must shift instead, so
        // the full budget is used, skewed toward the side that has room.
        const FileByteRange window = planner.BeginAt(200, 10000);
        const bool ok = window.start == 0 && window.end == 1000;
        Report(log, ok,
               L"ManualWindowPlanner: BeginAt() near the file start shifts (not shrinks) the "
               L"window to keep it full-size");
        allPassed &= ok;
    }
    {
        ManualWindowPlanner planner(config);
        const FileByteRange window = planner.BeginAt(9800, 10000);
        const bool ok = window.start == 9000 && window.end == 10000;
        Report(log, ok,
               L"ManualWindowPlanner: BeginAt() near the file end shifts (not shrinks) the window "
               L"to keep it full-size");
        allPassed &= ok;
    }
    {
        ManualWindowPlanner planner(config);
        // A file smaller than one window: the whole file is the window,
        // regardless of where centerOffset falls within it.
        const FileByteRange window = planner.BeginAt(300, 600);
        const bool ok = window.start == 0 && window.end == 600;
        Report(log, ok, L"ManualWindowPlanner: BeginAt() on a file smaller than one window covers it entirely");
        allPassed &= ok;
    }

    // --- OnViewportChanged(): no reload while comfortably inside the
    // margin, a reload once within it, and no duplicate request while one
    // is already outstanding. ---
    {
        ManualWindowPlanner planner(config);
        planner.BeginAt(2500, 10000);  // loads [2000, 3000) once serviced.
        planner.OnWindowServiced(FileByteRange{2000, 3000}, true);

        const auto farFromEdges = planner.OnViewportChanged(2500, 2500, 10000);
        const bool ok1 = !farFromEdges.has_value() && !planner.HasPendingRequest();
        Report(log, ok1, L"ManualWindowPlanner: OnViewportChanged() triggers no reload comfortably inside the margin");
        allPassed &= ok1;

        // 50 bytes from the loaded window's start (< the 100-byte margin).
        const auto nearStart = planner.OnViewportChanged(2050, 2050, 10000);
        const bool ok2 = nearStart.has_value() && nearStart->start == 1550 && nearStart->end == 2550 &&
                         planner.HasPendingRequest() &&
                         planner.LoadedRange().start == 2000;  // old window still authoritative - see class comment.
        Report(log, ok2,
               L"ManualWindowPlanner: OnViewportChanged() requests a recentered reload once within "
               L"the margin of the loaded window's start, keeping the old range loaded until serviced");
        allPassed &= ok2;

        // A second call before the pending request is serviced must not
        // fire another one, even though the position (hypothetically)
        // moved further - see HasPendingRequest()'s contract.
        const auto whilePending = planner.OnViewportChanged(2010, 2010, 10000);
        const bool ok3 = !whilePending.has_value();
        Report(log, ok3, L"ManualWindowPlanner: OnViewportChanged() never issues a second request while one is pending");
        allPassed &= ok3;

        planner.OnWindowServiced(FileByteRange{1550, 2550}, true);
        const bool ok4 = !planner.HasPendingRequest() && planner.LoadedRange().start == 1550 &&
                         planner.LoadedRange().end == 2550;
        Report(log, ok4, L"ManualWindowPlanner: OnWindowServiced() advances LoadedRange() and clears the pending request");
        allPassed &= ok4;
    }

    // --- Edge-of-file guards: being within the margin of a loaded edge that
    // is also the file's true start/end must NOT trigger a reload - there
    // is nothing more to fetch that way (this is what lets TextViewControl
    // tell "genuinely at the file start/end" apart from "just the edge of
    // one particular loaded chunk"). ---
    {
        ManualWindowPlanner planner(config);
        planner.BeginAt(50, 10000);  // clamped to [0, 1000) - see the BeginAt() edge test above.
        planner.OnWindowServiced(FileByteRange{0, 1000}, true);

        const auto nearTrueStart = planner.OnViewportChanged(30, 30, 10000);
        const bool ok = !nearTrueStart.has_value() && !planner.HasPendingRequest();
        Report(log, ok,
               L"ManualWindowPlanner: OnViewportChanged() does not reload toward a loaded window's "
               L"start that is already the file's true start (offset 0)");
        allPassed &= ok;
    }
    {
        ManualWindowPlanner planner(config);
        planner.BeginAt(9950, 10000);  // clamped to [9000, 10000).
        planner.OnWindowServiced(FileByteRange{9000, 10000}, true);

        const auto nearTrueEnd = planner.OnViewportChanged(9970, 9970, 10000);
        const bool ok = !nearTrueEnd.has_value() && !planner.HasPendingRequest();
        Report(log, ok,
               L"ManualWindowPlanner: OnViewportChanged() does not reload toward a loaded window's "
               L"end that is already the file's true current end");
        allPassed &= ok;
    }

    // --- Regression test (docs/Decisions.md #15, "Nachtrag: sehr lange
    // Zeilen") - the BOTTOM of the visible viewport, not just its top line,
    // must be checked against the loaded window's end. Before this, a
    // viewport whose top line was still comfortably far from the loaded
    // window's end could wrongly report "plenty of room left" even though
    // the BOTTOM of the screen (with long enough lines, spanning hundreds
    // of bytes to megabytes on a real file) had already run past it -
    // stalling downward scrolling permanently once TextViewControl's own
    // array-index clamp was hit, since by then this check would never fire
    // again to unstick it. ---
    {
        ManualWindowPlanner planner(config);
        planner.BeginAt(2500, 10000);
        planner.OnWindowServiced(FileByteRange{2000, 3000}, true);

        // Top of screen: 2500 (500 bytes from the loaded end - comfortably
        // outside the 100-byte margin on its own, so a top-only check would
        // wrongly see no need to reload). Bottom of screen: 2950 (only 50
        // bytes from the loaded end - within the margin, because in this
        // scenario the lines making up the visible screen are long enough
        // to span that whole 450-byte difference by themselves).
        const auto longLineViewport = planner.OnViewportChanged(2500, 2950, 10000);
        // Centered on the viewport's MIDDLE (2725 = 2500 + (2950-2500)/2),
        // not just its top - see OnViewportChanged()'s comment on why: a
        // window centered purely on the top (2500) would again barely clear
        // the old bottom (2950), risking another reload one step later.
        const bool ok = longLineViewport.has_value() && planner.HasPendingRequest() &&
                        longLineViewport->start == 2225 && longLineViewport->end == 3225;
        Report(log, ok,
               L"ManualWindowPlanner: OnViewportChanged() reloads when the BOTTOM of a (long-line) "
               L"viewport nears the loaded window's end, even though its top line is still far from it");
        allPassed &= ok;
    }
    {
        // Complementary check: distanceToStart is still measured from the
        // TOP offset specifically, independent of the bottom - a viewport
        // whose top line is near the loaded window's start still triggers a
        // reload even when its bottom (again, long lines) is far from the
        // end (100 bytes away here - deliberately not itself within the
        // margin, so only the start-side check can be responsible for the
        // reload firing).
        ManualWindowPlanner planner(config);
        planner.BeginAt(2500, 10000);
        planner.OnWindowServiced(FileByteRange{2000, 3000}, true);

        const auto longLineNearStart = planner.OnViewportChanged(2050, 2900, 10000);
        const bool ok = longLineNearStart.has_value() && planner.HasPendingRequest();
        Report(log, ok,
               L"ManualWindowPlanner: OnViewportChanged() still reloads via the TOP offset when "
               L"scrolling toward the loaded window's start, independent of how far away the bottom is");
        allPassed &= ok;
    }

    // --- Consecutive-empty-reload circuit breaker (docs/Decisions.md #17,
    // "Robustheit bei extrem langen Zeilen") - a runaway line (or a binary
    // file mistakenly opened as text) can make every reload in one
    // direction come back with zero usable lines; after
    // Config::maxConsecutiveEmptyReloads such misses in a row,
    // IsStalled() must become true and OnViewportChanged() must stop
    // requesting further reloads, rather than continuing to walk toward
    // file offset 0 forever. ---
    {
        ManualWindowPlanner::Config cappedConfig = config;
        cappedConfig.maxConsecutiveEmptyReloads = 3;
        ManualWindowPlanner planner(cappedConfig);

        planner.BeginAt(50000, 100000);
        planner.OnWindowServiced(FileByteRange{49500, 50500}, /*containedAnyLines=*/false);
        const bool notStalledYet1 = !planner.IsStalled();

        const auto reload1 = planner.OnViewportChanged(49500, 49500, 100000);
        const bool reload1Ok = reload1.has_value();
        planner.OnWindowServiced(FileByteRange{49000, 50000}, /*containedAnyLines=*/false);
        const bool notStalledYet2 = !planner.IsStalled();

        const auto reload2 = planner.OnViewportChanged(49000, 49000, 100000);
        const bool reload2Ok = reload2.has_value();
        planner.OnWindowServiced(FileByteRange{48500, 49500}, /*containedAnyLines=*/false);
        // Third consecutive empty reload - the cap (3) is now reached.
        const bool nowStalled = planner.IsStalled();

        const auto reload3 = planner.OnViewportChanged(48500, 48500, 100000);
        const bool noMoreReloadsWhileStalled = !reload3.has_value() && !planner.HasPendingRequest();

        const bool ok = notStalledYet1 && reload1Ok && notStalledYet2 && reload2Ok && nowStalled &&
                        noMoreReloadsWhileStalled;
        Report(log, ok,
               L"ManualWindowPlanner: IsStalled() becomes true after maxConsecutiveEmptyReloads "
               L"consecutive empty windows, and OnViewportChanged() then stops requesting reloads");
        allPassed &= ok;
    }
    {
        // A single successful reload (containedAnyLines = true) resets the
        // counter and clears IsStalled() immediately - it does not need a
        // matching run of successes to "undo" a run of failures.
        ManualWindowPlanner::Config cappedConfig = config;
        cappedConfig.maxConsecutiveEmptyReloads = 2;
        ManualWindowPlanner planner(cappedConfig);

        planner.BeginAt(50000, 100000);
        planner.OnWindowServiced(FileByteRange{49500, 50500}, /*containedAnyLines=*/false);
        planner.OnWindowServiced(FileByteRange{49000, 50000}, /*containedAnyLines=*/false);
        const bool stalledBeforeSuccess = planner.IsStalled();

        planner.OnWindowServiced(FileByteRange{40000, 41000}, /*containedAnyLines=*/true);
        const bool clearedBySuccess = !planner.IsStalled();
        const auto worksAgain = planner.OnViewportChanged(40000, 40000, 100000);
        const bool ok = stalledBeforeSuccess && clearedBySuccess && worksAgain.has_value();
        Report(log, ok,
               L"ManualWindowPlanner: a single successful OnWindowServiced() clears IsStalled() and "
               L"resets the consecutive-miss counter");
        allPassed &= ok;
    }
    {
        // A fresh BeginAt() (a new center position - e.g. the user gave up
        // and jumped elsewhere) also clears IsStalled(), independent of any
        // success - the new neighborhood deserves its own fresh attempts.
        ManualWindowPlanner::Config cappedConfig = config;
        cappedConfig.maxConsecutiveEmptyReloads = 1;
        ManualWindowPlanner planner(cappedConfig);

        planner.BeginAt(50000, 100000);
        planner.OnWindowServiced(FileByteRange{49500, 50500}, /*containedAnyLines=*/false);
        const bool stalledBefore = planner.IsStalled();

        planner.BeginAt(10000, 100000);
        const bool ok = stalledBefore && !planner.IsStalled();
        Report(log, ok, L"ManualWindowPlanner: a fresh BeginAt() clears IsStalled() even without an intervening success");
        allPassed &= ok;
    }

    // --- A fresh BeginAt() (e.g. a scrollbar-thumb jump to a far-away
    // position) supersedes any request already in flight. ---
    {
        ManualWindowPlanner planner(config);
        planner.BeginAt(2500, 10000);
        const bool hadPendingBefore = planner.HasPendingRequest();
        const FileByteRange jumped = planner.BeginAt(8000, 10000);
        const bool ok = hadPendingBefore && planner.HasPendingRequest() && jumped.start == 7500 &&
                        jumped.end == 8500 && planner.PendingRequest()->start == 7500;
        Report(log, ok, L"ManualWindowPlanner: a fresh BeginAt() overwrites an outstanding request rather than queuing behind it");
        allPassed &= ok;
    }

    return allPassed;
}

bool RunHighlightingSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;

    // --- ApplyOverlay(): the core layering primitive - only options the
    // overlay explicitly sets are copied, everything else in `base` survives
    // untouched (see [10] "Stil-Layering"). ---
    {
        HighlightStyle base;
        base.foreground = RGB(1, 2, 3);
        HighlightStyle overlay;
        overlay.fontFamily = L"Consolas";
        overlay.decoration = Decoration::Bold | Decoration::Italic;
        ApplyOverlay(base, overlay);
        const bool ok = base.foreground == std::optional<COLORREF>(RGB(1, 2, 3)) &&
                        base.fontFamily == std::optional<std::wstring>(L"Consolas") &&
                        base.decoration == std::optional<Decoration>(Decoration::Bold | Decoration::Italic) &&
                        !base.background && !base.fontSize;
        Report(log, ok, L"Highlighting: ApplyOverlay() only overwrites options the overlay explicitly sets");
        allPassed &= ok;
    }

    // --- Regex matching: case-sensitive by default, PCRE2_CASELESS only when requested. ---
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::Regex;
        rule.pattern = L"error";
        CompiledHighlightRules rules({rule}, WordBoundaryConfig{});
        const std::vector<StyledSegment> segments = rules.ComputeStyledSegments(L"an Error occurred, error again");
        const bool ok = segments.size() == 1 && segments[0].start == 19 && segments[0].length == 5;
        Report(log, ok, L"Highlighting: case-sensitive regex matches only the lowercase occurrence");
        allPassed &= ok;
    }
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::Regex;
        rule.pattern = L"error";
        rule.caseInsensitive = true;
        CompiledHighlightRules rules({rule}, WordBoundaryConfig{});
        const std::vector<StyledSegment> segments = rules.ComputeStyledSegments(L"an Error occurred, error again");
        const bool ok = segments.size() == 2 && segments[0].start == 3 && segments[0].length == 5 &&
                        segments[1].start == 19 && segments[1].length == 5;
        Report(log, ok, L"Highlighting: caseInsensitive=true regex matches both occurrences");
        allPassed &= ok;
    }

    // --- PlainText wholeWord with the default separator list - "concatenate"
    // must NOT count as containing the whole word "cat", but "cat-fish"
    // must (the default list includes '-' explicitly). ---
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::PlainText;
        rule.pattern = L"cat";
        rule.wholeWord = true;
        CompiledHighlightRules rules({rule}, WordBoundaryConfig{});
        const std::vector<StyledSegment> segments =
            rules.ComputeStyledSegments(L"cat concatenate cat-fish cat");
        const bool ok = segments.size() == 3 && segments[0].start == 0 && segments[1].start == 16 &&
                        segments[2].start == 25;
        Report(log, ok,
               L"Highlighting: wholeWord rejects a mid-word occurrence but accepts one bounded by an "
               L"explicit separator character");
        allPassed &= ok;
    }
    // --- Word-boundary character CLASSES: a Unicode punctuation character
    // not in the explicit separator list only counts as a boundary while
    // includePunctuationClass is on. ---
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::PlainText;
        rule.pattern = L"mid";
        rule.wholeWord = true;
        // U+00B7 MIDDLE DOT (Unicode category Po) - built from an explicit
        // code unit rather than an embedded literal/escape in the source
        // file, which depends on the compiler's assumed source encoding
        // (MSVC without /utf-8 misreads a UTF-8-encoded non-ASCII source
        // character as two separate Latin-1-ish code units instead of one).
        const std::wstring line = L"x" + std::wstring(1, static_cast<wchar_t>(0x00B7)) + L"mid" +
                                   std::wstring(1, static_cast<wchar_t>(0x00B7)) + L"y";

        WordBoundaryConfig withClass;
        CompiledHighlightRules rulesWithClass({rule}, withClass);
        const bool matchedWithClass = !rulesWithClass.ComputeStyledSegments(line).empty();

        WordBoundaryConfig withoutClass;
        withoutClass.includePunctuationClass = false;
        CompiledHighlightRules rulesWithoutClass({rule}, withoutClass);
        const bool matchedWithoutClass = !rulesWithoutClass.ComputeStyledSegments(line).empty();

        const bool ok = matchedWithClass && !matchedWithoutClass;
        Report(log, ok,
               L"Highlighting: \\p{P} character only counts as a word boundary while "
               L"includePunctuationClass is enabled");
        allPassed &= ok;
    }
    // --- An explicitly listed separator character still separates even with
    // its covering class disabled (docs: "explizit in der Zeichenliste
    // vorhanden" always wins over a disabled class). ---
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::PlainText;
        rule.pattern = L"cat";
        rule.wholeWord = true;
        WordBoundaryConfig config;
        config.includePunctuationClass = false;  // '-' stays a separator anyway - it is in separatorChars.
        CompiledHighlightRules rules({rule}, config);
        const bool ok = !rules.ComputeStyledSegments(L"cat-fish").empty();
        Report(log, ok,
               L"Highlighting: an explicitly listed separator char still separates with its class disabled");
        allPassed &= ok;
    }

    // --- Invert: zero occurrences means no match at all, not "the whole line". ---
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::PlainText;
        rule.pattern = L"Z";
        rule.invert = true;
        CompiledHighlightRules rules({rule}, WordBoundaryConfig{});
        const bool ok = rules.ComputeStyledSegments(L"abcdef").empty();
        Report(log, ok, L"Highlighting: invert with zero raw occurrences yields no match at all");
        allPassed &= ok;
    }
    // --- Invert with real occurrences: the match becomes the gaps between them. ---
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::PlainText;
        rule.pattern = L"X";
        rule.invert = true;
        CompiledHighlightRules rules({rule}, WordBoundaryConfig{});
        const std::vector<StyledSegment> segments = rules.ComputeStyledSegments(L"abcXdefXghi");
        const bool ok = segments.size() == 3 && segments[0].start == 0 && segments[0].length == 3 &&
                        segments[1].start == 4 && segments[1].length == 3 && segments[2].start == 8 &&
                        segments[2].length == 3;
        Report(log, ok, L"Highlighting: invert with occurrences highlights everything except them");
        allPassed &= ok;
    }

    // --- No rule matches at all -> no segments (caller falls back to the
    // control's own default appearance, see [10]). ---
    {
        HighlightRule rule;
        rule.scope = RuleScope::Matches;
        rule.mode = SearchMode::PlainText;
        rule.pattern = L"nope";
        CompiledHighlightRules rules({rule}, WordBoundaryConfig{});
        const bool ok = rules.ComputeStyledSegments(L"nothing to see here").empty();
        Report(log, ok, L"Highlighting: no rule match at all yields an empty segment list");
        allPassed &= ok;
    }

    // --- G/F priority resolution ([10] "Anzeigemodi"): a whole-line rule's
    // style is the base for the entire line; an F-rule positioned BEFORE it
    // always applies on top; one positioned AFTER it only applies with
    // highlightAlways=true; one positioned after it without highlightAlways
    // is ignored entirely (its span does not even show up as a boundary). ---
    {
        std::vector<HighlightRule> ruleList(4);
        ruleList[0].scope = RuleScope::Matches;  // before the G rule - always applied.
        ruleList[0].mode = SearchMode::PlainText;
        ruleList[0].pattern = L"ERROR";
        ruleList[0].style.foreground = RGB(255, 0, 0);

        ruleList[1].scope = RuleScope::WholeLine;
        ruleList[1].mode = SearchMode::PlainText;
        ruleList[1].pattern = L"WARN";
        ruleList[1].style.background = RGB(255, 255, 0);

        ruleList[2].scope = RuleScope::Matches;  // after the G rule, no highlightAlways - ignored.
        ruleList[2].mode = SearchMode::PlainText;
        ruleList[2].pattern = L"CODE";
        ruleList[2].style.foreground = RGB(0, 255, 0);

        ruleList[3].scope = RuleScope::Matches;  // after the G rule, highlightAlways=true - still applied.
        ruleList[3].mode = SearchMode::PlainText;
        ruleList[3].pattern = L"TAG";
        ruleList[3].highlightAlways = true;
        ruleList[3].style.foreground = RGB(0, 0, 255);

        CompiledHighlightRules rules(ruleList, WordBoundaryConfig{});
        const std::vector<StyledSegment> segments = rules.ComputeStyledSegments(L"WARN: ERROR CODE TAG");

        const auto yellow = std::optional<COLORREF>(RGB(255, 255, 0));
        const bool ok =
            segments.size() == 4 &&
            // "WARN: " - G style only.
            segments[0].start == 0 && segments[0].length == 6 && segments[0].style.background == yellow &&
            !segments[0].style.foreground &&
            // "ERROR" - G style plus the before-G rule's foreground.
            segments[1].start == 6 && segments[1].length == 5 && segments[1].style.background == yellow &&
            segments[1].style.foreground == std::optional<COLORREF>(RGB(255, 0, 0)) &&
            // " CODE " (merged with the surrounding gaps: CODE's own rule never applied) - G style only.
            segments[2].start == 11 && segments[2].length == 6 && segments[2].style.background == yellow &&
            !segments[2].style.foreground &&
            // "TAG" - G style plus the after-G highlightAlways rule's foreground.
            segments[3].start == 17 && segments[3].length == 3 && segments[3].style.background == yellow &&
            segments[3].style.foreground == std::optional<COLORREF>(RGB(0, 0, 255));
        Report(log, ok,
               L"Highlighting: F-rules before a matched G-rule always apply, after it only with "
               L"highlightAlways, and CODE's untouched region merges into the plain G-styled gap");
        allPassed &= ok;
    }

    // --- StyledLine::lineBackground: the winning G-rule's background (for
    // the fill behind the line end, kWholeLineHighlightToRightEdge), even
    // where an F-rule overrides the background of the last characters;
    // empty without a G hit or when the G rule sets no background. ---
    {
        std::vector<HighlightRule> ruleList(3);
        ruleList[0].scope = RuleScope::Matches;
        ruleList[0].mode = SearchMode::PlainText;
        ruleList[0].pattern = L"END";
        ruleList[0].style.background = RGB(0, 255, 0);
        ruleList[1].scope = RuleScope::WholeLine;
        ruleList[1].mode = SearchMode::PlainText;
        ruleList[1].pattern = L"WARN";
        ruleList[1].style.background = RGB(255, 255, 0);
        ruleList[2].scope = RuleScope::WholeLine;
        ruleList[2].mode = SearchMode::PlainText;
        ruleList[2].pattern = L"INFO";
        ruleList[2].style.foreground = RGB(0, 0, 255);
        CompiledHighlightRules rules(ruleList, WordBoundaryConfig{});
        const StyledLine warn = rules.ComputeStyledLine(L"WARN at the END");
        const StyledLine info = rules.ComputeStyledLine(L"INFO line");
        const StyledLine plain = rules.ComputeStyledLine(L"only the END");
        const bool ok = warn.lineBackground == std::optional<COLORREF>(RGB(255, 255, 0)) &&
                        warn.segments.size() == 2 && !info.lineBackground && !info.segments.empty() &&
                        !plain.lineBackground && plain.segments.size() == 1;
        Report(log, ok,
               L"Highlighting: StyledLine carries the winning G-rule's background as the line fill, "
               L"none without a G hit or without a G background");
        allPassed &= ok;
    }

    // --- Overlapping F-rules: higher priority wins on the overlap, both are
    // still visible outside of it ([10] "Anzeigemodi"). ---
    {
        std::vector<HighlightRule> ruleList(2);
        ruleList[0].scope = RuleScope::Matches;  // higher priority (earlier in the list).
        ruleList[0].mode = SearchMode::PlainText;
        ruleList[0].pattern = L"BCDE";
        ruleList[0].style.foreground = RGB(255, 0, 0);

        ruleList[1].scope = RuleScope::Matches;  // lower priority.
        ruleList[1].mode = SearchMode::PlainText;
        ruleList[1].pattern = L"CDEF";
        ruleList[1].style.background = RGB(0, 255, 0);

        CompiledHighlightRules rules(ruleList, WordBoundaryConfig{});
        const std::vector<StyledSegment> segments = rules.ComputeStyledSegments(L"ABCDEFG");

        const auto red = std::optional<COLORREF>(RGB(255, 0, 0));
        const auto green = std::optional<COLORREF>(RGB(0, 255, 0));
        const bool ok = segments.size() == 3 &&
                        // "B" - only the higher-priority rule covers it.
                        segments[0].start == 1 && segments[0].length == 1 && segments[0].style.foreground == red &&
                        !segments[0].style.background &&
                        // "CDE" - the overlap: both properties present, higher priority contributed its own.
                        segments[1].start == 2 && segments[1].length == 3 && segments[1].style.foreground == red &&
                        segments[1].style.background == green &&
                        // "F" - only the lower-priority rule covers it.
                        segments[2].start == 5 && segments[2].length == 1 && !segments[2].style.foreground &&
                        segments[2].style.background == green;
        Report(log, ok,
               L"Highlighting: overlapping F-rules layer their distinct properties, higher priority "
               L"wins the shared range");
        allPassed &= ok;
    }

    // --- Sweep against a brute-force reference (docs/Decisions.md #30):
    // several nested/overlapping F-rules, every character's layered style
    // computed independently, lowest priority first. ---
    {
        const std::wstring line = L"xxABCDABCDEFxxDEFABCxxCDxABCDEFCDxx";
        const wchar_t* patterns[] = {L"CD", L"ABCDEF", L"DEF", L"BCDEFCD"};
        std::vector<HighlightRule> ruleList(std::size(patterns));
        for (std::size_t i = 0; i < ruleList.size(); ++i) {
            ruleList[i].scope = RuleScope::Matches;
            ruleList[i].mode = SearchMode::PlainText;
            ruleList[i].pattern = patterns[i];
            // Each rule sets the foreground; every other one also a background.
            ruleList[i].style.foreground = RGB(10 * (i + 1), 0, 0);
            if (i % 2 == 1) {
                ruleList[i].style.background = RGB(0, 10 * (i + 1), 0);
            }
        }
        std::vector<HighlightStyle> expected(line.size());
        for (std::size_t i = ruleList.size(); i-- > 0;) {
            const std::wstring& needle = ruleList[i].pattern;
            for (std::size_t pos = line.find(needle); pos != std::wstring::npos;
                 pos = line.find(needle, pos + needle.size())) {
                for (std::size_t c = pos; c < pos + needle.size(); ++c) {
                    ApplyOverlay(expected[c], ruleList[i].style);
                }
            }
        }
        CompiledHighlightRules rules(ruleList, WordBoundaryConfig{});
        std::vector<HighlightStyle> actual(line.size());
        for (const StyledSegment& segment : rules.ComputeStyledSegments(line)) {
            for (std::size_t c = segment.start; c < segment.start + segment.length; ++c) {
                actual[c] = segment.style;
            }
        }
        bool ok = true;
        for (std::size_t c = 0; c < line.size(); ++c) {
            ok &= actual[c].foreground == expected[c].foreground && actual[c].background == expected[c].background;
        }
        Report(log, ok, L"Highlighting: layered styles of nested overlapping rules match a per-character reference");
        allPassed &= ok;
    }

    // --- Empty regex matches step over a whole surrogate pair: after the
    // first pcre2_match() the UTF check is skipped (docs/Decisions.md #30),
    // so a start offset inside a pair would be undefined. ---
    {
        const CompiledMatcher matcher(SearchPattern{SearchMode::Regex, L"a*", false, false}, L"Smoke-Test");
        const WordBoundaryClassifier boundaries(WordBoundaryConfig{});
        std::wstring spans;
        for (const MatchSpan& m : matcher.FindMatches(L"\xD83D\xDE00" L"a", false, boundaries)) {
            spans += (spans.empty() ? L"" : L",") + std::to_wstring(m.start) + L"+" + std::to_wstring(m.length);
        }
        const bool ok = spans == L"0+0,2+1,3+0";
        Report(log, ok, (L"Matcher: empty matches step over a surrogate pair (" + spans + L")").c_str());
        allPassed &= ok;
    }

    // --- Very long line (docs/Decisions.md #30): ~1 MB with ~16,000 hits
    // must stay fast - the old per-interval check over all hits was
    // quadratic (~8 s in x86 Release). ---
    {
        std::vector<HighlightRule> ruleList(2);
        ruleList[0].scope = RuleScope::Matches;
        ruleList[0].mode = SearchMode::Regex;
        ruleList[0].pattern = L"[0-9]+";
        ruleList[0].style.decoration = Decoration::Bold;
        ruleList[1].scope = RuleScope::Matches;
        ruleList[1].mode = SearchMode::PlainText;
        ruleList[1].pattern = L"XYZ-0";
        ruleList[1].style.foreground = RGB(0, 0, 255);
        CompiledHighlightRules rules(ruleList, WordBoundaryConfig{});

        const std::wstring chunk = L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-";
        std::wstring line;
        line.reserve(chunk.size() * 16000);
        for (int i = 0; i < 16000; ++i) {
            line += chunk;
        }
        const ULONGLONG started = GetTickCount64();
        const std::vector<StyledSegment> segments = rules.ComputeStyledSegments(line);
        const ULONGLONG elapsedMs = GetTickCount64() - started;
        // Per chunk: "0" (bold+blue), "123456789" (bold), "XYZ-" (blue) - the
        // first chunk has no preceding "XYZ-", so its "0" is bold only and
        // merges with "123456789".
        const bool countOk = segments.size() == 16000 * 3 - 2;
        const bool fastEnough = elapsedMs < 2000;
        const std::wstring message = L"Highlighting: a ~1 MB line with ~16,000 hits is segmented correctly in " +
                                     std::to_wstring(elapsedMs) + L" ms (limit 2000 ms)";
        Report(log, countOk && fastEnough, message.c_str());
        allPassed &= countOk && fastEnough;
    }

    return allPassed;
}

}  // namespace avtail
