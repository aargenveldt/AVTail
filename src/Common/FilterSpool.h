#pragma once

#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "FilterExport.h"
#include "FilterGroupColumns.h"
#include "LineFilterEngine.h"

namespace avtail {

// Spool der Filteransicht ([18] Phase 2, docs/Decisions.md #49): schreibt
// neue T-Treffer laufend in eine Datei - ueber Rollover und Wechsel der
// Filterkriterien hinweg, mit Abschnittsmarken und Sicherungen. Ohne
// Fensterbezug (AVTailSmokeTests).
//
// Die Treffer kommen als FilterHitSink direkt von der Engine, mit Text -
// nichts muss nachgelesen werden (die Datei kann nach einem Rollover schon
// eine andere sein), und die Grenze der Ergebnisliste spielt keine Rolle.
// Ein eigener Thread schreibt; die Engine puffert nur in die Warteschlange.

struct FilterSpoolLimits {
    std::uint64_t maxFileBytes = std::uint64_t{100} << 20;           // 100 MiB.
    std::uint64_t maxDurationMs = std::uint64_t{24} * 3600 * 1000;  // 24 h; 0 = ohne Grenze.
    std::uint64_t minFreeBytes = std::uint64_t{10240} << 20;         // 10 GiB; 0 = keine Pruefung.
};

// Warum ein Spool endet.
enum class FilterSpoolStop {
    None,        // laeuft noch bzw. nie gestartet.
    User,
    TabClosed,
    MaxSize,
    MaxDuration,
    LowDisk,
    WriteError,
};
// Schluessel fuer JSON ("user", "maxSize", ...).
std::wstring FilterSpoolStopKey(FilterSpoolStop reason);
// Englischer Text fuer die Abschnittsmarke in Text/Spalten.
std::wstring FilterSpoolStopText(FilterSpoolStop reason);

enum class FilterSpoolEvent {
    Start,
    Filter,     // neue Filterkriterien.
    Rotated,    // Rollover der ueberwachten Datei.
    Truncated,  // Kuerzen der ueberwachten Datei.
    Encoding,   // Kodierung des Tabs gewechselt.
    Lost,       // Treffer verloren - der Spool kam nicht mit.
    Stop,
};

struct FilterSpoolSection {
    FilterSpoolEvent event = FilterSpoolEvent::Start;
    std::uint64_t timeUtc = 0;              // FILETIME-Ticks (UTC).
    std::wstring file;                      // Start: die ueberwachte Datei.
    std::vector<FilterExpression> filters;  // Start, Filter.
    std::wstring encoding;                  // Encoding.
    FilterSpoolStop reason = FilterSpoolStop::None;  // Stop.
    std::uint64_t count = 0;                // Stop: geschriebene, Lost: verlorene Treffer.
};

// Eine Abschnittsmarke als Zeile (ohne Zeilenende): Text/Spalten
// "--- AVTail <Zeit>: <Ereignis> ---", JSON Lines {"type":"section",...}
// bzw. fuer Lost {"type":"marker","kind":"gap","lost":N}.
std::wstring FormatSpoolSection(FilterExportFormat format, const FilterSpoolSection& section);

struct FilterSpoolConfig {
    std::wstring path;
    FilterExportOptions options;
    // Feste Spaltentitel (Spalten-Format); die Gruppenspalten folgen dem Lauf.
    std::wstring lineTitle = L"Line";
    std::wstring timeTitle = L"Time";
    std::wstring textTitle = L"Text";
    // Ueberwachte Datei, Kodierung, Ausdruecke und Gruppenregeln des
    // laufenden Filters - fuer "Write current results first" und die
    // Gruppenspalten.
    FilterExportSource source;
    bool timeTenths = false;
    FilterSpoolLimits limits;
    bool writeCurrentFirst = false;
};

struct FilterSpoolStatus {
    bool running = false;
    FilterSpoolStop stop = FilterSpoolStop::None;
    std::wstring error;            // WriteError/LowDisk: Einzelheiten.
    std::uint64_t fileSize = 0;
    std::uint64_t hits = 0;        // geschriebene Treffer.
    std::uint64_t lostHits = 0;
    std::uint64_t startedTick = 0; // GetTickCount64() beim Start.
};

class FilterSpool : public FilterHitSink, public std::enable_shared_from_this<FilterSpool> {
public:
    // Feuert auf dem Spool-Thread nach jedem geschriebenen Block und beim
    // Ende - nur kurz (PostMessage).
    using NotifyCallback = std::function<void()>;

