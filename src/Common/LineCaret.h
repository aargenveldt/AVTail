#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace avtail {

// Edit-Modus einer Zeile ([12] GUI (in Phasen).md, Phase 8;
// docs/Decisions.md #32) - die reine Caret-Logik ohne Fensterbezug, damit
// sie in AVTailSmokeTests geprueft werden kann. Positionen sind
// UTF-16-Indizes 0..text.size() zwischen den Zeichen, nie mitten in einem
// Ersatzpaar.
namespace linecaret {

std::size_t NextChar(const std::wstring& text, std::size_t pos);
std::size_t PrevChar(const std::wstring& text, std::size_t pos);

// Wortweise wie in Windows-Eingabefeldern ([12] Rueckfrage 7): Ctrl+Rechts
// an den Anfang des naechsten Worts (ueber den Rest des aktuellen Worts und
// die folgenden Trennzeichen hinweg), Ctrl+Links an den Anfang des
// aktuellen bzw. vorherigen Worts. `isSeparator`: die Trennzeichen aus [10]
// (WordBoundaryClassifier::IsSeparatorChar()).
using SeparatorTest = std::function<bool(wchar_t)>;
std::size_t NextWordStart(const std::wstring& text, std::size_t pos, const SeparatorTest& isSeparator);
std::size_t PrevWordStart(const std::wstring& text, std::size_t pos, const SeparatorTest& isSeparator);

// [19] Doppel-/Dreifachklick: das Wort an `pos` (Caret-Position zwischen
// den Zeichen) als [first, second). Bevorzugt ein Wortzeichen - erst das
// Zeichen rechts von `pos`, dann das links; sind beide Trennzeichen, die
// zusammenhaengende Folge von Trennzeichen. Leerer Text: {0, 0}.
std::pair<std::size_t, std::size_t> WordRangeAt(const std::wstring& text, std::size_t pos,
                                                const SeparatorTest& isSeparator);

// Dargestellte Zeilen bei Umbruch: `breaks` wie textwrap::ComputeBreaks()
// (erstes Zeichen jeder Folgezeile). Eine Position genau an einer
// Umbruchstelle gehoert zur folgenden dargestellten Zeile ([12]: "am Ende
// einer dargestellten Zeile an den Anfang der Folgezeile").
std::size_t RowOf(const std::vector<std::size_t>& breaks, std::size_t pos);
std::size_t RowStart(const std::vector<std::size_t>& breaks, std::size_t row);
// Letzte Caret-Position der dargestellten Zeile `row` - bei einer
// Folgezeile die Position vor ihrem letzten Zeichen, damit sie nicht schon
// zur naechsten gehoert; bei der letzten das Textende.
std::size_t RowLastPos(const std::vector<std::size_t>& breaks, std::size_t row, std::size_t textSize);

}  // namespace linecaret

// Markierte Zeichen der Zeile im Edit-Modus: feste Bereiche (mit Ctrl per
// Maus hinzugefuegt) plus ein laufender Bereich vom Anker zum Caret.
class CharSelection {
public:
    struct Range {
        std::size_t start = 0;
        std::size_t end = 0;  // exklusiv.
    };

    // Caret setzen, alle Markierungen verwerfen (Klick, Bewegung ohne Shift).
    void Reset(std::size_t caret);
    // Caret bewegen; `extend` (Shift/Ziehen): der laufende Bereich reicht vom
    // Anker bis zum neuen Caret, sonst wie Reset().
    void MoveCaret(std::size_t caret, bool extend);
    // Ctrl+Maustaste: den laufenden Bereich uebernehmen, ab `caret` einen
    // neuen beginnen ([12]: unabhaengige Bereiche nur per Maus).
    void BeginAdditional(std::size_t caret);
    // Ctrl+A: die ganze Zeile.
    void SelectAll(std::size_t textSize);

    std::size_t Caret() const { return caret_; }
    std::size_t Anchor() const { return anchor_; }
    // Sortiert, ohne leere, ueberlappende/angrenzende verschmolzen.
    std::vector<Range> Ranges() const;
    bool Empty() const { return Ranges().empty(); }

private:
    std::vector<Range> fixed_;
    std::size_t anchor_ = 0;
    std::size_t caret_ = 0;
};

}  // namespace avtail
