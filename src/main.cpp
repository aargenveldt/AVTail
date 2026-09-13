#include <windows.h>

#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>

#include <string>
#include <vector>

#include "SmokeTests.h"

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailMainWindow";

// DPI_AWARENESS_CONTEXT and its PerMonitorV2 value only exist in the Windows
// SDK headers when _WIN32_WINNT targets Windows 10 1607+; the x86 build
// targets Windows 7 (see docs/Decisions.md #7) and would fail to compile
// against them. Declared by hand with plain HANDLE so the same source
// compiles for both targets, and resolved via GetProcAddress at runtime so a
// missing export (Windows 7 has no such function at all) never breaks
// loading there.
using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(HANDLE);
const HANDLE kPerMonitorAwareV2 = reinterpret_cast<HANDLE>(-4);

// Redundant with resources/app.manifest's dpiAwareness declaration - kept as
// a runtime fallback because the manifest's effect could not be conclusively
// verified in this environment. Harmless if the manifest already worked; a
// no-op on Windows 7, which never has this export.
void EnablePerMonitorV2DpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) {
        return;
    }
    auto setDpiAwareness = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
        GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (setDpiAwareness) {
        setDpiAwareness(kPerMonitorAwareV2);
    }
}

// Smoke test: prove PCRE2 is correctly linked before any real feature work.
void CheckPcre2Linkage() {
    int errorCode = 0;
    PCRE2_SIZE errorOffset = 0;
    pcre2_code* re = pcre2_compile(
        reinterpret_cast<PCRE2_SPTR>("(?<=foo)bar"), PCRE2_ZERO_TERMINATED,
        0, &errorCode, &errorOffset, nullptr);

    const wchar_t* result = re ? L"AVTail: PCRE2 smoke test OK\n"
                               : L"AVTail: PCRE2 smoke test FAILED\n";
    OutputDebugStringW(result);

    if (re) {
        pcre2_code_free(re);
    }
}

// Smoke test: prove the sliding-window memory-mapped file access
// (docs/Decisions.md #6) and its long-path helper (docs/Decisions.md #8)
// behave correctly, including the >4GiB-offset case. Only logs - never
// blocks or fails startup, same as CheckPcre2Linkage() above.
void CheckFileWindowSmokeTest() {
    std::vector<std::wstring> log;
    const bool longPathOk = avtail::RunLongPathSmokeTest(log);
    const bool fileWindowOk = avtail::RunFileWindowSmokeTest(log);
    const bool fileWindowRefreshOk = avtail::RunFileWindowRefreshSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(longPathOk && fileWindowOk && fileWindowRefreshOk
                            ? L"AVTail: FileWindow smoke test OK\n"
                            : L"AVTail: FileWindow smoke test FAILED\n");
}

// Smoke test for the background file-watch handler (docs/Decisions.md).
// Only logs - the handler is not activated here; that is left to whatever
// future code actually needs to watch a file (GUI/Manager layer).
void CheckFileWatchHandlerSmokeTest() {
    std::vector<std::wstring> log;
    const bool fileWatchHandlerOk = avtail::RunFileWatchHandlerSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(fileWatchHandlerOk ? L"AVTail: FileWatchHandler smoke test OK\n"
                                           : L"AVTail: FileWatchHandler smoke test FAILED\n");
}

// Smoke test for the text-decoding/line-management layer above
// FileWatchHandler (docs/Decisions.md #12). Only logs - like
// FileWatchHandler itself, nothing in the real application activates
// FileViewManager yet; that is left to the GUI/Management layer that will
// actually consume it.
void CheckTextDecoderSmokeTest() {
    std::vector<std::wstring> log;
    const bool textDecoderOk = avtail::RunTextDecoderSmokeTest(log);
    const bool fileViewManagerOk = avtail::RunFileViewManagerSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(textDecoderOk && fileViewManagerOk ? L"AVTail: TextDecoder/FileViewManager smoke test OK\n"
                                                            : L"AVTail: TextDecoder/FileViewManager smoke test FAILED\n");
}

// Smoke test for the diagnostic-logging module (docs/Decisions.md). Only
// logs - the module itself is not activated here; that is left to the
// later config/CLI-driven activation step.
void CheckLoggingSmokeTest() {
    std::vector<std::wstring> log;
    const bool loggingOk = avtail::RunLoggingSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(loggingOk ? L"AVTail: Logging smoke test OK\n"
                                  : L"AVTail: Logging smoke test FAILED\n");
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_DPICHANGED: {
            // Only reached on Windows 10 1607+, where the manifest (see
            // resources/app.manifest) opts us into PerMonitorV2: Windows
            // does not rescale the window for us, it just suggests a new
            // size/position via lParam that keeps the window's on-screen
            // extent visually consistent across the DPI change. Windows 7
            // never sends this message (it only ever grants System DPI
            // Aware), so this handler is inert there.
            //
            // This only repositions the window frame. Rescaling the actual
            // text rendering (fonts, line/column metrics) is deferred until
            // the real text-viewer control exists - see docs/Decisions.md #7.
            const RECT* suggestedRect = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd, nullptr,
                         suggestedRect->left, suggestedRect->top,
                         suggestedRect->right - suggestedRect->left,
                         suggestedRect->bottom - suggestedRect->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    EnablePerMonitorV2DpiAwareness();
    CheckPcre2Linkage();
    CheckFileWindowSmokeTest();
    CheckFileWatchHandlerSmokeTest();
    CheckTextDecoderSmokeTest();
    CheckLoggingSmokeTest();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kWindowClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, kWindowClassName, L"AVTail",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700,
        nullptr, nullptr, hInstance, nullptr);

    if (!hwnd) {
        return 0;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return static_cast<int>(msg.wParam);
}
