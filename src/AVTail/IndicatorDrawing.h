#pragma once

#include <windows.h>

#include <optional>

#include "FileTab.h"

namespace avtail {

// Gemeinsame Zeichenroutinen der Filter- und Aktivitaetsanzeigen - im Reiter
// ([12] GUI, Phase 1; docs/Decisions.md #24) und im Kopfbereich der
// Filteransicht (Phase 9, dort 30 % groesser; #33). Pixelgenau mit
// Rechtecken gezeichnet, ohne Antialiasing.

void FillSolid(HDC dc, const RECT& rect, COLORREF color);

// Fuenf waagerechte Balken uebereinander in `area`, unten blau, oben rot;
// `litBars` wie ActivityMeter::LitBars() (kIdle = alles grau).
void DrawActivityMeter(HDC dc, const RECT& area, int litBars);

// Nach unten weisendes Dreieck; fuer eine laufende CF-Suche darueber zwei
// Querstriche, der untere doppelt so stark wie der obere. `idle`: Tail-Symbol
// grau. `color` (optional) ersetzt die Farbe des Zustands - fuer "pausiert"
// im Filterkopf (grau, Rueckfrage 6 zu Phase 9).
void DrawFilterSymbol(HDC dc, const RECT& area, TabIndicators::Filter filter, bool idle,
                      std::optional<COLORREF> color = std::nullopt);

// Grauer Kreis in `area` - keine Filteroperation (Phase 9).
void DrawIdleCircle(HDC dc, const RECT& area);

// Gleichschenkliges Dreieck mit der Spitze in Richtung `direction`
// (0 links, 1 rechts, 2 oben, 3 unten), `size` lang, mittig um (cx, cy).
void DrawArrow(HDC dc, int cx, int cy, int size, int direction, COLORREF color);

// Grau fuer "keine Aktivitaet"/pausiert.
constexpr COLORREF kIndicatorIdleColor = RGB(170, 170, 170);

}  // namespace avtail
