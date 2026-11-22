#pragma once

#include "TabStrip.h"

namespace avtail {

// Vom Benutzer gewaehlte Einstellungen, die einen Neustart ueberdauern -
// bis zur eigentlichen Konfigurationsschicht (docs/ToDo.md) in der Registry:
// HKEY_CURRENT_USER\Software\Aargenveldt\AVTail\Settings (neben der
// Recent-Liste, siehe RecentFilesRegistry.h). Fehlende oder unbekannte Werte
// ergeben die Standardvorgabe; Fehler beim Speichern werden still
// uebergangen.

// [12] GUI Phase 5: Lage der Tab-Leiste - Wert "TabPosition" (REG_SZ
// "Top"/"Bottom"/"Left"/"Right"), Standard "Top".
TabStrip::Position LoadTabPosition();
void SaveTabPosition(TabStrip::Position position);

// [13] Wildcards beim Oeffnen - unter ...\AVTail\Open (REG_DWORD):
// - "AskForDuplicates": bereits geoeffnete Treffer eines Musters per
//   gemeinsamer Rueckfrage ein weiteres Mal oeffnen; Standard 0 = still
//   uebergehen.
// - "ConfirmThreshold": ab mehr als so vielen Dateien nachfragen; Standard
//   50, 0 = nie nachfragen.
struct OpenSettings {
    bool askForDuplicates = false;
    unsigned confirmThreshold = 50;
};
OpenSettings LoadOpenSettings();

}  // namespace avtail
