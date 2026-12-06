#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "FileLineScanner.h"
#include "FilterInputModel.h"
#include "FilterResultStore.h"
#include "Matcher.h"
#include "TextDecoder.h"

namespace avtail {

// "Find Text" ([22] Find Text.md; docs/Decisions.md #52): Suche nach einem
// Suchtext/-ausdruck in der Hauptansicht (direkt in der Datei) bzw. in der
// Trefferliste der Filteransicht. Hier die fensterlose Logik - Matcher,
// Suche in Datei und Trefferliste, Treffer-Cache -, damit sie per Smoke-Test
// pruefbar ist; Dialog, Aktivitaetsanzeige und Hotkeys liegen in src/AVTail.

enum class FindDirection { Forward, Backward };

// Wo die Suche beginnt ([22]: "von der aktuellen Zeile Richtung Dateiende
// (vorwaerts) oder Richtung Dateianfang (rueckwaerts) ... vom Dateianfang
// aus vorwaerts ... oder vom Dateiende aus rueckwaerts").
enum class FindOrigin { ForwardFromCurrent, BackwardFromCurrent, ForwardFromStart, BackwardFromEnd };

inline FindDirection DirectionOf(FindOrigin origin) {
    return origin == FindOrigin::ForwardFromCurrent || origin == FindOrigin::ForwardFromStart ? FindDirection::Forward
                                                                                               : FindDirection::Backward;
}
inline bool StartsAtCurrent(FindOrigin origin) {
    return origin == FindOrigin::ForwardFromCurrent || origin == FindOrigin::BackwardFromCurrent;
}

// Die Eintraege von Verlauf bzw. Favoriten, die der Find-Dialog anbietet
// ([22]: "dieselbe History ... gefiltert auf diejenigen Eintraege mit
// singulaerem Suchtext/-ausdruck"): genau ein nicht leerer Ausdruck, keine
// Scoped group.
bool IsSingleExpression(const FilterGroup& group);
std::vector<FilterGroup> SingleExpressionGroups(const std::vector<FilterGroup>& groups);

// Ein Suchtext/-ausdruck mit seinen Optionen, wie eine Filterung ihn
// auswertet: dieselbe Suchsemantik (Matcher, Trennzeichen fuer "Whole
// word"), dieselben Makros ([20], einmal beim Anlegen expandiert) und
// "Invert match" (gesucht wird dann die naechste Zeile OHNE Fundstelle).
// Nicht thread-sicher - ein Objekt je Such-Thread.
class FindMatcher {
public:
    FindMatcher(const FilterEntry& entry, const WordBoundaryConfig& boundaries);

    FindMatcher(const FindMatcher&) = delete;
    FindMatcher& operator=(const FindMatcher&) = delete;

