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
// "Follow Tail" pausiert ([14]): zwei senkrechte Balken.
void DrawGlyphPause(HDC dc, int size);

// Text so gross wie moeglich in die Symbolflaeche (fett, Segoe UI), mittig
// zwischen `top` und `bottom` (-1 = size).
void DrawGlyphText(HDC dc, int size, const wchar_t* text, int top = 0, int bottom = -1);
// Gefuelltes Dreieck nach oben/unten, `inset` Abstand zum Rand.
void DrawGlyphTriangle(HDC dc, int size, bool up, int inset);
// "Whole word": "ab" mit darunterliegender eckiger Klammer.
void DrawGlyphWholeWord(HDC dc, int size);
// Highlighting ([12] Phase 10): "match only" ("_[]_": Strich, Kaestchen,
// Strich) und "whole line" (liegendes Rechteck so breit wie "match only").
void DrawGlyphMatchOnly(HDC dc, int size);
void DrawGlyphWholeLine(HDC dc, int size);

// "Special Characters" ([24]): Absatzzeichen (Pilcrow), als Form
// gezeichnet statt aus der Schrift - so ist es halbfett und sitzt genau mittig
// (in der Schrift reicht es unter die Grundlinie). Fuer RenderGlyphSmooth().
void DrawGlyphPilcrow(HDC dc, int size);

// Farbkreis (Farbauswahl): Tortenstueck `slice` (0..5) von sechs - jedes
// als eigene Ebene in seiner Grundfarbe.
void DrawGlyphPieSlice(HDC dc, int size, int slice);

// Wie RenderGlyph, aber vierfach vergroessert gezeichnet und geglaettet -
// fuer schraege Linien (die GDI-Stifte glaetten nicht). `draw` erhaelt die
// vergroesserte Kantenlaenge.
HBITMAP RenderGlyphSmooth(int size, COLORREF color, const GlyphDraw& draw);

// Referenzen ([12] Phase 14; Rueckfrage: Symbole): Pfeil nach rechts oben
// (der Eintrag ist eine Referenz) und eine Verzweigung - ein Punkt, von dem
// drei Pfeile nach rechts auffaechern (der Eintrag wird von anderen Saetzen
// referenziert).
void DrawGlyphReference(HDC dc, int size);
void DrawGlyphReferenced(HDC dc, int size);
// Farben der Symbole und Pastellfarben der Zeilen/des Eingabefelds: [14]
// Advanced: Colors & Markers (CurrentSettings()).
COLORREF ReferenceGlyphColor();
COLORREF ReferencedGlyphColor();
COLORREF ReferenceTint();
COLORREF ReferencedTint();
// Pinsel in der Toenung (referenced = false: Referenz) - gehoert der
// Funktion; bei geaenderter Farbe neu erzeugt.
HBRUSH ReferenceTintBrush(bool referenced);

// "Follow Filter Tail": kleines "A" (Automatik) unten rechts bzw. Querstrich
// von links oben nach rechts unten ("nie").
void DrawGlyphAutoMark(HDC dc, int size);
void DrawGlyphSlash(HDC dc, int size);

// Farbe des Follow-Symbols.
constexpr COLORREF kFollowGlyphColor = RGB(30, 110, 220);

}  // namespace avtail
