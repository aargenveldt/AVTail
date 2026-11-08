#pragma once

#include <windows.h>

#include <functional>
#include <vector>

namespace avtail {

// Von der Anwendung gezeichnete Symbole fuer Toolbar-Buttons ([12] GUI,
// Phase 9 Rueckfrage 10; docs/Decisions.md #33) - gemeinsam fuer die
// Filteransicht und die Symbolleiste des Hauptfensters.
//
// Jede Ebene wird schwarz auf weiss gezeichnet (Schrift mit
// Graustufen-Glaettung), ihre Deckkraft aus der Helligkeit gewonnen und in
// ihrer Farbe ueber die bisherigen gelegt; das Ergebnis ist eine 32-Bit-
// Bitmap mit vormultipliziertem Alphakanal fuer eine ImageList.
using GlyphDraw = std::function<void(HDC dc, int size)>;
struct GlyphLayer {
    COLORREF color;
    GlyphDraw draw;
};
HBITMAP RenderGlyphLayers(int size, const std::vector<GlyphLayer>& layers);
HBITMAP RenderGlyph(int size, COLORREF color, const GlyphDraw& draw);

// "Follow (Filter) Tail": Dreieck nach unten auf einen waagerechten Strich -
// "ans Ende und dort bleiben". `width`: genutzte Breite von links.
void DrawGlyphFollow(HDC dc, int size, int width);

// Farbe des Follow-Symbols.
constexpr COLORREF kFollowGlyphColor = RGB(30, 110, 220);

}  // namespace avtail
