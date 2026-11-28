#pragma once

#include <string>
#include <vector>

#include "ConfigSet.h"

namespace avtail::reg {

// Persistenz der Konfigurationssaetze ([12] GUI, Phase 13; [A1];
// docs/Decisions.md #42) unter HKEY_CURRENT_USER\Software\Aargenveldt\AVTail:
//
//   ConfigSets                      Order (REG_MULTI_SZ): die Ids der Saetze
//                                   ausser [default] in Listenreihenfolge
//   ConfigSets\<Id>                 ein Satz - <Id> ist "[default]" oder
//                                   eine GUID
//     Description (REG_SZ; auch bei [default]),
//     Name (REG_SZ), Visible, PatternEnabled (REG_DWORD 0/1),
//     PatternMode (REG_SZ "Glob" | "Regex"), Pattern (REG_SZ),
//     Anzeige - jeweils fehlt = nicht gesetzt:
//       FontFace (REG_SZ), FontSize (REG_DWORD, Punkt),
//       Decoration (REG_DWORD, Bitmaske avtail::Decoration),
//       Foreground, Background (REG_DWORD COLORREF),
//       Encoding (REG_SZ wie EncodingChoiceLabel(), eine Codepage als Zahl)
//   ConfigSets\<Id>\HighlightRules  Regeln (HighlightRulesRegistry.h)
//   ConfigSets\<Id>\FilterFavorites Favoriten (FilterLibraryRegistry.h)
//
// Fehler (keine Rechte) werden still uebergangen.

std::wstring ConfigSetKey(const std::wstring& id);
std::wstring ConfigSetRulesKey(const std::wstring& id);
std::wstring ConfigSetFavoritesKey(const std::wstring& id);

// Uebernimmt die Schluessel von vor Phase 13 (HighlightRules\[default],
// FilterFavorites\[default]) nach ConfigSets\[default] und loescht sie
// danach (Rueckfrage zu Phase 13). Nichts zu tun, wenn sie fehlen oder
// ConfigSets\[default] schon die jeweiligen Daten hat.
void MigrateConfigSetRegistry();

// Alle Saetze in Listenreihenfolge, [default] immer zuerst (auch wenn er in
// der Registry fehlt). Migriert vorher (MigrateConfigSetRegistry()).
std::vector<ConfigSet> LoadConfigSets();
// Schreibt alle Saetze samt Reihenfolge neu; Saetze, die nicht mehr in
// `sets` stehen, werden geloescht.
void SaveConfigSets(const std::vector<ConfigSet>& sets);

}  // namespace avtail::reg
