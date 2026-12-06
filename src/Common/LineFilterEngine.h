#pragma once

#include <chrono>
#include <condition_variable>
#include <deque>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "BytePrefilter.h"
#include "FileViewManager.h"
#include "FilterProgram.h"
#include "FilterResultStore.h"
#include "Matcher.h"
#include "ScopedGroup.h"

namespace avtail {

// Die Filterausdruecke einer Filteroperation, einmalig kompiliert. [11]
// "Bewertung der Filterausdruecke": Auswertung in Listenreihenfolge, Abbruch
// nach dem ersten Fund - innerhalb eines Ausdrucks reicht ebenfalls die
// erste Fundstelle. Nicht thread-sicher (CompiledMatcher/
// WordBoundaryClassifier besitzen je eine PCRE2-match_data) - LineFilterEngine
// haelt deshalb je Thread eine eigene Instanz.
class CompiledFilterList {
public:
    CompiledFilterList(const std::vector<FilterExpression>& filters, const WordBoundaryConfig& wordBoundaries);

    // 0-basierter Index des ersten zutreffenden Ausdrucks, -1 wenn keiner.
    int FirstMatch(const wchar_t* text, std::size_t length) const;
    int FirstMatch(const std::wstring& line) const { return FirstMatch(line.data(), line.size()); }

private:
    std::vector<CompiledMatcher> matchers_;
    std::vector<bool> invert_;
    WordBoundaryClassifier boundaries_;
};

// Zustand einer Teiloperation (CF bzw. T) - siehe [11] "Steuerungs-
// moeglichkeiten".
enum class FilterPhaseState {
    Inactive,  // nicht Teil des aktuellen Modus / noch nie gestartet.
    Running,
    Paused,
    Finished,  // nur CF: Ende erreicht (bzw. Ergebnisliste im Modus CF voll).
    Stopped,   // nur CF: vom Benutzer gestoppt (Stopp-Marker in der Liste).
    Aborted,   // nur CF: im Modus CF+T von T-Treffern verdraengt.
};

struct FilterStatus {
    FilterMode mode = FilterMode::CurrentFile;
    FilterPhaseState currentFile = FilterPhaseState::Inactive;
    FilterPhaseState tail = FilterPhaseState::Inactive;

    // Fortschritt der CF-Suche: erreichte Position und aktuelles Ziel (der
    // 100%-Bezug - im Modus CF die aktuelle Dateigroesse, waechst also mit;
    // im Modus CF+T die Nahtstelle zur T-Suche).
    std::int64_t currentFilePosition = 0;
    std::int64_t currentFileTarget = 0;
    double currentFilePercent = 0.0;

