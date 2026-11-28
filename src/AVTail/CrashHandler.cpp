#include "CrashHandler.h"

#include <windows.h>

#include <dbghelp.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "LogText.h"
#include "Logging.h"

namespace avtail {

namespace {

using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION,
                                          PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);

// Beim Installieren vorbereitet: im Absturz keine DLL mehr laden und
// moeglichst wenig rechnen.
std::wstring g_dumpDirectory;
MiniDumpWriteDumpFn g_writeDump = nullptr;
std::atomic<bool> g_handling{false};
std::atomic<bool> g_dumpEnabled{true};  // [14] Logging\CrashDump.

const wchar_t* ExceptionName(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION: return L"access violation";
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return L"array bounds exceeded";
        case EXCEPTION_DATATYPE_MISALIGNMENT: return L"datatype misalignment";
        case EXCEPTION_FLT_DIVIDE_BY_ZERO: return L"float divide by zero";
        case EXCEPTION_ILLEGAL_INSTRUCTION: return L"illegal instruction";
        case EXCEPTION_IN_PAGE_ERROR: return L"in-page error";
        case EXCEPTION_INT_DIVIDE_BY_ZERO: return L"integer divide by zero";
        case EXCEPTION_PRIV_INSTRUCTION: return L"privileged instruction";
        case EXCEPTION_STACK_OVERFLOW: return L"stack overflow";
        case STATUS_HEAP_CORRUPTION: return L"heap corruption";
        case STATUS_STACK_BUFFER_OVERRUN: return L"stack buffer overrun";
        case 0xE06D7363: return L"C++ exception";
        default: return L"exception";
    }
}

std::wstring Hex(ULONG_PTR value) {
    wchar_t text[24];
    std::swprintf(text, std::size(text), L"0x%llX", static_cast<unsigned long long>(value));
    return text;
}

// "AVTail.exe+0x1A2B3" - mit der PDB des Builds auf eine Quellzeile
// zurueckzufuehren.
std::wstring ModuleOffset(const void* address) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(address), &module)) {
        return Hex(reinterpret_cast<ULONG_PTR>(address));
    }
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(module, path, MAX_PATH);
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    return std::wstring(name) + L"+" +
           Hex(reinterpret_cast<ULONG_PTR>(address) - reinterpret_cast<ULONG_PTR>(module));
}

std::wstring Describe(const EXCEPTION_RECORD& record) {
    std::wstring text = std::wstring(ExceptionName(record.ExceptionCode)) + L" " +
                        Hex(record.ExceptionCode) + L" at " + ModuleOffset(record.ExceptionAddress);
    if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
        record.NumberParameters >= 2) {
        const ULONG_PTR kind = record.ExceptionInformation[0];
        text += kind == 0 ? L", reading " : kind == 1 ? L", writing " : L", executing ";
        text += Hex(record.ExceptionInformation[1]);
    }
    return text;
}

struct DumpRequest {
    EXCEPTION_POINTERS* exception = nullptr;
    DWORD threadId = 0;
    std::wstring reason;
};

