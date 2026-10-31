#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace avtail {

// Zeilenumbruch am rechten Fensterrand ([12] GUI (in Phasen).md, Phase 6;
// docs/Decisions.md #29) - reine Logik ohne GDI, damit sie in
// AVTailSmokeTests geprueft werden kann. Die Breiten der Zeichen misst der
// Aufrufer (TextViewBase, mit der jeweils verwendeten Schrift).
//
// Umbrochen wird zeichengenau (nicht an Wortgrenzen - Rueckfrage 2 zu
// Phase 6): eine Teilzeile nimmt so viele Zeichen auf, wie in ihre Breite
// passen. Jede Teilzeile enthaelt mindestens ein Zeichen, auch wenn schon
// das nicht passt (sehr schmales Fenster) - sonst kaeme der Umbruch nie
// voran. Ein Ersatzpaar (UTF-16-Surrogate) wird nie getrennt.
namespace textwrap {

// `charWidths[i]`: Breite von text[i] in Pixeln (fuer die zweite Haelfte
// eines Ersatzpaars typischerweise 0 - gezaehlt wird die Summe des Paars).
// `firstRowWidth`: verfuegbare Breite der ersten Teilzeile,
// `continuationRowWidth`: die der folgenden (um den Einzug kleiner).
//
// Ergebnis: der Index des ersten Zeichens jeder FOLGE-Teilzeile, aufsteigend
// - leer, wenn die Zeile in eine Teilzeile passt. Die Zeile hat also
// Ergebnis.size() + 1 Teilzeilen.
std::vector<std::size_t> ComputeBreaks(const std::wstring& text, const std::vector<int>& charWidths, int firstRowWidth,
                                       int continuationRowWidth);

}  // namespace textwrap

}  // namespace avtail
