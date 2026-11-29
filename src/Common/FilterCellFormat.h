#pragma once

#include <string>

#include "FilterResultStore.h"

namespace avtail {

// Zellinhalte der Spalten Zeile und Zeit der Filteransicht ([16]) - ohne
// Fensterbezug, damit Anzeige (FilterResultColumns.cpp) und Export ([18],
// FilterExport.h) dieselben Texte liefern.

// "123", "+5" (relativ zur Startposition), ">4G" (zu gross), leer = unbekannt.
std::wstring FormatFilterLineNumber(const FilterResultEntry& entry);

// Ortszeit "YYYY-MM-DD HH:MM:SS" bzw. mit `timeOnly` "HH:MM:SS", mit
// `tenths` zusaetzlich ".t". Leer ohne Zeitstempel.
std::wstring FormatFilterTime(const FilterResultEntry& entry, bool timeOnly, bool tenths);

// ISO 8601 in Ortszeit mit Abstand zu UTC, z.B. "2026-11-29T14:03:12.4+01:00"
// (".t" nur mit `tenths`). Leer ohne Zeitstempel.
std::wstring FormatFilterTimeIso(const FilterResultEntry& entry, bool tenths);

}  // namespace avtail
