#pragma once

#include <windows.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace avtail {

// Text-Highlighting-Engine ([10] AVTail - Text Highlighting.md,
// docs/Decisions.md - neuer Abschnitt). Rein zeilenbezogen: nimmt genau eine
// bereits nach UTF-16 dekodierte Zeile (siehe TextDecoder::DecodeLineText())
// entgegen und liefert die daraus resultierenden Format-Segmente. Kennt
// weder eine Datei noch ein HWND - wie FileWindow/TextDecoder/
// ManualWindowPlanner eine reine, per Smoke-Test testbare Logikschicht
// (COLORREF & Co. sind trotzdem ok, siehe deren Klassenkommentare: "rein"
// heisst hier "unabhaengig von HWND/Rendering", nicht "plattformneutral" -
// AVTail ist ohnehin ein reines Windows-Programm).
//
// Bewusst NICHT Teil dieses Moduls (siehe docs/ToDo.md): die zentrale
// Pool-/Verweislisten-Verwaltung (global vs. dateispezifisch), Persistenz
// und jede Konfigurations-UI dafuer. CompiledHighlightRules nimmt eine
// bereits fertig zusammengestellte, nach Prioritaet geordnete Regelliste
// entgegen - wie diese Liste zustande kommt, ist Sache des Aufrufers
// (aktuell: eine fest verdrahtete Beispielliste in main.cpp).

// Wonach gesucht wird - siehe [10], Abschnitt "Suchmodi und Treffer".
enum class SearchMode {
    Regex,
    PlainText,
};

// Auf was sich eine Regel bezieht - "G" (ganze Zeile) bzw. "F" (nur die
// Fundstellen) aus [10], Abschnitt "Anzeigemodi".
enum class RuleScope {
    WholeLine,
    Matches,
};

// "Auszeichnung" aus [10], Abschnitt "Optionen fuer das Highlighting" - als
// Bitmask, da mehrere gleichzeitig gelten koennen (z.B. fett UND kursiv).
// GDI-Hinweis (siehe Highlighting.cpp/TextViewControl.cpp): Bold/Italic/
// Underline/Strikethrough bilden sich direkt auf LOGFONT-Felder ab;
// DoubleStrikethrough und LetterSpaced ("gesperrt") haben keine native
// LOGFONT-Entsprechung und werden beim Rendering manuell nachgebildet.
enum class Decoration : unsigned {
    None = 0,
    Bold = 1u << 0,
    Italic = 1u << 1,
    Underline = 1u << 2,
    Strikethrough = 1u << 3,
    DoubleStrikethrough = 1u << 4,
    LetterSpaced = 1u << 5,
};

constexpr Decoration operator|(Decoration a, Decoration b) {
    return static_cast<Decoration>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}
constexpr Decoration operator&(Decoration a, Decoration b) {
    return static_cast<Decoration>(static_cast<unsigned>(a) & static_cast<unsigned>(b));
}
constexpr bool HasDecoration(Decoration flags, Decoration bit) {
    return (flags & bit) != Decoration::None;
}

// Schriftgroesse einer Regel: entweder eine absolute Punktgroesse, oder eine
// von drei Abstufungen (je 10%) relativ zur jeweils aktuellen
// Standard-Schriftgroesse der Anzeige - siehe [10]. `relativeSteps` ist
// deshalb auf [-3, 3] \ {0} sinnvoll (negativ = kleiner, positiv = groesser);
// welcher Basiswert "die aktuelle Standardschriftgroesse" ist, kennt dieses
// Modul nicht - das loest TextViewControl beim Rendering auf.
struct FontSizeSpec {
    enum class Kind {
        Absolute,
        RelativeSteps,
    };
    Kind kind = Kind::Absolute;
    float absolutePoints = 0.0f;
    int relativeSteps = 0;
};

inline bool operator==(const FontSizeSpec& a, const FontSizeSpec& b) {
    return a.kind == b.kind && a.absolutePoints == b.absolutePoints && a.relativeSteps == b.relativeSteps;
}

// Eine Formatierungs-"Ebene": jede Option ist einzeln optional (siehe [10],
// Abschnitt "Auflösung mehrerer zutreffender Regeln (Stil-Layering)") -
// nicht gesetzte Optionen wirken sich nicht aus und lassen beim Layering den
// bis dahin akkumulierten Wert unveraendert. Ein voll aufgeloester Stil
// (fuer die tatsaechliche GDI-Ausgabe) entsteht erst in TextViewControl,
// das die verbleibenden unset-Felder gegen seine eigenen Standardwerte
// aufloest.
struct HighlightStyle {
    std::optional<COLORREF> foreground;
    std::optional<COLORREF> background;
    std::optional<std::wstring> fontFamily;
    std::optional<FontSizeSpec> fontSize;
    std::optional<Decoration> decoration;

