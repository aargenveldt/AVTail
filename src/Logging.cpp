#include "Logging.h"

#include <windows.h>

#include <cstddef>
#include <cwchar>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>

#include "LongPath.h"

namespace avtail::log {

namespace {

std::mutex g_mutex;
HANDLE g_fileHandle = INVALID_HANDLE_VALUE;
Level g_minLevel = Level::Err;

const wchar_t* LevelText(Level level) {
    switch (level) {
        case Level::Err: return L"ERR";
        case Level::Wrn: return L"WRN";
        case Level::Inf: return L"INF";
        case Level::Dbg: return L"DBG";
        case Level::Trc: return L"TRC";
        case Level::Vbs: return L"VBS";
    }
    return L"???";
}

// __FUNCTION__ identifiers are always plain ASCII (the basic source
// character set) - a byte-for-byte widen is correct here, unlike it would
// be for arbitrary/user-supplied text.
std::wstring WidenAscii(std::string_view ascii) {
    return std::wstring(ascii.begin(), ascii.end());
}

// Splits "Class::Method" into {"Class", "Method"}; a free function's plain
// "Method" (no "::") yields an empty class part.
void SplitFuncSignature(const char* funcSignature, std::wstring& classPart,
                         std::wstring& methodPart) {
    const std::string_view signature(funcSignature);
    const std::size_t separator = signature.rfind("::");
    if (separator == std::string_view::npos) {
        classPart.clear();
        methodPart = WidenAscii(signature);
    } else {
        classPart = WidenAscii(signature.substr(0, separator));
        methodPart = WidenAscii(signature.substr(separator + 2));
    }
}

// Requires g_mutex to already be held by the caller.
void WriteLocked(Level level, const char* funcSignature, const std::wstring& message) {
    if (g_fileHandle == INVALID_HANDLE_VALUE) {
        return;
    }

    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);

    wchar_t timestamp[32];
    std::swprintf(timestamp, std::size(timestamp), L"%04u-%02u-%02u %02u:%02u:%02u,%03u",
                  localTime.wYear, localTime.wMonth, localTime.wDay, localTime.wHour,
                  localTime.wMinute, localTime.wSecond, localTime.wMilliseconds);

    std::wstring classPart;
    std::wstring methodPart;
    SplitFuncSignature(funcSignature, classPart, methodPart);

    const std::wstring line = std::wstring(timestamp) + L" | " + LevelText(level) + L" | " +
                               std::to_wstring(GetCurrentThreadId()) + L" | " + classPart +
                               L" | " + methodPart + L" | " + message + L"\r\n";

    const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, line.c_str(),
                                                static_cast<int>(line.size()), nullptr, 0,
                                                nullptr, nullptr);
    if (utf8Length <= 0) {
        return;
    }
    std::string utf8Line(static_cast<std::size_t>(utf8Length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), utf8Line.data(),
                         utf8Length, nullptr, nullptr);

    DWORD written = 0;
    WriteFile(g_fileHandle, utf8Line.data(), static_cast<DWORD>(utf8Line.size()), &written,
              nullptr);

    // Err/Wrn are worth the extra cost of hitting disk immediately - this
    // log exists specifically to survive a crash/hang that the normal OS
    // write-behind buffering might not (docs/Decisions.md). Less severe
    // levels stay on the faster, buffered path.
    if (level == Level::Err || level == Level::Wrn) {
        FlushFileBuffers(g_fileHandle);
    }
}

}  // namespace

bool Initialize(const std::wstring& path, Level minLevel) {
    std::lock_guard<std::mutex> lock(g_mutex);

    if (g_fileHandle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_fileHandle);
        g_fileHandle = INVALID_HANDLE_VALUE;
    }

    const std::wstring extendedPath = ToExtendedLengthPath(path);
    HANDLE handle = CreateFileW(extendedPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    // OPEN_ALWAYS leaves the file pointer at the start even for a file that
    // already has content - move to the end so we append instead of
    // overwriting what earlier runs logged.
    LARGE_INTEGER zero{};
    SetFilePointerEx(handle, zero, nullptr, FILE_END);

    g_fileHandle = handle;
    g_minLevel = minLevel;
    return true;
}

void Shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_fileHandle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_fileHandle);
        CloseHandle(g_fileHandle);
        g_fileHandle = INVALID_HANDLE_VALUE;
    }
}

bool IsEnabled(Level level) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_fileHandle != INVALID_HANDLE_VALUE && level <= g_minLevel;
}

void Write(Level level, const char* funcSignature, const std::wstring& message) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_fileHandle == INVALID_HANDLE_VALUE || level > g_minLevel) {
        return;
    }
    WriteLocked(level, funcSignature, message);
}

TraceScope::TraceScope(const char* funcSignature)
    : funcSignature_(funcSignature), enabled_(IsEnabled(Level::Trc)) {
    if (enabled_) {
        Write(Level::Trc, funcSignature_, L"Enter");
    }
}

TraceScope::~TraceScope() {
    if (enabled_) {
        Write(Level::Trc, funcSignature_, L"Exit");
    }
}

}  // namespace avtail::log
