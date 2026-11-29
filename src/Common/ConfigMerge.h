#pragma once

#include <string>
#include <vector>

#include "ConfigSet.h"
#include "FastOpen.h"
#include "SettingsModel.h"

namespace avtail::merge {

// Zusammenfuehren je Wert beim Speichern der Konfigurationsdatei ([15]
// Phase 3; docs/Decisions.md #46): Dreiwege-Abgleich zwischen
//   base   - dem Stand, den diese Instanz zuletzt geladen bzw. gespeichert hat,
//   mine   - dem Stand dieser Instanz, der gespeichert werden soll,
//   theirs - dem aktuellen Stand der Datei (andere Instanz, Hand).
// Nur was diese Instanz gegenueber `base` geaendert hat, ueberschreibt
// `theirs`. Haben beide Seiten dasselbe geaendert, gewinnt `mine`; der
// Konflikt steht in `conflicts` (fuers Log).

// Konfigurationsoptionen je Schluessel; ein fehlender Schluessel zaehlt als
// eigener Wert (zurueck auf den Standard).
SettingsValues MergeOptions(const SettingsValues& base, const SettingsValues& mine, const SettingsValues& theirs,
                            std::vector<std::wstring>& conflicts);

// Listen je Eintrag (ueber die Id): hinzugefuegt, entfernt, geaendert.
// Reihenfolge: die von `mine`; nur in `theirs` hinzugefuegte Eintraege
// folgen ihrem Vorgaenger aus `theirs` (bzw. stehen vorn, falls es keinen
// gibt). [default] bleibt bei den Konfigurationssaetzen vorn.
std::vector<ConfigSet> MergeConfigSets(const std::vector<ConfigSet>& base, const std::vector<ConfigSet>& mine,
                                       const std::vector<ConfigSet>& theirs, std::vector<std::wstring>& conflicts);
std::vector<FastOpenGroup> MergeFastOpenGroups(const std::vector<FastOpenGroup>& base,
                                               const std::vector<FastOpenGroup>& mine,
                                               const std::vector<FastOpenGroup>& theirs,
                                               std::vector<std::wstring>& conflicts);

}  // namespace avtail::merge
