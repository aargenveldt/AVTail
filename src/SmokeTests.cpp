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

}  // namespace avtail
