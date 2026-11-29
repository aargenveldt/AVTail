#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

namespace avtail {

// Zeilen-Filterung ([11] AVTail - Zeilen Filterung.md, docs/Decisions.md
// #20): Ergebnismenge einer Filteroperation. Reine Logik (kein Thread, keine
// Datei, kein HWND) - per Smoke-Test testbar wie ManualWindowPlanner/
// CompiledHighlightRules. Nicht thread-sicher: LineFilterEngine
// serialisiert jeden Zugriff ueber ihren eigenen Mutex.

// Grenzen, die sich aus dem Packen von FilterHit ergeben ([16] "Speicherung
// im Ergebnisrecord", docs/Decisions.md #47).
// Hoechstzahl der Ausdruecke einer Filterung (filterIndex 0..126; die
// negativen Werte sind Marker).
constexpr std::size_t kMaxFilterExpressions = 127;
// Hoechstlaenge einer Zeile in Rohbytes (24 Bit). maxLineBytes
// (StreamingTextDecoder) wird darauf begrenzt - die Konfiguration erlaubt
// hoechstens 16 MiB, gerechnet wird mit 16 MiB - 1 Byte.
constexpr std::size_t kMaxFilterLineBytes = (std::size_t{1} << 24) - 1;
// Groesster darstellbarer Datei-Offset (48 Bit, 256 TiB).
constexpr std::int64_t kMaxFilterFileOffset = (std::int64_t{1} << 48) - 1;

// Ein CF-Filtervorgang wurde vom Benutzer gestoppt ([11] "Steuerungs-
// moeglichkeiten": "Sondereintrag in der Ergebnisliste [... = -1]") - steht
// an der Stelle, an der CF angehalten hat; Treffer zwischen dort und dem
// Ende des CF-Bereichs fehlen (Anzeige: Pfeile nach unten).
constexpr int kFilterMarkerCfStopped = -1;
// Eine pausierte T-Filterung wurde fortgesetzt - Treffer aus der Pause
// fehlen an dieser Stelle (docs/Decisions.md #20, Ergaenzung zu [11]).
constexpr int kFilterMarkerTailGap = -2;
// Anker fuer die Zeitstempel ([16] "Anker-Marker"): traegt die volle Zeit,
// ist aber fuer alle Leser unsichtbar (zaehlt nicht, belegt keine Position).
constexpr int kFilterMarkerAnchor = -3;

// Ein Eintrag der Ergebnisliste, wie er gespeichert wird - bewusst genau
// 16 Bytes (siehe static_assert unten), damit sich die Maximalgroesse der
// Ergebnisliste direkt in eine Trefferzahl umrechnen laesst (Standard
// 8 MiB / 16 B = 524288 Treffer). Gepackt in zwei 64-Bit-Woerter ([16]):
//
//   lo: fileOffset (48 Bit) | lineLength Bits 0..15 (16 Bit)
//   hi: lineLength Bits 16..23 (8) | filterIndex (8, mit Vorzeichen) |
//       lineNumber (32) | timeDelta (16)
//
// Ein Anker (filterIndex == kFilterMarkerAnchor) traegt statt Offset und
// Laenge die volle Zeit (FILETIME, UTC) in `lo`.
//
// Gelesen wird die Liste ueber FilterResultEntry - erst der Store kann Zeit und
// Zeilennummer aufloesen (Anker der Page, Basis des T-Bereichs).
struct FilterHit {
    std::uint64_t lo = 0;
    std::uint64_t hi = 0;

    // Werte ausserhalb der Grenzen werden gesaettigt (lineNumber: auf
    // kLineNumberOverflow).
    static FilterHit Make(std::int64_t fileOffset, std::uint32_t lineLength, int filterIndex,
                          std::uint64_t lineNumber = 0, std::uint32_t timeDelta = 0);
    static FilterHit MakeAnchor(std::uint64_t fileTimeUtc);

