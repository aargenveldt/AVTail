#pragma once

#include <vector>

namespace avtail {

// Reine Geometrie der Reiterleiste ([12] GUI, Phasen 3 und 5;
// docs/Decisions.md #28) - ohne Fensterbezug, damit sie in AVTailSmokeTests
// geprueft werden kann. Alle Laengen entlang der Hauptachse der Leiste (bei
// einer Leiste oben/unten die Breiten, links/rechts die Hoehen der Reiter).
//
// Gerollt wird reiterweise: `first` ist der erste (ganz) sichtbare Reiter,
// die Reiter liegen ab Position 0 lueckenlos hintereinander; `available` ist
// die Laenge, die fuer Reiter zur Verfuegung steht (ohne Roll-Buttons).
namespace tabstrip {

// Summe aller Laengen.
int TotalExtent(const std::vector<int>& extents);

// Position des Anfangs von Reiter `index`, wenn `first` der erste sichtbare
// ist (negativ fuer Reiter davor).
int Offset(const std::vector<int>& extents, int first, int index);

// Der groesste sinnvolle erste Reiter: der kleinste, ab dem alle restlichen
// in `available` passen - weiter zu rollen liesse hinten nur leere Flaeche.
int MaxFirst(const std::vector<int>& extents, int available);

bool IsFullyVisible(const std::vector<int>& extents, int first, int index, int available);

// Kleinstes Rollen, damit `index` ganz sichtbar ist.
int EnsureVisible(const std::vector<int>& extents, int first, int index, int available);

// Erster Reiter, mit dem `index` moeglichst mittig steht ([12] Phase 3,
// mittlerer Button) - auf MaxFirst() begrenzt.
int CenterFirst(const std::vector<int>& extents, int index, int available);

// Drag & Drop (Phase 5): die Einfuegestelle 0..n fuer eine Mausposition
// `position` (relativ zum Leistenanfang): vor dem Reiter, ueber dessen erster
// Haelfte die Maus steht, sonst dahinter.
int InsertionSlot(const std::vector<int>& extents, int first, int position);

// Der neue Index eines Reiters, der von `from` an die Einfuegestelle `slot`
// verschoben wird (nach dem Herausnehmen gezaehlt) - gleich `from`, wenn
// sich nichts aendert.
int MoveTarget(int from, int slot);

}  // namespace tabstrip

}  // namespace avtail