    std::size_t hitCount = 0;
    // [16]: die Zeilennummer bei S ist bekannt (T-Treffer absolut) bzw. der
    // Zaehldurchlauf laeuft gerade.
    bool lineBaseKnown = false;
    bool lineCountRunning = false;
    bool evictedAtStart = false;
    bool missingAtEnd = false;
    std::uint64_t evictedHitCount = 0;
};

// Was sich seit dem letzten Event geaendert hat - mehrere Flags koennen
// gleichzeitig gesetzt sein (Events werden gebuendelt, siehe
// LineFilterEngine's Klassenkommentar). `status` ist immer der komplette,
// aktuelle Stand.
struct FilterEvent {
    FilterStatus status;
    bool listReset = false;             // Start/Rollover/Ablöschen - Anzeige komplett neu aufbauen.
    bool resultsChanged = false;        // neue Treffer/Marker in der Liste.
    bool evicted = false;               // [11]: "Sobald Daten [...] verdraengt werden".
    bool progress = false;              // [11]: CF-Fortschritt.
    bool currentFileFinished = false;   // [11]: "Das Ende einer CF Suche [...] gesondert".
    bool stateChanged = false;          // Start/Pause/Fortsetzen/Stopp/Abbruch.
    // [20] "Failsafes": seit dem letzten Event zwangsweise geschlossene
    // offene Gruppen einer Scoped group (fuer einen zusammengefassten Toast).
    std::size_t scopedGroupsAborted = 0;
};

// Zeilen-Filterung, Phase 1: die Engine mit Verwaltung der Ergebnisliste
// ([11] AVTail - Zeilen Filterung.md, docs/Decisions.md #20).
//
// --- Zwei Datenquellen ---
// - CF ("Current File"): eigener Worker-Thread (niedrige Prioritaet) mit
//   eigenem FileWindow + StreamingTextDecoder, liest die Datei sequenziell ab
//   dem Inhaltsanfang in Bloecken (kCurrentFileChunkBytes) - unabhaengig
//   vom Follow-/Display-Fenster des FileWatchHandler.
// - T ("Tail"): haengt als zweiter Empfaenger am Zeilen-Event-Strom des
//   FileViewManager (SetLineObserver()) und wertet dessen neue Zeilen direkt
//   auf dessen Hintergrund-Thread aus.
//
// --- Nahtstelle CF+T ---
// Beim Start wird T erst mit dem naechsten Zeilen-Event wirksam; die dort
// bestimmte Nahtstelle B (Offset der ersten Zeile, die T sieht) teilt die
// Datei exakt: CF nimmt nur Zeilen vor B, T nur ab B. CF beginnt im Modus
// CF+T erst, wenn B bekannt ist (spaetestens nach einem Poll-Intervall).
//
// --- Rollover ---
// Rotated/TruncatedInPlace im Event-Strom: die gespeicherten Offsets
// beziehen sich auf eine Datei, die es so nicht mehr gibt - die Liste wird
// verworfen (ohne "Anfang fehlt"-Merker: bezogen auf die neue Datei fehlt
// nichts), ein laufendes/pausiertes CF beginnt wieder bei 0, T laeuft in der
// neuen Datei weiter. Ein Generationszaehler verwirft CF-Treffer, die der
// Worker noch aus der alten Datei gelesen hatte.
//
// --- Thread-Vertrag ---
// Alle Steuermethoden und Abfragen sind von jedem Thread aus aufrufbar. Der
// Event-Callback feuert ausschliesslich auf dem Worker-Thread der Engine
// (ein einziger Ausfuehrungskontext, analog zu [04] "Callback-Verhalten") -
// T meldet neue Treffer nur per Weckruf an den Worker. Events werden
// gebuendelt: Zustandswechsel sofort, alles andere hoechstens alle
// kEventInterval.
//
// --- Scoped group ([20], docs/Decisions.md #50) ---
// Der Gruppenzustand entsteht lueckenlos in Dateireihenfolge. Im Modus CF+T
// gibt es deshalb keine Nahtstelle beim Start: CF liest bis zum jeweils
// aktuellen Dateiende, T puffert solange nur die neuen Zeilen. Erreicht CF
// das Ende, wird dort die Nahtstelle gesetzt und der Auswerter samt offener
// Gruppen an T uebergeben; gepufferte Zeilen ab der Nahtstelle wertet T
// zuerst aus. Zurueckgehaltene Eintraege vor der Nahtstelle gehen noch in
// den CF-Bereich (absolute Zeilennummer, ohne Zeit) - er bleibt dafuer
// offen, bis keiner mehr aussteht.
//
// [18] Spool (docs/Decisions.md #49): ein FilterHitSink bekommt die neuen
// T-Treffer samt dekodiertem Text sowie Start und Rollover - in derselben
// Reihenfolge, in der sie in die Liste kommen (gerufen unter dem Lock der
// Engine; der Sink darf daher nur kurz puffern und die Engine nicht rufen).
class FilterHitSink {
public:
    virtual ~FilterHitSink() = default;
    // Neue Filterung (Start()) - `filters` sind die Ausdruecke des Laufs.
    virtual void OnFilterStarted(const std::vector<FilterExpression>& filters) = 0;
    // Rollover bzw. Kuerzen der Datei - die Liste wurde verworfen.
    virtual void OnFileRollover(bool truncated) = 0;
    // Neue T-Eintraege (Treffer und Luecken-Marker) mit ihrem Text (Marker:
    // leer), gleich lang wie `entries`.
    virtual void OnTailEntries(const std::vector<FilterResultEntry>& entries,
                               const std::vector<std::wstring>& texts) = 0;
};

class LineFilterEngine {
public:
    using EventCallback = std::function<void(const FilterEvent&)>;

    // Registriert sich per FileViewManager::SetLineObserver() - muss daher
    // VOR FileViewManager::Start() konstruiert werden, und `fileViewManager`
    // muss die Engine ueberleben (bzw. vor ihr gestoppt werden).
    LineFilterEngine(FileViewManager& fileViewManager, WordBoundaryConfig wordBoundaries = {},
                     FilterResultStore::Config storeConfig = {});
    ~LineFilterEngine();

