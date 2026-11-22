#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "Logging.h"

namespace avtail::log {

// Einstellungen des Diagnose-Loggings ([13] "Aktivierung des
// Diagnose-Loggings") - die Bausteine, die Kommandozeile und Registry
// gemeinsam nutzen.

inline constexpr Level kDefaultLevel = Level::Inf;
inline constexpr int kDefaultGenerations = 3;
inline constexpr int kMaxGenerations = 100;
inline constexpr std::uint64_t kDefaultMaxSizeBytes = 10ull * 1024 * 1024;

// "Err", "Wrn", "Inf", "Dbg", "Trc", "Vbs" oder ausgeschrieben ("Error",
// "Warning", "Info", "Debug", "Trace", "Verbose"); ohne Gross-/
// Kleinschreibung, Leerzeichen am Rand werden ignoriert.
std::optional<Level> ParseLevel(const std::wstring& text);

// Kurzname wie im Logging-Modul ("Inf").
const wchar_t* LevelName(Level level);

// Groesse mit optionaler Einheit B, KB, MB, GB (KiB/MiB/GiB, ohne Gross-/
// Kleinschreibung, Leerzeichen zwischen Zahl und Einheit erlaubt), als
// Fliesskommazahl ("1.5MB", "1e3KB"), aufgerundet auf ganze Byte. Ohne
// Einheit Byte. Ungueltig: leer, negativ, 0, nicht endlich, ueber 1 PiB.
std::optional<std::uint64_t> ParseByteSize(const std::wstring& text);

// Ganzzahl >= 0 als Text; ungueltig (auch negativ) = nullopt. Werte ueber
// kMaxGenerations werden auf kMaxGenerations begrenzt.
std::optional<int> ParseGenerations(const std::wstring& text);
// Dasselbe fuer einen Registry-Wert (REG_DWORD).
int ClampGenerations(std::uint64_t value);

}  // namespace avtail::log
