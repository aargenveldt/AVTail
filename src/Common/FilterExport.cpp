#include "FilterExport.h"

#include <algorithm>
#include <cstdio>

#include "FilterCellFormat.h"
#include "FilterLineReader.h"

namespace avtail {

namespace {

constexpr std::size_t kFlushBytes = std::size_t{1} << 20;  // 1 MiB
constexpr std::size_t kExportBatch = 1000;

// Fuer die Spalten: TAB trennt, Zeilenumbrueche beendeten die Zeile.
std::wstring CellText(std::wstring text) {
    std::replace_if(text.begin(), text.end(), [](wchar_t c) { return c == L'\t' || c == L'\r' || c == L'\n'; },
                    L' ');
    return text;
}

std::wstring SystemErrorText(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                            FORMAT_MESSAGE_IGNORE_INSERTS,
                                        nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text = length && buffer ? std::wstring(buffer, length) : std::wstring();
    if (buffer) {
        LocalFree(buffer);
    }
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' ')) {
        text.pop_back();
    }
    return text + L" (" + std::to_wstring(code) + L")";
}

const wchar_t* MarkerKind(FilterExportMarker marker) {
    switch (marker) {
        case FilterExportMarker::Evicted: return L"evicted";
        case FilterExportMarker::Missing: return L"missing";
        case FilterExportMarker::Stopped: return L"stopped";
        case FilterExportMarker::Gap: return L"gap";
    }
    return L"gap";
}

FilterExportMarker MarkerOf(const FilterResultEntry& entry) {
    return entry.filterIndex == kFilterMarkerTailGap ? FilterExportMarker::Gap : FilterExportMarker::Stopped;
}

}  // namespace

FilterExportColumns MakeExportColumns(std::wstring lineTitle, std::wstring timeTitle, std::wstring textTitle,
                                      const std::vector<FilterExpression>& filters, FilterGroupScope scope,
                                      std::size_t maxGroupColumns, bool timeTenths) {
    FilterExportColumns columns;
    columns.lineTitle = std::move(lineTitle);
    columns.timeTitle = std::move(timeTitle);
    columns.textTitle = std::move(textTitle);
    columns.timeTenths = timeTenths;
    const FilterGroupExtractor groups(filters, scope, maxGroupColumns);
    for (const FilterGroupColumn& column : groups.Layout().columns) {
        columns.groupTitles.push_back(column.key);
    }
    return columns;
}

FilterExportEncoding EffectiveExportEncoding(FilterExportFormat format, FilterExportEncoding encoding) {
    return format == FilterExportFormat::JsonLines ? FilterExportEncoding::Utf8 : encoding;
}

std::wstring JsonEscape(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const wchar_t c = text[i];
        switch (c) {
            case L'"': out += L"\\\""; continue;
            case L'\\': out += L"\\\\"; continue;
            case L'\b': out += L"\\b"; continue;
            case L'\f': out += L"\\f"; continue;
            case L'\n': out += L"\\n"; continue;
            case L'\r': out += L"\\r"; continue;
            case L'\t': out += L"\\t"; continue;
            default: break;
        }
        // Ein vollstaendiges Surrogatpaar bleibt (UTF-8 kodiert es als ein
        // Zeichen); ein einzelnes Surrogat wuerde beim Kodieren zu U+FFFD -
        // als Escape bleibt es erhalten und das JSON gueltig.
        const bool high = c >= 0xD800 && c <= 0xDBFF;
        const bool low = c >= 0xDC00 && c <= 0xDFFF;
        if (high && i + 1 < text.size() && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF) {
            out += c;
            out += text[++i];
            continue;
        }
        if (c < 0x20 || high || low) {
            wchar_t buffer[8];
            swprintf_s(buffer, L"\\u%04x", static_cast<unsigned>(c));
            out += buffer;
            continue;
        }
        out += c;
    }
    return out;
}

std::wstring FormatExportHeader(const FilterExportColumns& columns) {
    std::wstring line = CellText(columns.lineTitle) + L'\t' + CellText(columns.timeTitle);
    for (const std::wstring& title : columns.groupTitles) {
        line += L'\t' + CellText(title);
    }
    return line + L'\t' + CellText(columns.textTitle);
}

