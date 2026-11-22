#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "CheckListView.h"
#include "ConfigSet.h"

namespace avtail {

// Was ein Editor (Highlighting-Regeln, Favoriten) fuer Referenzen braucht
// ([12] GUI (in Phasen).md, Phase 14; docs/Decisions.md #43) - geliefert
// vom Dialog, der die Arbeitskopie aller Konfigurationssaetze haelt.
struct ReferenceContext {
    // Id des bearbeiteten Satzes.
    std::function<std::wstring()> ownSetId;
    // Alle Saetze im Stand des Dialogs; der eigene Satz darf veraltet sein
    // (seine Liste steht im Editor).
    std::function<std::vector<ConfigSet>()> sets;
    // Aenderung anderer Saetze (Break References, Original ueberschreiben,
    // Referenzen loeschen): `change` wird auf die Arbeitskopie angewandt;
    // Aenderungen am eigenen Satz verwirft der Dialog.
    std::function<void(const std::function<void(std::vector<ConfigSet>&)>& change)> changeOthers;

    explicit operator bool() const { return ownSetId && sets && changeOthers; }
};

// Die Referenz-Ablaeufe eines Editors - fuer beide Arten von Eintraegen
// (Entry/List = HighlightRuleEntry/HighlightRuleList bzw.
// FilterGroup/FavoriteList): Symbole der Liste, Klappfeld, Rueckfragen bei
// Update, Delete und Clear.
template <typename Entry, typename List>
class ReferenceEditing {
public:
    // `titleId`: Titel der Rueckfragen.
    explicit ReferenceEditing(UINT titleId) : titleId_(titleId) {}

    void SetContext(ReferenceContext context) { context_ = std::move(context); }
    bool Active() const { return static_cast<bool>(context_); }
    std::wstring OwnSetId() const;

    // Alle Saetze, der eigene mit `list`, die Kopien der Referenzen frisch.
    std::vector<ConfigSet> Workspace(const List& list) const;
    // Symbole der Spalte "Ref" je Eintrag.
    std::vector<CheckListView::ReferenceMark> Marks(const List& list) const;
    // Art des Eintrags `index` (Eingabefeld: Toenung und Symbol).
    CheckListView::ReferenceKind KindOf(const List& list, int index) const;
    // Inhalt der eigenen Referenzen nach einer Aenderung anderer Saetze.
    void RefreshOwn(List& list) const;

    // Update des aktuellen Eintrags mit `edited`, bei Referenzbezug mit
    // Rueckfrage. false = abgebrochen.
    bool Update(HWND owner, List& list, Entry edited);
    // Delete bzw. Clear, wenn andere Saetze betroffene Eintraege
    // referenzieren: Rueckfrage, dann ausgefuehrt (true) oder abgebrochen
    // (false). nullopt = nichts referenziert - der gewohnte Ablauf.
    std::optional<bool> Delete(HWND owner, List& list);
    std::optional<bool> Clear(HWND owner, List& list);
    // Klappfeld des Eintrags `row`; true = geaendert (Break).
    bool Popup(HINSTANCE instance, HWND owner, HFONT uiFont, CheckListView& view, List& list, int row,
               const RECT& cell);

private:
    std::optional<bool> DeleteIds(HWND owner, List& list, const std::vector<std::wstring>& ids);

    UINT titleId_;
    ReferenceContext context_;
};

// Namen untereinander ("- Name" je Zeile).
std::wstring JoinSetNames(const std::vector<std::wstring>& names);
// Name des Satzes `id` in `sets` (leer, wenn es ihn nicht gibt).
std::wstring ConfigSetName(const std::vector<ConfigSet>& sets, const std::wstring& id);

}  // namespace avtail
