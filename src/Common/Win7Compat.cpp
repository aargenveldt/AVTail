// Windows 7 compatibility of the x86 build (AVTAIL_MIN_WINDOWS_VERSION 0x0601,
// docs/Decisions.md #7). Only compiled into that build (target
// AVTailWin7Compat, src/Common/CMakeLists.txt).
//
// Since MSVC 14.50 (Visual Studio 18) the static STL no longer supports
// Windows 7: libcpmt.lib(xtime.obj) - pulled in by std::chrono::steady_clock
// and with it by std::condition_variable::wait_for - imports
// GetSystemTimePreciseAsFileTime (Windows 8+) directly instead of looking it
// up at runtime. _WIN32_WINNT cannot change that, the library is precompiled.
// The result: Windows 7 refuses to start the EXE ("entry point not found").
//
// Win7CompatImports_x86.asm therefore defines the import slot
// __imp__GetSystemTimePreciseAsFileTime@4 itself, pointing to the function
// below. A definition in an object file wins over kernel32.lib, so the EXE
// no longer imports the function; it is looked up at runtime instead, with
// GetSystemTimeAsFileTime as the fallback on Windows 7 (same format, only
// coarser). cmake/CheckWin7Imports.cmake checks the result after linking.

#include <windows.h>

#include <atomic>

namespace {

using SystemTimeFunction = VOID(WINAPI*)(LPFILETIME);

std::atomic<SystemTimeFunction> g_systemTime{nullptr};

SystemTimeFunction ResolveSystemTime() {
    if (HMODULE kernel = GetModuleHandleW(L"kernel32.dll")) {
        if (FARPROC precise = GetProcAddress(kernel, "GetSystemTimePreciseAsFileTime")) {
            return reinterpret_cast<SystemTimeFunction>(precise);
        }
    }
    return &GetSystemTimeAsFileTime;
}

}  // namespace

// Target of the import slot (Win7CompatImports_x86.asm): __stdcall, so the
// decorated name is _AVTailGetSystemTimePreciseAsFileTime@4. Resolving twice
// in a race is harmless - both threads find the same function.
extern "C" VOID WINAPI AVTailGetSystemTimePreciseAsFileTime(LPFILETIME time) {
    SystemTimeFunction function = g_systemTime.load(std::memory_order_acquire);
    if (function == nullptr) {
        function = ResolveSystemTime();
        g_systemTime.store(function, std::memory_order_release);
    }
    function(time);
}
