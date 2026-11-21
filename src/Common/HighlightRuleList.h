#pragma once

#include <windows.h>

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Highlighting.h"

namespace avtail {

// Bearbeitungsmodell des Highlighting-Dialogs ([12] GUI (in Phasen).md,
// Phase 10; [A1]; docs/Decisions.md #34) - ohne Fensterbezug, damit es in
// AVTailSmokeTests geprueft werden kann.

// Die benannten Farben der Farbauswahl ([12]: Black ... Gray7) - "Default"
// und "Custom" sind keine Farben, sondern Zustaende (siehe
// HighlightRuleEntry).
struct NamedColor {
    const wchar_t* name;
    COLORREF color;
};
const std::vector<NamedColor>& NamedHighlightColors();
// Index in NamedHighlightColors(), -1 wenn keine benannte Farbe.
int FindNamedColor(COLORREF color);

// Schriftgroesse als Text der Groessenauswahl: "+10%" ... "+30%",
// "-10%" ... "-30%" (relative Stufen, [10]) oder die Punktzahl ("12",
// "10.5").
std::wstring FontSizeText(const FontSizeSpec& size);
// Umkehrung; leer bei ungueltigem Text. Absolute Groessen 4 bis 99 Punkt
// (wie die Symbolleiste), relative nur in 10%-Stufen bis 30%.
std::optional<FontSizeSpec> ParseFontSizeText(const std::wstring& text);
// Die Eintraege der Groessenauswahl: die relativen Stufen, dann die
// ueblichen Punktgroessen.
std::vector<std::wstring> FontSizeChoices();

// Eine Regel im Konfigurationssatz: [A1] verlangt je Regel eine GUID (fuer
// spaetere Verweise aus anderen Konfigurationssaetzen). Dazu die zuletzt
// explizit gewaehlten Farben ("Custom" der Farbauswahl - bleibt erhalten,
// auch wenn die Regel gerade eine benannte Farbe oder "Default" nutzt).
struct HighlightRuleEntry {
    std::wstring id;
    HighlightRule rule;
    std::optional<COLORREF> customForeground;
    std::optional<COLORREF> customBackground;

    // Gleiche Regel und gleiche Custom-Farben - die Id zaehlt nicht.
    bool SameContent(const HighlightRuleEntry& other) const;
};

bool SameHighlightRule(const HighlightRule& a, const HighlightRule& b);

// Die Liste im Dialog mit dem aktuellen Eintrag und den Operationen der
// Buttonleiste ([12] Phase 10). Merkt sich den Stand beim Oeffnen, um die
// Aenderungen fuer die Rueckfrage bei Cancel zu zaehlen.
class HighlightRuleList {
public:
    // Neuer Ausgangsstand (Dialog geoeffnet); kein aktueller Eintrag.
    void Reset(std::vector<HighlightRuleEntry> entries);

    const std::vector<HighlightRuleEntry>& Entries() const { return entries_; }
    bool Empty() const { return entries_.empty(); }
    int Current() const { return current_; }
    // -1 = keiner; sonst auf die Liste begrenzt.
    void SetCurrent(int index);
    const HighlightRuleEntry* CurrentEntry() const;

    // Add: hinter dem aktuellen Eintrag, ohne einen solchen am Ende; der
    // neue Eintrag wird aktuell. `entry.id` muss gesetzt sein.
    bool CanAdd(const HighlightRuleEntry& entry) const { return !entry.rule.pattern.empty(); }
    void Add(HighlightRuleEntry entry);
    // Apply: Regel und Custom-Farben des aktuellen Eintrags ersetzen (die Id
    // bleibt).
    bool CanApply(const HighlightRuleEntry& entry) const { return current_ >= 0 && CanAdd(entry); }
    void Apply(const HighlightRuleEntry& entry);
    // Markierungen (Checkboxen der Liste, [12] Phase 10A) - unabhaengig vom
    // aktuellen Eintrag. Sind Eintraege markiert, wirken Delete, Move up und
    // Move down auf sie, sonst auf den aktuellen Eintrag. Markierungen
    // zaehlen nicht als Aenderung.
    bool IsMarked(int index) const;
    void SetMarked(int index, bool marked);
    int MarkedCount() const { return static_cast<int>(marked_.size()); }
    bool AllMarked() const { return !entries_.empty() && MarkedCount() == static_cast<int>(entries_.size()); }
    // Kopf-Checkbox: sind Markierungen vorhanden, alle entfernen, sonst alle
    // markieren.
    void ToggleAllMarks();

    // Delete: mit Markierungen alle markierten Eintraege - danach ist der
    // erste verbleibende hinter dem ersten markierten aktuell, ohne einen
    // solchen der davor. Ohne Markierungen der aktuelle Eintrag - danach ist
    // der folgende aktuell, ohne einen solchen der davor.
    bool CanDelete() const { return !marked_.empty() || current_ >= 0; }
    // Anzahl der Eintraege, die Delete entfernt.
    int DeleteCount() const;
    void Delete();
    bool CanClear() const { return !entries_.empty(); }
    void Clear();
    // Move up/down: mit Markierungen ruecken alle markierten Eintraege um
    // einen Platz, soweit vor (bzw. hinter) ihnen noch ein nicht markierter
    // steht - sie bleiben markiert, ihre Reihenfolge untereinander bleibt.
    // Der aktuelle Eintrag bleibt derselbe (wandert ggf. mit).
    bool CanMoveUp() const;
    bool CanMoveDown() const;
    void MoveUp();
    void MoveDown();
    // Neuer Ausgangsstand fuer CountChanges() (Apply des Dialogs) - aktueller
    // Eintrag und Markierungen bleiben.
    void Rebase();

    // Veraenderte, hinzugefuegte und geloeschte Regeln seit Reset() -
    // inhaltlich geaendert, neu, entfernt, oder per Move verschoben (die
    // Position bestimmt die Prioritaet; Rueckfrage 6). Verschobene Regeln
    // zaehlen nicht mehr, sobald die urspruengliche Reihenfolge wieder
    // hergestellt ist.
    int CountChanges() const;

    std::vector<HighlightRule> Rules() const;

private:
    std::vector<HighlightRuleEntry> baseline_;
    std::vector<HighlightRuleEntry> entries_;
    std::set<std::wstring> moved_;
    std::set<std::wstring> marked_;  // Ids der markierten Eintraege.
    int current_ = -1;

    int IndexOf(const std::wstring& id) const;
};

}  // namespace avtail
