#pragma once

#include <string>
#include <vector>

#include "ConfigSet.h"

namespace avtail {

// Referenzen auf Highlighting-Regeln und Such-Favoriten anderer
// Konfigurationssaetze ([12] GUI (in Phasen).md, Phase 14; [A1];
// docs/Decisions.md #43) - das Modell ohne Fensterbezug, fuer
// AVTailSmokeTests.
//
// Ein Eintrag (HighlightRuleEntry, FilterGroup) ist entweder lokal
// (`refSet` leer) oder eine Referenz auf den lokalen Eintrag `id` des Satzes
// `refSet`. Die Ids sind programmweit eindeutig (DeduplicateEntryIds), eine
// Referenz traegt die Id ihres Originals. Referenzen auf Referenzen gibt es
// nicht. Der Inhalt einer Referenz ist eine Kopie des Originals; nach jeder
// Aenderung bringt RefreshReferences() die Kopien auf den neuen Stand.
//
// Die Funktionen gibt es fuer beide Arten von Eintraegen (Entry =
// HighlightRuleEntry bzw. FilterGroup).

template <typename Entry>
struct SetEntries;
template <>
struct SetEntries<HighlightRuleEntry> {
    static std::vector<HighlightRuleEntry>& Of(ConfigSet& set) { return set.rules; }
    static const std::vector<HighlightRuleEntry>& Of(const ConfigSet& set) { return set.rules; }
};
template <>
struct SetEntries<FilterGroup> {
    static std::vector<FilterGroup>& Of(ConfigSet& set) { return set.favorites; }
    static const std::vector<FilterGroup>& Of(const ConfigSet& set) { return set.favorites; }
};

// Das Original: der lokale Eintrag `id` im Satz `setId`; nullptr = keiner.
template <typename Entry>
const Entry* FindOriginal(const std::vector<ConfigSet>& sets, const std::wstring& setId, const std::wstring& id);

// Referenz auf `entry` aus dem Satz `sourceSetId` - ist `entry` selbst eine
// Referenz, die auf dessen Original.
template <typename Entry>
Entry MakeReference(const Entry& entry, const std::wstring& sourceSetId);

// Lokale Kopie ohne Bezug zum Original (Break Reference).
template <typename Entry>
Entry MakeLocalCopy(Entry entry, std::wstring newId);

// Wer referenziert die Eintraege `ids` des Satzes `setId`? Anzahl der
// Referenzen und die Namen der Saetze (ohne Gross-/Kleinschreibung
// alphabetisch, jeder einmal).
struct ReferenceUsage {
    int count = 0;
    std::vector<std::wstring> setNames;

    bool Empty() const { return count == 0; }
};
template <typename Entry>
ReferenceUsage FindReferences(const std::vector<ConfigSet>& sets, const std::wstring& setId,
                              const std::vector<std::wstring>& ids);
// Beide Arten zusammen, fuer alle Eintraege des Satzes (Satz loeschen, Reset
// von [default]).
ReferenceUsage FindReferencesToSet(const std::vector<ConfigSet>& sets, const std::wstring& setId);

// Break References: jede Referenz auf (`setId`, `id`) wird zur lokalen Kopie
// von `content` (je mit neuer Id) - an ihrer Position.
template <typename Entry>
void BreakReferences(std::vector<ConfigSet>& sets, const std::wstring& setId, const std::wstring& id,
                     const Entry& content, const NewIdFunction& newId);
// Fuer alle Eintraege beider Arten des Satzes `setId` (mit ihrem Inhalt in
// `sets`).
void BreakReferencesToSet(std::vector<ConfigSet>& sets, const std::wstring& setId, const NewIdFunction& newId);
// Entfernt alle Referenzen auf (`setId`, `ids`).
template <typename Entry>
void DeleteReferences(std::vector<ConfigSet>& sets, const std::wstring& setId, const std::vector<std::wstring>& ids);
// Update ueber eine Referenz: das Original (`reference.refSet`,
// `reference.id`) erhaelt den Inhalt von `reference`. false = kein Original.
template <typename Entry>
bool UpdateOriginal(std::vector<ConfigSet>& sets, const Entry& reference);

// Kopien einer Liste auf den Stand der Originale in `sets` bringen.
// Referenzen ohne Original (Satz oder Eintrag fehlt, Referenz auf eine
// Referenz oder auf den eigenen Satz) werden entfernt - Anzahl.
template <typename Entry>
int RefreshReferenceCopies(std::vector<Entry>& entries, const std::wstring& ownSetId,
                           const std::vector<ConfigSet>& sets);
// Alle Listen aller Saetze; Anzahl der entfernten Referenzen.
int RefreshReferences(std::vector<ConfigSet>& sets);

// Add References: die Referenzen auf die Eintraege `ids` des Satzes `source`,
// die `target` (Liste des Satzes `targetSetId`) noch nicht enthaelt - in der
// Reihenfolge von `source`. Eine Referenz in `source` wird zur Referenz auf
// ihr Original; Referenzen auf den eigenen Satz entfallen.
template <typename Entry>
std::vector<Entry> NewReferences(const std::vector<Entry>& target, const std::wstring& targetSetId,
                                 const ConfigSet& source, const std::vector<std::wstring>& ids);

// Highlighting-/Favoriten-Dialog: veraenderte, hinzugefuegte und geloeschte
// Eintraege in allen Saetzen ausser `exceptId` zwischen `before` und `after`
// (Referenzen zaehlen ohne ihren Inhalt; neue Saetze mit allen Eintraegen).
template <typename Entry>
int CountOtherChanges(const std::vector<ConfigSet>& before, const std::vector<ConfigSet>& after,
                      const std::wstring& exceptId);

// Reihenfolge der Auswahl im Dialog "Add References": [default] zuerst, dann
// alle anderen (auch ausgeblendete) alphabetisch - ohne `exceptId`. Indizes
// in `sets`.
std::vector<int> ReferenceSourceOrder(const std::vector<ConfigSet>& sets, const std::wstring& exceptId);

}  // namespace avtail
