#include "Logging.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <iterator>
#include <atomic>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "LongPath.h"

namespace avtail::log {

namespace {

// Innerhalb des Prozesses schuetzt g_mutex den Zustand; zwischen den
// Prozessen schuetzt g_crossMutex (benannt nach dem Logpfad) das Anhaengen,
// die Groessenpruefung und die Rotation (docs/Decisions.md #10).
std::mutex g_mutex;
HANDLE g_fileHandle = INVALID_HANDLE_VALUE;
HANDLE g_crossMutex = nullptr;
Options g_options;
Level g_minLevel = Level::Err;
// Schnelle Vorpruefung fuer IsEnabled() ohne Mutex: das Mindest-Level, -1
// ohne offene Logdatei. Write() prueft unter g_mutex erneut.
std::atomic<int> g_activeLevel{-1};
// Nach einer gescheiterten Rotation (z.B. eine Generation ist ohne
// FILE_SHARE_DELETE geoeffnet) erst ab dieser Groesse erneut versuchen -
// sonst bei jeder Zeile.
std::uint64_t g_rotationRetrySize = 0;

// Startpuffer (BeginStartupBuffer()).
struct BufferedLine {
    SYSTEMTIME time{};
    DWORD threadId = 0;
    Level level = Level::Inf;
    const char* funcSignature = "";  // __FUNCTION__ - statisch.
    std::wstring message;
};
constexpr std::size_t kMaxBufferedLines = 5000;
bool g_buffering = false;
std::vector<BufferedLine> g_buffer;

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

// Name des Mutex: derselbe Pfad (ohne Gross-/Kleinschreibung) ergibt in
// jeder Instanz denselben Namen. FNV-1a, 64 Bit.
std::wstring CrossMutexName(const std::wstring& path) {
    std::wstring upper = path;
    if (!upper.empty()) {
        CharUpperBuffW(upper.data(), static_cast<DWORD>(upper.size()));
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (const wchar_t ch : upper) {
        hash ^= static_cast<std::uint16_t>(ch);
        hash *= 1099511628211ull;
    }
    wchar_t text[32];
    std::swprintf(text, std::size(text), L"%016llx", static_cast<unsigned long long>(hash));
    return std::wstring(L"Local\\AVTail.Log.") + text;
}

class CrossProcessLock {
public:
    explicit CrossProcessLock(HANDLE mutex) : mutex_(mutex) {
        if (mutex_) {
            const DWORD wait = WaitForSingleObject(mutex_, INFINITE);
            // WAIT_ABANDONED: eine andere Instanz ist beim Schreiben beendet
            // worden - der Mutex gehoert jetzt trotzdem uns.
            held_ = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
        }
    }
    ~CrossProcessLock() {
        if (held_) {
            ReleaseMutex(mutex_);
        }
    }
    CrossProcessLock(const CrossProcessLock&) = delete;
    CrossProcessLock& operator=(const CrossProcessLock&) = delete;

private:
    HANDLE mutex_;
    bool held_ = false;
};

HANDLE OpenForAppend(const std::wstring& path) {
    return CreateFileW(ToExtendedLengthPath(path).c_str(), GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, nullptr);
}

struct FileId {
    DWORD volume = 0;
    DWORD high = 0;
    DWORD low = 0;
    bool operator==(const FileId& other) const {
        return volume == other.volume && high == other.high && low == other.low;
    }
};

bool GetFileId(HANDLE handle, FileId& id) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info)) {
        return false;
    }
    id = {info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow};
    return true;
}

