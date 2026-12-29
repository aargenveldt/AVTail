#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

#include "SettingsModel.h"

namespace avtail {

// Der Katalog aller Optionen des Konfigurationsdialogs ([14];
// docs/Decisions.md #45; Gruppen: docs/Konfigurationsgruppen.md).
//
// Jede Option hat einen eindeutigen Schluessel; ihr Wert liegt als Text in
// SettingsValues. Gespeichert wird unter HKCU\Software\Aargenveldt\AVTail\
// <subkey> (ohne subkey: ...\Settings), Bool/Int als REG_DWORD, alles andere
// als REG_SZ. Ein Wert gleich dem Standard wird nicht gespeichert (geloescht),
// damit ein geaenderter Standard einer spaeteren Version wirkt.
// Highlighting-Regeln, Suchfavoriten und Fast-Open-Gruppen gehoeren nicht
// dazu ([14]).

enum class SettingsGroup {
    General,
    Opening,
    Display,
    FollowTail,
    Toolbar,
    Filter,
    Highlighting,
    Encoding,
    Copy,
    Logging,
    // Stufe C ("Advanced"): technische Werte, mit Warnhinweis auf der Seite.
    AdvancedBuffers,
    AdvancedTiming,
    AdvancedAppearance,
};
inline constexpr int kSettingsGroupCount = 13;
UINT SettingsGroupTitleId(SettingsGroup group);
bool IsAdvancedGroup(SettingsGroup group);

enum class OptionKind {
    Bool,      // "0"/"1" - Checkbox.
    Int,       // Dezimalzahl in [minValue, maxValue] - Up/Down mit Eingabe.
    Choice,    // einer der Werte von `choices` - Combobox.
    Text,      // freier Text - Textbox.
    Color,     // "#RRGGBB" - Farbauswahl ohne "Default".
    OptColor,  // "" (Systemfarbe) oder "#RRGGBB" - Farbauswahl mit "Default".
    Font,      // "" (automatisch) oder Schriftname - Schriftauswahl.
    Encoding,  // ParseEncodingChoice() - Kodierungsauswahl.
    Toolbar,   // SerializeToolbarLayout(), "" = Standard - eigener Editor.
    LogFile,   // Pfad, "" = Standardpfad - Textbox mit "...".
    ByteSize,  // log::ParseByteSize() - Textbox.
};

struct OptionChoice {
    const wchar_t* value;
    UINT labelId;
};

struct OptionDef {
    const wchar_t* key;
    const wchar_t* subkey;  // nullptr = "Settings".
    OptionKind kind;
    std::vector<SettingsGroup> groups;  // Seiten, auf denen die Option steht.
    UINT titleId;
    UINT helpId;
    const wchar_t* defaultValue;
    long long minValue;
    long long maxValue;
    UINT unitId;  // 0 = ohne Einheit.
    std::vector<OptionChoice> choices;
    // Frueherer Schluessel (gleicher subkey): sein Wert gilt, solange der
    // eigene fehlt - in der Registry und in importierten Dateien.
    const wchar_t* legacyKey = nullptr;
};

const std::vector<OptionDef>& SettingsCatalog();
const OptionDef* FindOption(const std::wstring& key);
// Die Optionen einer Gruppe in Katalogreihenfolge.
std::vector<const OptionDef*> OptionsOfGroup(SettingsGroup group);

// Lesbarer Wert, z.B. "On", "Top", "10 pt", "System color" - fuer
// "Default: ..." und Logmeldungen.
std::wstring OptionDisplayValue(const OptionDef& option, const std::wstring& value);
// Grenzen als Text fuer rechts neben dem Control ("4 - 99 pt"); leer ohne.
std::wstring OptionRangeText(const OptionDef& option);
// Hilfetext: Beschreibung, Standardwert, Bereichsgrenzen ([14]).
std::wstring OptionHelpText(const OptionDef& option);
// Fehlertext fuer einen ungueltigen Wert; nullopt = gueltig.
std::optional<std::wstring> ValidateOptionValue(const OptionDef& option, const std::wstring& value);
// Vereinheitlichte Schreibweise (z.B. Leerzeichen am Rand einer Zahl), damit
// der Vergleich mit dem Standard stimmt. Nur fuer gueltige Werte.
std::wstring NormalizeOptionValue(const OptionDef& option, const std::wstring& value);

SettingsValues DefaultSettingsValues();

// Registry-Backend des ConfigStore (ConfigStore.h) - die uebrigen Module
// greifen nur ueber ActiveConfigStore() zu.
namespace reg {

// Fehlende und ungueltige Werte ergeben den Standard (ungueltige mit WRN).
SettingsValues LoadSettingsValues();
// Speichert alle Werte (gleich dem Standard: Wert loeschen). false, wenn
// mindestens ein Wert nicht geschrieben werden konnte.
bool SaveSettingsValues(const SettingsValues& values);

// Zustand des Dialogs selbst (Suchmodus, Ergebnisanzeige) - keine Option.
SettingsSearchMode LoadDialogSearchMode();
bool LoadDialogHideNonMatches();
void SaveDialogSearchState(SettingsSearchMode mode, bool hideNonMatches);

}  // namespace reg

}  // namespace avtail
