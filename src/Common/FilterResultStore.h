#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace avtail {

// Zeilen-Filterung ([11] AVTail - Zeilen Filterung.md, docs/Decisions.md
// #20): Ergebnismenge einer Filteroperation. Reine Logik (kein Thread, keine
// Datei, kein HWND) - per Smoke-Test testbar wie ManualWindowPlanner/
// CompiledHighlightRules. Nicht thread-sicher: LineFilterEngine
// serialisiert jeden Zugriff ueber ihren eigenen Mutex.

// Ein Eintrag der Ergebnisliste - bewusst genau 16 Bytes (siehe
// static_assert unten), damit sich die Maximalgroesse der Ergebnisliste
// direkt in eine Trefferzahl umrechnen laesst (Standard 8 MiB / 16 B =
// 524288 Treffer).
struct FilterHit {
    // Offset des Zeileninhalts (Terminator ausgeschlossen) - identisch zu
    // TextLine::fileOffset. Bei einem Marker-Eintrag (filterIndex < 0) die
    // Dateiposition, an der der Marker logisch steht.
    std::int64_t fileOffset = 0;
    // Laenge des Zeileninhalts in Rohbytes (Terminator ausgeschlossen) -
    // durch StreamingTextDecoder's maxLineBytes (Standard 8 MiB) ohnehin
    // weit unter 4 GiB begrenzt. 0 bei Marker-Eintraegen.
    std::uint32_t lineLength = 0;
    // >= 0: 0-basierter Index des Filterausdrucks, der den Treffer lieferte
    // (der erste zutreffende in Listenreihenfolge, [11] "Bewertung der
    // Filterausdruecke"). < 0: Marker, siehe kFilterMarker*.
    std::int16_t filterIndex = 0;
    std::uint16_t reserved = 0;

    bool IsMarker() const { return filterIndex < 0; }
};
static_assert(sizeof(FilterHit) == 16, "FilterHit muss 16 Bytes gross sein (siehe Kommentar)");

// Ein CF-Filtervorgang wurde vom Benutzer gestoppt ([11] "Steuerungs-
// moeglichkeiten": "Sondereintrag in der Ergebnisliste [... = -1]") - steht
// an der Stelle, an der CF angehalten hat; Treffer zwischen dort und dem
// Ende des CF-Bereichs fehlen (Anzeige: Pfeile nach unten).
constexpr std::int16_t kFilterMarkerCfStopped = -1;
// Eine pausierte T-Filterung wurde fortgesetzt - Treffer aus der Pause
// fehlen an dieser Stelle (docs/Decisions.md #20, Ergaenzung zu [11]).
constexpr std::int16_t kFilterMarkerTailGap = -2;

// Welche Teiloperationen eine Filterung umfasst ([11] "Filtermodi").
enum class FilterMode {
    CurrentFile,         // "CF"
    Tail,                // "T"
    CurrentFileAndTail,  // "CF+T"
};

inline bool ModeHasCurrentFile(FilterMode mode) { return mode != FilterMode::Tail; }
inline bool ModeHasTail(FilterMode mode) { return mode != FilterMode::CurrentFile; }

// Page-basierte Ergebnisliste ([11] "Verwaltung der Ergebnismenge",
// docs/Decisions.md #20 "Page-Verwaltung an der Nahtstelle"):
//
// - Alle Pages liegen in EINER dateisortierten Folge. Die ersten
//   `cfPageCount_` Pages gehoeren zum CF-Bereich, der Rest zum T-Bereich.
//   CF schreibt in die letzte CF-Page (neue CF-Pages werden an der
//   Bereichsgrenze eingefuegt - nur Zeiger im deque werden verschoben, nie
//   Treffer kopiert), T in die letzte Page ueberhaupt.
// - Jede Page fuehrt ihren eigenen Fuellstand. Eine beim CF-Ende nur
//   teilweise gefuellte Page bleibt einfach so stehen (kein Umkopieren) -
//   in den Tail-Modi rueckt sie mit der Zeit nach vorne und wird irgendwann
//   regulaer verdraengt.
// - Maximalgroesse: floor(maxBytes / pageBytes) Pages. Im Modus CF+T ist
//   dauerhaft eine Page mehr erlaubt (zwei parallel befuellte, ggf.
//   teilgefuellte Pages - vom Projektverantwortlichen so abgestimmt), der
//   Speicherbedarf ist damit hart auf maxBytes + pageBytes begrenzt.
// - Verdraengt wird immer die erste Page. Wuerde dabei eine T-Page
//   verdraengt, waehrend CF noch offen ist, koennten weitere CF-Treffer nur
//   noch VOR bereits verdraengten Treffern landen - CF wird dann
//   abgebrochen (siehe AppendOutcome::CurrentFileAborted).
class FilterResultStore {
public:
    struct Config {
        std::size_t maxBytes = std::size_t{8} << 20;  // 8 MiB, [11].
        std::size_t pageBytes = 100 * 1024;           // 100 KiB, [11].
    };

