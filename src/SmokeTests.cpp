#include "SmokeTests.h"

#include <windows.h>
#include <winioctl.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>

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
