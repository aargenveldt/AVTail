#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace avtail::log {

// Increasing verbosity: Err is the least chatty, Vbs the most. IsEnabled()
// admits a level iff it is no more verbose than the configured minimum.
enum class Level { Err, Wrn, Inf, Dbg, Trc, Vbs };

// Wie die Logdatei gefuehrt wird ([13] "Aktivierung des Diagnose-Loggings").
// Mehrere Instanzen von AVTail duerfen gleichzeitig in dieselbe Datei
// schreiben: jede Zeile wird am Stueck angehaengt, ein benannter Mutex je
// Pfad koordiniert Groessenpruefung und Rotation (docs/Decisions.md #10).
struct Options {
    std::wstring path;  // Voller Pfad; fehlende Verzeichnisse werden angelegt.
    Level minLevel = Level::Inf;
    // Ab dieser Groesse wird rotiert (AVTail.log -> AVTail.1.log ...). Mit
    // 0 Generationen wird die Datei stattdessen geleert.
    std::uint64_t maxSizeBytes = 10ull * 1024 * 1024;
    int generations = 3;
    // Beim Start leeren - nur, wenn keine andere Instanz die Datei offen hat.
    bool overwrite = false;
};

struct InitializeResult {
    bool ok = false;
    DWORD error = ERROR_SUCCESS;     // Bei !ok.
    bool overwriteSkipped = false;   // overwrite verlangt, Datei aber in Benutzung.
};

// Opens/creates the log file (appended unless options.overwrite) and sets
// the minimum level. Closes any previously open log file first. Call before
// any other thread starts logging.
InitializeResult Initialize(const Options& options);

// Kurzform fuer die Smoke-Tests: anhaengen, Standard-Rotation.
bool Initialize(const std::wstring& path, Level minLevel);

// Flushes and closes the log file. Safe to call even without a prior
// Initialize().
void Shutdown();

// Ohne Mutex (atomar) - billig genug fuer jede Logstelle, auch in Schleifen.
bool IsEnabled(Level level);
// true, solange eine Logdatei offen ist (unabhaengig vom Level).
bool IsActive();

// `funcSignature` is expected to be __FUNCTION__ at the call site
// ("Class::Method", or just "Method" for a free function) - split
// internally into the Klasse/Methode fields of the log line. Thread-safe
// (writes are internally serialized, across processes as well).
void Write(Level level, const char* funcSignature, const std::wstring& message);

// Schreibt als INF unabhaengig vom Mindest-Level (die Kopfzeile beim Start).
void WriteAlways(const char* funcSignature, const std::wstring& message);

// Startpuffer ([15] Phase 2, "Start"): Die Konfiguration (und damit die
// Logging-Einstellungen) wird gelesen, bevor das Log laeuft. Zwischen
// BeginStartupBuffer() und EndStartupBuffer() sammelt Write() ohne offene
// Logdatei alle Level (mit Zeitpunkt); EndStartupBuffer(true) schreibt die
// Eintraege ab dem Mindest-Level in die inzwischen offene Datei, sonst
// werden sie verworfen. Hoechstens einige tausend Eintraege.
void BeginStartupBuffer();
void EndStartupBuffer(bool write);

// Name einer Generation: "C:\x\AVTail.log", 2 -> "C:\x\AVTail.2.log"
// (ohne Endung: "C:\x\AVTail.2").
std::wstring GenerationPath(const std::wstring& path, int generation);

// RAII entry/exit tracer for TRC ("Methoden-Ein-/Ausprung"): logs on
// construction and on destruction, so entry/exit can't drift apart on an
// early return or exception. Use via AVTAIL_LOG_TRC_SCOPE() below rather
// than directly.
class TraceScope {
public:
    explicit TraceScope(const char* funcSignature);
    ~TraceScope();

    TraceScope(const TraceScope&) = delete;
    TraceScope& operator=(const TraceScope&) = delete;

private:
    const char* funcSignature_;
    bool enabled_;
};

}  // namespace avtail::log

// Each macro checks IsEnabled() before touching __FUNCTION__ or the message
// expression, so a disabled level costs next to nothing - the common case
// while logging is switched off.
#define AVTAIL_LOG(level, message)                                 \
    do {                                                            \
        if (::avtail::log::IsEnabled(level)) {                      \
            ::avtail::log::Write(level, __FUNCTION__, (message));   \
        }                                                            \
    } while (false)

#define AVTAIL_LOG_ERR(message) AVTAIL_LOG(::avtail::log::Level::Err, message)
#define AVTAIL_LOG_WRN(message) AVTAIL_LOG(::avtail::log::Level::Wrn, message)
#define AVTAIL_LOG_INF(message) AVTAIL_LOG(::avtail::log::Level::Inf, message)
#define AVTAIL_LOG_DBG(message) AVTAIL_LOG(::avtail::log::Level::Dbg, message)
#define AVTAIL_LOG_TRC(message) AVTAIL_LOG(::avtail::log::Level::Trc, message)
#define AVTAIL_LOG_VBS(message) AVTAIL_LOG(::avtail::log::Level::Vbs, message)

#define AVTAIL_CONCAT_INNER(a, b) a##b
#define AVTAIL_CONCAT(a, b) AVTAIL_CONCAT_INNER(a, b)

// Place at the top of a method to log its entry now and its exit whenever
// the method returns (normally or via exception).
#define AVTAIL_LOG_TRC_SCOPE() \
    ::avtail::log::TraceScope AVTAIL_CONCAT(avtailTraceScope_, __LINE__)(__FUNCTION__)
