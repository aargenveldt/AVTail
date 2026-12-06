#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ConfigSet.h"
#include "FastOpen.h"
#include "FilterLibrary.h"
#include "HighlightRuleList.h"
#include "LogConfig.h"
#include "SettingsModel.h"

namespace avtail {

// Speicher-Abstraktion der Konfiguration ([15] Phase 2, Architektur;
// docs/Decisions.md #46): Die Module greifen nur ueber ActiveConfigStore()
// zu, nicht mehr direkt auf die Registry. Backends: Registry (Standard) und
// Datei (Konfigurations- und State-Datei).
//
// Lesen und Schreiben sind bereichsweise - jeder Aufruf ersetzt genau einen
// Bereich, wie heute je Registry-Teilbaum. Damit kann das Datei-Backend
// unter einem Mutex lesen, den Bereich mischen und schreiben, ohne die
// Aenderungen einer anderen Instanz in anderen Bereichen zu verlieren.
//
// Fehler werden wie bisher geloggt und sonst still uebergangen; nur
// SaveOptions() meldet sie (Konfigurationsdialog).

// Zustand des Konfigurationsdialogs selbst (keine Option).
struct DialogSearchState {
    SettingsSearchMode mode = SettingsSearchMode::AnyWord;
    bool hideNonMatches = true;  // [14]: "Nur Suchtreffer anzeigen" ist der Standard.
};

// Woher die aktive Konfiguration stammt ([15] Phase 2, "Auswahl").
enum class ConfigSource {
    Registry,         // Standard.
    CommandLine,      // --config-file.
    ExeFolder,        // implizit neben der EXE.
    AppData,          // implizit in %APPDATA%\Aargenveldt\AVTail.
    RegistryPointer,  // gemerkter Zeiger in der Registry.
    Menu,             // zur Laufzeit gewaehlt ("Configuration from File...").
};

// Fuer About-Dialog, Log und Tooltip.
struct ConfigStoreInfo {
    bool file = false;  // false = Registry.
    std::wstring configPath;
    std::wstring statePath;
    bool readOnly = false;
};

// Alles fuer einen Export - ohne die Basis des Zusammenfuehrens zu aendern.
struct ConfigSnapshot {
    SettingsValues options;
    std::vector<ConfigSet> configSets;
    std::vector<FastOpenGroup> fastOpen;
};

// [15] Phase 3: Stand der Datei gegenueber dem, was diese Instanz kennt.
// `generation` waechst, sobald ein von aussen geaenderter Stand gelesen
// wurde (auch beim Speichern mit Zusammenfuehren); `errorGeneration`, wenn
// eine geaenderte Datei nicht lesbar war (`error`).
struct ExternalChange {
    std::uint64_t generation = 0;
    std::uint64_t errorGeneration = 0;
    std::wstring error;
};

class ConfigStore {
public:
    virtual ~ConfigStore() = default;

    virtual ConfigStoreInfo Info() const = 0;

    // Das Datei-Backend merkt sich je Bereich den zuletzt geladenen bzw.
    // gespeicherten Stand (Basis) und fuehrt beim Speichern je Wert zusammen
    // (src/Common/ConfigMerge.h). Load*() setzt die Basis - nur fuer Staende,
    // die das Programm danach auch verwendet; fuer einen Export ReadSnapshot().
    virtual ConfigSnapshot ReadSnapshot() { return {LoadOptions(), LoadConfigSets(), LoadFastOpenGroups()}; }
    // Liest eine von aussen geaenderte Datei neu. Registry: nie eine Aenderung.
    virtual ExternalChange CheckExternalChange() { return {}; }

    // Konfigurationsoptionen ([14]) inkl. Logging. Fehlende und ungueltige
    // Werte ergeben den Standard.
    virtual SettingsValues LoadOptions() = 0;
    // false, wenn mindestens ein Wert nicht gespeichert werden konnte.
    virtual bool SaveOptions(const SettingsValues& values) = 0;
    // Die Logging-Werte fuer den Programmstart ([08]), vor dem Hauptfenster.
    virtual log::RegistryValues LoadLogging() = 0;