// Im eigenen Thread: Bei einem Stack-Ueberlauf ist auf dem betroffenen
// Thread kein Platz mehr fuer Log und Dump.
DWORD WINAPI WriteCrashReport(void* parameter) {
    const DumpRequest& request = *static_cast<DumpRequest*>(parameter);
    log::Write(log::Level::Err, "CrashHandler",
               L"Fatal error in thread " + std::to_wstring(request.threadId) + L": " + request.reason);
    if (!g_dumpEnabled) {
        log::Write(log::Level::Err, "CrashHandler", L"No crash dump written: switched off in the settings");
        return 0;
    }
    if (!g_writeDump) {
        log::Write(log::Level::Err, "CrashHandler", L"No crash dump written: dbghelp.dll not available");
        return 0;
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t name[64];
    std::swprintf(name, std::size(name), L"AVTail-%lu-%04u%02u%02u-%02u%02u%02u.dmp", GetCurrentProcessId(),
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    const std::wstring path = g_dumpDirectory + name;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        log::Write(log::Level::Err, "CrashHandler",
                   L"Crash dump could not be created: " + path + L" - " + log::LastErrorText());
        return 0;
    }
    MINIDUMP_EXCEPTION_INFORMATION info{};
    info.ThreadId = request.threadId;
    info.ExceptionPointers = request.exception;
    info.ClientPointers = FALSE;
    // Klein halten: Stacks, Threads und Module, kein Heap. Der Stack kann
    // trotzdem Bruchstuecke der angezeigten Dateien enthalten - der Dump
    // wird nur nach einem Absturz geschrieben (docs/Decisions.md #10).
    const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo |
                                                 MiniDumpWithUnloadedModules);
    const BOOL ok = g_writeDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
                                request.exception ? &info : nullptr, nullptr, nullptr);
    const DWORD error = GetLastError();
    CloseHandle(file);
    if (ok) {
        log::Write(log::Level::Err, "CrashHandler", L"Crash dump written: " + path);
    } else {
        DeleteFileW(path.c_str());
        log::Write(log::Level::Err, "CrashHandler", L"Crash dump failed: " + log::ErrorText(error));
    }
    return 0;
}

void Report(EXCEPTION_POINTERS* exception, std::wstring reason) {
    if (g_handling.exchange(true)) {
        return;  // Zweiter Fehler waehrend des Berichts.
    }
    DumpRequest request{exception, GetCurrentThreadId(), std::move(reason)};
    HANDLE thread = CreateThread(nullptr, 0, WriteCrashReport, &request, 0, nullptr);
    if (thread) {
        WaitForSingleObject(thread, 60 * 1000);
        CloseHandle(thread);
    }
}

LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* exception) {
    Report(exception, Describe(*exception->ExceptionRecord));
    // Weiter an Windows (Fehlerberichterstattung, Programmende).
    return EXCEPTION_CONTINUE_SEARCH;
}

// Ohne Ausnahme-Kontext: der Dump zeigt den Thread, der hier steht.
void ReportWithoutException(const wchar_t* reason) {
    Report(nullptr, reason);
}

void OnTerminate() {
    ReportWithoutException(L"std::terminate called (uncaught C++ exception or noexcept violation)");
    std::abort();
}

void OnPureCall() {
    ReportWithoutException(L"pure virtual function call");
    std::abort();
}

void OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
    ReportWithoutException(L"invalid parameter passed to a C runtime function");
    std::abort();
}

}  // namespace

void SetCrashDumpEnabled(bool enabled) {
    g_dumpEnabled = enabled;
}

void InstallCrashHandler(const std::wstring& logPath) {
    const std::size_t slash = logPath.find_last_of(L"\\/");
    g_dumpDirectory = slash == std::wstring::npos ? std::wstring() : logPath.substr(0, slash + 1);
    if (HMODULE dbghelp = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        g_writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(
            reinterpret_cast<void*>(GetProcAddress(dbghelp, "MiniDumpWriteDump")));
    } else if (HMODULE fallback = LoadLibraryW(L"dbghelp.dll")) {
        // Windows 7 ohne KB2533623 kennt LOAD_LIBRARY_SEARCH_SYSTEM32 nicht.
        g_writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(
            reinterpret_cast<void*>(GetProcAddress(fallback, "MiniDumpWriteDump")));
    }
    SetUnhandledExceptionFilter(OnUnhandledException);
    std::set_terminate(OnTerminate);
    _set_purecall_handler(OnPureCall);
    _set_invalid_parameter_handler(OnInvalidParameter);
    // Ein Stack-Ueberlauf hinterlaesst sonst zu wenig Platz fuer den Filter.
    ULONG guarantee = 32 * 1024;
    SetThreadStackGuarantee(&guarantee);
    AVTAIL_LOG_DBG(L"Crash handler installed, dumps go to " + g_dumpDirectory +
                   (g_writeDump ? L"" : L" (dbghelp.dll not available: log line only)"));
}

}  // namespace avtail