    bool IsValid() const { return matcher_.IsValid(); }
    bool Matches(const wchar_t* text, std::size_t length) const;
    bool Matches(const std::wstring& text) const { return Matches(text.data(), text.size()); }
    // Alle Fundstellen in einer Trefferzeile (zum Hervorheben); bei
    // "Invert match" keine - die Zeile trifft gerade ohne Fundstelle.
    std::vector<MatchSpan> Spans(const std::wstring& text) const;

private:
    CompiledMatcher matcher_;
    WordBoundaryClassifier boundaries_;
    bool invert_ = false;
};

// Fortschritt und Abbruch einer laufenden Suche - vom Such-Thread
// geschrieben, von der Aktivitaetsanzeige gelesen ([22]: "Aktualisierung der
// Zeilennummer ... ca. alle 300ms").
struct FindProgress {
    std::atomic<bool> cancel{false};
    // Gepruefte Zeilen (Hauptansicht) bzw. Eintraege (Filteransicht) seit
    // dem Ausgangspunkt.
    std::atomic<std::int64_t> scanned{0};
    // Die Zeilennummer (1-basiert) der zuletzt geprueften Zeile; 0 = nicht
    // bekannt (dann zeigt die Anzeige +x/-x relativ zum Ausgangspunkt).
    std::atomic<std::uint64_t> lineNumber{0};
};

struct FindResult {
    enum class Status { Found, NotFound, Cancelled, Failed };
    Status status = Status::NotFound;
    std::int64_t fileOffset = 0;  // Zeilenanfang des Treffers (bei Found).
    std::uint64_t lineNumber = 0;  // 1-basiert; 0 = nicht bekannt.
};

// Hauptansicht: Suche direkt in der Datei (eigenes Handle, wie Goto Line),
// mit dem Dekodierer der Anzeige (gleiche Zeilengrenzen).
// - Forward: ab der Zeile NACH `from` (nullopt: ab der ersten Zeile).
// - Backward: ab der Zeile VOR `from` (nullopt: ab der letzten Zeile vor
//   `endOffset`, der Dateigroesse beim Start der Suche).
// `fromLineNumber`: Nummer der Zeile bei `from` (0 = unbekannt) - damit die
// Anzeige und der Treffer eine Zeilennummer tragen. Ab dem Dateianfang ist
// sie immer bekannt. Rueckwaerts wird in Abschnitten von
// `backwardChunkLines` Zeilen gesucht (Anfang per SeekLines, dann vorwaerts
// gelesen).
struct FileFindParams {
    std::wstring path;
    DecoderConfig config;
    std::size_t maxLineBytes = kDefaultMaxLineBytes;
    std::size_t blockBytes = FileLineScanner::kBlockBytes;  // kleiner nur fuer Tests.
    FindDirection direction = FindDirection::Forward;
    std::optional<std::int64_t> from;
    std::uint64_t fromLineNumber = 0;
    std::int64_t endOffset = 0;
    std::int64_t backwardChunkLines = 4096;  // kleiner nur fuer Tests.
};
FindResult FindInFile(const FileFindParams& params, const FindMatcher& matcher, FindProgress& progress);

// Filteransicht: Suche in der Trefferliste. Zugriff ueber Funktionen, damit
// die Suche in einem eigenen Thread laufen kann (die Engine liefert ihre
// Ausschnitte unter einem Lock) und testbar bleibt. Anker sind Datei-Offsets
// statt Listenindizes - die Liste waechst am Ende und kann am Anfang
// verdraengt werden, solange gesucht wird. Marker-Eintraege werden
// uebersprungen.
struct HitListAccess {
    // Index des ersten Eintrags mit fileOffset >= offset.
    std::function<std::size_t(std::int64_t offset)> lowerBound;
    // Eintraege [first, first + count) (am Ende ggf. weniger) und die
    // aktuelle Gesamtzahl.
    std::function<std::vector<FilterResultEntry>(std::size_t first, std::size_t count, std::size_t& total)> copy;
    // Der Zeilentext je Eintrag (gleiche Reihenfolge).
    std::function<std::vector<std::wstring>(const std::vector<FilterResultEntry>& entries)> loadTexts;
};
inline constexpr std::size_t kHitListChunk = 512;
// `from`: Datei-Offset des Ausgangseintrags (exklusiv); nullopt = ab dem
// Anfang (Forward) bzw. dem Ende (Backward) der Liste. Die Zeilennummer
// des Treffers ist die des Eintrags (falls absolut bekannt).
FindResult FindInHitList(const HitListAccess& access, FindDirection direction, std::optional<std::int64_t> from,
                         const FindMatcher& matcher, FindProgress& progress);

// Der Treffer-Cache einer Ansicht ([22]: "Die Suche baut einen Cache pro
// Ansicht pro angezeigter Datei auf ..., ueber den ggf. mit Fortsetzung per
// F3/Shift-F3 direkt die jeweilige Fundstelle angesteuert werden kann, ohne
// dass erneut gesucht wird"). Er haelt eine Folge AUFEINANDERFOLGENDER
// Treffer (zwischen zwei benachbarten Eintraegen liegt sicher kein weiterer)
// - nur so ist "der naechste Treffer" ohne Suche bekannt. Ein Treffer, der
// nicht an ein Ende der Folge anschliesst, beginnt eine neue Folge.
// Hoechstens `capacity` Eintraege; beim Anfuegen faellt der am anderen Ende
// heraus.
struct FindHit {
    std::int64_t fileOffset = 0;
    std::uint64_t lineNumber = 0;  // 0 = unbekannt.
};

class FindHitCache {
public:
    explicit FindHitCache(std::size_t capacity = 100) : capacity_(capacity) {}

    void SetCapacity(std::size_t capacity);
    void Clear() { hits_.clear(); }
    std::size_t Size() const { return hits_.size(); }
    const std::deque<FindHit>& Hits() const { return hits_; }

    // Der naechste Treffer von der Zeile bei `from` aus in Richtung
    // `direction` - nur, wenn er sicher bekannt ist (`from` liegt innerhalb
    // der Folge und dahinter folgt noch ein Eintrag).
    std::optional<FindHit> Next(std::int64_t from, FindDirection direction) const;
    // Ein gecachter Treffer genau bei `fileOffset` (fuer seine Zeilennummer).
    std::optional<FindHit> At(std::int64_t fileOffset) const;

    // Eine Suche ab `from` (nullopt = vom Dateianfang bzw. -ende) in
    // Richtung `direction` hat `hit` gefunden - zwischen beiden liegt also
    // kein Treffer.
    void Record(std::optional<std::int64_t> from, FindDirection direction, const FindHit& hit);

private:
    void Trim(bool dropFront);

    std::size_t capacity_;
    std::deque<FindHit> hits_;  // aufsteigend nach fileOffset, aufeinanderfolgend.
};

// Zahl fuer die Aktivitaetsanzeige: die Zeilennummer ("1,234"), sonst die
// Position relativ zum Ausgangspunkt ("+1,234" bzw. "-1,234") - mit
// Tausendertrennung. `absolute` sagt, welche der beiden es ist.
std::wstring FormatFindPosition(std::uint64_t lineNumber, std::int64_t scanned, FindDirection direction,
                                bool& absolute);
std::wstring GroupDigits(std::uint64_t value);

}  // namespace avtail
