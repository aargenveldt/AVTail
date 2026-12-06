#pragma once

#include <string>
#include <vector>

#include "Highlighting.h"

namespace avtail {

// "Copy with Highlighting" ([12] GUI (in Phasen).md, Phase 7, "Details zum
// Kopieren mit Highlighting"; docs/Decisions.md #31): die markierten Zeilen
// als HTML fuer das Zwischenablage-Format "HTML Format" (CF_HTML) - reine
// Logik ohne Fensterbezug, per Smoke-Test pruefbar.
//
// Eine Zeile ist ihr Text plus die fertig aufgeloesten Format-Segmente
// (CompiledHighlightRules::ComputeStyledSegments()) - also das Highlighting
// genau so, wie die Ansicht es zeigt.
struct HtmlLine {
    std::wstring text;
    std::vector<StyledSegment> segments;
};

// Liefert den kompletten CF_HTML-Inhalt (UTF-8): den Kopf mit den
// Byte-Offsets (StartHTML/EndHTML/StartFragment/EndFragment), darin ein
// HTML-Dokument, dessen Fragment je Zeile ein <div> ist. Grundschrift ist
// `fontFace`/`fontPointSize` der Ansicht (Monospace, damit Spalten
// ausgerichtet bleiben); Leerzeichenfolgen und Tabulatoren bleiben erhalten.
// Traegt eine Zeile durchgehend denselben Hintergrund (typisch: eine Regel
// fuer die ganze Zeile), gilt er fuer das ganze <div>, also die volle
// Zeilenbreite.
std::string BuildClipboardHtml(const std::vector<HtmlLine>& lines, const std::wstring& fontFace, int fontPointSize);

// Filteransicht mit Spalten ([16] "Kopieren"): je Treffer eine Tabellenzeile
// - die Zellen der Spalten als Text, die letzte Zelle die Trefferzeile mit
// Highlighting. Leere Zellen bleiben als leere Zelle erhalten.
struct HtmlTableRow {
    std::vector<std::wstring> cells;
    HtmlLine line;
};
std::string BuildClipboardHtmlTable(const std::vector<HtmlTableRow>& rows, const std::wstring& fontFace,
                                    int fontPointSize);

// [23] Hilfe: ein fertiges HTML-Fragment als CF_HTML (Kopf mit Offsets).
std::string BuildClipboardHtmlFragment(const std::wstring& fragment);

}  // namespace avtail
