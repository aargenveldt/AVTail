#pragma once

#include <string>
#include <vector>

#include "FilterLibrary.h"

namespace avtail {

// Persistenz der Filterdaten ([12] GUI, Phase 9; docs/Decisions.md #33),
// nach dem Muster der Recent-Liste (RecentFilesRegistry.h) unter
// HKEY_CURRENT_USER\Software\Aargenveldt\AVTail:
//
//   FilterHistory\0, 1, ...                Verlauf, zuletzt verwendet zuerst
//   FilterFavorites\[default]\0, 1, ...    Favoriten des Konfigurationssatzes
//
// Jede Gruppe ist ein Unterschluessel mit den REG_SZ-Werten Id, Name und
// Description und je Eintrag einem Unterschluessel "0", "1", ... mit
//   Text (REG_SZ), Mode (REG_SZ "Regex" | "Text"), IgnoreCase, WholeWord,
//   Invert (REG_DWORD 0/1), Description (REG_SZ).
//
// Der Verlauf ist immer global ([12] Rueckfrage 4); solange es nur den
// Konfigurationssatz "[default]" gibt, werden genau dessen Favoriten
// gespeichert. Mit der Konfigurationsschicht wandert das dorthin
// (docs/ToDo.md).
//
// Fehler (Schluessel fehlt, keine Rechte) werden still uebergangen.
void LoadFilterLibrary(FilterLibrary& library);

// Aendern mit Abgleich: vorher frisch aus der Registry lesen (eine parallel
// laufende AVTail-Instanz kann inzwischen gespeichert haben), aendern,
// zurueckschreiben.
void UseInFilterHistory(FilterLibrary& library, const FilterGroup& group);
// Vergibt einer neuen Gruppe ohne Id eine GUID. true = hinzugefuegt (kein
// inhaltsgleicher Favorit vorhanden).
bool AddToFilterFavorites(FilterLibrary& library, FilterGroup group);

// Einzeln, fuer Tests und spaetere Aufrufer.
std::vector<FilterGroup> LoadFilterHistory();
void SaveFilterHistory(const std::vector<FilterGroup>& groups);
std::vector<FilterGroup> LoadFilterFavorites();
void SaveFilterFavorites(const std::vector<FilterGroup>& groups);
std::wstring NewFilterGroupId();

}  // namespace avtail
