#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "FilterProgram.h"
#include "Matcher.h"
#include "TextDecoder.h"

namespace avtail {

// [21] Ansatz 2: Byte-Vorfilter fuer die CF-Suche (requirements/[21]
// Optimierung Filterengine.md, docs/Decisions.md #51).
//
// Ein Literal, das jeder Treffer eines Ausdrucks enthalten muss, wird direkt
// in den Bytes des Blocks gesucht. Zeilen ohne ein solches Literal treffen
// sicher nicht (bzw. bei "Invert match" sicher) - nur sie spart der
// Vorfilter ein. Alle anderen Zeilen entscheidet wie bisher der Matcher.
// Wo nicht sicher ist, dass "Literal fehlt in den Bytes" auch "Ausdruck
// trifft im dekodierten Text nicht" bedeutet, gibt es keinen Vorfilter.

// Das Pflicht-Literal eines Ausdrucks als Bytes der Kodierung.
struct PrefilterLiteral {
    std::string bytes;
    // Vergleich ohne Beachtung der Gross-/Kleinschreibung - nur fuer
    // ASCII-Bytes (dann besteht `bytes` nur aus ASCII).
    bool asciiCaseInsensitive = false;
};

// Das Pflicht-Literal von `pattern` fuer Zeilen in `config` - nullopt, wenn
// es keines gibt oder der Vorfilter dafuer nicht sicher waere:
// - Kodierungen: UTF-8; ANSI nur mit einer Ein-Byte-Codepage, in der jedes
//   Zeichen des Literals nur aus seinem eigenen Byte entsteht.
// - Text: der Suchtext. Mit Ignore case nur ASCII-Zeichen, die bei der
//   Faltung der Suche mit keinem anderen Zeichen zusammenfallen
//   (CaseInsensitiveAsciiIsClosed()).
// - Regex: das laengste Literal der obersten Verkettung, das jeder Treffer
//   enthalten muss (keine Alternative auf oberster Ebene, keine Inline-
//   Optionen, im Zweifel keines). Mit Ignore case wie bei Text.
std::optional<PrefilterLiteral> FindPrefilterLiteral(const SearchPattern& pattern, const DecoderConfig& config);

// Das Literal, das die Regex-Analyse fuer `pattern` liefert (UTF-16, vor der
// Kodierung) - fuer Tests und das Log. nullopt wie oben.
std::optional<std::wstring> RequiredRegexLiteral(const std::wstring& pattern);

class BytePrefilter {
public:
    // nullptr, wenn nicht jeder Ausdruck ein Literal hat (oder einer
    // ungueltig ist bzw. nie treffen kann).
    static std::unique_ptr<BytePrefilter> Create(const std::vector<FilterExpression>& filters,
                                                 const DecoderConfig& config);

    // Neuer Block - Positionen unten sind relativ zu `data`.
    void SetBlock(const std::byte* data, std::size_t length);

    // Enthaelt der Bereich [lineStart, lineEnd) eines der Literale? Aufrufe
    // mit aufsteigendem lineStart (Zeilen in Dateireihenfolge).
    bool LineHasCandidate(std::size_t lineStart, std::size_t lineEnd);

    // Ergebnis von CompiledFilterList::FirstMatch() fuer eine Zeile ohne
    // Kandidaten: der erste invertierte Ausdruck (er trifft sicher), sonst -1.
    int NonCandidateResult() const { return nonCandidateResult_; }

    // Fuer das Log: 'ERROR', 'warn' (ic) ...
    std::wstring Describe() const;

private:
    struct Literal {
        std::string folded;  // bei asciiCaseInsensitive in Kleinbuchstaben.
        bool asciiCaseInsensitive = false;
        std::size_t shift[256] = {};
        std::size_t next = 0;  // naechste Fundstelle (relativ), gueltig wenn `nextValid`.
        bool nextValid = false;
    };
    std::size_t Find(const Literal& literal, std::size_t from) const;

    std::vector<Literal> literals_;
    int nonCandidateResult_ = -1;
    const unsigned char* data_ = nullptr;
    std::size_t length_ = 0;
};

}  // namespace avtail