    LineFilterEngine(const LineFilterEngine&) = delete;
    LineFilterEngine& operator=(const LineFilterEngine&) = delete;

    // Vor der ersten Filterung setzen, danach nicht mehr aendern.
    void SetEventCallback(EventCallback callback);
    // [18] Spool: jederzeit setz- und entfernbar (nullptr). Nach der Rueckkehr
    // von SetHitSink(nullptr) ruft die Engine den alten Sink nicht mehr.
    void SetHitSink(std::shared_ptr<FilterHitSink> sink);
    // Praefix der Logmeldungen (z.B. "[tab 3] "); vor dem ersten Start setzen.
    void SetLogTag(std::wstring tag);

    // Startet eine neue Filterung - eine vorhandene Ergebnisliste wird
    // verworfen. Bei CF+T werden beide Teiloperationen gestartet. Eine leere
    // Filterliste bedeutet "keine Filterung" ([11]) - dann passiert nichts,
    // Rueckgabe false.
    bool Start(FilterMode mode, std::vector<FilterExpression> filters);
    // [20] Mit einem Filterprogramm (List of expressions oder Scoped group).
    // Makros werden einmal beim Start expandiert (program.macroTime, 0 =
    // jetzt). Bei einer Scoped group laufen CF und T nicht parallel: im
    // Modus CF+T liest CF bis zum Dateiende und uebergibt dann nahtlos an T
    // (siehe Klassenkommentar).
    bool Start(FilterMode mode, FilterProgram program);
    // Wortgrenzen und Speicher der Ergebnisliste fuer die naechsten Starts
    // ([14] Konfigurationsoptionen); eine laufende Filterung bleibt dabei.
    void SetConfig(WordBoundaryConfig wordBoundaries, FilterResultStore::Config storeConfig);
    // Zaehldurchlauf ([16] "Zaehldurchlauf") ein/aus - wirkt ab sofort; aus
    // bricht einen laufenden ab.
    void SetLineCountPass(bool enabled);

    // CF-Steuerung - jeweils ohne Wirkung, wenn der Zustand nicht passt.
    void PauseCurrentFile();   // Running -> Paused
    void ResumeCurrentFile();  // Paused -> Running
    void StopCurrentFile();    // Running/Paused -> Stopped (+ Stopp-Marker)

    // T-Steuerung. Waehrend der Pause geschriebene Zeilen werden nicht
    // nachgeholt ([11]); gab es welche, markiert ResumeTail() die Luecke
    // (kFilterMarkerTailGap).
    void PauseTail();
    void ResumeTail();
    // Tail-Filtern endgueltig beenden ([12] Phase 9 "Stopp": "kann dann nicht
    // mehr fortgesetzt werden") - der Zustand wird wieder Inactive.
    void StopTail();
    // Tail waehrend eines Laufs zuschalten ([12] Phase 9, Rueckmeldung zur
    // Pruefung: der Haken "Filter Tail" wirkt sofort). Der Modus wird CF+T,
    // die Liste bleibt. Laeuft CF noch (oder ist pausiert), teilt eine neue
    // Nahtstelle die Datei wie bei einem CF+T-Start - auch wenn CF schon
    // ueber sie hinaus gelesen hat, ohne Luecke und ohne doppelte Treffer.
    // Ist CF regulaer fertig und lief noch nie T, setzt CF an seiner
    // erreichten Position fort, bis zur Nahtstelle. Sonst (gestoppt,
    // abgebrochen, Liste voll, T lief schon) laeuft ab dem naechsten Event
    // nur T weiter, die Liste bleibt (lief T schon bzw. fehlte das Ende: mit
    // Luecken-Marker). false nur, wenn T schon laeuft oder nie eine
    // Filterung gestartet wurde.
    bool EnableTail();

    // Ergebnisliste abloeschen ([11]) - laufende Teiloperationen laufen weiter.
    void ClearResults();

    FilterStatus Status() const;
    std::vector<FilterResultEntry> CopyHits(std::size_t first, std::size_t count) const;
    std::size_t LowerBound(std::int64_t fileOffset) const;
    // [20] Hauptansicht: filterIndex des Treffers der Zeile ab `fileOffset`
    // (Binaersuche in der sortierten Liste) - nullopt, wenn sie keiner ist
    // bzw. er nicht (mehr) in der Liste steht.
    std::optional<int> HitFilterIndexAt(std::int64_t fileOffset) const;

