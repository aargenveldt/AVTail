#pragma once

#include <windows.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "CommandLine.h"
#include "ConfigStore.h"

namespace avtail {

// Konfiguration in einer Datei statt in der Registry ([15] Phase 2;
// docs/Decisions.md #46): Auswahl der Datei beim Start und das
// Datei-Backend des ConfigStore.

// --- Namen und Orte ---

// Name der EXE ohne die letzte Extension (Standard "AVTail").
std::wstring ExeBaseName();
// "<Name der EXE>.config.toml" im Verzeichnis der EXE bzw. in
// %APPDATA%\Aargenveldt\AVTail (leer, wenn AppData nicht ermittelbar ist).
std::wstring ExeFolderConfigPath();
std::wstring AppDataConfigPath();
// true, wenn `path` eine der beiden impliziten Dateien ist (die wird beim
// Start ohnehin gefunden - "Remember this file" ist dann sinnlos).
bool IsImplicitConfigPath(const std::wstring& path);
// Die State-Datei zur Konfigurationsdatei: ".config" -> ".state", sonst
// ".state" vor der Extension.
std::wstring StatePathFor(const std::wstring& configPath);

// Der gemerkte Zeiger in der Registry (Wert "ConfigFile" im Root-Schluessel).
std::optional<std::wstring> ReadConfigFilePointer();
void WriteConfigFilePointer(const std::wstring& path);
void ClearConfigFilePointer();

// --- Datei-Backend ---

struct FileOpenResult {
    bool ok = false;
    std::wstring error;  // fertige Meldung fuer den Fehlerdialog.
    bool created = false;
    bool readOnly = false;
    std::size_t warnings = 0;
};

// Anfangsstand fuer eine neue Datei; ohne: Standardwerte.
struct FileInitialContent {
    SettingsValues options;
    std::vector<ConfigSet> configSets;
    std::vector<FastOpenGroup> fastOpen;
};

// Oeffnet `path` (absolut) und liest sie vollstaendig. Fehlt die Datei und
// ist `create` gesetzt, wird sie angelegt (aus `initial` bzw. den
// Standardwerten; das Verzeichnis muss existieren). nullptr bei Fehler:
// `result.error`.
std::unique_ptr<ConfigStore> OpenFileConfigStore(const std::wstring& path, bool create,
                                                 const FileInitialContent* initial, FileOpenResult& result);

// --- Umschalten und Aufraeumen ---

// Bietet vor einem Umschalten bzw. Loeschen den Export von `store` an
// (Buttons "Export first...", `continueTextId`, "Cancel"; danach der
// Speichern-Dialog). Cancelled auch bei Abbruch im Speichern-Dialog.
enum class ExportOffer { Exported, Skipped, Cancelled };
ExportOffer OfferExport(HWND owner, ConfigStore& store, const std::wstring& title, const std::wstring& instruction,
                        const std::wstring& content, UINT continueTextId);

// "Clear Configuration from Registry" (Menue und Kommandozeile): deutliche
// Sicherheitsabfrage mit Export-Angebot (Export aus der Registry), loescht
// den Root-Schluessel vollstaendig und meldet das Ergebnis.
enum class ClearResult { Cancelled, Deleted, Nothing, Failed };
ClearResult ClearConfigurationFromRegistry(HWND owner);

// --- Start ---

struct ConfigStartup {
    bool exit = false;  // Fehlerdialog: "Beenden" gewaehlt.
    struct Toast {
        std::wstring title;
        std::vector<std::wstring> lines;
    };
    std::vector<Toast> toasts;  // nach dem Anlegen des Hauptfensters zeigen.
};

// Vor StartDiagnosticLogging(): waehlt die Konfiguration (Kommandozeile >
// neben der EXE > AppData > Zeiger > Registry), oeffnet sie und setzt den
// aktiven ConfigStore. Fehler beim Laden: modaler Dialog (Beenden oder
// Registry fuer diese Sitzung). Meldungen gehen in den Startpuffer des Logs.
ConfigStartup InitializeConfiguration(const CommandLineOptions& commandLine, const std::wstring& startDirectory);

}  // namespace avtail
