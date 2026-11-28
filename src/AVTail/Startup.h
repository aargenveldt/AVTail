#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

#include "CommandLine.h"
#include "LogConfig.h"

namespace avtail {

// Programmstart ([13]): Kommandozeile, Diagnose-Logging, Meldungen.

// Die Argumente ohne Programmnamen (CommandLineToArgvW).
std::vector<std::wstring> GetCommandLineArguments();

// Liest den Unterschluessel Logging des Registry-Roots (RegistryValues.h);
// Registry-Backend des ConfigStore (ConfigStore.h).
namespace reg {
log::RegistryValues ReadLoggingRegistry();
}

struct LoggingStart {
    log::NoticeStyle noticeStyle = log::NoticeStyle::Dialog;
    // Gesetzt, wenn das Logging eingeschaltet war, die Datei sich aber nicht
    // oeffnen liess: Pfad und Fehlerursache.
    struct OpenFailure {
        std::wstring path;
        std::wstring reason;
    };
    std::optional<OpenFailure> openFailure;
    // Pfad der laufenden Logdatei; leer, wenn nicht geloggt wird.
    std::wstring logPath;
};

// Schaltet das Logging ganz am Anfang ein (vor dem Hauptfenster), schreibt
// die Kopfzeile, die ungueltigen Registry-Werte und die Meldungen zur
// Kommandozeile ins Log.
LoggingStart StartDiagnosticLogging(const CommandLineOptions& commandLine);

// Text der Meldung zu unbekannten Parametern und ungueltigen Angaben; leer,
// wenn es nichts zu melden gibt.
std::wstring CommandLineMessage(const CommandLineOptions& commandLine);

// Die Parameteruebersicht (--help, /?) - modal, das Programm startet danach
// nicht.
void ShowCommandLineHelp();

// Nicht-modaler Hinweis im Vordergrund, dass das Logging nicht laeuft -
// hoechstens einmal je Programmlauf.
void ShowLogOpenFailureDialog(const LoggingStart::OpenFailure& failure);

}  // namespace avtail
