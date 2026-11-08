#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <memory>
#include <string>
#include <vector>

#include "MainWindow.h"

namespace {

// Every command-line argument is a file to open, one tab each ([12] GUI,
// Phase 1 - Rueckfrage 6). CommandLineToArgvW (rather than wWinMain's own
// pCmdLine) so a path containing spaces, passed quoted, is split correctly.
std::vector<std::wstring> GetPathsFromCommandLine() {
    std::vector<std::wstring> paths;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return paths;
    }
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != L'\0') {
            paths.emplace_back(argv[i]);
        }
    }
    LocalFree(argv);
    return paths;
}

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

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    EnablePerMonitorV2DpiAwareness();

    // Fuer den Oeffnen-Dialog (IFileOpenDialog, OpenFileDialog.cpp) - ein
    // Shell-Dialog verlangt ein Single-Threaded Apartment.
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    int exitCode = 0;
    {
        // Die Highlighting-Regeln laedt das Hauptfenster selbst (Registry,
        // [12] Phase 10).
        avtail::MainWindow mainWindow;
        if (mainWindow.Create(hInstance, nCmdShow)) {
            for (const std::wstring& path : GetPathsFromCommandLine()) {
                mainWindow.OpenFile(path, /*followTail=*/true);
            }

            MSG msg{};
            while (GetMessageW(&msg, nullptr, 0, 0)) {
                if (mainWindow.PreTranslateMessage(msg)) {
                    continue;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            exitCode = static_cast<int>(msg.wParam);
        }
    }

    if (SUCCEEDED(comResult)) {
        CoUninitialize();
    }
    return exitCode;
}