    enum class AppendOutcome {
        Stored,
        // Nur CF (Modus CurrentFile): die Ergebnisliste ist voll - der Treffer
        // wurde verworfen, MissingAtEnd() ist jetzt gesetzt, der CF-Bereich
        // geschlossen. Der Aufrufer beendet den CF-Durchlauf ([11]: "endet
        // bei der ersten Fundstelle, nachdem der maximale Speicherplatz [...]
        // ausgenutzt wurde").
        RejectedFull,
        // Tail-Modi: um Platz zu schaffen, haette eine T-Page verdraengt
        // werden muessen, waehrend CF noch offen war - der CF-Bereich ist
        // jetzt geschlossen, der Aufrufer beendet den CF-Durchlauf. Bei
        // AppendTail() wurde der T-Treffer trotzdem gespeichert; bei
        // AppendCurrentFile() wurde der CF-Treffer verworfen.
        CurrentFileAborted,
    };

    explicit FilterResultStore(Config config = {});

    FilterResultStore(const FilterResultStore&) = delete;
    FilterResultStore& operator=(const FilterResultStore&) = delete;

    // Neuer Filtervorgang (Start bzw. Rollover): verwirft alles, setzt beide
    // Merker zurueck, oeffnet den CF-Bereich, wenn `mode` CF enthaelt.
    void Reset(FilterMode mode);
    // Neue Groessen fuer den naechsten Reset() ([14] Konfigurationsoption);
    // verwirft alles wie Reset().
    void Reconfigure(Config config, FilterMode mode);

    // Benutzer loescht die Ergebnisliste ab ([11] "Steuerungsmoeglichkeiten"):
    // verwirft alle Eintraege. Ist der CF-Bereich noch offen, fehlen danach
    // Treffer am Anfang (EvictedAtStart()); MissingAtEnd() wird
    // zurueckgesetzt (die bis dahin fehlenden Treffer am Ende gehoerten zu
    // einer jetzt verworfenen Liste).
    void Clear();

    AppendOutcome AppendCurrentFile(const FilterHit& hit);
    AppendOutcome AppendTail(const FilterHit& hit);

    // CF regulaer beendet oder vom Aufrufer abgebrochen - danach nimmt der
    // CF-Bereich nichts mehr an. Idempotent.
    void CloseCurrentFile();
    bool IsCurrentFileOpen() const { return cfOpen_; }

    // Tail waehrend eines Laufs zuschalten (LineFilterEngine::EnableTail()):
    // ab jetzt gelten die Regeln von CF+T (eine Page mehr, verdraengen statt
    // abweisen). Die Liste bleibt.
    void SwitchToTailMode();
    // Einen regulaer beendeten CF-Bereich wieder oeffnen - nur zulaessig,
    // solange die Liste ausschliesslich CF-Treffer enthaelt (es lief nie T).
    void ReopenCurrentFile();
    // "Ende fehlt" aufheben - die Luecke markiert dann ein Marker in der
    // Liste (T wird nach einer vollen CF-Liste zugeschaltet).
    void ClearMissingAtEnd();

    // Stopp-Marker ans Ende des CF-Bereichs setzen und den Bereich
    // schliessen. Passt der Marker nicht mehr (Liste im Modus CF voll), wird
    // stattdessen MissingAtEnd() gesetzt - gleiche Aussage fuer die Anzeige.
    void MarkCurrentFileStopped(std::int64_t atOffset);

    FilterMode Mode() const { return mode_; }
    bool EvictedAtStart() const { return evictedAtStart_; }
    bool MissingAtEnd() const { return missingAtEnd_; }

    // Lesezugriff (Anzeige, Tests) - Positionen sind 0-basiert relativ zum
    // aktuell ersten gespeicherten Eintrag, verschieben sich also bei
    // Verdraengung und beim Einfuegen von CF-Treffern vor T-Treffern. Ein
    // stabiler Anker ist FilterHit::fileOffset (die Liste ist nach Offset
    // sortiert, siehe LowerBound()).
    std::size_t Count() const { return totalCount_; }
    FilterHit At(std::size_t index) const;
    std::vector<FilterHit> CopyRange(std::size_t first, std::size_t count) const;
    // Position des ersten Eintrags mit fileOffset >= `offset` (Count(), wenn
    // keiner).
    std::size_t LowerBound(std::int64_t offset) const;

    // Diagnose/Tests.
    std::size_t PageCount() const { return pages_.size(); }
    std::size_t CurrentFilePageCount() const { return cfPageCount_; }
    std::size_t EntriesPerPage() const { return entriesPerPage_; }
    std::size_t MaxPages() const { return maxPages_; }
    std::uint64_t EvictedHitCount() const { return evictedHitCount_; }
    // Zaehlt jede Aenderung an der Liste hoch - fuer billige
    // Aenderungserkennung beim Aufrufer (Events/Anzeige).
    std::uint64_t ChangeSerial() const { return changeSerial_; }

private:
    struct Page {
        std::unique_ptr<FilterHit[]> entries;
        std::size_t count = 0;
    };

    std::unique_ptr<Page> NewPage() const;
    std::size_t PageLimit() const;
    void EvictFrontPage();
    // Findet Page-Index und Index innerhalb der Page fuer eine Position.
    void Locate(std::size_t index, std::size_t& pageIndex, std::size_t& inPage) const;

    std::size_t entriesPerPage_;
    std::size_t maxPages_;

    FilterMode mode_ = FilterMode::CurrentFile;
    std::deque<std::unique_ptr<Page>> pages_;
    std::size_t cfPageCount_ = 0;
    bool cfOpen_ = false;
    std::size_t totalCount_ = 0;

    bool evictedAtStart_ = false;
    bool missingAtEnd_ = false;
    std::uint64_t evictedHitCount_ = 0;
    std::uint64_t changeSerial_ = 0;
};

}  // namespace avtail