    // Ein Ausschnitt der Ergebnisliste plus Gesamtzahl und beide Merker -
    // alles aus EINEM konsistenten Stand (ein Lock), damit eine Anzeige
    // (FilterResultView, docs/Decisions.md #23) Fenster und Rollbalken nie
    // aus zwei verschiedenen Listenstaenden zusammensetzt.
    struct HitWindow {
        std::size_t first = 0;  // Position von hits[0] (auf totalCount geklemmt).
        std::vector<FilterResultEntry> hits;
        std::size_t totalCount = 0;
        bool evictedAtStart = false;
        bool missingAtEnd = false;
        // [18] Export/Spool: aendert sich `generation` (Start, Rollover) oder
        // `clearCount` (Abloeschen), ist es eine andere Liste;
        // `evictedHitCount` waechst mit jeder Verdraengung am Anfang.
        std::uint64_t generation = 0;
        std::uint64_t clearCount = 0;
        std::uint64_t evictedHitCount = 0;
    };
    HitWindow CopyWindow(std::size_t first, std::size_t count) const;

    // Siehe docs/ToDo.md - Konfigurationskandidaten.
    static constexpr std::size_t kCurrentFileChunkBytes = std::size_t{1} << 20;  // 1 MiB
    static constexpr std::chrono::milliseconds kEventInterval{100};
    // [20] Obergrenze des Puffers bis zur Uebergabe CF -> T.
    static constexpr std::size_t kHandoffBufferBytes = std::size_t{16} << 20;
    // [21] Ansatz 2: ist mehr als jede kPrefilterDensity-te Zeile eines Blocks
    // ein Kandidat, werden die naechsten Bloecke ohne Vorfilter ausgewertet
    // (1, 2, 4 ... hoechstens kPrefilterMaxPauseBlocks, solange es dicht
    // bleibt). Gemessen: bis 47 % Kandidaten ist der Vorfilter schneller, ab
    // etwa 75 % langsamer (requirements/[21], "Umsetzung").
    static constexpr std::size_t kPrefilterDensity = 2;
    static constexpr std::size_t kPrefilterMaxPauseBlocks = 16;

private:
    // Nur fuer den Worker-Thread.
    struct CurrentFileScan {
        std::uint64_t generation = 0;  // fuer welche Generation initialisiert (0 = nie).
        FileWindow window;
        StreamingTextDecoder decoder;
        DecoderConfig config;
        std::unique_ptr<CompiledFilterList> filters;
        // [20] Scoped group statt `filters`; geht bei der Uebergabe an T.
        std::shared_ptr<ScopedGroupEvaluator> scoped;
        std::int64_t position = 0;        // naechstes zu lesendes Byte.
        std::int64_t resumeOffset = 0;    // Beginn der ersten noch nicht abgeschlossenen Zeile.
        // [16]: abgeschlossene Zeilen vor `resumeOffset` - die Zeilennummer
        // der CF-Treffer und, bei Erreichen von S, die Basis des T-Bereichs.
        // Nicht mehr exakt, wenn ein Block ueber eine waehrenddessen gesetzte
        // Nahtstelle hinaus gezaehlt hat (dann liefert der Zaehldurchlauf).
        std::uint64_t lineCount = 0;
        bool lineCountExact = true;
        // Eine Zeile, die vor der Nahtstelle beginnt und dort noch offen ist
        // (einzelnes CR am Ende im Modus CR/LF), endet an der Nahtstelle - sie
        // wurde schon ausgewertet und darf spaeter nicht noch einmal kommen.
        std::int64_t leftoverDoneAt = -1;
        // [21] Ansatz 1: Dekodierpuffer, ueber alle Zeilen wiederverwendet.
        std::wstring text;
        // [21] Ansatz 2: Byte-Vorfilter (nur List of expressions, UTF-8/ANSI);
        // nullptr = keiner. Lagen in einem Block zu viele Zeilen unter den
        // Kandidaten (kPrefilterDensity), laufen die naechsten
        // `prefilterPauseBlocks` Bloecke ohne ihn.
        std::unique_ptr<BytePrefilter> prefilter;
        std::size_t prefilterPauseBlocks = 0;
        std::size_t prefilterNextPause = 1;
    };