    // Konfigurationssaetze in Listenreihenfolge, [default] immer zuerst.
    virtual std::vector<ConfigSet> LoadConfigSets() = 0;
    // Schreibt alle Saetze samt Reihenfolge; fehlende werden geloescht.
    virtual void SaveConfigSets(const std::vector<ConfigSet>& sets) = 0;
    // Nur die Regeln bzw. Favoriten eines Satzes.
    virtual void SaveConfigSetRules(const std::wstring& setId, const std::vector<HighlightRuleEntry>& rules) = 0;
    virtual void SaveConfigSetFavorites(const std::wstring& setId, const std::vector<FilterGroup>& favorites) = 0;

    virtual std::vector<FastOpenGroup> LoadFastOpenGroups() = 0;
    virtual void SaveFastOpenGroups(const std::vector<FastOpenGroup>& groups) = 0;

    // Sitzungswerte (im Datei-Modus in der State-Datei).
    virtual std::vector<std::wstring> LoadRecentFiles() = 0;
    virtual void SaveRecentFiles(const std::vector<std::wstring>& paths) = 0;
    virtual std::vector<FilterGroup> LoadFilterHistory() = 0;
    virtual void SaveFilterHistory(const std::vector<FilterGroup>& groups) = 0;
    virtual std::vector<FilterGroup> LoadHighlightHistory() = 0;
    virtual void SaveHighlightHistory(const std::vector<FilterGroup>& groups) = 0;
    virtual DialogSearchState LoadDialogSearchState() = 0;
    virtual void SaveDialogSearchState(const DialogSearchState& state) = 0;
};

// Das Registry-Backend (HKCU, RegistryValues.h).
std::unique_ptr<ConfigStore> CreateRegistryConfigStore();

// Der aktive Speicher; ohne SetActiveConfigStore() die Registry. Nur im
// UI-Thread verwenden.
ConfigStore& ActiveConfigStore();
// Setzt den aktiven Speicher und gibt den bisherigen zurueck.
std::unique_ptr<ConfigStore> SetActiveConfigStore(std::unique_ptr<ConfigStore> store, ConfigSource source);
ConfigSource ActiveConfigSource();
const wchar_t* ConfigSourceText(ConfigSource source);  // fuers Log.

// Hinweise des Speichers zur Laufzeit (Nur-Lesen, Schreibfehler) - das
// Hauptfenster zeigt sie als Toast. Ohne Ziel nur im Log.
using ConfigNotifier = std::function<void(const std::wstring& title, const std::vector<std::wstring>& lines)>;
void SetConfigNotifier(ConfigNotifier notifier);
void NotifyConfig(const std::wstring& title, const std::vector<std::wstring>& lines);

// Logik ueber dem Speicher, fuer beide Backends gleich:

// Aendern mit Abgleich: vorher frisch lesen (eine parallel laufende
// AVTail-Instanz kann inzwischen gespeichert haben), aendern, zurueckschreiben.
void UseInFilterHistory(FilterLibrary& library, const FilterGroup& group);
// [20] Nachtrag: `origin` (Ausgangsstand des Gruppendialogs) durch `group`
// ersetzen.
void ReplaceInFilterHistory(FilterLibrary& library, const FilterGroup& origin, const FilterGroup& group);
// Verlauf des Highlighting-Dialogs; `library.favorites` bleibt leer.
void UseInHighlightHistory(FilterLibrary& library, const FilterGroup& group);
// Vergibt einer neuen Gruppe ohne Id eine GUID. true = hinzugefuegt (kein
// inhaltsgleicher Favorit vorhanden).
bool AddToFilterFavorites(FilterLibrary& library, const std::wstring& setId, FilterGroup group);

}  // namespace avtail
