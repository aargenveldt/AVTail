#pragma once

#include <vector>

#include "FastOpen.h"

namespace avtail::reg {

// Persistenz der Fast-Open-Gruppen ([13]) unter
// HKEY_CURRENT_USER\Software\Aargenveldt\AVTail:
//
//   FastOpen\<n>             eine Gruppe; n = 0, 1, ... (Reihenfolge ohne
//                            Bedeutung - Dialog und Menue sortieren nach Name)
//     Id (REG_SZ, GUID), Name, Description, BaseFolder (REG_SZ),
//     Enabled (REG_DWORD 0/1; fehlt = 1)
//   FastOpen\<n>\Entries\<m> ein Eintrag in Listenreihenfolge
//     Kind (REG_SZ "Glob" | "Regex"; sonst Glob), Pattern, Folder (REG_SZ),
//     Recursive (REG_DWORD 0/1)
//
// Fehler (keine Rechte) werden still uebergangen.

// Gruppen ohne oder mit doppelter Id erhalten eine neue.
std::vector<FastOpenGroup> LoadFastOpenGroups();
// Schreibt alle Gruppen neu (geloeschte verschwinden).
void SaveFastOpenGroups(const std::vector<FastOpenGroup>& groups);

}  // namespace avtail::reg
