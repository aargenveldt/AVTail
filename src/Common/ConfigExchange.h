#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ConfigSet.h"
#include "ConfigTree.h"
#include "FastOpen.h"
#include "SettingsModel.h"

namespace avtail::exchange {

// Export und Import der Konfiguration ([15] Phase 1; docs/Decisions.md #46):
// Zuordnung der AVTail-Daten zum formatneutralen Modell (ConfigTree.h),
// Validierung, Versionsbehandlung und Zusammenfuehren - unabhaengig vom
// Dateiformat und ohne Fensterbezug (AVTailSmokeTests).
//
// Aufbau der Datei:
//   [file]              formatVersion, program, exported, sections
//   [options]           die Konfigurationsoptionen ([14]); Optionen mit
//   [options.<Subkey>]  eigenem Registry-Unterschluessel (Logging, Open)
//                       in einer Untertabelle
//   [[configSet]]       ein Konfigurationssatz; darin [[configSet.rule]]
//                       und [[configSet.favorite]] (Eintraege kompakt)
//   [[fastOpenGroup]]   eine Fast-Open-Gruppe (Eintraege kompakt)

// Formatversion dieser Programmversion. Erhoehen bei jeder inkompatiblen
// Aenderung der Struktur; aeltere Versionen migriert MigrateTree().
inline constexpr std::int64_t kFormatVersion = 1;

enum class Area { Options, ConfigSets, FastOpen };
const wchar_t* AreaKey(Area area);  // "options", "configSets", "fastOpen".

// Beschreibung einer Option fuer die Zuordnung - im Programm aus dem
// Katalog des Konfigurationsdialogs (SettingsCatalog), in den Tests von
// Hand.
struct OptionSpec {
    enum class Type { Bool, Int, Text };
    std::wstring key;
    std::wstring subkey;  // leer = [options].
    Type type = Type::Text;
    std::wstring defaultValue;
    long long minValue = 0;
    long long maxValue = 0;
    // Erlaeuterung im Export: Beschreibung, Standardwert, Bereichsgrenzen
    // bzw. zulaessige Werte ([15] "Kommentare im Export").
    std::wstring comment;
    // Nur Text: Fehlertext fuer einen ungueltigen Wert (nullopt = gueltig)
    // und die vereinheitlichte Schreibweise; leer = jeder Wert gilt.
    std::function<std::optional<std::wstring>(const std::wstring&)> validate;
    std::function<std::wstring(const std::wstring&)> normalize;
    // Frueherer Schluessel (gleiche Tabelle): sein Wert gilt beim Import,
    // wenn der eigene fehlt; leer = keiner.
    std::wstring legacyKey;
};

// --- Export ---

struct ExportHeader {
    std::wstring program;    // z.B. "AVTail 1.0.0".
    std::wstring timestamp;  // RFC 3339, z.B. "2026-11-28T14:03:00Z".
    bool comments = true;    // "Mit Erlaeuterungen exportieren".
    // Weitere Zeilen fuer den Kommentar am Dateianfang (nur mit `comments`),
    // z.B. der Hinweis der Konfigurationsdatei ([15] Phase 2, "Schreiben").
    std::wstring note;
};

// Was exportiert wird; nullptr = Bereich nicht exportiert. Konfigurations-
// saetze und Fast-Open-Gruppen schon auf die Auswahl beschraenkt.
struct ExportContent {
    const SettingsValues* options = nullptr;
    const std::vector<ConfigSet>* configSets = nullptr;
    const std::vector<FastOpenGroup>* fastOpen = nullptr;
};

cfg::Node BuildExportTree(const ExportContent& content, const std::vector<OptionSpec>& specs,
                          const ExportHeader& header);

// --- Import: Lesen und Pruefen ---

// Inhalt einer Datei nach der Pruefung. Nur gueltige Teile; alles
// Uebergangene steht als Warnung in `warnings`.
struct ImportData {
    std::int64_t formatVersion = kFormatVersion;
    std::wstring program;
    std::wstring exported;
    bool hasOptions = false;
    SettingsValues options;  // nur die in der Datei enthaltenen Optionen.
    bool hasConfigSets = false;
    std::vector<ConfigSet> configSets;  // [default] (falls enthalten) zuerst.
    bool hasFastOpen = false;
    std::vector<FastOpenGroup> fastOpen;
    std::vector<std::wstring> warnings;
};

// false = die Datei ist nicht verwendbar (neuere oder ungueltige
// Formatversion, kein bekannter Bereich): `error`. Fehlende Ids werden mit
// `newId` vergeben, doppelte Ids und Namen innerhalb der Datei aufgeloest.
// `now`: Zeitpunkt fuer die Pruefung der Fast-Open-Makros.
bool ParseImport(const cfg::Node& root, const std::vector<OptionSpec>& specs, const NewIdFunction& newId,
                 const FILETIME& now, ImportData& data, std::wstring& error);

// Migriert den Baum einer aelteren Formatversion auf kFormatVersion. Bisher
// gibt es nur Version 1.
void MigrateTree(cfg::Node& root, std::int64_t fromVersion);

// --- Import: Uebernehmen ---

enum class ImportMode { Replace, Merge };
enum class ConflictChoice { Overwrite, Rename, Skip };
// Namenskonflikt beim Zusammenfuehren: der Name des importierten Eintrags.
// Die Oberflaeche fragt nach (einzeln oder "fuer alle weiteren").
using ConflictResolver = std::function<ConflictChoice(Area area, const std::wstring& name)>;
// Name fuer "umbenennen": n = 1 -> "Name (Import)", n = 2 -> "Name (Import 2)".
using RenameFunction = std::function<std::wstring(const std::wstring& name, int n)>;

struct ApplyStats {
    int added = 0;
    int overwritten = 0;
    int renamed = 0;
    int skipped = 0;
    int newIds = 0;              // importierte Eintraege mit neuer Id.
    int droppedReferences = 0;   // Referenzen ohne Original.
    std::vector<std::wstring> warnings;
};

// Optionen werden immer einzeln uebernommen: fehlende behalten ihren Wert.
// Liefert die Zahl der geaenderten Optionen.
int ApplyOptions(SettingsValues& current, const SettingsValues& imported);

// `imported`: die ausgewaehlten Saetze. Ersetzen: [default] aus der Datei
// ersetzt den bisherigen nur, wenn er dabei ist; die Ids der Datei bleiben.
// Zusammenfuehren: Namenskonflikte ueber `resolve`; kollidiert eine Id mit
// einem Eintrag, der nicht ueberschrieben wird, gibt es eine neue Id, und
// Referenzen innerhalb der importierten Daten werden umgeschrieben.
// Danach: Ids eindeutig, Referenzen ohne Original entfernt (Warnung).
ApplyStats ApplyConfigSets(std::vector<ConfigSet>& current, std::vector<ConfigSet> imported, ImportMode mode,
                           const ConflictResolver& resolve, const RenameFunction& rename,
                           const NewIdFunction& newId);

ApplyStats ApplyFastOpenGroups(std::vector<FastOpenGroup>& current, std::vector<FastOpenGroup> imported,
                               ImportMode mode, const ConflictResolver& resolve, const RenameFunction& rename,
                               const NewIdFunction& newId);

// --- State-Datei ([15] Phase 2, "Umfang") ---
//
// Was Phase 1 bewusst nicht exportiert: Verlaeufe, Recent-Liste,
// Sitzungswerte. Eigene, schlichte Datei neben der Konfigurationsdatei:
//   [file]                 formatVersion, program, written
//   [recentFiles]          paths = [...]
//   [[filterHistory]]      eine Gruppe wie [[configSet.favorite]]
//   [[highlightHistory]]   ebenso
//   [optionsDialog]        searchMode, hideNonMatches
// Fehlt ein Bereich, ist sein has*-Flag false (Standard bzw. leer).

struct StateData {
    bool hasRecentFiles = false;
    std::vector<std::wstring> recentFiles;
    bool hasFilterHistory = false;
    std::vector<FilterGroup> filterHistory;
    bool hasHighlightHistory = false;
    std::vector<FilterGroup> highlightHistory;
    bool hasOptionsDialog = false;
    SettingsSearchMode searchMode = SettingsSearchMode::AnyWord;
    bool hideNonMatches = true;
    std::vector<std::wstring> warnings;
};

// Schreibt die Bereiche mit gesetztem has*-Flag.
cfg::Node BuildStateTree(const StateData& data, const ExportHeader& header);
// false = nicht verwendbar (neuere Formatversion): `error`. Ungueltige
// Teile werden mit Warnung uebergangen.
bool ParseState(const cfg::Node& root, StateData& data, std::wstring& error);

// Zeitstempel des Dateikopfs (`[file] exported`, RFC 3339 bzw. TOML-
// Datum-Zeit wie "2026-11-28T14:03:00Z" oder "...+01:00"; ohne Offset:
// lokale Zeit). Sekundenbruchteile werden ignoriert. Fuer die Anzeige im
// Importdialog ([15] Phase 3).
struct TimestampParts {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    std::optional<int> offsetMinutes;  // leer = lokale Zeit.
};
std::optional<TimestampParts> ParseTimestamp(const std::wstring& text);

}  // namespace avtail::exchange
