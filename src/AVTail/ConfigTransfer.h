#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ConfigExchange.h"
#include "ConfigSet.h"
#include "ConfigStore.h"
#include "FastOpen.h"
#include "SettingsModel.h"

namespace avtail {

// Export und Import der Konfiguration ([15] Phase 1; docs/Decisions.md #46)
// - die Verbindung zwischen dem formatneutralen Teil (src/Common/
// ConfigExchange.*, TomlFormat.*) und dem Programm: Katalog der Optionen,
// Dateien, Datei-Dialoge.

// Die Optionen des Konfigurationsdialogs fuer die Zuordnung; die
// Erlaeuterungen sind die Hilfetexte des Dialogs ([14], OptionHelpText()).
const std::vector<exchange::OptionSpec>& CatalogOptionSpecs();

// "AVTail 1.0.0" bzw. der aktuelle Zeitpunkt als RFC 3339 (UTC).
std::wstring ProgramText();
std::wstring UtcTimestamp();

// Was exportiert bzw. importiert wird (Auswahl im Dialog).
struct ExchangeSelection {
    bool options = false;
    bool configSets = false;
    std::set<std::wstring> setIds;  // ausgewaehlte Saetze.
    bool fastOpen = false;
    std::set<std::wstring> groupIds;  // ausgewaehlte Fast-Open-Gruppen.
    exchange::ImportMode setsMode = exchange::ImportMode::Merge;
    exchange::ImportMode fastOpenMode = exchange::ImportMode::Merge;
    bool comments = true;  // "Mit Erlaeuterungen exportieren".
    std::wstring note;     // weitere Kopfzeilen (exchange::ExportHeader::note).
};

// Der Text der Exportdatei (UTF-8 ohne BOM).
std::string BuildExportText(const SettingsValues& options, const std::vector<ConfigSet>& sets,
                            const std::vector<FastOpenGroup>& groups, const ExchangeSelection& selection);

// Schreibt ueber eine temporaere Datei im selben Verzeichnis und ersetzt
// dann das Ziel - ein Abbruch hinterlaesst nie eine halbe Datei. false:
// `error` mit dem Systemfehler.
bool WriteTextFileAtomic(const std::wstring& path, const std::string& utf8, std::wstring& error);
// Liest eine Datei ganz (hoechstens 64 MiB).
bool ReadTextFile(const std::wstring& path, std::string& utf8, std::wstring& error);

// Ein relativer Pfad bezieht sich auf `base` (ein Verzeichnis); das Ergebnis
// ist absolut und normalisiert (GetFullPathName).
std::wstring AbsolutePath(const std::wstring& path, const std::wstring& base);

// Datei-Dialoge mit dem Filter "*.toml"; nullopt bei Abbruch.
std::optional<std::wstring> ShowConfigSaveDialog(HWND owner, const std::wstring& initialName);
std::optional<std::wstring> ShowConfigOpenDialog(HWND owner, UINT titleId);
// "Configuration from File..." ([15] Phase 2): vorbelegt mit `current`; ein
// neuer Name ist erlaubt. `remember`: Checkbox "Remember this file" - fuer
// Dateien, die `isImplicit` erkennt, gesperrt bzw. ignoriert.
std::optional<std::wstring> ShowConfigFileDialog(HWND owner, const std::wstring& current,
                                                 const std::function<bool(const std::wstring&)>& isImplicit,
                                                 bool& remember);

// Alles aus `store` mit Erlaeuterungen, ohne Rueckfrage (Kommandozeile
// --export-config, Export-Angebot beim Umschalten und Loeschen). false: `error`.
bool ExportCompleteConfiguration(ConfigStore& store, const std::wstring& path, std::wstring& error);

// Liest und prueft eine Datei fuer den Import. false: `error` ist die
// fertige Meldung (Syntaxfehler mit Zeile und Spalte, neuere Formatversion,
// Datei nicht lesbar).
bool LoadImportFile(const std::wstring& path, exchange::ImportData& data, std::wstring& error);
// Ebenso fuer die Konfigurationsdatei ([15] Phase 2); `what` leitet die
// Log-Meldungen ein ("Configuration import", "Configuration file").
bool ReadConfigurationFile(const std::wstring& path, const std::wstring& what, exchange::ImportData& data,
                           std::wstring& error);

}  // namespace avtail
