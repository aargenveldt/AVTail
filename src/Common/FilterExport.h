#pragma once

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "FilterGroupColumns.h"
#include "FilterResultStore.h"
#include "LineFilterEngine.h"
#include "TextDecoder.h"

namespace avtail {

// Textexport der Filteransicht ([18], docs/Decisions.md #49): Formate,
// Kodierung und das Schreiben einer Datei - ohne Fensterbezug, damit es in
// AVTailSmokeTests geprueft werden kann. Die Auswahl (Dateidialog) und der
// Fortschritt liegen in AVTail.

enum class FilterExportFormat {
    Text,       // nur der Fundtext.
    Columns,    // alle Spalten des Laufs, TAB-getrennt, Kopfzeile in eine neue Datei.
    JsonLines,  // ein JSON-Objekt je Zeile, immer UTF-8.
};

enum class FilterExportEncoding {
    Utf8,     // ohne BOM (Standard).
    Utf8Bom,
    Utf16LE,  // mit BOM.
    Ansi,     // Codepage des Systems (CP_ACP).
};

// Marker der Ergebnisliste ([11]) - nur JSON Lines schreibt sie.
enum class FilterExportMarker {
    Evicted,  // Treffer am Anfang verdraengt.
    Missing,  // Treffer am Ende fehlen (Liste voll).
    Stopped,  // CF vom Benutzer gestoppt.
    Gap,      // Luecke nach einer Tail-Pause bzw. beim Export verdraengt.
};

// BOM am Anfang einer bestehenden Datei.
enum class FileBom { None, Utf8, Utf16LE, Utf16BE };

// Spaltenkoepfe des Laufs: Zeile, Zeit, die Gruppenspalten (in der
// Reihenfolge von FilterGroupExtractor::Extract()), Fundtext.
struct FilterExportColumns {
    std::wstring lineTitle = L"Line";
    std::wstring timeTitle = L"Time";
    std::vector<std::wstring> groupTitles;
    std::wstring textTitle = L"Text";
    bool timeTenths = false;  // Zaehlschritt 100 ms - Zeit mit Zehnteln.
};

// Spaltenkoepfe eines Laufs: die festen Titel plus die Gruppenspalten aus
// denselben Regeln wie die Anzeige (FilterGroupExtractor).
FilterExportColumns MakeExportColumns(std::wstring lineTitle, std::wstring timeTitle, std::wstring textTitle,
                                      const std::vector<FilterExpression>& filters, FilterGroupScope scope,
                                      std::size_t maxGroupColumns, bool timeTenths);

// JSON-Lines erzwingt UTF-8 ([18]: "bei JSON Lines immer UTF-8").
FilterExportEncoding EffectiveExportEncoding(FilterExportFormat format, FilterExportEncoding encoding);

// --- Reine Formatierung (eine Zeile ohne Zeilenende) ---
std::wstring JsonEscape(const std::wstring& text);
std::wstring FormatExportHeader(const FilterExportColumns& columns);
std::wstring FormatExportHit(FilterExportFormat format, const FilterExportColumns& columns,
                             const FilterResultEntry& entry, const std::wstring& text,
                             const std::vector<std::wstring>& groupCells);
// nullopt: das Format schreibt keine Marker (Text, Spalten).
std::optional<std::wstring> FormatExportMarker(FilterExportFormat format, FilterExportMarker marker);

// --- Kodierung ---
std::string ExportBom(FilterExportEncoding encoding);
std::string EncodeExportText(const std::wstring& text, FilterExportEncoding encoding);
FileBom DetectBom(const std::string& firstBytes);
// Passt das Anhaengen mit `encoding` an eine Datei mit `bom`? `fileEmpty`:
// eine leere Datei passt immer.
bool AppendEncodingMatches(FileBom bom, bool fileEmpty, FilterExportEncoding encoding);

struct FilterExportOptions {
    FilterExportFormat format = FilterExportFormat::Text;
    FilterExportEncoding encoding = FilterExportEncoding::Utf8;
    bool append = false;
};

// Schreibt eine Exportdatei: neu (CREATE_ALWAYS) bzw. angehaengt
// (OPEN_ALWAYS, ans Ende); waehrenddessen fuer andere lesbar. Gepuffert, je
// Zeile CRLF. Ein BOM nur in eine neue bzw. leere Datei.
class FilterExportWriter {
public:
    FilterExportWriter() = default;
    ~FilterExportWriter();
    FilterExportWriter(const FilterExportWriter&) = delete;
    FilterExportWriter& operator=(const FilterExportWriter&) = delete;

