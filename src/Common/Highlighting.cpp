#include "Highlighting.h"

#include <algorithm>

namespace avtail {

namespace {

// Komplement der (als sortiert/nicht ueberlappend vorausgesetzten) `matches`
// innerhalb von [0, lineLength) - siehe [10], Abschnitt "Fund invertieren".
// Wird nur aufgerufen, wenn `matches` bereits nicht-leer ist (siehe
// CompiledHighlightRules::FindMatches()) - bei null Rohtreffern liefert der
// Aufrufer direkt eine leere Liste zurueck, nicht das Komplement der
// leeren Menge (das waere faelschlich die gesamte Zeile, siehe [10]).
std::vector<MatchSpan> InvertMatches(const std::vector<MatchSpan>& matches, std::size_t lineLength) {
    std::vector<MatchSpan> complement;
    std::size_t cursor = 0;
    for (const MatchSpan& m : matches) {
        if (m.start > cursor) {
            complement.push_back(MatchSpan{cursor, m.start - cursor});
        }
        cursor = std::max(cursor, m.start + m.length);
    }
    if (cursor < lineLength) {
        complement.push_back(MatchSpan{cursor, lineLength - cursor});
    }
    return complement;
}

bool StylesEqual(const HighlightStyle& a, const HighlightStyle& b) {
    return a.foreground == b.foreground && a.background == b.background && a.fontFamily == b.fontFamily &&
           a.fontSize == b.fontSize && a.decoration == b.decoration;
}

}  // namespace

void ApplyOverlay(HighlightStyle& base, const HighlightStyle& overlay) {
    if (overlay.foreground) base.foreground = overlay.foreground;
    if (overlay.background) base.background = overlay.background;
    if (overlay.fontFamily) base.fontFamily = overlay.fontFamily;
    if (overlay.fontSize) base.fontSize = overlay.fontSize;
    if (overlay.decoration) base.decoration = overlay.decoration;
}

CompiledHighlightRules::CompiledHighlightRules(std::vector<HighlightRule> rulesInPriorityOrder,
                                                WordBoundaryConfig wordBoundaries)
    : boundaries_(std::move(wordBoundaries)) {
    rules_.reserve(rulesInPriorityOrder.size());
    for (HighlightRule& rule : rulesInPriorityOrder) {
        CompiledMatcher matcher(rule.ToSearchPattern(), L"Highlighting-Regel");
        rules_.push_back(CompiledRule{std::move(rule), std::move(matcher)});
    }
}

CompiledHighlightRules::~CompiledHighlightRules() = default;

std::vector<MatchSpan> CompiledHighlightRules::FindMatches(const std::wstring& line, const CompiledRule& compiled,
                                                            bool stopAtFirst) const {
    const HighlightRule& rule = compiled.rule;
    // Invertierung braucht die vollstaendige Rohtreffermenge, um das
    // Komplement korrekt zu bilden - die "nur Existenz pruefen"-Abkuerzung
    // gilt nur ohne Invertierung (siehe Header-Kommentar auf FindMatches()).
    const bool stopAtFirstRaw = stopAtFirst && !rule.invert;
    std::vector<MatchSpan> rawMatches = compiled.matcher.FindMatches(line, stopAtFirstRaw, boundaries_);

    if (!rule.invert) {
        return rawMatches;
    }
    if (rawMatches.empty()) {
        return {};  // [10]: kein Vorkommen -> kein Treffer, nicht "ganze Zeile".
    }
    return InvertMatches(rawMatches, line.size());
}

std::vector<StyledSegment> CompiledHighlightRules::ComputeStyledSegments(const std::wstring& line) const {
    // Phase 1: erste (hoechstpriorisierte) G-Regel mit Treffer ermitteln -
    // [10], Abschnitt "Anzeigemodi": "nur bis zum ersten Treffer
    // beruecksichtigt werden". Sobald gefunden, zaehlen keine weiteren
    // G-Regeln mehr fuer den Zeilen-Look.
    std::optional<std::size_t> winningG;
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        if (rules_[i].rule.scope != RuleScope::WholeLine) {
            continue;
        }
        if (!FindMatches(line, rules_[i], /*stopAtFirst=*/true).empty()) {
            winningG = i;
            break;
        }
    }

    // Phase 2: in-scope F-Treffer sammeln. Vor der gewinnenden G-Regel (bzw.
    // alle, falls keine gewann): immer. Ab/nach ihr: nur bei highlightAlways.
    struct Layer {
        std::size_t priorityIndex;
        MatchSpan span;
        const HighlightStyle* style;
    };
    std::vector<Layer> layers;
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        const HighlightRule& rule = rules_[i].rule;
        if (rule.scope != RuleScope::Matches) {
            continue;
        }
        if (winningG && i >= *winningG && !rule.highlightAlways) {
            continue;
        }
        for (const MatchSpan& m : FindMatches(line, rules_[i], /*stopAtFirst=*/false)) {
            layers.push_back(Layer{i, m, &rule.style});
        }
    }

    if (!winningG && layers.empty()) {
        return {};  // Kein Regel-Treffer ueberhaupt -> globale Standardeinstellungen (siehe [10]).
    }

    // Phase 3: Sweep ueber alle Grenzpunkte (Zeilenanfang/-ende plus jede
    // F-Trefferspanne) - jedes so entstehende, atomare Teilintervall liegt
    // fuer jede Spanne entweder komplett innerhalb oder komplett ausserhalb
    // (nie halb ueberlappend), da die Grenzpunkte genau aus den
    // Spannengrenzen gebildet werden.
    std::vector<std::size_t> boundaries{0, line.size()};
    for (const Layer& l : layers) {
        boundaries.push_back(l.span.start);
        boundaries.push_back(l.span.start + l.span.length);
    }
    std::sort(boundaries.begin(), boundaries.end());
    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());

    std::vector<StyledSegment> result;
    for (std::size_t bi = 0; bi + 1 < boundaries.size(); ++bi) {
        const std::size_t p = boundaries[bi];
        const std::size_t q = boundaries[bi + 1];

        HighlightStyle style;
        bool anyContribution = false;
        if (winningG) {
            style = rules_[*winningG].rule.style;
            anyContribution = true;
        }

        std::vector<const Layer*> covering;
        for (const Layer& l : layers) {
            if (l.span.start <= p && q <= l.span.start + l.span.length) {
                covering.push_back(&l);
            }
        }
        // Aufsteigende Prioritaet zuerst (= absteigender Listenindex), damit
        // die hoechste Prioritaet (kleinster Index) zuletzt - und damit
        // gewinnend - angewendet wird (siehe [10], Stil-Layering).
        std::sort(covering.begin(), covering.end(),
                  [](const Layer* a, const Layer* b) { return a->priorityIndex > b->priorityIndex; });
        for (const Layer* l : covering) {
            ApplyOverlay(style, *l->style);
            anyContribution = true;
        }

        if (!anyContribution) {
            continue;  // reine Standard-Region - kein Segment noetig.
        }
        if (!result.empty() && result.back().start + result.back().length == p &&
            StylesEqual(result.back().style, style)) {
            result.back().length += (q - p);
        } else {
            result.push_back(StyledSegment{p, q - p, style});
        }
    }
    return result;
}

}  // namespace avtail
