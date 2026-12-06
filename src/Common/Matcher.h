#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace avtail {

// Gemeinsamer Such-Baustein fuer Text-Highlighting ([10] AVTail - Text
// Highlighting.md, docs/Decisions.md #18) und Zeilen-Filterung ([11] AVTail -
// Zeilen Filterung.md, docs/Decisions.md #20). Aus CompiledHighlightRules
// herausgezogen, damit beide Features garantiert dieselbe Suchsemantik
// (Regex-Optionen, Gross-/Kleinschreibung, "ganzes Wort") haben - der
// Unterschied liegt nur in der Auswertung der Treffer: Highlighting braucht
// ggf. alle Fundstellen (und kennt "Fund invertieren"), die Filterung nur die
// Existenz eines ersten Treffers.

// Wonach gesucht wird - siehe [10], Abschnitt "Suchmodi und Treffer".
enum class SearchMode {
    Regex,
    PlainText,
};

// Eine Fundstelle - UTF-16-Codeunit-Offsets in den bereits dekodierten
// Zeilentext (kein Byte->UTF16-Mapping noetig, siehe docs/Decisions.md
// Abschnitt 2/12 - die Suche laeuft direkt ueber PCRE2::16BIT auf diesem
// Text).
struct MatchSpan {
    std::size_t start = 0;
    std::size_t length = 0;
};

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

// Das reine Suchkriterium - ohne jede Auswertungs-Option (Scope/Stil/
// Invertierung beim Highlighting). Bei der Filterung ist das bereits der
// komplette Filterausdruck.
struct SearchPattern {
    SearchMode mode = SearchMode::PlainText;
    std::wstring pattern;
    bool caseInsensitive = false;  // beide Modi.
    bool wholeWord = false;        // nur PlainText.
};

namespace detail {
// pcre2_code_16 ist ein opakes C-Handle - Deleter aus der .cpp, damit
// dieser Header kein <pcre2.h> braucht (das definiert PCRE2_CODE_UNIT_WIDTH
// global fuer alles, was es inkludiert, siehe Matcher.cpp).
struct Pcre2Code16Deleter {
    void operator()(void* code) const;
};
struct Pcre2MatchData16Deleter {
    void operator()(void* matchData) const;
};
}  // namespace detail

// Entscheidet, ob ein Zeichen fuer "ganzes Wort" als Trennzeichen gilt - die
// drei Unicode-Klassen (\p{Z}/\p{P}/\p{Cc}) laufen ueber einmalig
// kompilierte 1-Zeichen-Muster derselben PCRE2-Instanz wie die eigentliche
// Suche, damit garantiert dieselbe Unicode-Tabellen-Version zugrunde liegt
// (nicht z.B. die CRT-eigene iswspace/iswpunct-Klassifikation).
//
// Nicht thread-sicher (eine gemeinsame match_data) - jeder Besitzer
// (CompiledHighlightRules, CompiledFilterList) haelt seine eigene Instanz.
class WordBoundaryClassifier {
public:
    explicit WordBoundaryClassifier(WordBoundaryConfig config);
    ~WordBoundaryClassifier();

    WordBoundaryClassifier(const WordBoundaryClassifier&) = delete;
    WordBoundaryClassifier& operator=(const WordBoundaryClassifier&) = delete;
    WordBoundaryClassifier(WordBoundaryClassifier&&) = default;
    WordBoundaryClassifier& operator=(WordBoundaryClassifier&&) = default;

    bool IsSeparatorChar(wchar_t ch) const;

private:
    WordBoundaryConfig config_;
    std::unique_ptr<void, detail::Pcre2Code16Deleter> whitespaceClassCode_;
    std::unique_ptr<void, detail::Pcre2Code16Deleter> punctuationClassCode_;
    std::unique_ptr<void, detail::Pcre2Code16Deleter> controlClassCode_;
    std::unique_ptr<void, detail::Pcre2MatchData16Deleter> matchData_;
};

// Prueft einen regulaeren Ausdruck mit denselben Optionen, mit denen er
// spaeter gesucht wird ([12] GUI, Phase 9: Fehleranzeige im Kopfbereich der
// Filteransicht). Leer, wenn er gueltig ist; sonst die Fehlermeldung von
// PCRE2 samt Position (1-basiert, in Zeichen), z.B. "missing closing
// parenthesis (at position 7)". `errorOffset` (optional): die Position
// 0-basiert.
std::optional<std::wstring> ValidateRegex(const std::wstring& pattern, bool caseInsensitive,
                                          std::size_t* errorOffset = nullptr);

// [21] Ansatz 2 (Byte-Vorfilter): trifft ein Muster mit Ignore case an der
// Stelle des ASCII-Zeichens `ch` nur `ch` selbst und sein Gegenstueck in der
// anderen Schreibweise - und kein anderes Zeichen? Geprueft mit genau der
// Faltung der Suche: Text ueber CharUpperBuffW (wie FoldUpper), Regex ueber
// PCRE2_CASELESS (z.B. trifft "k" auch das Kelvin-Zeichen U+212A, "s" das
// lange s U+017F). Einmal je Prozess berechnet (beim ersten Aufruf).
bool CaseInsensitiveAsciiIsClosed(wchar_t ch, SearchMode mode);

