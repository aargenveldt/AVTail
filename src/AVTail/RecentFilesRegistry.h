#pragma once

#include <string>
#include <vector>

namespace avtail::reg {

// Persistenz der Recent-Liste ([12] GUI, Phase 1; docs/Decisions.md #24):
// HKEY_CURRENT_USER\Software\Aargenveldt\AVTail\RecentFiles, ein REG_SZ-Wert
// je Eintrag mit den Namen "0", "1", ... in Listenreihenfolge.
//
// HKCU statt des in [12] genannten HKLM ([12]-Rueckfrage 1): unter HKLM
// darf ein normaler Benutzer ohne Adminrechte nicht schreiben, und die Liste
// ist ohnehin benutzerbezogen. Der Speicherort ist ein
// Konfigurationskandidat (docs/ToDo.md).
//
// Fehler (Schluessel fehlt, keine Rechte) werden still uebergangen - eine
// nicht gespeicherte Recent-Liste ist kein Grund, den Benutzer zu stoeren.
std::vector<std::wstring> LoadRecentFiles();
void SaveRecentFiles(const std::vector<std::wstring>& paths);

}  // namespace avtail::reg
