#pragma once

#include <windows.h>

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "EditableList.h"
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

// Die Liste im Highlighting-Dialog ([12] Phase 10/10A): EditableList mit
// HighlightRuleEntry - hinzufuegen nur mit Suchtext/-ausdruck, gezaehlt wird
// jede inhaltliche Aenderung (Regel und Custom-Farben).
struct HighlightRuleTraits {
    static bool Valid(const HighlightRuleEntry& entry) { return !entry.rule.pattern.empty(); }
    static bool Same(const HighlightRuleEntry& a, const HighlightRuleEntry& b) { return a.SameContent(b); }
};

class HighlightRuleList : public EditableList<HighlightRuleEntry, HighlightRuleTraits> {
public:
    std::vector<HighlightRule> Rules() const;
};

}  // namespace avtail