// [21] Ansatz 3 (PCRE2-JIT): ein Regex-Matcher wird JIT-kompiliert, sobald
// er mehr als RegexJitThreshold() Suchaufrufe (HasMatch, FindMatches,
// FirstMatchGroups) hinter sich hat - so zahlen Matcher, die nur wenige
// Zeilen sehen oder nur nach ihren Gruppen gefragt werden, die
// JIT-Kompilierung nicht. 0 = schon vor dem ersten Aufruf, kRegexJitNever =
// nie. Gilt fuer Matcher, die danach ihren naechsten Aufruf machen. Schlaegt
// die JIT-Kompilierung fehl, wird interpretiert wie ohne JIT.
inline constexpr std::uint32_t kRegexJitNever = 0xFFFFFFFFu;
inline constexpr std::uint32_t kDefaultRegexJitThreshold = 256;
void SetRegexJitThreshold(std::uint32_t matchCalls);
std::uint32_t RegexJitThreshold();

// Ein einmalig kompiliertes SearchPattern. Ein Regex-Muster, das sich nicht
// kompilieren laesst, fuehrt nicht zum Abbruch, sondern zu einem Matcher,
// der nie etwas findet (IsValid() == false) - protokolliert per
// AVTAIL_LOG_WRN, mit `logContext` als Hinweis, zu welchem Feature das
// Muster gehoert.
//
// Fuer Logmeldungen: 'regex "a.b", ignore case' bzw. 'text "x", whole word'.
std::wstring DescribeSearchPattern(const SearchPattern& pattern);

// Nicht thread-sicher (eigene match_data) - wie WordBoundaryClassifier.
class CompiledMatcher {
public:
    CompiledMatcher(SearchPattern pattern, const wchar_t* logContext);
    ~CompiledMatcher();

    CompiledMatcher(const CompiledMatcher&) = delete;
    CompiledMatcher& operator=(const CompiledMatcher&) = delete;
    CompiledMatcher(CompiledMatcher&&) = default;
    CompiledMatcher& operator=(CompiledMatcher&&) = default;

    const SearchPattern& Pattern() const { return pattern_; }
    bool IsValid() const;

    // Alle nicht ueberlappenden Fundstellen, aufsteigend - bzw. hoechstens
    // die erste, wenn `stopAtFirst`. `boundaries` wird nur bei
    // PlainText + wholeWord befragt.
    std::vector<MatchSpan> FindMatches(const std::wstring& line, bool stopAtFirst,
                                        const WordBoundaryClassifier& boundaries) const;

    // Kurzform fuer "gibt es mindestens eine Fundstelle" - dasselbe Ergebnis
    // wie !FindMatches(..., stopAtFirst=true, ...).empty(), aber ohne
    // Rueckgabe-Vektor und ohne Kopie der Zeile ([21] Ansatz 1). Bei Ignore
    // case wird in einen wiederverwendeten Puffer gefaltet.
    bool HasMatch(const wchar_t* text, std::size_t length, const WordBoundaryClassifier& boundaries) const;
    bool HasMatch(const std::wstring& line, const WordBoundaryClassifier& boundaries) const {
        return HasMatch(line.data(), line.size(), boundaries);
    }

    // Die erfassenden Gruppen eines gueltigen Regex ([16] "Regex-Gruppen"),
    // aufsteigend nach Nummer, je Nummer ein Eintrag (Branch-Reset-Gruppen
    // teilen sich eine Nummer). `name` ist leer fuer unbenannte Gruppen.
    // Suchtext-Muster und ungueltige Regex: keine Gruppen.
    struct CaptureGroup {
        int number = 0;  // 1-basiert.
        std::wstring name;
    };
    const std::vector<CaptureGroup>& CaptureGroups() const { return captureGroups_; }

    // Die Gruppen des ersten Treffers (derselbe, der fuer HasMatch zaehlt):
    // Index = Gruppennummer, [0] = der Treffer selbst; nicht beteiligte
    // Gruppen sind nullopt. Leer, wenn kein Treffer oder kein Regex.
    std::vector<std::optional<MatchSpan>> FirstMatchGroups(const std::wstring& line) const;

    // Liegt fuer diesen Regex JIT-Code vor? (Tests und Benchmark.)
    bool IsJitCompiled() const;

private:
    // Zaehlt einen Regex-Suchaufruf und kompiliert bei Erreichen der
    // Schwelle per JIT (siehe RegexJitThreshold()).
    void CountRegexCall() const;

    SearchPattern pattern_;
    std::unique_ptr<void, detail::Pcre2Code16Deleter> code_;
    std::unique_ptr<void, detail::Pcre2MatchData16Deleter> matchData_;
    // Fuer PlainText + caseInsensitive einmalig vorab gefaltet, statt bei
    // jeder Zeile erneut.
    std::wstring foldedNeedle_;
    // Puffer fuer HasMatch() mit Ignore case (der Matcher ist ohnehin nicht
    // thread-sicher).
    mutable std::wstring foldBuffer_;
    std::vector<CaptureGroup> captureGroups_;
    mutable std::uint32_t regexCalls_ = 0;
    mutable bool jitAttempted_ = false;
};

}  // namespace avtail