    std::int64_t FileOffset() const { return static_cast<std::int64_t>(lo & 0xFFFF'FFFF'FFFFull); }
    std::uint32_t LineLength() const {
        return static_cast<std::uint32_t>((lo >> 48) | ((hi & 0xFFull) << 16));
    }
    int FilterIndex() const { return static_cast<std::int8_t>(static_cast<std::uint8_t>((hi >> 8) & 0xFFull)); }
    std::uint32_t LineNumber() const { return static_cast<std::uint32_t>((hi >> 16) & 0xFFFF'FFFFull); }
    std::uint32_t TimeDelta() const { return static_cast<std::uint32_t>(hi >> 48); }
    std::uint64_t AnchorTime() const { return lo; }

    bool IsMarker() const { return FilterIndex() < 0; }
    bool IsAnchor() const { return FilterIndex() == kFilterMarkerAnchor; }

    // Gespeicherte Zeilennummer, die fuer "groesser als 2^32 - 2" steht
    // (Anzeige ">4G").
    static constexpr std::uint32_t kLineNumberOverflow = 0xFFFF'FFFFu;
    static constexpr std::uint32_t kMaxTimeDelta = 0xFFFFu;
};
static_assert(sizeof(FilterHit) == 16, "FilterHit muss 16 Bytes gross sein (siehe Kommentar)");

// Ein Eintrag der Ergebnisliste, wie ihn Engine, Anzeige und Tests lesen
// und anhaengen - ungepackt, mit aufgeloester Zeit und Zeilennummer.
struct FilterResultEntry {
    // Offset des Zeileninhalts (Terminator ausgeschlossen) - identisch zu
    // TextLine::fileOffset. Bei einem Marker-Eintrag (filterIndex < 0) die
    // Dateiposition, an der der Marker logisch steht.
    std::int64_t fileOffset = 0;
    // Laenge des Zeileninhalts in Rohbytes (Terminator ausgeschlossen).
    // 0 bei Marker-Eintraegen.
    std::uint32_t lineLength = 0;
    // >= 0: 0-basierter Index des Filterausdrucks, der den Treffer lieferte
    // (der erste zutreffende in Listenreihenfolge, [11] "Bewertung der
    // Filterausdruecke"). < 0: Marker, siehe kFilterMarker*.
    int filterIndex = 0;
    // Zeilennummer ([16] "Zeilennummer"), 1-basiert; 0 = unbekannt.
    // Beim Anhaengen: CF absolut, T relativ zur Startposition S (1 = erste
    // Zeile ab S). Beim Lesen: absolut, sobald die Basis des T-Bereichs
    // bekannt ist, sonst relativ (lineRelative).
    std::uint64_t lineNumber = 0;
    bool lineRelative = false;
    // Zahl groesser als darstellbar (Anzeige ">4G").
    bool lineOverflow = false;
    // Erkennungszeitpunkt bei "Filter Tail" (FILETIME, UTC, als 64-Bit-Zahl)
    // - beim Lesen auf den Zaehlschritt gerundet; 0 = keiner (CF-Treffer,
    // Marker).
    std::uint64_t timeUtc = 0;

    bool IsMarker() const { return filterIndex < 0; }
};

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
//
// Zeitstempel ([16] "Anker-Marker", docs/Decisions.md #47): jeder T-Treffer
// speichert nur den Abstand (16 Bit, in Zaehlschritten) zum letzten Anker
// seiner Page. Ein Anker wird vor dem ersten T-Treffer einer Page
// geschrieben und, wenn der Abstand nicht mehr passt. Anker sind
// unsichtbar: Count(), Positionen, At()/CopyRange()/LowerBound() kennen sie
// nicht; sie belegen aber Platz in ihrer Page und verschwinden mit ihr.
// Daran erkennt der Store auch, ob ein Eintrag zum T-Bereich gehoert: in
// einer Page stehen CF-Treffer immer vor T-Treffern, und jeder T-Treffer hat
// einen Anker vor sich.
class FilterResultStore {
public:
    struct Config {
        std::size_t maxBytes = std::size_t{8} << 20;  // 8 MiB, [11].
        std::size_t pageBytes = 100 * 1024;           // 100 KiB, [11].
        // Zaehlschritt der Zeitstempel in Millisekunden ([16]: 1 s oder
        // 100 ms).
        std::uint32_t timeStepMs = 1000;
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
    // Merker und die Basis des T-Bereichs zurueck, oeffnet den CF-Bereich,
    // wenn `mode` CF enthaelt.
    void Reset(FilterMode mode);
    // Neue Groessen fuer den naechsten Reset() ([14] Konfigurationsoption);
    // verwirft alles wie Reset().
    void Reconfigure(Config config, FilterMode mode);

    // Benutzer loescht die Ergebnisliste ab ([11] "Steuerungsmoeglichkeiten"):
    // verwirft alle Eintraege. Ist der CF-Bereich noch offen, fehlen danach
    // Treffer am Anfang (EvictedAtStart()); MissingAtEnd() wird
    // zurueckgesetzt (die bis dahin fehlenden Treffer am Ende gehoerten zu
    // einer jetzt verworfenen Liste). Die Basis des T-Bereichs bleibt.
    void Clear();

    // `entry.lineNumber`: CF absolut. Bei AppendTail() relativ zu S;
    // `entry.timeUtc` ist der Erkennungszeitpunkt (Marker: ohne Zeit).
    AppendOutcome AppendCurrentFile(const FilterResultEntry& entry);
    AppendOutcome AppendTail(const FilterResultEntry& entry);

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

    // Basis des T-Bereichs ([16] "Ermittlung"): Zahl der Zeilen vor der
    // Startposition S. Ab dann liefern die Leser fuer T-Treffer "Basis +
    // Abstand"; gespeicherte Eintraege werden nicht umgeschrieben.
    void SetTailLineBase(std::uint64_t linesBeforeStart);
    std::optional<std::uint64_t> TailLineBase() const { return tailLineBase_; }

    FilterMode Mode() const { return mode_; }
    bool EvictedAtStart() const { return evictedAtStart_; }
    bool MissingAtEnd() const { return missingAtEnd_; }
    std::uint32_t TimeStepMs() const { return timeStepMs_; }

    // Lesezugriff (Anzeige, Tests) - Positionen sind 0-basiert relativ zum
    // aktuell ersten gespeicherten Eintrag, verschieben sich also bei
    // Verdraengung und beim Einfuegen von CF-Treffern vor T-Treffern. Ein
    // stabiler Anker ist FilterResultEntry::fileOffset (die Liste ist nach Offset
    // sortiert, siehe LowerBound()). Anker-Marker zaehlen nicht mit.
    std::size_t Count() const { return totalCount_; }
    FilterResultEntry At(std::size_t index) const;
    std::vector<FilterResultEntry> CopyRange(std::size_t first, std::size_t count) const;
    // Position des ersten Eintrags mit fileOffset >= `offset` (Count(), wenn
    // keiner).
    std::size_t LowerBound(std::int64_t offset) const;

    // Diagnose/Tests.
    std::size_t PageCount() const { return pages_.size(); }
    std::size_t CurrentFilePageCount() const { return cfPageCount_; }
    std::size_t EntriesPerPage() const { return entriesPerPage_; }
    std::size_t MaxPages() const { return maxPages_; }
    std::uint64_t EvictedHitCount() const { return evictedHitCount_; }
    std::size_t AnchorCount() const;
    // Zaehlt jede Aenderung an der Liste hoch - fuer billige
    // Aenderungserkennung beim Aufrufer (Events/Anzeige).
    std::uint64_t ChangeSerial() const { return changeSerial_; }

private:
    struct Page {
        std::unique_ptr<FilterHit[]> entries;
        std::size_t count = 0;              // belegte Eintraege inkl. Anker.
        std::vector<std::uint32_t> anchors;  // Positionen der Anker, aufsteigend.

        std::size_t Visible() const { return count - anchors.size(); }
        // Position (im Array) des `visible`-ten sichtbaren Eintrags.
        std::size_t ArrayIndex(std::size_t visible) const;
    };

    std::unique_ptr<Page> NewPage() const;
    std::size_t PageLimit() const;
    void EvictFrontPage();
    // Findet Page-Index und Array-Position fuer eine (sichtbare) Position.
    void Locate(std::size_t index, std::size_t& pageIndex, std::size_t& arrayIndex) const;
    FilterResultEntry Unpack(const Page& page, std::size_t arrayIndex) const;
    // Schafft am Ende der Folge Platz fuer `slots` T-Eintraege (ggf. neue
    // Page, Verdraengung) - true, wenn dabei CF abgebrochen wurde.
    bool EnsureTailRoom(std::size_t slots);
    // Abstand von `timeUtc` zum letzten Anker von `page` in Zaehlschritten,
    // leer, wenn ein neuer Anker noetig ist.
    std::optional<std::uint32_t> DeltaToAnchor(const Page& page, std::uint64_t timeUtc) const;

    std::size_t entriesPerPage_;
    std::size_t maxPages_;
    std::uint32_t timeStepMs_;

    FilterMode mode_ = FilterMode::CurrentFile;
    std::deque<std::unique_ptr<Page>> pages_;
    std::size_t cfPageCount_ = 0;
    bool cfOpen_ = false;
    std::size_t totalCount_ = 0;
    std::optional<std::uint64_t> tailLineBase_;

    bool evictedAtStart_ = false;
    bool missingAtEnd_ = false;
    std::uint64_t evictedHitCount_ = 0;
    std::uint64_t changeSerial_ = 0;
};

}  // namespace avtail
