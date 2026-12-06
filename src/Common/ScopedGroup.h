#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "FilterProgram.h"
#include "FilterResultStore.h"
#include "Matcher.h"

namespace avtail {

// Auswertung einer Scoped group ([20] Filtergruppen.md, docs/Decisions.md
// #50) - reine Logik, zeilenweise gefuettert, ohne Thread, Datei oder HWND.
// Nicht thread-sicher; der Besitzer (CF-Worker bzw. T-Thread der
// LineFilterEngine) fuettert sie der Reihe nach in Dateireihenfolge.
//
// - Offene Gruppen: jeder Trigger-Fund eroeffnet eine mit eigenen
//   Trigger-Werten; Elemente mit {x:TRIGGER:...} werden je Gruppe kompiliert.
// - Je Zeile ein Eintrag nach Vorrang: allgemeines Element (kleinste
//   Nummer) > Terminator > Trigger ([20] "Ein Fund je Zeile").
// - Ein Trigger-Fund wird erst zum Treffer, wenn seine Gruppe bestaetigt ist
//   (ein allgemeines Element hat getroffen). Bis dahin haelt die Auswertung
//   ihn und alles danach zurueck ([20] "Zurueckhalten bis zur
//   Entscheidung") - die Ausgabe ist nach Offset sortiert und wird nur
//   angehaengt.
class ScopedGroupEvaluator {
public:
    struct Line {
        std::int64_t fileOffset = 0;
        std::uint32_t lineLength = 0;
        std::uint64_t lineNumber = 0;
        std::uint64_t timeUtc = 0;
    };
    struct Output {
        FilterResultEntry entry;  // filterIndex = Index des Elements in der Gruppe.
        std::wstring payload;     // was der Aufrufer zur Zeile mitgab (Spool: Text).
    };
    // [20] "Failsafes": eine offene Gruppe wurde zwangsweise geschlossen.
    struct Abort {
        std::int64_t triggerOffset = 0;
        std::uint64_t triggerLine = 0;
        bool tooManyOpenGroups = false;  // sonst: Hoechstzahl Zeilen erreicht.
        bool confirmed = false;          // die Gruppe hatte schon Treffer.
    };

    // `program` muss eine Scoped group sein (CheckFilterProgram() ohne
    // Befund); `program.macroTime` gesetzt.
    ScopedGroupEvaluator(const FilterProgram& program, const WordBoundaryConfig& boundaries);
    ~ScopedGroupEvaluator();

    ScopedGroupEvaluator(const ScopedGroupEvaluator&) = delete;
    ScopedGroupEvaluator& operator=(const ScopedGroupEvaluator&) = delete;

    // Wertet eine Zeile aus und haengt die nun entschiedenen Treffer an `out`.
    // `payload` wird nur gerufen, wenn die Zeile ein (moeglicher) Eintrag wird.
    void Feed(const Line& line, const std::wstring& text, const std::function<std::wstring()>& payload,
              std::vector<Output>& out);
    // Ende der Auswertung (CF-Ende, Pause mit verpassten Zeilen): offene
    // Gruppen schliessen ohne Abbruchmeldung, unbestaetigte Trigger
    // verwerfen, alles Entschiedene ausgeben.
    void Finish(std::vector<Output>& out);
    // Alles verwerfen (Rollover, Neustart).
    void Reset();
    // Abbrueche seit dem letzten Aufruf.
    std::vector<Abort> TakeAborts();

    std::size_t OpenGroupCount() const { return groups_.size(); }
    std::size_t HeldBackCount() const { return queue_.size(); }
    // Offset des aeltesten zurueckgehaltenen Eintrags.
    std::optional<std::int64_t> OldestHeldOffset() const;

private:
    struct Element;
    struct Group;
    struct Held {
        enum class State { Pending, Hit, Drop };
        Output output;
        State state = State::Pending;
    };

    bool Matches(const Group* group, std::size_t index, const std::wstring& text) const;
    void CloseGroup(Group& group);
    void AbortGroup(Group& group, bool tooManyOpenGroups);
    void Flush(std::vector<Output>& out);
    Held* HeldAt(std::uint64_t serial);

    std::vector<std::unique_ptr<Element>> elements_;
    std::size_t count_ = 0;
    std::size_t terminator_ = 0;  // Index des Terminators, 0 = keiner.
    std::size_t lastGeneral_ = 0;
    std::uint32_t maxLines_ = kDefaultScopedMaxLines;
    std::uint32_t maxOpenGroups_ = kDefaultScopedMaxOpenGroups;
    bool singleOpen_ = false;
    FILETIME macroTime_{};
    std::vector<CompiledMatcher::CaptureGroup> triggerGroups_;
    WordBoundaryClassifier boundaries_;

    std::deque<std::unique_ptr<Group>> groups_;  // in der Reihenfolge ihrer Eroeffnung.
    std::deque<Held> queue_;
    std::uint64_t queueBase_ = 0;  // laufende Nummer von queue_.front().
    std::vector<Abort> aborts_;
};

}  // namespace avtail
