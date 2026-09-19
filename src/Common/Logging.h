#pragma once

#include <string>

namespace avtail::log {

// Increasing verbosity: Err is the least chatty, Vbs the most. IsEnabled()
// admits a level iff it is no more verbose than the configured minimum.
enum class Level { Err, Wrn, Inf, Dbg, Trc, Vbs };

// Opens/creates `path` (appended, not truncated - the log grows across
// program runs) and sets the minimum level that gets written. Closes any
// previously open log file first. Returns false on failure (GetLastError()).
// Call before any other thread starts logging.
bool Initialize(const std::wstring& path, Level minLevel);

// Flushes and closes the log file. Safe to call even without a prior
// Initialize().
void Shutdown();

bool IsEnabled(Level level);

// `funcSignature` is expected to be __FUNCTION__ at the call site
// ("Class::Method", or just "Method" for a free function) - split
// internally into the Klasse/Methode fields of the log line. Thread-safe
// (writes are internally serialized).
void Write(Level level, const char* funcSignature, const std::wstring& message);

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
// until logging is wired up to config/CLI (see docs/Decisions.md).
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