std::wstring FormatExportHit(FilterExportFormat format, const FilterExportColumns& columns,
                             const FilterResultEntry& entry, const std::wstring& text,
                             const std::vector<std::wstring>& groupCells) {
    switch (format) {
        case FilterExportFormat::Text:
            return text;
        case FilterExportFormat::Columns: {
            // Alle Spalten des Laufs, auch leere - die TABs bleiben erhalten.
            std::wstring line = FormatFilterLineNumber(entry) + L'\t' +
                                FormatFilterTime(entry, /*timeOnly=*/false, columns.timeTenths);
            for (std::size_t g = 0; g < columns.groupTitles.size(); ++g) {
                line += L'\t';
                if (g < groupCells.size()) {
                    line += CellText(groupCells[g]);
                }
            }
            return line + L'\t' + text;
        }
        case FilterExportFormat::JsonLines: {
            std::wstring line = L"{\"type\":\"hit\"";
            if (entry.lineOverflow) {
                line += L",\"lineOverflow\":true";
            } else if (entry.lineNumber != 0) {
                line += L",\"line\":" + std::to_wstring(entry.lineNumber);
                if (entry.lineRelative) {
                    line += L",\"lineRelative\":true";
                }
            }
            const std::wstring time = FormatFilterTimeIso(entry, columns.timeTenths);
            if (!time.empty()) {
                line += L",\"time\":\"" + time + L"\"";
            }
            line += L",\"filter\":" + std::to_wstring(entry.filterIndex + 1);
            std::wstring groups;
            for (std::size_t g = 0; g < columns.groupTitles.size() && g < groupCells.size(); ++g) {
                if (groupCells[g].empty()) {
                    continue;
                }
                groups += (groups.empty() ? L"" : L",") + std::wstring(L"\"") + JsonEscape(columns.groupTitles[g]) +
                          L"\":\"" + JsonEscape(groupCells[g]) + L"\"";
            }
            if (!groups.empty()) {
                line += L",\"groups\":{" + groups + L"}";
            }
            return line + L",\"text\":\"" + JsonEscape(text) + L"\"}";
        }
    }
    return text;
}

std::optional<std::wstring> FormatExportMarker(FilterExportFormat format, FilterExportMarker marker) {
    if (format != FilterExportFormat::JsonLines) {
        return std::nullopt;
    }
    return std::wstring(L"{\"type\":\"marker\",\"kind\":\"") + MarkerKind(marker) + L"\"}";
}

std::string ExportBom(FilterExportEncoding encoding) {
    switch (encoding) {
        case FilterExportEncoding::Utf8Bom: return "\xEF\xBB\xBF";
        case FilterExportEncoding::Utf16LE: return "\xFF\xFE";
        default: return {};
    }
}

std::string EncodeExportText(const std::wstring& text, FilterExportEncoding encoding) {
    if (text.empty()) {
        return {};
    }
    if (encoding == FilterExportEncoding::Utf16LE) {
        std::string bytes(text.size() * 2, '\0');
        for (std::size_t i = 0; i < text.size(); ++i) {
            bytes[2 * i] = static_cast<char>(text[i] & 0xFF);
            bytes[2 * i + 1] = static_cast<char>((text[i] >> 8) & 0xFF);
        }
        return bytes;
    }
    const UINT codePage = encoding == FilterExportEncoding::Ansi ? CP_ACP : CP_UTF8;
    const int length = WideCharToMultiByte(codePage, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                           nullptr, nullptr);
    std::string bytes(static_cast<std::size_t>(std::max(0, length)), '\0');
    if (length > 0) {
        WideCharToMultiByte(codePage, 0, text.data(), static_cast<int>(text.size()), bytes.data(), length, nullptr,
                            nullptr);
    }
    return bytes;
}

FileBom DetectBom(const std::string& firstBytes) {
    if (firstBytes.size() >= 3 && firstBytes.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        return FileBom::Utf8;
    }
    if (firstBytes.size() >= 2 && firstBytes.compare(0, 2, "\xFF\xFE") == 0) {
        return FileBom::Utf16LE;
    }
    if (firstBytes.size() >= 2 && firstBytes.compare(0, 2, "\xFE\xFF") == 0) {
        return FileBom::Utf16BE;
    }
    return FileBom::None;
}