    bool IsEmpty() const {
        return !foreground && !background && !fontFamily && !fontSize && !decoration;
    }
};

// Ueberschreibt in `base` jede von `overlay` explizit gesetzte Option;
// nicht gesetzte Optionen in `overlay` lassen `base` unveraendert. Das ist
// die einzige Stelle, an der die Layering-Regel aus [10] tatsaechlich
// implementiert ist - ComputeStyledSegments() ruft sie in aufsteigender
// Prioritaet auf.
void ApplyOverlay(HighlightStyle& base, const HighlightStyle& overlay);

// Trennzeichen-Konfiguration fuer "ganzes Wort suchen" (Suchtext-Modus,
// [10] Abschnitt "Suchmodi und Treffer"). `separatorChars` gilt IMMER als
// Trennzeichenliste, unabhaengig von den drei Klassen darunter - eine Klasse
// fuegt zusaetzliche Trennzeichen hinzu, nimmt aber nie eines aus
// `separatorChars` wieder heraus (siehe [10]: "Ist eine Klasse abgewaehlt
// aber ein Zeichen explizit in der Zeichenliste vorhanden, dann wird es als
// Trennzeichen gewertet."). Anfang/Ende einer Zeile zaehlen beim Matching
// implizit immer als Trennzeichen, unabhaengig von dieser Struktur.
struct WordBoundaryConfig {
    std::wstring separatorChars = L" \t\n\r\f\v!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
    bool includeWhitespaceClass = true;   // \p{Z}
    bool includePunctuationClass = true;  // \p{P}
    bool includeControlClass = true;      // \p{Cc}
};

// Eine konfigurierte Regel. `scope`/`highlightAlways` steuern die
// Prioritaets-/Ueberschneidungsaufloesung aus [10], Abschnitt
// "Anzeigemodi"; `highlightAlways` ist nur fuer scope == Matches (F)
// relevant - siehe ComputeStyledSegments().
struct HighlightRule {
    RuleScope scope = RuleScope::Matches;
    SearchMode mode = SearchMode::PlainText;
    std::wstring pattern;
    bool caseInsensitive = false;  // beide Modi.
    bool wholeWord = false;        // nur PlainText.
    bool invert = false;           // beide Modi ("Fund invertieren").
    bool highlightAlways = false;  // nur fuer scope == Matches relevant.
    HighlightStyle style;
};

// Eine Fundstelle - UTF-16-Codeunit-Offsets in den bereits dekodierten
// Zeilentext (kein Byte->UTF16-Mapping noetig, siehe docs/Decisions.md
// Abschnitt 2/12 - die Suche laeuft direkt ueber PCRE2::16BIT auf diesem
// Text).
struct MatchSpan {
    std::size_t start = 0;
    std::size_t length = 0;
};

// Ergebnis der Prioritaets-/Layering-Aufloesung fuer einen Teilbereich der
// Zeile: `style` ist bereits das layered Ergebnis aller dort zutreffenden
// Regeln (siehe ApplyOverlay()), aber weiterhin mit optionalen Feldern -
// unset bedeutet "TextViewControls eigener Standard gilt hier weiter".
// Segmente sind nicht ueberlappend und aufsteigend nach `start` sortiert;
// nicht jede Zeichenposition der Zeile muss von einem Segment abgedeckt
// sein (Luecken = reiner Standard-Stil, siehe TextViewControl::PaintToBackBuffer()).
struct StyledSegment {
    std::size_t start = 0;
    std::size_t length = 0;
    HighlightStyle style;
};

namespace detail {
// pcre2_code_16 ist ein opakes C-Handle - Deleter aus der .cpp, damit
// dieser Header kein <pcre2.h> braucht (das definiert PCRE2_CODE_UNIT_WIDTH
// global fuer alles, was es inkludiert, siehe Highlighting.cpp).
struct Pcre2Code16Deleter {
    void operator()(void* code) const;
};
struct Pcre2MatchData16Deleter {
    void operator()(void* matchData) const;
};
}  // namespace detail

