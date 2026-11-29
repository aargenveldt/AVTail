// Smoke-Tests des Textexports der Filteransicht ([18], docs/Decisions.md #49).
#include "SmokeTests.h"

#include <windows.h>

#include <chrono>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "FileViewManager.h"
#include "FilterCellFormat.h"
#include "FilterExport.h"
#include "LineFilterEngine.h"

namespace avtail {

namespace {

void Report(std::vector<std::wstring>& log, bool ok, const std::wstring& what) {
    log.push_back(std::wstring(ok ? L"[PASS] " : L"[FAIL] ") + what);
}

std::wstring TempPath(const wchar_t* name) {
    wchar_t buffer[4096];
    const DWORD length = GetTempPathW(static_cast<DWORD>(std::size(buffer)), buffer);
    return std::wstring(buffer, length) + name;
}

bool WriteBytes(const std::wstring& path, std::string_view content) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const bool ok = content.empty() ||
                    WriteFile(file, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
    CloseHandle(file);
    return ok && written == content.size();
}

std::string ReadBytes(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    std::string content;
    char buffer[65536];
    DWORD read = 0;
    while (ReadFile(file, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
        content.append(buffer, read);
    }
    CloseHandle(file);
    return content;
}

bool WaitUntil(const std::function<bool()>& predicate, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return predicate();
}

FilterResultEntry Entry(std::uint64_t line, int filter, std::uint64_t timeUtc = 0) {
    FilterResultEntry entry;
    entry.fileOffset = 100;
    entry.lineLength = 10;
    entry.filterIndex = filter;
    entry.lineNumber = line;
    entry.timeUtc = timeUtc;
    return entry;
}

}  // namespace

bool RunFilterExportSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const std::wstring& what) {
        Report(log, ok, L"FilterExport: " + what);
        allPassed &= ok;
    };

    // --- JSON-Escaping ---
    {
        const std::wstring input = std::wstring(L"a\"b\\c\td\r\ne") + wchar_t(0x01) + L"\xD83D\xDE00" +
                                   wchar_t(0xD800) + L"x";
        check(JsonEscape(input) == L"a\\\"b\\\\c\\td\\r\\ne\\u0001\xD83D\xDE00\\ud800x",
              L"JSON escaping: quotes, backslash, control characters, surrogate pair kept, lone surrogate escaped");
        check(EncodeExportText(L"\xD83D\xDE00", FilterExportEncoding::Utf8) == "\xF0\x9F\x98\x80",
              L"a character outside the BMP is one 4-byte UTF-8 sequence");
    }

    // --- Formate einer Zeile ---
    {
        FilterExportColumns columns;
        columns.groupTitles = {L"user", L"2.1"};
        FilterResultEntry entry = Entry(123, 1);
        const std::vector<std::wstring> groups{L"a\tb", L""};
        check(FormatExportHit(FilterExportFormat::Text, columns, entry, L"line\ttext", groups) == L"line\ttext",
              L"text only: just the line text");
        check(FormatExportHit(FilterExportFormat::Columns, columns, entry, L"line\ttext", groups) ==
                  L"123\t\ta b\t\tline\ttext",
              L"columns: line, empty time, groups (TAB replaced), empty group, text");
        check(FormatExportHeader(columns) == L"Line\tTime\tuser\t2.1\tText", L"columns: header line");
        check(FormatExportHit(FilterExportFormat::JsonLines, columns, entry, L"say \"hi\"", groups) ==
                  L"{\"type\":\"hit\",\"line\":123,\"filter\":2,\"groups\":{\"user\":\"a\\tb\"},\"text\":\"say \\\"hi\\\"\"}",
              L"JSON Lines: fields without value are omitted, filter 1-based");
        entry.lineRelative = true;
        entry.lineNumber = 5;
        check(FormatExportHit(FilterExportFormat::JsonLines, columns, entry, L"x", {}) ==
                  L"{\"type\":\"hit\",\"line\":5,\"lineRelative\":true,\"filter\":2,\"text\":\"x\"}",
              L"JSON Lines: relative line number");
        entry.lineOverflow = true;
        check(FormatExportHit(FilterExportFormat::Columns, columns, entry, L"x", {}) == L">4G\t\t\t\tx",
              L"columns: overflowing line number, missing group cells stay empty");
        check(!FormatExportMarker(FilterExportFormat::Text, FilterExportMarker::Gap) &&
                  !FormatExportMarker(FilterExportFormat::Columns, FilterExportMarker::Gap) &&
                  FormatExportMarker(FilterExportFormat::JsonLines, FilterExportMarker::Evicted) ==
                      std::wstring(L"{\"type\":\"marker\",\"kind\":\"evicted\"}"),
              L"markers only in JSON Lines");
    }