// Ist unser Handle noch die Datei unter g_options.path? Nach einer Rotation
// durch eine andere Instanz zeigt es auf AVTail.1.log.
bool HandleIsCurrentPath() {
    HANDLE probe = CreateFileW(ToExtendedLengthPath(g_options.path).c_str(), FILE_READ_ATTRIBUTES,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (probe == INVALID_HANDLE_VALUE) {
        return false;
    }
    FileId pathId;
    FileId handleId;
    const bool same = GetFileId(probe, pathId) && GetFileId(g_fileHandle, handleId) && pathId == handleId;
    CloseHandle(probe);
    return same;
}

std::uint64_t FileSize(HANDLE handle) {
    LARGE_INTEGER size{};
    return GetFileSizeEx(handle, &size) ? static_cast<std::uint64_t>(size.QuadPart) : 0;
}

void Reopen() {
    CloseHandle(g_fileHandle);
    g_fileHandle = OpenForAppend(g_options.path);
}

bool MoveFileReplacing(const std::wstring& from, const std::wstring& to) {
    return MoveFileExW(ToExtendedLengthPath(from).c_str(), ToExtendedLengthPath(to).c_str(),
                       MOVEFILE_REPLACE_EXISTING) != 0;
}

bool FileExists(const std::wstring& path) {
    return GetFileAttributesW(ToExtendedLengthPath(path).c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Requires g_mutex and the cross-process lock. false = nicht rotiert.
bool Rotate() {
    if (g_options.generations <= 0) {
        // Ohne Generationen neu beginnen; die anderen Instanzen schreiben
        // ans (neue) Dateiende derselben Datei weiter.
        LARGE_INTEGER zero{};
        return SetFilePointerEx(g_fileHandle, zero, nullptr, FILE_BEGIN) && SetEndOfFile(g_fileHandle);
    }

    CloseHandle(g_fileHandle);
    g_fileHandle = INVALID_HANDLE_VALUE;

    // Die aelteste Generation erst umbenennen, dann loeschen: unter Windows 7
    // blockiert eine geloeschte, aber noch von einer anderen Instanz
    // geoeffnete Datei sonst ihren Namen.
    const std::wstring oldest = GenerationPath(g_options.path, g_options.generations);
    if (FileExists(oldest)) {
        const std::wstring doomed = oldest + L".del-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                                    std::to_wstring(GetTickCount64());
        if (MoveFileReplacing(oldest, doomed)) {
            DeleteFileW(ToExtendedLengthPath(doomed).c_str());
        } else {
            DeleteFileW(ToExtendedLengthPath(oldest).c_str());
        }
    }
    for (int generation = g_options.generations - 1; generation >= 1; --generation) {
        const std::wstring from = GenerationPath(g_options.path, generation);
        if (FileExists(from)) {
            MoveFileReplacing(from, GenerationPath(g_options.path, generation + 1));
        }
    }
    const bool moved = MoveFileReplacing(g_options.path, GenerationPath(g_options.path, 1));
    g_fileHandle = OpenForAppend(g_options.path);
    return moved;
}

// Vor dem Schreiben von `lineBytes` Byte: Groessengrenze pruefen, ggf. der
// Rotation einer anderen Instanz folgen oder selbst rotieren. Requires
// g_mutex and the cross-process lock.
void PrepareForWrite(std::uint64_t lineBytes) {
    if (g_options.maxSizeBytes == 0) {
        return;
    }
    std::uint64_t size = FileSize(g_fileHandle);
    // Eine einzelne Zeile ueber der Grenze wird trotzdem geschrieben.
    if (size == 0 || size + lineBytes <= g_options.maxSizeBytes) {
        return;
    }
    if (!HandleIsCurrentPath()) {
        Reopen();
        if (g_fileHandle == INVALID_HANDLE_VALUE) {
            return;
        }
        size = FileSize(g_fileHandle);
        if (size == 0 || size + lineBytes <= g_options.maxSizeBytes) {
            return;
        }
    }
    if (size < g_rotationRetrySize) {
        return;
    }
    if (Rotate()) {
        g_rotationRetrySize = 0;
    } else {
        const std::uint64_t step = g_options.maxSizeBytes / 8 > 65536 ? g_options.maxSizeBytes / 8 : 65536;
        g_rotationRetrySize = size + step;
    }
}

// Requires g_mutex to already be held by the caller.
// `when`/`threadId`: fuer Eintraege aus dem Startpuffer, sonst jetzt bzw.
// der aktuelle Thread.
void WriteLocked(Level level, const char* funcSignature, const std::wstring& message,
                 const SYSTEMTIME* when = nullptr, DWORD threadId = 0) {
    if (g_fileHandle == INVALID_HANDLE_VALUE) {
        return;
    }

    SYSTEMTIME localTime{};
    if (when) {
        localTime = *when;
    } else {
        GetLocalTime(&localTime);
    }

    wchar_t timestamp[32];
    std::swprintf(timestamp, std::size(timestamp), L"%04u-%02u-%02u %02u:%02u:%02u,%03u",
                  localTime.wYear, localTime.wMonth, localTime.wDay, localTime.wHour,
                  localTime.wMinute, localTime.wSecond, localTime.wMilliseconds);

    std::wstring classPart;
    std::wstring methodPart;
    SplitFuncSignature(funcSignature, classPart, methodPart);

    const std::wstring line = std::wstring(timestamp) + L" | " + LevelText(level) + L" | " +
                               std::to_wstring(GetCurrentProcessId()) + L" | " +
                               std::to_wstring(threadId != 0 ? threadId : GetCurrentThreadId()) + L" | " +
                               classPart + L" | " +
                               methodPart + L" | " + message + L"\r\n";

    const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, line.c_str(),
                                                static_cast<int>(line.size()), nullptr, 0,
                                                nullptr, nullptr);
    if (utf8Length <= 0) {
        return;
    }
    std::string utf8Line(static_cast<std::size_t>(utf8Length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), utf8Line.data(),
                         utf8Length, nullptr, nullptr);

    CrossProcessLock crossLock(g_crossMutex);
    PrepareForWrite(utf8Line.size());
    if (g_fileHandle == INVALID_HANDLE_VALUE) {
        return;
    }
    // Andere Instanzen haengen ebenfalls an - immer ans aktuelle Ende.
    LARGE_INTEGER zero{};
    SetFilePointerEx(g_fileHandle, zero, nullptr, FILE_END);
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

bool IsPathSeparator(wchar_t ch) { return ch == L'\\' || ch == L'/'; }

// "C:", "C:\", "\\server" oder "\\server\share" - legt niemand an.
bool IsRootDirectory(std::wstring directory) {
    while (directory.size() > 1 && IsPathSeparator(directory.back())) {
        directory.pop_back();
    }
    if (directory.size() == 2 && directory[1] == L':') {
        return true;
    }
    if (directory.size() > 2 && IsPathSeparator(directory[0]) && IsPathSeparator(directory[1])) {
        int separators = 0;
        for (std::size_t i = 2; i < directory.size(); ++i) {
            separators += IsPathSeparator(directory[i]) ? 1 : 0;
        }
        return separators < 2;
    }
    return directory.size() <= 1;
}

// Legt `directory` samt fehlender uebergeordneter Verzeichnisse an.
bool CreateDirectories(const std::wstring& directory) {
    if (directory.empty()) {
        return false;
    }
    const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(directory).c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
    if (IsRootDirectory(directory)) {
        return false;
    }
    const std::size_t slash = directory.find_last_of(L"\\/");
    if (slash != std::wstring::npos && slash > 0 && !CreateDirectories(directory.substr(0, slash))) {
        return false;
    }
    return CreateDirectoryW(ToExtendedLengthPath(directory).c_str(), nullptr) != 0 ||
           GetLastError() == ERROR_ALREADY_EXISTS;
}

void CloseLocked() {
    g_activeLevel.store(-1);
    if (g_fileHandle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_fileHandle);
        CloseHandle(g_fileHandle);
        g_fileHandle = INVALID_HANDLE_VALUE;
    }
    if (g_crossMutex) {
        CloseHandle(g_crossMutex);
        g_crossMutex = nullptr;
    }
}

}  // namespace

std::wstring GenerationPath(const std::wstring& path, int generation) {
    const std::size_t slash = path.find_last_of(L"\\/");
    const std::size_t nameStart = slash == std::wstring::npos ? 0 : slash + 1;
    const std::size_t dot = path.find_last_of(L'.');
    const std::wstring number = L"." + std::to_wstring(generation);
    if (dot == std::wstring::npos || dot <= nameStart) {
        return path + number;
    }
    return path.substr(0, dot) + number + path.substr(dot);
}

InitializeResult Initialize(const Options& options) {
    std::lock_guard<std::mutex> lock(g_mutex);
    CloseLocked();

    InitializeResult result;
    g_options = options;
    g_rotationRetrySize = 0;

    const std::size_t slash = options.path.find_last_of(L"\\/");
    if (slash != std::wstring::npos && slash > 0) {
        CreateDirectories(options.path.substr(0, slash));  // Ein Fehler zeigt sich beim Oeffnen.
    }

    g_crossMutex = CreateMutexW(nullptr, FALSE, CrossMutexName(options.path).c_str());
    CrossProcessLock crossLock(g_crossMutex);

    if (options.overwrite) {
        // Nur leeren, wenn keine andere Instanz schreibt: deren Handle mit
        // Schreibzugriff vertraegt sich nicht mit unserer Freigabe nur zum
        // Lesen (reine Leser stoeren dagegen nicht).
        HANDLE exclusive = CreateFileW(ToExtendedLengthPath(options.path).c_str(), GENERIC_WRITE,
                                       FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (exclusive != INVALID_HANDLE_VALUE) {
            SetEndOfFile(exclusive);  // Position 0 nach dem Oeffnen.
            CloseHandle(exclusive);
        } else if (GetLastError() == ERROR_SHARING_VIOLATION) {
            result.overwriteSkipped = true;
        }
    }

    g_fileHandle = OpenForAppend(options.path);
    if (g_fileHandle == INVALID_HANDLE_VALUE) {
        result.error = GetLastError();
        return result;
    }
    g_minLevel = options.minLevel;
    g_activeLevel.store(static_cast<int>(options.minLevel));
    result.ok = true;
    return result;
}

bool Initialize(const std::wstring& path, Level minLevel) {
    Options options;
    options.path = path;
    options.minLevel = minLevel;
    return Initialize(options).ok;
}

void Shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    CloseLocked();
}

bool IsEnabled(Level level) {
    return static_cast<int>(level) <= g_activeLevel.load(std::memory_order_relaxed);
}

bool IsActive() {
    return g_activeLevel.load(std::memory_order_relaxed) >= 0;
}

void Write(Level level, const char* funcSignature, const std::wstring& message) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_fileHandle == INVALID_HANDLE_VALUE && g_buffering) {
        if (g_buffer.size() < kMaxBufferedLines) {
            BufferedLine line;
            GetLocalTime(&line.time);
            line.threadId = GetCurrentThreadId();
            line.level = level;
            line.funcSignature = funcSignature;
            line.message = message;
            g_buffer.push_back(std::move(line));
        }
        return;
    }
    if (g_fileHandle == INVALID_HANDLE_VALUE || level > g_minLevel) {
        return;
    }
    WriteLocked(level, funcSignature, message);
}

void WriteAlways(const char* funcSignature, const std::wstring& message) {
    std::lock_guard<std::mutex> lock(g_mutex);
    WriteLocked(Level::Inf, funcSignature, message);
}

void BeginStartupBuffer() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_fileHandle != INVALID_HANDLE_VALUE) {
        return;
    }
    g_buffering = true;
    g_activeLevel.store(static_cast<int>(Level::Vbs));  // alles sammeln.
}

void EndStartupBuffer(bool write) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (write && g_fileHandle != INVALID_HANDLE_VALUE) {
        for (const BufferedLine& line : g_buffer) {
            if (line.level <= g_minLevel) {
                WriteLocked(line.level, line.funcSignature, line.message, &line.time, line.threadId);
            }
        }
    }
    g_buffer.clear();
    g_buffer.shrink_to_fit();
    g_buffering = false;
    if (g_fileHandle == INVALID_HANDLE_VALUE) {
        g_activeLevel.store(-1);
    }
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
