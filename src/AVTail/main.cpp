#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <memory>
#include <string>
#include <vector>

#include "CommandLine.h"
#include "AppSettings.h"
#include "ConfigFile.h"
#include "ConfigTransfer.h"
#include "CrashHandler.h"
#include "FileCollector.h"
#include "LogText.h"
#include "Logging.h"
#include "MainWindow.h"
#include "Startup.h"
#include "Strings.h"
#include "resource.h"

namespace {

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

    // [13]: Parameter beginnen mit "--" oder "/", alles andere wird
    // geoeffnet ([12] Phase 1 - Rueckfrage 6: ein Tab je Datei).
    const avtail::CommandLineOptions commandLine = avtail::ParseCommandLine(avtail::GetCommandLineArguments());
    // [19]: --help nach StdOut, --help-panel (oder ohne Konsole) im Fenster.
    if (commandLine.helpPanel || (commandLine.help && !avtail::WriteCommandLineHelp())) {
        avtail::ShowCommandLineHelpPanel();
        return 0;
    }
    if (commandLine.help) {
        return 0;
    }
    // Bevor ein Dialog es aendern kann.
    std::wstring startDirectory(MAX_PATH, L'\0');
    startDirectory.resize(GetCurrentDirectoryW(static_cast<DWORD>(startDirectory.size()), startDirectory.data()));
    if (startDirectory.size() >= MAX_PATH) {
        startDirectory.resize(GetCurrentDirectoryW(0, nullptr));
        startDirectory.resize(GetCurrentDirectoryW(static_cast<DWORD>(startDirectory.size()), startDirectory.data()));
    }
    // [15] Phase 2: Die Konfiguration (Datei oder Registry) steht vor dem
    // Log fest - die Logging-Einstellungen stehen darin. Die Meldungen der
    // Auswahl sammelt der Startpuffer des Logs.
    avtail::log::BeginStartupBuffer();
    // [15] Phase 2: reines Wartungskommando - vor der eigentlichen
    // Anwendung, auf der Registry (deren Stand wird zum Export angeboten).
    if (commandLine.clearRegistry) {
        avtail::StartDiagnosticLogging(commandLine);
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const avtail::ClearResult result = avtail::ClearConfigurationFromRegistry(nullptr);
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        const int code = result == avtail::ClearResult::Failed ? 1 : 0;
        AVTAIL_LOG_INF(L"AVTail exits after --clear-configuration-from-registry, exit code " + std::to_wstring(code));
        avtail::log::Shutdown();
        return code;
    }
    const avtail::ConfigStartup configuration = avtail::InitializeConfiguration(commandLine, startDirectory);
    // Ganz am Anfang, damit auch das Laden der Konfiguration im Log landet.
    const avtail::LoggingStart logging = avtail::StartDiagnosticLogging(commandLine);
    if (!logging.logPath.empty()) {
        avtail::InstallCrashHandler(logging.logPath);
    }
    if (configuration.exit) {
        AVTAIL_LOG_INF(L"AVTail exits: configuration file not loaded, exit code 1");
        avtail::log::Shutdown();
        return 1;
    }

    // Fuer den Oeffnen-Dialog (IFileOpenDialog, OpenFileDialog.cpp) - ein
    // Shell-Dialog verlangt ein Single-Threaded Apartment.
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(comResult)) {
        AVTAIL_LOG_ERR(L"CoInitializeEx failed, file dialogs will not work: " +
                       avtail::log::HResultText(comResult));
    }

    int exitCode = 0;
    // [15] --export-config: alles exportieren, Ergebnis melden, beenden.
    if (commandLine.exportConfig) {
        const std::wstring path = avtail::AbsolutePath(*commandLine.exportConfig, startDirectory);
        std::wstring error;
        if (avtail::ExportCompleteConfiguration(avtail::ActiveConfigStore(), path, error)) {
            MessageBoxW(nullptr, avtail::FormatStr(IDS_CX_EXPORTED_CLI, path).c_str(),
                        avtail::LoadStr(IDS_APP_NAME).c_str(), MB_OK | MB_ICONINFORMATION);
        } else {
            MessageBoxW(nullptr, (avtail::FormatStr(IDS_CX_WRITE_FAILED, path) + L"\n\n" + error).c_str(),
                        avtail::LoadStr(IDS_APP_NAME).c_str(), MB_OK | MB_ICONERROR);
            exitCode = 1;
        }
        if (SUCCEEDED(comResult)) {
            CoUninitialize();
        }
        AVTAIL_LOG_INF(L"AVTail exits after --export-config, exit code " + std::to_wstring(exitCode));
        avtail::log::Shutdown();
        return exitCode;
    }
    {
        // Die Highlighting-Regeln laedt das Hauptfenster selbst (Registry,
        // [12] Phase 10).
        avtail::MainWindow mainWindow;
        mainWindow.SetStartDirectory(startDirectory);
        if (mainWindow.Create(hInstance, nCmdShow)) {
            // [15] Phase 2: Hinweise der Konfigurationsdatei.
            avtail::SetConfigNotifier([&mainWindow](const std::wstring& title, const std::vector<std::wstring>& lines) {
                mainWindow.ShowToast(title, lines);
            });
            for (const avtail::ConfigStartup::Toast& toast : configuration.toasts) {
                mainWindow.ShowToast(toast.title, toast.lines);
            }
            if (logging.openFailure) {
                // Konfigurationsoption Logging\OpenErrorNotice ([13]).
                if (logging.noticeStyle == avtail::log::NoticeStyle::Toast) {
                    mainWindow.ShowToast(avtail::LoadStr(IDS_TOAST_LOG_OPEN_FAILED),
                                         {logging.openFailure->path, logging.openFailure->reason});
                } else {
                    avtail::ShowLogOpenFailureDialog(*logging.openFailure);
                }
            }
            const std::wstring message = avtail::CommandLineMessage(commandLine);
            if (!message.empty()) {
                MessageBoxW(mainWindow.Handle(), message.c_str(), avtail::LoadStr(IDS_APP_NAME).c_str(),
                            MB_OK | MB_ICONWARNING);
            }
            // Relative Pfade und Muster beziehen sich auf das aktuelle
            // Verzeichnis beim Programmstart.
            std::vector<avtail::OpenSpec> specs;
            for (const avtail::OpenItem& item : commandLine.items) {
                if (item.kind == avtail::OpenItem::Kind::File) {
                    specs.push_back(avtail::ClassifyArgument(item.value, commandLine.noGlob, startDirectory));
                    specs.back().view = item.view;  // [17] Praefix 1:/2:, sonst die erste.
                } else {
                    // Gemeinsam mit den Dateien: eine Dubletten-Erkennung.
                    mainWindow.AppendFastOpenSpecs(item.value, specs);
                }
            }
            mainWindow.OpenFiles(specs, avtail::CurrentSettings().followTailOnOpen);  // [14]
            if (commandLine.importConfig) {
                mainWindow.ScheduleConfigImport(*commandLine.importConfig);  // [15]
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
        avtail::SetConfigNotifier(nullptr);
    }

    if (SUCCEEDED(comResult)) {
        CoUninitialize();
    }
    AVTAIL_LOG_INF(L"AVTail exits, exit code " + std::to_wstring(exitCode));
    avtail::log::Shutdown();
    return exitCode;
}
