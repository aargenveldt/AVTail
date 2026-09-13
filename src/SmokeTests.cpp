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
