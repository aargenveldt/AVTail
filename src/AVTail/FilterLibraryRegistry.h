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
//   ConfigSets\<Id>\FilterFavorites\0, ... Favoriten eines Konfigurationssatzes
//                                          (ConfigSetFavoritesKey(),
//                                          ConfigSetRegistry.h)
//   HighlightHistory\0, 1, ...             Verlauf der Suchtexte/-ausdruecke
//                                          des Highlighting-Dialogs (Phase 10;
//                                          global, ohne Favoriten)
//
// Jede Gruppe ist ein Unterschluessel mit den REG_SZ-Werten Id, Name und
// Description und je Eintrag einem Unterschluessel "0", "1", ... mit
//   Text (REG_SZ), Mode (REG_SZ "Regex" | "Text"), IgnoreCase, WholeWord,
//   Invert (REG_DWORD 0/1), Description (REG_SZ).
//
// Der Verlauf ist immer global ([12] Rueckfrage 4), die Favoriten gehoeren
// zum Konfigurationssatz (Phase 13). `favoritesKey`: Schluessel der
// Favoriten unterhalb von HKEY_CURRENT_USER.
//
// Fehler (Schluessel fehlt, keine Rechte) werden still uebergangen.
void LoadFilterLibrary(FilterLibrary& library, const std::wstring& favoritesKey);

// Aendern mit Abgleich: vorher frisch aus der Registry lesen (eine parallel
// laufende AVTail-Instanz kann inzwischen gespeichert haben), aendern,
// zurueckschreiben.
void UseInFilterHistory(FilterLibrary& library, const FilterGroup& group);
// Vergibt einer neuen Gruppe ohne Id eine GUID. true = hinzugefuegt (kein
// inhaltsgleicher Favorit vorhanden).
bool AddToFilterFavorites(FilterLibrary& library, const std::wstring& favoritesKey, FilterGroup group);

// Einzeln, fuer Tests und spaetere Aufrufer.
std::vector<FilterGroup> LoadFilterHistory();
void SaveFilterHistory(const std::vector<FilterGroup>& groups);
std::vector<FilterGroup> LoadFilterFavorites(const std::wstring& favoritesKey);
void SaveFilterFavorites(const std::wstring& favoritesKey, const std::vector<FilterGroup>& groups);
std::wstring NewFilterGroupId();

// Verlauf des Highlighting-Dialogs ([12] Phase 10) - gleiches Format, gleicher
// Abgleich wie UseInFilterHistory(); `library.favorites` bleibt leer.
// [14]: Laenge der Verlaeufe laut Konfiguration.
std::size_t FilterHistoryCapacity();
std::size_t HighlightHistoryCapacity();
std::vector<FilterGroup> LoadHighlightHistory();
void SaveHighlightHistory(const std::vector<FilterGroup>& groups);
void UseInHighlightHistory(FilterLibrary& library, const FilterGroup& group);

}  // namespace avtail