    // Nur per std::make_shared (Start() meldet shared_from_this() an).
    FilterSpool(FilterSpoolConfig config, NotifyCallback notify);
    ~FilterSpool() override;
    FilterSpool(const FilterSpool&) = delete;
    FilterSpool& operator=(const FilterSpool&) = delete;

    // Prueft den freien Platz, oeffnet die Datei, schreibt Kopfzeile (Spalten,
    // leere Datei) und Startmarke, meldet sich bei `engine` als Sink an und
    // startet den Thread. `engine` nullptr: ohne Engine (Tests) - dann gibt
    // es auch keine Momentaufnahme. false: Status().stop/.error sagen warum.
    bool Start(LineFilterEngine* engine);
    // Meldet sich ab, schreibt was noch wartet, die Abschlussmarke und
    // schliesst. Ohne Wirkung, wenn der Spool schon von selbst endete.
    void Stop(FilterSpoolStop reason);

    // Gruppenregeln und Zeitaufloesung des naechsten Laufs - vor
    // LineFilterEngine::Start() (OnFilterStarted() uebernimmt sie).
    void SetNextRun(FilterGroupScope scope, std::size_t maxGroupColumns, bool timeTenths);
    void OnEncodingChanged(std::wstring encodingName);

    FilterSpoolStatus Status() const;
    const std::wstring& Path() const { return config_.path; }
    const FilterSpoolConfig& Config() const { return config_; }

    // FilterHitSink - unter dem Lock der Engine.
    void OnFilterStarted(const std::vector<FilterExpression>& filters) override;
    void OnFileRollover(bool truncated) override;
    void OnTailEntries(const std::vector<FilterResultEntry>& entries,
                       const std::vector<std::wstring>& texts) override;

    // Siehe docs/ToDo.md - Konfigurationskandidaten.
    static constexpr std::size_t kMaxQueuedEntries = 100000;
    static constexpr DWORD kCheckIntervalMs = 1000;
    static constexpr int kDiskCheckEvery = 5;  // freier Platz alle 5 Pruefungen.

private:
    struct Item {
        enum class Kind { Entries, Filter, Rollover, Encoding } kind = Kind::Entries;
        std::vector<FilterResultEntry> entries;
        std::vector<std::wstring> texts;
        std::vector<FilterExpression> filters;
        FilterGroupScope scope = FilterGroupScope::AllExpressions;
        std::size_t maxGroupColumns = kDefaultMaxFilterGroupColumns;
        bool timeTenths = false;
        bool truncated = false;
        std::wstring encoding;
    };

    void Push(Item item);
    // `engine`: nur fuer die Momentaufnahme (Stop() wartet auf den Thread).
    void Main(LineFilterEngine* engine);
    // false: der Spool endet (`autoStop_` gesetzt).
    bool Process(Item& item);
    bool WriteSection(FilterSpoolSection section);
    bool AfterWrite();  // Groessengrenze.
    bool CheckLimits(bool checkDisk);
    void Finish(FilterSpoolStop reason);
    void PublishStatus();
    static std::uint64_t NowUtc();

    const FilterSpoolConfig config_;
    NotifyCallback notify_;
    LineFilterEngine* engine_ = nullptr;

    // --- nur fuer den Spool-Thread (bzw. Start() vor dem Thread) ---
    FilterExportWriter writer_;
    std::unique_ptr<FilterGroupExtractor> groups_;
    bool timeTenths_ = false;
    std::optional<std::int64_t> dedupeUntil_;  // nach der Momentaufnahme.
    FilterSpoolStop autoStop_ = FilterSpoolStop::None;
    std::wstring autoError_;
    int checks_ = 0;

    // --- durch mutex_ geschuetzt ---
    mutable std::mutex mutex_;
    std::condition_variable wakeCv_;
    std::deque<Item> queue_;
    std::size_t queuedEntries_ = 0;
    std::uint64_t lostPending_ = 0;
    bool stopRequested_ = false;
    FilterSpoolStop requestedReason_ = FilterSpoolStop::None;
    FilterGroupScope nextScope_ = FilterGroupScope::AllExpressions;
    std::size_t nextMaxGroupColumns_ = kDefaultMaxFilterGroupColumns;
    bool nextTimeTenths_ = false;
    FilterSpoolStatus status_;

    FilterExportProgress snapshot_;  // "Write current results first" (cancel: Stop()).
    std::thread thread_;
};

}  // namespace avtail
