// Smoke-Tests des Spools der Filteransicht ([18] Phase 2, docs/Decisions.md #49).
#include "SmokeTests.h"

#include <windows.h>

#include <chrono>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "FileViewManager.h"
#include "FilterExport.h"
#include "FilterSpool.h"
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

bool WriteBytes(const std::wstring& path, std::string_view content, bool append = false) {
    HANDLE file = CreateFileW(path.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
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

std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find("\r\n", start);
        if (end == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 2;
    }
    return lines;
}

bool StartsWith(const std::string& text, std::string_view prefix) { return text.rfind(prefix, 0) == 0; }
bool Contains(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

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

FilterResultEntry Hit(std::int64_t offset, std::uint64_t line) {
    FilterResultEntry entry;
    entry.fileOffset = offset;
    entry.lineLength = 10;
    entry.filterIndex = 0;
    entry.lineNumber = line;
    return entry;
}

FilterSpoolConfig BaseConfig(const std::wstring& path, FilterExportFormat format) {
    FilterSpoolConfig config;
    config.path = path;
    config.options.format = format;
    config.options.append = false;
    config.source.sourcePath = L"C:\\logs\\app.log";
    config.source.filters = {SearchPattern{SearchMode::PlainText, L"ERROR", true, false}};
    config.limits.minFreeBytes = 0;
    return config;
}

}  // namespace

bool RunFilterSpoolSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const std::wstring& what) {
        Report(log, ok, L"FilterSpool: " + what);
        allPassed &= ok;
    };

    // --- Abschnittsmarken ---
    {
        FilterSpoolSection start;
        start.event = FilterSpoolEvent::Start;
        start.timeUtc = 133000000000000000ULL;
        start.file = L"C:\\logs\\app.log";
        start.filters = {SearchPattern{SearchMode::Regex, L"a\tb", true, false}, FilterExpression(SearchPattern{}, true)};
        const std::wstring text = FormatSpoolSection(FilterExportFormat::Text, start);
        check(text.rfind(L"--- AVTail ", 0) == 0 && text.size() > 4 && text.substr(text.size() - 4) == L" ---" &&
                  text.find(L"spool started, file C:\\logs\\app.log, filter #1 \"a b\" (regex, ignore case), #2 \"\" (invert)") !=
                      std::wstring::npos,
              L"text section mark: start with file and expressions, TAB replaced");
        const std::wstring json = FormatSpoolSection(FilterExportFormat::JsonLines, start);
        check(json.rfind(L"{\"type\":\"section\",\"event\":\"start\",\"time\":\"", 0) == 0 &&
                  json.find(L"\"file\":\"C:\\\\logs\\\\app.log\",\"filters\":[{\"pattern\":\"a\\tb\",\"regex\":true,"
                            L"\"ignoreCase\":true,\"wholeWord\":false,\"invert\":false},") != std::wstring::npos,
              L"JSON section mark: start");
        FilterSpoolSection stop;
        stop.event = FilterSpoolEvent::Stop;
        stop.reason = FilterSpoolStop::MaxSize;
        stop.count = 7;
        check(FormatSpoolSection(FilterExportFormat::JsonLines, stop).find(L"\"event\":\"stop\"") != std::wstring::npos &&
                  FormatSpoolSection(FilterExportFormat::JsonLines, stop).find(L"\"reason\":\"maxSize\",\"hits\":7}") !=
                      std::wstring::npos &&
                  FormatSpoolSection(FilterExportFormat::Columns, stop).find(L"spool stopped (maximum file size reached), 7 hit(s) written") !=
                      std::wstring::npos,
              L"section mark: stop with reason and count");
        FilterSpoolSection lost;
        lost.event = FilterSpoolEvent::Lost;
        lost.count = 3;
        check(FormatSpoolSection(FilterExportFormat::JsonLines, lost).rfind(L"{\"type\":\"marker\",\"kind\":\"gap\"", 0) == 0,
              L"JSON: lost hits are a gap marker");
    }

    const std::wstring out = TempPath(L"AVTail_FilterSpool_Out.tmp");

    // --- Ablauf ohne Engine: Treffer, Rollover, Kriterienwechsel, Stopp ---
    {
        auto spool = std::make_shared<FilterSpool>(BaseConfig(out, FilterExportFormat::Text), nullptr);
        const bool started = spool->Start(nullptr);
        spool->OnTailEntries({Hit(0, 1), Hit(20, 2)}, {L"ERROR one", L"ERROR two"});
        spool->OnFileRollover(false);
        spool->OnFilterStarted({SearchPattern{SearchMode::PlainText, L"WARN", false, false}});
        FilterResultEntry gap;
        gap.fileOffset = 5;
        gap.filterIndex = kFilterMarkerTailGap;
        spool->OnTailEntries({gap, Hit(10, 1)}, {L"", L"WARN three"});
        spool->OnEncodingChanged(L"UTF-16 LE");
        spool->Stop(FilterSpoolStop::User);
        spool->OnTailEntries({Hit(30, 9)}, {L"ERROR late"});  // nach dem Stopp: verworfen.
        const std::vector<std::string> lines = Lines(ReadBytes(out));
        const FilterSpoolStatus status = spool->Status();
        check(started && lines.size() == 8 && StartsWith(lines[0], "--- AVTail ") &&
                  Contains(lines[0], "spool started, file C:\\logs\\app.log, filter #1 \"ERROR\" (ignore case)") &&
                  lines[1] == "ERROR one" && lines[2] == "ERROR two" && Contains(lines[3], ": file rotated ---") &&
                  Contains(lines[4], ": filter changed to #1 \"WARN\" ---") && lines[5] == "WARN three" &&
                  Contains(lines[6], ": encoding changed to UTF-16 LE ---") &&
                  Contains(lines[7], "spool stopped (by the user), 3 hit(s) written ---"),
              L"text spool: hits, rollover, filter change, encoding, stop mark (" + std::to_wstring(lines.size()) +
                  L" lines)");
        check(!status.running && status.stop == FilterSpoolStop::User && status.hits == 3,
              L"status after stop: not running, reason user, 3 hits");
    }

    // --- JSON Lines: Luecken-Marker und Abschnitte als Objekte ---
    {
        auto spool = std::make_shared<FilterSpool>(BaseConfig(out, FilterExportFormat::JsonLines), nullptr);
        spool->Start(nullptr);
        FilterResultEntry gap;
        gap.fileOffset = 5;
        gap.filterIndex = kFilterMarkerTailGap;
        spool->OnTailEntries({gap, Hit(10, 4)}, {L"", L"ERROR \"x\""});
        spool->OnFileRollover(true);
        spool->Stop(FilterSpoolStop::TabClosed);
        const std::vector<std::string> lines = Lines(ReadBytes(out));
        check(lines.size() == 5 && StartsWith(lines[0], "{\"type\":\"section\",\"event\":\"start\"") &&
                  lines[1] == "{\"type\":\"marker\",\"kind\":\"gap\"}" &&
                  lines[2] == "{\"type\":\"hit\",\"line\":4,\"filter\":1,\"text\":\"ERROR \\\"x\\\"\"}" &&
                  Contains(lines[3], "\"event\":\"rollover\"") && Contains(lines[3], "\"kind\":\"truncated\"") &&
                  Contains(lines[4], "\"reason\":\"tabClosed\",\"hits\":1}"),
              L"JSON spool: gap marker, hit, rollover (truncated), stop");
    }

    // --- Spalten: Kopfzeile vor der Startmarke und nach einem Kriterienwechsel ---
    {
        FilterSpoolConfig config = BaseConfig(out, FilterExportFormat::Columns);
        config.lineTitle = L"Line";
        auto spool = std::make_shared<FilterSpool>(config, nullptr);
        spool->Start(nullptr);
        spool->OnTailEntries({Hit(0, 1)}, {L"ERROR a"});
        spool->SetNextRun(FilterGroupScope::AllExpressions, 6, false);
        spool->OnFilterStarted({SearchPattern{SearchMode::Regex, L"user=(?<user>\\w+)", false, false}});
        spool->OnTailEntries({Hit(10, 2)}, {L"user=abc"});
        spool->Stop(FilterSpoolStop::User);
        const std::vector<std::string> lines = Lines(ReadBytes(out));
        check(lines.size() == 7 && lines[0] == "Line\tTime\tText" && StartsWith(lines[1], "--- AVTail ") &&
                  lines[2] == "1\t\tERROR a" && Contains(lines[3], "filter changed to") &&
                  lines[4] == "Line\tTime\tuser\tText" && lines[5] == "2\t\tabc\tuser=abc" &&
                  Contains(lines[6], "spool stopped"),
              L"columns spool: header, new header with the group column after a filter change");
    }

    // --- Groessengrenze: Stopp mit Abschlussmarke ---
    {
        FilterSpoolConfig config = BaseConfig(out, FilterExportFormat::Text);
        config.limits.maxFileBytes = 2000;
        auto spool = std::make_shared<FilterSpool>(config, nullptr);
        spool->Start(nullptr);
        const std::wstring text(98, L'x');
        for (int i = 0; i < 100; ++i) {
            spool->OnTailEntries({Hit(i * 100, static_cast<std::uint64_t>(i + 1))}, {text});
        }
        const bool stopped = WaitUntil([&] { return !spool->Status().running; }, std::chrono::milliseconds(5000));
        spool->Stop(FilterSpoolStop::User);  // schon gestoppt - bleibt "maxSize".
        const std::string content = ReadBytes(out);
        const std::vector<std::string> lines = Lines(content);
        const FilterSpoolStatus status = spool->Status();
        check(stopped && status.stop == FilterSpoolStop::MaxSize && content.size() >= 2000 && content.size() < 2300 &&
                  !lines.empty() && Contains(lines.back(), "spool stopped (maximum file size reached)"),
              L"size limit: stops by itself with a stop mark (" + std::to_wstring(content.size()) + L" bytes)");
    }

    // --- Zu wenig freier Platz: kein Start ---
    {
        DeleteFileW(out.c_str());
        FilterSpoolConfig config = BaseConfig(out, FilterExportFormat::Text);
        config.limits.minFreeBytes = std::uint64_t{1} << 62;
        auto spool = std::make_shared<FilterSpool>(config, nullptr);
        const bool started = spool->Start(nullptr);
        check(!started && spool->Status().stop == FilterSpoolStop::LowDisk &&
                  GetFileAttributesW(out.c_str()) == INVALID_FILE_ATTRIBUTES,
              L"not enough free disk space: refused, no file created");
    }

    // --- Mit Engine: Momentaufnahme, neue T-Treffer, Kuerzen der Datei ---
    const std::wstring source = TempPath(L"AVTail_FilterSpool_Source.tmp");
    {
        std::string content;
        for (int i = 1; i <= 30; ++i) {
            content += (i % 3 == 0 ? "ERROR old " : "info ") + std::to_string(i) + "\n";
        }
        WriteBytes(source, content);
        EncodingConfig encoding;
        encoding.mode = EncodingConfig::Mode::Static;
        encoding.staticEncoding = Encoding::Utf8;
        FileViewManager manager(source, encoding, LineEndingMode::Lf, std::chrono::milliseconds(10), 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        const std::vector<FilterExpression> filters{SearchPattern{SearchMode::PlainText, L"ERROR", false, false}};
        engine.Start(FilterMode::CurrentFileAndTail, filters);
        const bool cfDone = WaitUntil(
            [&] {
                return engine.Status().currentFile == FilterPhaseState::Finished && engine.CopyWindow(0, 0).totalCount == 10;
            },
            std::chrono::milliseconds(10000));
        FilterSpoolConfig config = BaseConfig(out, FilterExportFormat::Text);
        config.source.sourcePath = source;
        config.source.decoder = manager.CurrentDecoderConfig();
        config.source.filters = filters;
        config.writeCurrentFirst = true;
        auto spool = std::make_shared<FilterSpool>(config, nullptr);
        const bool started = spool->Start(&engine);
        std::string more;
        for (int i = 31; i <= 45; ++i) {
            more += (i % 3 == 0 ? "ERROR new " : "info ") + std::to_string(i) + "\n";
        }
        WriteBytes(source, more, /*append=*/true);
        const bool appended = WaitUntil([&] { return spool->Status().hits == 15; }, std::chrono::milliseconds(10000));
        WriteBytes(source, "ERROR after 1\ninfo\nERROR after 2\n");  // kuerzer: TruncatedInPlace.
        const bool truncated = WaitUntil([&] { return spool->Status().hits == 17; }, std::chrono::milliseconds(10000));
        spool->Stop(FilterSpoolStop::User);
        manager.Stop();
        const std::vector<std::string> lines = Lines(ReadBytes(out));
        std::size_t errors = 0;
        std::size_t truncatedMarks = 0;
        for (const std::string& line : lines) {
            errors += StartsWith(line, "ERROR") ? 1 : 0;
            truncatedMarks += Contains(line, ": file truncated ---") ? 1 : 0;
        }
        check(cfDone && started && appended && truncated && errors == 17 && truncatedMarks == 1 &&
                  lines.size() >= 2 && lines[1] == "ERROR old 3" && Contains(lines.back(), "17 hit(s) written"),
              L"with the engine: current results first, new tail hits once, truncation mark (" +
                  std::to_wstring(errors) + L" hits)");
    }
    DeleteFileW(source.c_str());
    DeleteFileW(out.c_str());
    return allPassed;
}

}  // namespace avtail
