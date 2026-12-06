#pragma once

#include <windows.h>

#include <cstddef>
#include <string>

#include "FilterProgram.h"

namespace avtail {

// Symbole im Gutter und in der Elementliste des Gruppendialogs ([20]
// "Darstellung von Suchtreffern im Gutter"): ein Modul fuer Filteransicht,
// Hauptansicht und Dialog, damit alle gleich aussehen.
enum class GutterSymbolKind {
    LineStart,   // Zeilenanfang ohne Treffer (nur Hauptansicht): hellgrauer Kreis.
    Circle,      // Treffer eines einzelnen (allgemeinen) Elements.
    Number,      // Treffer eines von mehreren (allgemeinen) Elementen.
    Trigger,     // nach unten weisendes Dreieck.
    Terminator,  // Quadrat.
};

struct GutterSymbol {
    GutterSymbolKind kind = GutterSymbolKind::LineStart;
    int number = 0;  // 1-basiert, nur bei Number.
};

// Die Form der Filtergruppe eines Laufs - genug, um aus filterIndex das
// Symbol abzuleiten (die Rolle ergibt sich aus der Position, [20]).
struct GroupShape {
    FilterGroupKind kind = FilterGroupKind::List;
    std::size_t count = 0;
    bool hasTerminator = false;

    bool IsScoped() const { return kind == FilterGroupKind::Scoped && count >= 2; }
};

GroupShape ShapeOf(const FilterProgram& program);
GutterSymbol SymbolForElement(const GroupShape& shape, int filterIndex);

// Englischer Rollenname fuer Tooltips ("Trigger", "Terminator",
// "Expression 2" ...).
std::wstring RoleLabel(const GroupShape& shape, int filterIndex);

// Zeichnet `symbol` zentriert um (centerX, centerY), hoechstens `maxWidth`
// breit und `height` hoch (Haarlinie inklusive). `numberFont` ist die
// Schrift der Nummer (GutterNumberFont); die Nummer wird zentriert und am
// Symbol abgeschnitten.
void PaintGutterSymbol(HDC dc, const GutterSymbol& symbol, int centerX, int centerY, int maxWidth, int height,
                       HFONT numberFont);

// Die UI-Schrift, verkleinert auf die Symbolhoehe ([20] "Konfiguration des
// Gutters"). Haelt die Schrift und erzeugt sie bei einer anderen Hoehe neu.
class GutterNumberFont {
public:
    GutterNumberFont() = default;
    ~GutterNumberFont();
    GutterNumberFont(const GutterNumberFont&) = delete;
    GutterNumberFont& operator=(const GutterNumberFont&) = delete;

    HFONT Get(HFONT uiFont, int symbolHeight);

private:
    HFONT font_ = nullptr;
    HFONT uiFont_ = nullptr;
    int height_ = 0;
};

}  // namespace avtail