    // --- Zeit: ISO mit Abstand zu UTC, passend zur Anzeige ---
    {
        SYSTEMTIME utc{2026, 11, 0, 29, 13, 3, 12, 400};
        FILETIME file{};
        SystemTimeToFileTime(&utc, &file);
        const std::uint64_t time = (static_cast<std::uint64_t>(file.dwHighDateTime) << 32) | file.dwLowDateTime;
        const FilterResultEntry entry = Entry(1, 0, time);
        const std::wstring display = FormatFilterTime(entry, false, true);
        const std::wstring iso = FormatFilterTimeIso(entry, true);
        TIME_ZONE_INFORMATION zone{};
        GetTimeZoneInformation(&zone);
        check(iso.size() == 27 && iso.substr(0, 10) == display.substr(0, 10) && iso[10] == L'T' &&
                  iso.substr(11, 10) == display.substr(11, 10) && (iso[21] == L'+' || iso[21] == L'-'),
              L"ISO time matches the displayed local time plus offset (" + iso + L")");
        check(FormatFilterTimeIso(Entry(1, 0), true).empty(), L"no time stamp - no ISO time");
    }

    // --- Kodierung und BOM ---
    {
        check(EncodeExportText(L"\x00E4", FilterExportEncoding::Utf16LE) == std::string("\xE4\x00", 2) &&
                  EncodeExportText(L"\x00E4", FilterExportEncoding::Utf8) == "\xC3\xA4",
              L"UTF-16 LE and UTF-8 encoding");
        check(ExportBom(FilterExportEncoding::Utf8).empty() && ExportBom(FilterExportEncoding::Utf8Bom) == "\xEF\xBB\xBF" &&
                  ExportBom(FilterExportEncoding::Utf16LE) == "\xFF\xFE" && ExportBom(FilterExportEncoding::Ansi).empty(),
              L"BOM per encoding");
        check(DetectBom("\xEF\xBB\xBFx") == FileBom::Utf8 && DetectBom("\xFF\xFEx") == FileBom::Utf16LE &&
                  DetectBom("\xFE\xFF") == FileBom::Utf16BE && DetectBom("ab") == FileBom::None,
              L"BOM detection");
        check(AppendEncodingMatches(FileBom::None, true, FilterExportEncoding::Utf16LE) &&
                  !AppendEncodingMatches(FileBom::None, false, FilterExportEncoding::Utf16LE) &&
                  AppendEncodingMatches(FileBom::Utf8, false, FilterExportEncoding::Utf8Bom) &&
                  !AppendEncodingMatches(FileBom::Utf8, false, FilterExportEncoding::Ansi) &&
                  !AppendEncodingMatches(FileBom::Utf16LE, false, FilterExportEncoding::Utf8) &&
                  AppendEncodingMatches(FileBom::Utf16LE, false, FilterExportEncoding::Utf16LE),
              L"append: encoding against the BOM of the existing file");
        check(EffectiveExportEncoding(FilterExportFormat::JsonLines, FilterExportEncoding::Utf16LE) ==
                  FilterExportEncoding::Utf8,
              L"JSON Lines is always UTF-8");
    }

