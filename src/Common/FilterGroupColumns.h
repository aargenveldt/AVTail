#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "LineFilterEngine.h"
#include "Matcher.h"

namespace avtail {

// Gruppenspalten der Filteransicht ([16] "Regex-Gruppen"). Die Spalten
// werden beim Start eines Filterlaufs aus den kompilierten Ausdruecken
// bestimmt und gelten fuer diesen Lauf; die Gruppeninhalte werden nicht
// gespeichert, sondern fuer die sichtbaren Zeilen per erneutem Matching des
// zustaendigen Ausdrucks (filterIndex) ermittelt.

// Welche Ausdruecke Gruppenspalten liefern.
enum class FilterGroupScope {
    AllExpressions,  // Standard.
    MainExpression,  // nur der erste Ausdruck der Filtergruppe.
};

// Standard-Hoechstzahl der Gruppenspalten.
constexpr std::size_t kDefaultMaxFilterGroupColumns = 6;

// Eine Gruppe eines Ausdrucks, die zu einer Spalte beitraegt.
struct FilterGroupSource {
    int expression = 0;  // 0-basiert (filterIndex).
    int group = 0;       // PCRE2-Gruppennummer, 1-basiert.
};

struct FilterGroupColumn {
    // Schluessel = Spaltenkopf: der Gruppenname bzw. "Nr.Gruppe" (beide
    // 1-basiert, z.B. "2.1"). Ein PCRE2-Name beginnt nie mit einer Ziffer -
    // keine Verwechslung moeglich. Auch Schluessel fuer die Spaltenbreite.
    std::wstring key;
    bool named = false;
    // In Reihenfolge der Ausdruecke, je Ausdruck nach Gruppennummer. Bei
    // (?J) kann ein Ausdruck mehrere Quellen derselben Spalte haben - es
    // zaehlt die erste beteiligte.
    std::vector<FilterGroupSource> sources;
};

struct FilterGroupLayout {
    std::vector<FilterGroupColumn> columns;
    // Spalten, die wegen der Hoechstzahl entfallen sind (fuer den Hinweis im
    // Tooltip des Spaltenkopfs).
    std::size_t omittedColumns = 0;
};

// Bestimmt die Spalten: Reihenfolge der Ausdruecke, innerhalb eines Ausdrucks
// nach Gruppennummer; gleichnamige Gruppen (auch verschiedener Ausdruecke)
// teilen sich eine Spalte an der Position ihres ersten Auftretens. Suchtext-
// Ausdruecke, ungueltige Regex und invertierte Ausdruecke liefern nichts
// (invertiert gibt es keinen Treffer des Ausdrucks). Ausdruecke ueber
// kMaxFilterExpressions hinaus zaehlen nicht (wie in CompiledFilterList).
FilterGroupLayout BuildFilterGroupLayout(const std::vector<CompiledMatcher>& matchers,
                                         const std::vector<bool>& invert, FilterGroupScope scope,
                                         std::size_t maxColumns);

// Haelt eigene kompilierte Ausdruecke (nicht thread-sicher, wie
// CompiledMatcher) - gedacht fuer den GUI-Thread der Filteransicht.
class FilterGroupExtractor {
public:
    FilterGroupExtractor(const std::vector<FilterExpression>& filters, FilterGroupScope scope,
                         std::size_t maxColumns);

    const FilterGroupLayout& Layout() const { return layout_; }
    std::size_t ColumnCount() const { return layout_.columns.size(); }
    // Das Muster eines Ausdrucks (fuer Tooltips), leer bei ungueltigem Index.
    const std::wstring& ExpressionPattern(int expression) const;

    // Je Spalte der Inhalt fuer eine Trefferzeile von Ausdruck `filterIndex`;
    // leer, wenn ein anderer Ausdruck zustaendig ist oder die Gruppe nicht
    // beteiligt war. Immer ColumnCount() Eintraege (auch fuer Marker-
    // Indizes < 0).
    std::vector<std::wstring> Extract(int filterIndex, const std::wstring& line) const;

private:
    struct Mapping {
        std::size_t column = 0;
        std::vector<int> groups;  // Gruppennummern dieses Ausdrucks fuer die Spalte.
    };
    std::vector<CompiledMatcher> matchers_;
    std::vector<bool> invert_;
    std::vector<std::vector<Mapping>> perExpression_;
    FilterGroupLayout layout_;
};

}  // namespace avtail