    bool Open(const std::wstring& path, const FilterExportOptions& options, const FilterExportColumns& columns);
    // Spalten: Kopfzeile, nur wenn die Datei beim Oeffnen leer war und nur
    // einmal; `force`: immer (Spool, neue Spalten nach einem Kriterienwechsel).
    bool WriteHeader(bool force = false);
    // Spool: Spalten eines neuen Laufs (danach WriteHeader(true)).
    void SetColumns(const FilterExportColumns& columns) { columns_ = columns; }
    bool WriteHit(const FilterResultEntry& entry, const std::wstring& text, const std::vector<std::wstring>& groupCells);
    bool WriteMarker(FilterExportMarker marker);
    // Eine fertige Zeile (ohne Zeilenende) - fuer Abschnittsmarken des Spools.
    bool WriteLine(const std::wstring& line);
    bool Flush();
    bool Close();

    bool IsOpen() const { return file_ != INVALID_HANDLE_VALUE; }
    bool WasEmpty() const { return wasEmpty_; }
    std::size_t HitCount() const { return hits_; }
    // Groesse der Datei einschliesslich noch gepufferter Bytes.
    std::uint64_t FileSize() const { return fileSize_ + buffer_.size(); }
    const std::wstring& Error() const { return error_; }
    const FilterExportOptions& Options() const { return options_; }

private:
    bool Fail(const std::wstring& what);

    HANDLE file_ = INVALID_HANDLE_VALUE;
    FilterExportOptions options_;
    FilterExportColumns columns_;
    std::string buffer_;
    std::uint64_t fileSize_ = 0;
    std::size_t hits_ = 0;
    bool wasEmpty_ = true;
    bool headerWritten_ = false;
    std::wstring error_;
};

// --- Export der Ergebnisliste (Momentaufnahme) ---

struct FilterExportProgress {
    std::atomic<bool> cancel{false};
    std::atomic<std::size_t> done{0};
    std::atomic<std::size_t> total{0};
    // Offset des letzten Eintrags der Momentaufnahme (nach dem Export; der
    // Spool laesst danach nur spaetere T-Treffer durch).
    std::optional<std::int64_t> lastOffset;
};

// Was der Export zum Lesen braucht: Spalten des Laufs, Gruppenausdruecke,
// Quelldatei und Kodierung - Kopien, der Export laeuft in einem eigenen
// Thread.
struct FilterExportSource {
    std::wstring sourcePath;
    DecoderConfig decoder;
    std::vector<FilterExpression> filters;
    FilterGroupScope groupScope = FilterGroupScope::AllExpressions;
    std::size_t maxGroupColumns = kDefaultMaxFilterGroupColumns;
};

enum class FilterExportOutcome {
    Done,
    Cancelled,
    ListChanged,  // Rollover, Neustart oder Abloeschen waehrend des Exports.
    WriteFailed,  // Open/Write: siehe FilterExportWriter::Error().
};

// Schreibt die Ergebnisliste von `engine` so, wie sie beim Aufruf ist,
// ueber den (bereits geoeffneten) `writer`. Iteriert nach Datei-Offset -
// stabil gegen Verdraengung am Anfang und gegen CF-Treffer, die vor T-
// Treffern einsortiert werden. Danach eintreffende Treffer gehoeren nicht
// dazu. Von jedem Thread aus aufrufbar (die Engine ist thread-sicher).
FilterExportOutcome ExportFilterResults(const LineFilterEngine& engine, const FilterExportSource& source,
                                        FilterExportWriter& writer, FilterExportProgress& progress);

}  // namespace avtail