    // --- Writer: neu, anhaengen, Kopfzeile nur in eine leere Datei ---
    const std::wstring out = TempPath(L"AVTail_FilterExport_SmokeTest.tsv");
    {
        FilterExportColumns columns;
        FilterExportOptions options;
        options.format = FilterExportFormat::Columns;
        options.encoding = FilterExportEncoding::Utf16LE;
        {
            FilterExportWriter writer;
            const bool opened = writer.Open(out, options, columns);
            writer.WriteHeader();
            writer.WriteHit(Entry(1, 0), L"one", {});
            check(opened && writer.Close() && writer.HitCount() == 1, L"writer: new file");
        }
        options.append = true;
        {
            FilterExportWriter writer;
            writer.Open(out, options, columns);
            writer.WriteHeader();
            writer.WriteHit(Entry(2, 0), L"two", {});
            check(!writer.WasEmpty() && writer.Close(), L"writer: append to an existing file");
        }
        const std::string expected = ExportBom(FilterExportEncoding::Utf16LE) +
                                     EncodeExportText(L"Line\tTime\tText\r\n1\t\tone\r\n2\t\ttwo\r\n",
                                                      FilterExportEncoding::Utf16LE);
        check(ReadBytes(out) == expected, L"writer: one BOM, header only once, CRLF");
        options.append = false;
        options.encoding = FilterExportEncoding::Utf8;
        {
            FilterExportWriter writer;
            writer.Open(out, options, columns);
            writer.WriteHit(Entry(3, 0), L"three", {});
            writer.Close();
        }
        check(ReadBytes(out) == "3\t\tthree\r\n", L"writer: overwrite replaces the content");
        DeleteFileW(out.c_str());
    }

    // --- Export der Ergebnisliste einer Datei (CF) ---
    const std::wstring source = TempPath(L"AVTail_FilterExport_Source.tmp");
    {
        std::string content;
        for (int i = 1; i <= 3000; ++i) {
            content += (i % 3 == 0 ? "ERROR id=" : "info id=") + std::to_string(i) + "\n";
        }
        WriteBytes(source, content);
        EncodingConfig encoding;
        encoding.mode = EncodingConfig::Mode::Static;
        encoding.staticEncoding = Encoding::Utf8;
        FileViewManager manager(source, encoding, LineEndingMode::Lf, std::chrono::milliseconds(10), 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        const std::vector<FilterExpression> filters{
            SearchPattern{SearchMode::Regex, L"ERROR id=(?<id>\\d+)", false, false}};
        engine.Start(FilterMode::CurrentFile, filters);
        const bool finished = WaitUntil([&] { return engine.Status().currentFile == FilterPhaseState::Finished; },
                                        std::chrono::milliseconds(10000));
        FilterExportSource exportSource;
        exportSource.sourcePath = source;
        exportSource.decoder = manager.CurrentDecoderConfig();
        exportSource.filters = filters;
        FilterExportColumns columns;
        columns.groupTitles = {L"id"};
        FilterExportOptions options;
        options.format = FilterExportFormat::JsonLines;
        FilterExportWriter writer;
        writer.Open(out, options, columns);
        FilterExportProgress progress;
        const FilterExportOutcome outcome = ExportFilterResults(engine, exportSource, writer, progress);
        writer.Close();
        const std::string text = ReadBytes(out);
        std::size_t lines = 0;
        for (char c : text) {
            lines += c == '\n' ? 1 : 0;
        }
        check(finished && outcome == FilterExportOutcome::Done && lines == 1000 && progress.done == 1000 &&
                  text.find("{\"type\":\"hit\",\"line\":3,\"filter\":1,\"groups\":{\"id\":\"3\"},\"text\":\"ERROR id=3\"}\r\n") == 0 &&
                  text.find("\"text\":\"ERROR id=3000\"}\r\n") != std::string::npos,
              L"export of a CF result list: every hit once, in file order, with group column (" +
                  std::to_wstring(lines) + L" lines)");
        progress.cancel = true;
        FilterExportWriter cancelled;
        cancelled.Open(out, options, columns);
        check(ExportFilterResults(engine, exportSource, cancelled, progress) == FilterExportOutcome::Cancelled,
              L"export can be cancelled");
        cancelled.Close();
        manager.Stop();
    }
    DeleteFileW(out.c_str());
    DeleteFileW(source.c_str());
    return allPassed;
}

}  // namespace avtail