bool AppendEncodingMatches(FileBom bom, bool fileEmpty, FilterExportEncoding encoding) {
    if (fileEmpty) {
        return true;
    }
    switch (bom) {
        case FileBom::Utf16LE: return encoding == FilterExportEncoding::Utf16LE;
        case FileBom::Utf16BE: return false;
        case FileBom::Utf8:
            return encoding == FilterExportEncoding::Utf8 || encoding == FilterExportEncoding::Utf8Bom;
        case FileBom::None:
            // Ohne BOM ist es eine 8-Bit-Datei (UTF-8 oder ANSI) - nur UTF-16
            // passt sicher nicht.
            return encoding != FilterExportEncoding::Utf16LE;
    }
    return true;
}

// ---------------------------------------------------------------------------
// FilterExportWriter
// ---------------------------------------------------------------------------

FilterExportWriter::~FilterExportWriter() {
    Close();
}

bool FilterExportWriter::Fail(const std::wstring& what) {
    error_ = what + L": " + SystemErrorText(GetLastError());
    return false;
}

bool FilterExportWriter::Open(const std::wstring& path, const FilterExportOptions& options,
                              const FilterExportColumns& columns) {
    Close();
    options_ = options;
    options_.encoding = EffectiveExportEncoding(options.format, options.encoding);
    columns_ = columns;
    buffer_.clear();
    hits_ = 0;
    headerWritten_ = false;
    error_.clear();
    // FILE_SHARE_READ: die Datei bleibt waehrenddessen lesbar (auch fuer
    // AVTail selbst).
    file_ = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                        options_.append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file_ == INVALID_HANDLE_VALUE) {
        return Fail(L"open");
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file_, &size)) {
        Fail(L"size");
        Close();
        return false;
    }
    LARGE_INTEGER end{};
    if (!SetFilePointerEx(file_, LARGE_INTEGER{}, &end, FILE_END)) {
        Fail(L"seek");
        Close();
        return false;
    }
    fileSize_ = static_cast<std::uint64_t>(size.QuadPart);
    wasEmpty_ = fileSize_ == 0;
    if (wasEmpty_) {
        buffer_ = ExportBom(options_.encoding);
    }
    return true;
}

bool FilterExportWriter::WriteLine(const std::wstring& line) {
    if (!IsOpen()) {
        return false;
    }
    buffer_ += EncodeExportText(line + L"\r\n", options_.encoding);
    return buffer_.size() < kFlushBytes || Flush();
}

bool FilterExportWriter::WriteHeader(bool force) {
    // Einmal je Datei - Export und Spool rufen es beide; `force` (Spool nach
    // einem Kriterienwechsel) schreibt die neuen Spaltenkoepfe immer.
    if (options_.format != FilterExportFormat::Columns || (!force && (!wasEmpty_ || headerWritten_))) {
        return true;
    }
    headerWritten_ = true;
    return WriteLine(FormatExportHeader(columns_));
}

bool FilterExportWriter::WriteHit(const FilterResultEntry& entry, const std::wstring& text,
                                  const std::vector<std::wstring>& groupCells) {
    ++hits_;
    return WriteLine(FormatExportHit(options_.format, columns_, entry, text, groupCells));
}

bool FilterExportWriter::WriteMarker(FilterExportMarker marker) {
    const std::optional<std::wstring> line = FormatExportMarker(options_.format, marker);
    return !line || WriteLine(*line);
}

bool FilterExportWriter::Flush() {
    if (!IsOpen()) {
        return false;
    }
    std::size_t written = 0;
    while (written < buffer_.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(buffer_.size() - written, kFlushBytes));
        DWORD done = 0;
        if (!WriteFile(file_, buffer_.data() + written, chunk, &done, nullptr) || done == 0) {
            buffer_.erase(0, written);
            fileSize_ += written;
            return Fail(L"write");
        }
        written += done;
    }
    fileSize_ += written;
    buffer_.clear();
    return true;
}

bool FilterExportWriter::Close() {
    if (!IsOpen()) {
        return true;
    }
    const bool ok = Flush();
    CloseHandle(file_);
    file_ = INVALID_HANDLE_VALUE;
    return ok;
}

// ---------------------------------------------------------------------------
// Export der Ergebnisliste
// ---------------------------------------------------------------------------