    // Zaehldurchlauf ([16]): zaehlt nur die Zeilen von Dateianfang bis S -
    // ohne UTF-16 und ohne Matching, mit derselben Zeilenerkennung wie der
    // Follow-Decoder (Kodierung, Zeilenende, Zerteilung ueberlanger Zeilen).
    struct LineCountScan {
        std::uint64_t generation = 0;  // fuer welche Generation initialisiert (0 = nie).
        FileWindow window;
        StreamingTextDecoder decoder;
        std::int64_t position = 0;
        std::int64_t target = 0;
        std::int64_t unit = 1;  // Code-Einheit der Kodierung.
        std::uint64_t lineCount = 0;
        std::chrono::steady_clock::time_point started{};
    };

    void OnLineChangeEvent(const LineChangeEvent& event);
    void WorkerMain();
    // Ein Block des Zaehldurchlaufs - true, wenn gearbeitet wurde. Aufruf mit
    // gehaltenem `lock`, das zwischendurch freigegeben wird.
    bool ProcessLineCountChunk(std::unique_lock<std::mutex>& lock, LineCountScan& scan);
    bool LineCountPassWanted() const;
    // Startposition S des T-Bereichs festlegen (erste Nahtstelle der
    // Generation) - liegt vor S nichts, ist die Basis sofort 0.
    void SetTailOrigin(std::int64_t origin, std::int64_t contentStart);
    // Zeilen eines Events fuer die relative Nummerierung zaehlen - laeuft
    // auch, waehrend T pausiert oder gestoppt ist.
    std::uint64_t CountTailLine(const TextLine& line);
    // Liest und wertet einen Block aus - true, wenn gearbeitet wurde.
    // Aufruf mit gehaltenem `lock`, das zwischendurch freigegeben wird.
    bool ProcessCurrentFileChunk(std::unique_lock<std::mutex>& lock, CurrentFileScan& scan);
    void PlaceStopMarkerIfPending(CurrentFileScan& scan);
    void MaybeFireEvent(std::unique_lock<std::mutex>& lock, bool force);
    FilterStatus StatusLocked() const;
    // [20] Scoped group: Abbrueche uebernehmen und protokollieren.
    void CollectAborts(ScopedGroupEvaluator& evaluator);
    // [20] Ausgaben des T-Auswerters eintragen (unter dem Lock): vor der
    // Nahtstelle in den noch offenen CF-Bereich, sonst als T-Eintraege.
    // `oldestHeld`: der aelteste noch zurueckgehaltene Offset danach.
    void AppendScopedTail(std::vector<ScopedGroupEvaluator::Output>& outputs,
                          std::optional<std::int64_t> oldestHeld);
    // [20] CF hat im Modus CF+T das Dateiende erreicht: Uebergabe an T.
    // false, wenn sie noch nicht moeglich ist (Puffer unvollstaendig).
    bool HandOffScopedToTail(CurrentFileScan& scan);
    // [20] Zeilen fuer die Uebergabe puffern, solange CF noch aufholt.
    void BufferForHandoff(const std::vector<TextLine>& lines, std::uint64_t detectedUtc);
    // Text einer Zeile fuer die Suche - ohne die Markierung, die
    // DecodeLineText() bei isLeftover/isTruncated anhaengt - in `out`.
    static void DecodeForMatching(const TextLine& line, const DecoderConfig& config, std::wstring& out);

    FileViewManager& fileViewManager_;
    EventCallback eventCallback_;

    mutable std::mutex mutex_;
    std::condition_variable wakeCv_;
    bool shutdown_ = false;

    // --- durch mutex_ geschuetzt ---
    std::shared_ptr<FilterHitSink> hitSink_;  // [18] Spool.
    // Fuer den naechsten Start (SetConfig()) bzw. die laufende Filterung.
    WordBoundaryConfig wordBoundaries_;
    FilterResultStore::Config storeConfig_;
    WordBoundaryConfig runBoundaries_;
    FilterResultStore store_;
    FilterMode mode_ = FilterMode::CurrentFile;
    // [20] Das Programm des Laufs (Makrozeit gesetzt) und die expandierten
    // Ausdruecke (bei einer Scoped group mit Platzhaltern, nur fuer Anzeige
    // und Spool).
    FilterProgram program_;
    std::vector<FilterExpression> filters_;
    // Neu bei jedem Start/Rollover - trennt Ergebnisse alter Durchlaeufe ab.
    std::uint64_t generation_ = 0;
    // Zaehlt ClearResults()-Aufrufe (fuer FilterEvent::listReset).
    std::uint64_t clearCount_ = 0;

