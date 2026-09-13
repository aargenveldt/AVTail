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

#include "FileWatchHandler.h"
#include "FileWindow.h"
#include "Logging.h"
#include "LongPath.h"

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

        const auto followAfterRapid = handler.FollowSnapshot();
        const std::int64_t sizeAfterRapidGrowth =
            sizeBeforeRapidGrowth + static_cast<std::int64_t>(rapidContent.size());
        const bool finalWindowOk =
            followAfterRapid != nullptr && followAfterRapid->data.size() == kFollowWindowSize &&
            BytesEqual(followAfterRapid->data.data(), followAfterRapid->data.size(),
                       std::string_view(rapidContent)
                           .substr(rapidContent.size() - kFollowWindowSize, kFollowWindowSize));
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

}  // namespace avtail