FilterExportOutcome ExportFilterResults(const LineFilterEngine& engine, const FilterExportSource& source,
                                        FilterExportWriter& writer, FilterExportProgress& progress) {
    // Stand beim Aufruf: Liste, Ende (der letzte Eintrag) und Merker.
    const LineFilterEngine::HitWindow start = engine.CopyWindow(0, 0);
    progress.total = start.totalCount;
    progress.lastOffset.reset();
    if (!writer.WriteHeader()) {
        return FilterExportOutcome::WriteFailed;
    }
    if (start.evictedAtStart && !writer.WriteMarker(FilterExportMarker::Evicted)) {
        return FilterExportOutcome::WriteFailed;
    }
    std::optional<FilterResultEntry> last;
    if (start.totalCount > 0) {
        const LineFilterEngine::HitWindow tail = engine.CopyWindow(start.totalCount - 1, 1);
        if (tail.generation != start.generation || tail.clearCount != start.clearCount) {
            return FilterExportOutcome::ListChanged;
        }
        if (!tail.hits.empty()) {
            last = tail.hits.front();
            progress.lastOffset = last->fileOffset;
        }
    }
    FilterGroupExtractor groups(source.filters, source.groupScope, source.maxGroupColumns);
    FilterLineReader reader(source.sourcePath);
    // Weiter ab dem Offset des zuletzt geschriebenen Eintrags; Eintraege mit
    // genau diesem Offset (ein Marker kann den Offset eines Treffers teilen)
    // werden gezaehlt und uebersprungen.
    std::optional<std::int64_t> cursor;
    std::size_t doneAtCursor = 0;
    std::uint64_t evicted = start.evictedHitCount;
    bool finished = !last;
    while (!finished) {
        if (progress.cancel) {
            return FilterExportOutcome::Cancelled;
        }
        const std::size_t first = cursor ? engine.LowerBound(*cursor) : 0;
        const LineFilterEngine::HitWindow window = engine.CopyWindow(first, kExportBatch + doneAtCursor);
        if (window.generation != start.generation || window.clearCount != start.clearCount) {
            return FilterExportOutcome::ListChanged;
        }
        // Waehrend des Exports schon verdraengt, was noch kommen sollte?
        if (window.evictedHitCount != evicted) {
            evicted = window.evictedHitCount;
            if (window.first == 0 && cursor && !window.hits.empty() && window.hits.front().fileOffset > *cursor &&
                !writer.WriteMarker(FilterExportMarker::Gap)) {
                return FilterExportOutcome::WriteFailed;
            }
        }
        std::vector<FilterResultEntry> batch;
        std::size_t skip = 0;
        for (const FilterResultEntry& entry : window.hits) {
            if (cursor && entry.fileOffset == *cursor && skip < doneAtCursor) {
                ++skip;
                continue;
            }
            if (entry.fileOffset > last->fileOffset) {
                finished = true;
                break;
            }
            batch.push_back(entry);
        }
        if (batch.empty()) {
            break;
        }
        std::vector<FilterResultEntry> hits;
        for (const FilterResultEntry& entry : batch) {
            if (!entry.IsMarker()) {
                hits.push_back(entry);
            }
        }
        FilterLineReader::Result raw = reader.Read(hits);
        std::size_t hitIndex = 0;
        for (const FilterResultEntry& entry : batch) {
            bool ok = true;
            if (entry.IsMarker()) {
                ok = writer.WriteMarker(MarkerOf(entry));
            } else {
                std::wstring text;
                if (hitIndex < raw.lines.size() && !raw.lines[hitIndex].empty()) {
                    TextLine line;
                    line.fileOffset = entry.fileOffset;
                    line.bytes = std::move(raw.lines[hitIndex]);
                    text = DecodeLineText(line, source.decoder);
                }
                ++hitIndex;
                ok = writer.WriteHit(entry, text, groups.Extract(entry.filterIndex, text));
            }
            if (!ok) {
                return FilterExportOutcome::WriteFailed;
            }
            if (cursor && entry.fileOffset == *cursor) {
                ++doneAtCursor;
            } else {
                cursor = entry.fileOffset;
                doneAtCursor = 1;
            }
            ++progress.done;
        }
        if (window.first + window.hits.size() >= window.totalCount) {
            break;  // Ende der Liste.
        }
    }
    if (start.missingAtEnd && !writer.WriteMarker(FilterExportMarker::Missing)) {
        return FilterExportOutcome::WriteFailed;
    }
    return writer.Flush() ? FilterExportOutcome::Done : FilterExportOutcome::WriteFailed;
}

}  // namespace avtail
