#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Matcher.h"

namespace avtail {

// Was eine Filterung auswertet ([11], [20] Filtergruppen.md,
// docs/Decisions.md #50): die Ausdruecke einer Filtergruppe samt ihrem Typ.

// Ein Filterausdruck: das Suchkriterium plus "Suchergebnis umkehren"
// ([12] GUI, Phase 9 "Invert match"; [11]). Invertiert trifft der Ausdruck
// eine Zeile, in der das Suchkriterium NICHT vorkommt. Implizit aus einem
// SearchPattern konstruierbar (nicht invertiert).
struct FilterExpression {
    FilterExpression() = default;
    FilterExpression(SearchPattern searchPattern, bool invertMatch = false)  // NOLINT: bewusst implizit.
        : pattern(std::move(searchPattern)), invert(invertMatch) {}
    SearchPattern pattern;
    bool invert = false;
};

// [20] "Definition Filtergruppe".
enum class FilterGroupKind {
    List,    // "List of expressions": der erste zutreffende Ausdruck gewinnt.
    Scoped,  // "Scoped group": Trigger, allgemeine Elemente, optional Terminator.
};

// [20] "Failsafes" - Standardwerte der Konfigurationsoptionen.
constexpr std::uint32_t kDefaultScopedMaxLines = 1000;
constexpr std::uint32_t kDefaultScopedMaxOpenGroups = 20;
constexpr std::uint32_t kMaxScopedMaxLines = 10'000'000;
constexpr std::uint32_t kMaxScopedMaxOpenGroups = 1000;

// Rolle eines Elements einer Scoped group ([20] "Aufbau und Rollen"): das
// erste ist der Trigger, das letzte - wenn gekennzeichnet - der Terminator,
// alle uebrigen sind allgemeine Elemente.
enum class ScopedRole { Trigger, General, Terminator };
ScopedRole ScopedRoleOf(std::size_t index, std::size_t count, bool hasTerminator);
// Anzahl der allgemeinen Elemente einer Scoped group.
std::size_t ScopedGeneralCount(std::size_t count, bool hasTerminator);

struct FilterProgram {
    FilterGroupKind kind = FilterGroupKind::List;
    // Wie eingegeben - ggf. mit Makros ([13]; bei einer Scoped group auch
    // {x:TRIGGER:...}).
    std::vector<FilterExpression> expressions;
    // Nur Scoped group.
    bool hasTerminator = false;
    std::uint32_t maxLines = kDefaultScopedMaxLines;
    bool singleOpen = false;
    std::uint32_t maxOpenGroups = kDefaultScopedMaxOpenGroups;
    // Zeitpunkt fuer DATE/TIMESTAMP ([20]: einmal beim Start des Filters);
    // 0 = beim Start setzen.
    FILETIME macroTime{};

    bool IsScoped() const { return kind == FilterGroupKind::Scoped; }
};

// Bezuege auf Gruppen des Trigger-Ausdrucks ([20] "Werte aus dem Trigger in
// anderen Elementen"): {x:TRIGGER:n}, {x:TRIGGER:name}, Kurzform {x:T:...}.
bool ContainsTriggerReference(const std::wstring& text);

// Prueft die Makros eines Ausdrucks. `trigger`: das Suchkriterium des
// Triggers, wenn Bezuege zulaessig sind (allgemeines Element, Terminator),
// sonst nullptr. Leer, wenn alles passt; sonst eine Meldung (englisch, wie
// die Regex-Fehler) und die Position (0-basiert).
struct MacroProblem {
    std::wstring message;
    std::size_t offset = 0;
};
std::optional<MacroProblem> CheckFilterMacros(const std::wstring& text, const SearchPattern* trigger);

// Prueft eine ganze Filtergruppe vor dem Start bzw. beim Verlassen des
// Bearbeitungsdialogs ([20] "Zusaetzlich bei einer Scoped group"). Leer,
// wenn sie gueltig ist; sonst der Index des Elements (oder npos fuer die
// Gruppe als Ganzes) und die Meldung.
struct ProgramProblem {
    std::size_t index = static_cast<std::size_t>(-1);
    std::wstring message;
};
std::optional<ProgramProblem> CheckFilterProgram(const FilterProgram& program);

// Die Ausdruecke, wie die Anzeige sie fuer das erneute Matching ([16]
// Gruppenspalten, Tooltips) und der Spool verwenden: Makros mit
// `program.macroTime` expandiert; Bezuege auf den Trigger durch die nicht
// erfassende Wildcard "(?:.*?)" ersetzt (Textsuche: leer). Bleibt ein
// Makrofehler, steht der Ausdruck unveraendert da.
std::vector<FilterExpression> DisplayExpressions(const FilterProgram& program);

// Der Text der erfassenden Gruppe `number` (1-basiert) in `regex`, samt
// Klammern - fuer Tooltips der Makrohilfe ([20]); leer, wenn nicht
// ermittelbar.
std::wstring CaptureGroupText(const std::wstring& regex, int number);

// Expandiert die Makros eines Ausdrucks fuer den Lauf. `triggerValue`: die
// Werte zu den Bezuegen (nullptr = Bezuege bleiben unveraendert stehen).
// Bei einem Fehler bleibt der Text unveraendert (und `problem` ist gesetzt).
struct TriggerValues {
    std::vector<std::optional<std::wstring>> byNumber;  // [n] = Gruppe n.
    std::vector<std::pair<std::wstring, int>> names;    // Name -> Nummer.
};
SearchPattern ExpandFilterMacros(const SearchPattern& pattern, const FILETIME& now, const TriggerValues* values,
                                 bool* problem = nullptr);

}  // namespace avtail
