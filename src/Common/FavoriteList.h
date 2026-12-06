#pragma once

#include <string>
#include <vector>

#include "EditableList.h"
#include "FilterInputModel.h"

namespace avtail {

// Bearbeitungsmodell des Favoriten-Dialogs ([12] GUI (in Phasen).md, Phase
// 11; docs/Decisions.md #41) - ohne Fensterbezug, fuer AVTailSmokeTests.

// Gleicher Favorit fuer die Zaehlung der Aenderungen: gleiche Eintraege
// (samt ihrer Beschreibungen), gleicher Name, gleiche Beschreibung.
bool SameFavorite(const FilterGroup& a, const FilterGroup& b);

// Ein Favorit braucht mindestens einen Suchtext/-ausdruck.
struct FavoriteTraits {
    static bool Valid(const FilterGroup& group) { return !group.entries.empty() && !group.entries.front().text.empty(); }
    static bool Same(const FilterGroup& a, const FilterGroup& b) { return SameFavorite(a, b); }
};
using FavoriteList = EditableList<FilterGroup, FavoriteTraits>;

// Doppelter Favorit (Rueckfrage zu Phase 11): Index des ersten Eintrags mit
// gleichem Inhalt (FilterGroup::SameContent - Ausdruecke und Optionen, nicht
// Name/Beschreibung) ausser dem mit `exceptId`; -1 = keiner.
int FindSameFavorite(const std::vector<FilterGroup>& favorites, const FilterGroup& group,
                     const std::wstring& exceptId);

// Tooltip eines Eintrags der Ausklappliste der Filteransicht ([12] Phase 11
// "Tooltips fuer Auswahlliste im Filterbereich"): bei einem Favoriten mit
// Name und/oder Beschreibung zuerst "Name: Beschreibung", "Name" bzw.
// "Beschreibung", darunter der komplette Suchtext/-ausdruck - bei einer
// Gruppe mit mehreren Eintraegen jeder in einer eigenen Zeile.
std::wstring FilterListTipText(const FilterGroup& group, bool favorite);
// [20] Eine Zeile je Element mit Rolle und Optionen, z.B.
// "Trigger (regex, ignore case): ..." bzw. "2 (text, invert): ...".
std::wstring FilterGroupElementsText(const FilterGroup& group);

}  // namespace avtail