// Eine kompilierte Regel: `code`/`matchData` sind nur bei mode == Regex
// gesetzt (nullptr bei PlainText, oder wenn das Kompilieren fehlschlug -
// siehe CompiledHighlightRules' Konstruktor-Kommentar). Kein
// Kopieren/Zuweisen (die Handles sind eindeutig besessen) - CompiledHighlightRules
// haelt seine Regeln deshalb in einem std::vector<CompiledRule>, das per
// std::move befuellt wird.
struct CompiledRule {
    HighlightRule rule;
    std::unique_ptr<void, detail::Pcre2Code16Deleter> code;
    std::unique_ptr<void, detail::Pcre2MatchData16Deleter> matchData;
};

// Nimmt ein fertig priorisiertes Regelwerk entgegen (Index 0 = hoechste
// Prioritaet - [10], Abschnitt "Anzeigemodi": "Die Position einer Regel in
// der Liste bestimmt die Prioritaet") und kompiliert alle Regex-Muster
// einmalig. Eine Regel mit ungueltigem Muster wird uebersprungen (nicht:
// die ganze Anwendung zum Absturz bringen) und per AVTAIL_LOG_WRN
// protokolliert - konsistent mit dem sonstigen Fehlerbehandlungsstil des
// Projekts (siehe docs/Decisions.md, FileWatchHandler-Abschnitt).
//
// Nicht thread-sicher (wie FileWindow/StreamingTextDecoder) - ComputeStyledSegments()
// wird ausschliesslich vom Aufrufer aus aufgerufen, der auch die dekodierten
// Zeilen erzeugt (aktuell: main.cpps DecodeDisplayLines() auf
// FileWatchHandlers Hintergrund-Thread, siehe docs/Decisions.md Abschnitt 11).
class CompiledHighlightRules {
public:
    CompiledHighlightRules(std::vector<HighlightRule> rulesInPriorityOrder, WordBoundaryConfig wordBoundaries);
    ~CompiledHighlightRules();

    CompiledHighlightRules(const CompiledHighlightRules&) = delete;
    CompiledHighlightRules& operator=(const CompiledHighlightRules&) = delete;
    CompiledHighlightRules(CompiledHighlightRules&&) = default;
    CompiledHighlightRules& operator=(CompiledHighlightRules&&) = default;

    // Wertet alle Regeln fuer genau eine Zeile aus und liefert die daraus
    // resultierenden, bereits nach Prioritaet aufgeloesten Format-Segmente -
    // siehe [10], Abschnitt "Anzeigemodi" fuer den Algorithmus. Leere
    // Rueckgabe (der haeufige Fall: keine Regel trifft) bedeutet "komplett
    // im Standard-Stil darstellen".
    std::vector<StyledSegment> ComputeStyledSegments(const std::wstring& line) const;

private:
    std::vector<CompiledRule> rules_;
    WordBoundaryConfig wordBoundaries_;

    // Einmalig kompilierte 1-Zeichen-Klassifikationsmuster fuer die
    // Wortgrenzen-Erkennung (\p{Z}/\p{P}/\p{Cc}) - siehe [10], Abschnitt
    // "Suchmodi und Treffer". Ueber dieselbe PCRE2-Instanz wie die
    // eigentliche Regelsuche, damit garantiert dieselbe Unicode-
    // Tabellen-Version zugrunde liegt (nicht z.B. die CRT-eigene
    // iswspace/iswpunct-Klassifikation, die davon abweichen kann).
    std::unique_ptr<void, detail::Pcre2Code16Deleter> whitespaceClassCode_;
    std::unique_ptr<void, detail::Pcre2Code16Deleter> punctuationClassCode_;
    std::unique_ptr<void, detail::Pcre2Code16Deleter> controlClassCode_;
    std::unique_ptr<void, detail::Pcre2MatchData16Deleter> classClassifyMatchData_;

    // Rohe (bereits Invertierung/Ganzes-Wort-Filterung angewendete) Treffer
    // fuer eine einzelne Regel - siehe Highlighting.cpp fuer den
    // Modus-spezifischen Teil (Regex vs. PlainText). `stopAtFirst` ist nur
    // bei rule.invert == false eine gueltige Abkuerzung (siehe dortiger
    // Kommentar) - bei aktivem Invert wird intern trotzdem die volle
    // Treffermenge ermittelt, da sonst das Komplement nicht korrekt
    // berechnet werden kann.
    std::vector<MatchSpan> FindMatches(const std::wstring& line, const CompiledRule& compiled, bool stopAtFirst) const;
    bool IsSeparatorChar(wchar_t ch) const;
};

}  // namespace avtail