    // [16] Zeilennummern: Startposition S des T-Bereichs (erste Nahtstelle
    // der Generation), bis wohin T Zeilen gezaehlt hat und wie viele.
    bool tailOriginKnown_ = false;
    std::int64_t tailOrigin_ = 0;
    std::int64_t tailCountedTo_ = 0;
    std::uint64_t tailLines_ = 0;
    // Spiegel von CurrentFileScan::lineCountExact (fuer LineCountPassWanted()).
    bool currentFileCountExact_ = true;
    bool lineCountPassEnabled_ = true;
    // Clear()/StopTail() beenden den Zaehldurchlauf fuer diese Generation.
    bool lineCountPassCancelled_ = false;
    bool lineCountRunning_ = false;

    // Nur fuer Logmeldungen.
    std::wstring logTag_;
    std::chrono::steady_clock::time_point startTime_{};
    bool evictionLogged_ = false;

    FilterPhaseState currentFileState_ = FilterPhaseState::Inactive;
    bool stopMarkerPending_ = false;
    std::int64_t currentFilePosition_ = 0;
    std::int64_t currentFileTarget_ = 0;

    FilterPhaseState tailState_ = FilterPhaseState::Inactive;
    std::shared_ptr<const CompiledFilterList> tailFilters_;
    // [20] Scoped group: der Auswerter von T - benutzt (auch ausserhalb des
    // Locks) nur vom Thread der Zeilen-Events, ausser waehrend der Uebergabe
    // (dann unter dem Lock vom Worker).
    std::shared_ptr<ScopedGroupEvaluator> tailScoped_;
    // T neu aufsetzen (Pause mit verpassten Zeilen) - erledigt der
    // Event-Thread vor der naechsten Auswertung.
    bool tailScopedRestart_ = false;
    // CF holt im Modus CF+T noch auf; T puffert nur.
    bool scopedHandoffPending_ = false;
    struct BufferedLine {
        TextLine line;
        std::uint64_t detectedUtc = 0;
    };
    std::deque<BufferedLine> handoffBuffer_;
    std::size_t handoffBufferBytes_ = 0;
    // Ende der wegen der Obergrenze verworfenen gepufferten Zeilen.
    std::int64_t handoffDroppedEnd_ = 0;
    // Nach der Uebergabe: der CF-Bereich bleibt offen, solange T noch
    // Eintraege vor der Nahtstelle zurueckhaelt.
    bool scopedCurrentFileHeldOpen_ = false;
    std::size_t pendingAborts_ = 0;
    bool seamKnown_ = false;
    std::int64_t seam_ = 0;
    // Kleinster Offset, den T noch annimmt - schuetzt vor erneut
    // gelieferten Zeilen (z.B. dem synthetischen Loaded nach einem
    // Kodierungswechsel, der das ganze Follow-Fenster neu liefert).
    std::int64_t tailNextOffset_ = 0;
    // Bis wohin CF die Datei ausgewertet hat (Beginn der ersten noch nicht
    // abgeschlossenen Zeile) - die Nahtstelle eines nachtraeglich
    // zugeschalteten T liegt nie davor.
    std::int64_t currentFileResumeOffset_ = 0;
    // T lief in diesem Durchlauf schon einmal (dann darf CF nicht wieder
    // aufgenommen werden - die Liste enthaelt T-Treffer).
    bool tailUsed_ = false;
    // Beim naechsten Event einen Luecken-Marker an die Nahtstelle setzen.
    bool tailGapPending_ = false;
    std::uint64_t tailSkippedLines_ = 0;

    // Stand beim letzten Event - fuer die Aenderungserkennung.
    struct FiredState {
        std::uint64_t generation = 0;
        std::uint64_t clearCount = 0;
        std::uint64_t changeSerial = 0;
        std::uint64_t evictedHitCount = 0;
        bool evictedAtStart = false;
        FilterPhaseState currentFile = FilterPhaseState::Inactive;
        FilterPhaseState tail = FilterPhaseState::Inactive;
        std::int64_t currentFilePosition = 0;
        std::chrono::steady_clock::time_point time{};
    };
    FiredState lastFired_;

    std::thread worker_;
};

}  // namespace avtail
