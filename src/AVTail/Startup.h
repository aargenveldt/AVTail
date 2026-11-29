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

// [19] Die Parameteruebersicht (--help, /?) nach StdOut: in eine Umleitung
// (Datei, Pipe) als UTF-8, sonst in die Konsole des Aufrufers. false: weder
// Umleitung noch Konsole (Start aus dem Explorer) - dann das Fenster.
bool WriteCommandLineHelp();

// [19] --help-panel: die Parameteruebersicht in einem Fenster (Text
// markier- und kopierbar, Button "Copy") - modal, das Programm startet
// danach nicht.
void ShowCommandLineHelpPanel();

// Ein langer Text in demselben Fenster (Festbreitenschrift, markier- und
// kopierbar, Groesse passend zum Text) - modal zu owner (nullptr: ohne
// Besitzer). title leer: Titel der Vorlage. Text mit CRLF.
void ShowTextPanel(HWND owner, const std::wstring& title, const std::wstring& text);

// Nicht-modaler Hinweis im Vordergrund, dass das Logging nicht laeuft -
// hoechstens einmal je Programmlauf.
void ShowLogOpenFailureDialog(const LoggingStart::OpenFailure& failure);

}  // namespace avtail
