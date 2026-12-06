// Smoke-Tests der Filtergruppen ([20] Filtergruppen.md): Rollen, Makro-
// Bezuege auf den Trigger und die Auswertung einer Scoped group.
#include <windows.h>

#include <chrono>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "FileViewManager.h"
#include "FilterInputModel.h"
#include "LineFilterEngine.h"
#include "FilterProgram.h"
#include "PathMacros.h"
#include "ScopedGroup.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

bool Expect(std::vector<std::wstring>& log, const std::wstring& what, bool condition) {
    if (!condition) {
        log.push_back(L"  FAIL " + what);
    }
    return condition;
}

FilterExpression Regex(const std::wstring& text, bool invert = false) {
    return FilterExpression{SearchPattern{SearchMode::Regex, text, false, false}, invert};
}

FilterExpression Text(const std::wstring& text) {
    return FilterExpression{SearchPattern{SearchMode::PlainText, text, false, false}};
}

FILETIME FixedTime() {
    SYSTEMTIME fields{2026, 3, 4, 5, 14, 7, 9, 0};
    FILETIME time{};
    SystemTimeToFileTime(&fields, &time);
    return time;
}

FilterProgram Scoped(std::vector<FilterExpression> expressions, bool terminator, std::uint32_t maxLines = 1000,
                     bool singleOpen = false, std::uint32_t maxOpen = 20) {
    FilterProgram program;
    program.kind = FilterGroupKind::Scoped;
    program.expressions = std::move(expressions);
    program.hasTerminator = terminator;
    program.maxLines = maxLines;
    program.singleOpen = singleOpen;
    program.maxOpenGroups = maxOpen;
    program.macroTime = FixedTime();
    return program;
}

// Fuettert die Zeilen (Offset = 100 * Zeilennummer) und liefert die
// ausgegebenen Treffer als "Zeile:Index" (Finish() am Ende).
std::wstring Run(const FilterProgram& program, const std::vector<std::wstring>& lines,
                 std::size_t* abortCount = nullptr, bool finish = true) {
    ScopedGroupEvaluator evaluator(program, WordBoundaryConfig{});
    std::vector<ScopedGroupEvaluator::Output> out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        ScopedGroupEvaluator::Line line;
        line.fileOffset = static_cast<std::int64_t>((i + 1) * 100);
        line.lineLength = static_cast<std::uint32_t>(lines[i].size());
        line.lineNumber = i + 1;
        evaluator.Feed(line, lines[i], nullptr, out);
    }
    if (finish) {
        evaluator.Finish(out);
    }
    if (abortCount) {
        *abortCount = evaluator.TakeAborts().size();
    }
    std::wstring result;
    std::int64_t previous = -1;
    for (const ScopedGroupEvaluator::Output& output : out) {
        if (output.entry.fileOffset <= previous) {
            return L"UNSORTED";
        }
        previous = output.entry.fileOffset;
        if (!result.empty()) {
            result += L' ';
        }
        result += std::to_wstring(output.entry.lineNumber) + L":" + std::to_wstring(output.entry.filterIndex);
    }
    return result;
}

bool ExpectRun(std::vector<std::wstring>& log, const wchar_t* what, const FilterProgram& program,
               const std::vector<std::wstring>& lines, const std::wstring& expected) {
    const std::wstring actual = Run(program, lines);
    if (actual == expected) {
        return true;
    }
    log.push_back(std::wstring(L"  FAIL ") + what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    return false;
}

// --- Engine ---

bool WriteText(const std::wstring& path, std::string_view content, bool append) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, append ? OPEN_EXISTING : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    if (append) {
        SetFilePointer(handle, 0, nullptr, FILE_END);
    }
    DWORD written = 0;
    const bool ok = content.empty() || (WriteFile(handle, content.data(), static_cast<DWORD>(content.size()),
                                                  &written, nullptr) != 0 &&
                                        written == content.size());
    CloseHandle(handle);
    return ok;
}

bool WaitFor(const std::function<bool()>& predicate, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!predicate()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

// Zeilen mit verschraenkten Gruppen: alle 40 Zeilen beginnt eine Gruppe
// (id = laufende Nummer), jede dritte bekommt einen Fehler, jede Gruppe ein
// Ende nach 25 Zeilen.
std::vector<std::string> GroupLines(int first, int count) {
    std::vector<std::string> lines;
    for (int n = first; n < first + count; ++n) {
        std::string line = "line " + std::to_string(n);
        if (n % 40 == 0) {
            line += " start id=" + std::to_string(n / 40);
        } else if (n % 40 == 17 && (n / 40) % 3 == 0) {
            line += " fail id=" + std::to_string(n / 40);
        } else if (n % 40 == 25) {
            line += " stop id=" + std::to_string(n / 40);
        } else if (n % 7 == 0) {
            line += " fail id=x";
        }
        lines.push_back(line);
    }
    return lines;
}

std::string Join(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += line;
        text += '\n';
    }
    return text;
}

// Die erwarteten Treffer: der Auswerter direkt ueber die Zeilen ab `from`
// (Zeilennummern absolut).
std::vector<FilterResultEntry> Expected(const FilterProgram& program, const std::vector<std::string>& lines,
                                        std::size_t from, bool finish) {
    ScopedGroupEvaluator evaluator(program, WordBoundaryConfig{});
    std::vector<ScopedGroupEvaluator::Output> out;
    std::int64_t offset = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i >= from) {
            const std::wstring text(lines[i].begin(), lines[i].end());
            evaluator.Feed(ScopedGroupEvaluator::Line{offset, static_cast<std::uint32_t>(lines[i].size()), i + 1, 0},
                           text, nullptr, out);
        }
        offset += static_cast<std::int64_t>(lines[i].size()) + 1;
    }
    if (finish) {
        evaluator.Finish(out);
    }
    std::vector<FilterResultEntry> result;
    for (const ScopedGroupEvaluator::Output& output : out) {
        result.push_back(output.entry);
    }
    return result;
}

std::wstring Compare(const std::vector<FilterResultEntry>& actual, const std::vector<FilterResultEntry>& expected,
                     bool lineNumbers) {
    if (actual.size() != expected.size()) {
        return L"count " + std::to_wstring(actual.size()) + L" != " + std::to_wstring(expected.size());
    }
    for (std::size_t i = 0; i < actual.size(); ++i) {
        if (actual[i].fileOffset != expected[i].fileOffset || actual[i].filterIndex != expected[i].filterIndex ||
            (lineNumbers && (actual[i].lineNumber != expected[i].lineNumber || actual[i].lineRelative))) {
            return L"entry " + std::to_wstring(i) + L": offset " + std::to_wstring(actual[i].fileOffset) + L"/" +
                   std::to_wstring(expected[i].fileOffset) + L", index " + std::to_wstring(actual[i].filterIndex) +
                   L"/" + std::to_wstring(expected[i].filterIndex) + L", line " +
                   std::to_wstring(actual[i].lineNumber) + L"/" + std::to_wstring(expected[i].lineNumber) +
                   (actual[i].lineRelative ? L" (relative)" : L"");
        }
    }
    return {};
}

bool RunScopedEngineChecks(std::vector<std::wstring>& log) {
    bool ok = true;
    wchar_t tempDir[MAX_PATH + 1]{};
    const DWORD length = GetTempPathW(static_cast<DWORD>(std::size(tempDir)), tempDir);
    if (length == 0 || length > MAX_PATH) {
        log.push_back(L"  FAIL no temp directory");
        return false;
    }
    const std::wstring path = std::wstring(tempDir) + L"AVTail_ScopedGroup_SmokeTest.tmp";
    constexpr auto kPoll = std::chrono::milliseconds(10);
    constexpr auto kTimeout = std::chrono::milliseconds(15000);
    EncodingConfig encoding;
    encoding.mode = EncodingConfig::Mode::Static;
    encoding.staticEncoding = Encoding::Utf8;

    FilterProgram program = Scoped({Regex(L"start id=(?<id>\\d+)"), Regex(L"fail id={x:T:id}\\b"),
                                    Regex(L"stop id={x:T:id}\\b")},
                                   true);

    // CF ueber mehrere Bloecke (> 1 MiB).
    std::vector<std::string> lines = GroupLines(1, 60000);
    lines.back() += " start id=999999";  // am Ende offen und unbestaetigt.
    WriteText(path, Join(lines), false);
    {
        FileViewManager manager(path, encoding, LineEndingMode::Lf, kPoll, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        engine.Start(FilterMode::CurrentFile, program);
        const bool finished =
            WaitFor([&] { return engine.Status().currentFile == FilterPhaseState::Finished; }, kTimeout);
        const std::vector<FilterResultEntry> hits = engine.CopyHits(0, engine.Status().hitCount);
        const std::wstring diff = Compare(hits, Expected(program, lines, 0, true), true);
        ok &= Expect(log, L"engine CF: " + diff, finished && diff.empty() && !hits.empty());
        manager.Stop();
    }

    // CF+T: CF uebergibt am Ende an T; die offene Gruppe vom Dateiende wird
    // erst im Tail bestaetigt (ihr Trigger geht noch in den CF-Bereich).
    WriteText(path, Join(lines), false);
    {
        FileViewManager manager(path, encoding, LineEndingMode::Lf, kPoll, 4096);
        LineFilterEngine engine(manager);
        std::size_t aborted = 0;
        engine.SetEventCallback([&](const FilterEvent& event) { aborted += event.scopedGroupsAborted; });
        manager.Start();
        engine.Start(FilterMode::CurrentFileAndTail, program);
        std::vector<std::string> more = GroupLines(60001, 2000);
        more.front() += " fail id=999999";
        more[1] += " stop id=999999";
        // Ein Teil kommt, waehrend CF noch liest.
        std::vector<std::string> firstPart(more.begin(), more.begin() + 1000);
        std::vector<std::string> secondPart(more.begin() + 1000, more.end());
        WriteText(path, Join(firstPart), true);
        const bool handedOver =
            WaitFor([&] { return engine.Status().currentFile == FilterPhaseState::Finished; }, kTimeout);
        WriteText(path, Join(secondPart), true);
        std::vector<std::string> all = lines;
        all.insert(all.end(), more.begin(), more.end());
        const std::vector<FilterResultEntry> expected = Expected(program, all, 0, false);
        WaitFor([&] { return engine.Status().hitCount >= expected.size(); }, kTimeout);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const FilterStatus status = engine.Status();
        const std::vector<FilterResultEntry> hits = engine.CopyHits(0, status.hitCount);
        const std::wstring diff = Compare(hits, expected, true);
        ok &= Expect(log, L"engine CF+T hand-over: " + diff,
                     handedOver && diff.empty() && status.tail == FilterPhaseState::Running && status.lineBaseKnown);
        // CF-Treffer ohne Zeit, danach nur noch T-Treffer mit Zeit (CF liest
        // auch, was waehrend seines Laufs angehaengt wird).
        bool timesOk = !hits.empty() && hits.front().timeUtc == 0 && hits.back().timeUtc != 0;
        bool tailSeen = false;
        for (const FilterResultEntry& hit : hits) {
            timesOk &= !(tailSeen && hit.timeUtc == 0);
            tailSeen = tailSeen || hit.timeUtc != 0;
        }
        ok &= Expect(log, L"engine CF+T: CF hits without time, then tail hits with time", timesOk);
        ok &= Expect(log, L"engine CF+T: no aborts", aborted == 0);
        manager.Stop();
    }

    // T: nur neue Zeilen; Failsafe "max. Zeilen" meldet Abbrueche.
    WriteText(path, Join(lines), false);
    {
        FilterProgram shortLived = program;
        shortLived.maxLines = 10;  // Gruppen enden nach 25 Zeilen - alle werden abgebrochen.
        FileViewManager manager(path, encoding, LineEndingMode::Lf, kPoll, 4096);
        LineFilterEngine engine(manager);
        std::size_t aborted = 0;
        engine.SetEventCallback([&](const FilterEvent& event) { aborted += event.scopedGroupsAborted; });
        manager.Start();
        engine.Start(FilterMode::Tail, shortLived);
        WaitFor([&] { return engine.Status().tail == FilterPhaseState::Running; }, kTimeout);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const std::vector<std::string> more = GroupLines(60001, 400);
        WriteText(path, Join(more), true);
        std::vector<std::string> all = lines;
        all.insert(all.end(), more.begin(), more.end());
        const std::vector<FilterResultEntry> expected = Expected(shortLived, all, lines.size(), false);
        WaitFor([&] { return aborted >= 10; }, kTimeout);
        const std::vector<FilterResultEntry> hits = engine.CopyHits(0, engine.Status().hitCount);
        const std::wstring diff = Compare(hits, expected, false);
        ok &= Expect(log, L"engine T with aborts: " + diff + L", aborted " + std::to_wstring(aborted),
                     diff.empty() && aborted >= 10);
        manager.Stop();
    }
    DeleteFileW(path.c_str());
    return ok;
}

}  // namespace

bool RunScopedGroupSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ScopedGroup]");
    bool ok = true;

    // --- Rollen ---
    ok &= Expect(log, L"role trigger", ScopedRoleOf(0, 3, true) == ScopedRole::Trigger);
    ok &= Expect(log, L"role general", ScopedRoleOf(1, 3, true) == ScopedRole::General);
    ok &= Expect(log, L"role terminator", ScopedRoleOf(2, 3, true) == ScopedRole::Terminator);
    ok &= Expect(log, L"role last general", ScopedRoleOf(2, 3, false) == ScopedRole::General);
    ok &= Expect(log, L"general count", ScopedGeneralCount(4, true) == 2 && ScopedGeneralCount(4, false) == 3);

    // --- Makros ---
    const SearchPattern trigger{SearchMode::Regex, L"begin (\\w+) id=(?<id>\\d+)", false, false};
    ok &= Expect(log, L"contains reference", ContainsTriggerReference(L"x {x:T:id} y") &&
                                                  ContainsTriggerReference(L"{x:trigger:1}") &&
                                                  !ContainsTriggerReference(L"{x:DATE}") &&
                                                  !ContainsTriggerReference(L"a{2}"));
    ok &= Expect(log, L"check known refs", !CheckFilterMacros(L"{x:T:1} {x:TRIGGER:id} {x:DATE}", &trigger));
    ok &= Expect(log, L"check unknown number", CheckFilterMacros(L"{x:T:3}", &trigger).has_value());
    ok &= Expect(log, L"check unknown name", CheckFilterMacros(L"{x:T:name}", &trigger).has_value());
    ok &= Expect(log, L"check ref not allowed", CheckFilterMacros(L"{x:T:1}", nullptr).has_value());
    ok &= Expect(log, L"check bad param", CheckFilterMacros(L"{x:T:}", &trigger).has_value());
    {
        const auto problem = CheckFilterMacros(L"ab{x:T:9}", &trigger);
        ok &= Expect(log, L"check offset", problem && problem->offset == 7);
    }
    {
        TriggerValues values;
        values.byNumber = {L"begin a.b id=12", L"a.b", L"12"};
        values.names = {{L"id", 2}};
        const SearchPattern regex{SearchMode::Regex, L"x={x:T:1} id={x:T:id}$", false, false};
        ok &= Expect(log, L"expand regex escaped",
                     ExpandFilterMacros(regex, FixedTime(), &values).pattern == L"x=a\\.b id=12$");
        const SearchPattern text{SearchMode::PlainText, L"x={x:T:1}", false, false};
        ok &= Expect(log, L"expand text literal", ExpandFilterMacros(text, FixedTime(), &values).pattern == L"x=a.b");
        const SearchPattern keep{SearchMode::Regex, L"{x:T:id}-{x:DATE::yyyy}", false, false};
        ok &= Expect(log, L"expand keeps refs",
                     ExpandFilterMacros(keep, FixedTime(), nullptr).pattern == L"{x:T:id}-2026");
        values.byNumber[1] = std::nullopt;
        ok &= Expect(log, L"expand missing group empty",
                     ExpandFilterMacros(regex, FixedTime(), &values).pattern == L"x= id=12$");
    }
    {
        FilterProgram program = Scoped({Regex(L"begin (\\d+)"), Regex(L"err {x:T:1}"), Text(L"end {x:T:1}")}, true);
        const std::vector<FilterExpression> display = DisplayExpressions(program);
        ok &= Expect(log, L"display placeholder", display[1].pattern.pattern == L"err (?:.*?)" &&
                                                      display[2].pattern.pattern == L"end ");
    }
    {
        // Makrohilfe: Text einer erfassenden Gruppe des Triggers.
        const std::wstring regex = L"^(?:x)(\\d+) [(]a(?<id>b(c)d)\\(e(?=f)(g)";
        ok &= Expect(log, L"group text 1", CaptureGroupText(regex, 1) == L"(\\d+)");
        ok &= Expect(log, L"group text named", CaptureGroupText(regex, 2) == L"(?<id>b(c)d)");
        ok &= Expect(log, L"group text nested", CaptureGroupText(regex, 3) == L"(c)");
        ok &= Expect(log, L"group text after lookahead", CaptureGroupText(regex, 4) == L"(g)");
        ok &= Expect(log, L"group text missing", CaptureGroupText(regex, 5).empty());
    }

    // --- Pruefung der Gruppe ---
    ok &= Expect(log, L"program valid",
                 !CheckFilterProgram(Scoped({Regex(L"b (\\d+)"), Regex(L"e {x:T:1}"), Regex(L"x")}, true)));
    ok &= Expect(log, L"program needs general", CheckFilterProgram(Scoped({Regex(L"b"), Regex(L"x")}, true)).has_value());
    ok &= Expect(log, L"program invert trigger",
                 CheckFilterProgram(Scoped({Regex(L"b", true), Regex(L"x")}, false)).has_value());
    ok &= Expect(log, L"program invert terminator",
                 CheckFilterProgram(Scoped({Regex(L"b"), Regex(L"x"), Regex(L"e", true)}, true)).has_value());
    ok &= Expect(log, L"program invert general ok",
                 !CheckFilterProgram(Scoped({Regex(L"b"), Regex(L"x", true), Regex(L"e")}, true)));
    ok &= Expect(log, L"program ref in trigger",
                 CheckFilterProgram(Scoped({Regex(L"b {x:T:1}"), Regex(L"x")}, false)).has_value());
    {
        FilterProgram list;
        list.expressions = {Regex(L"a"), Regex(L"b {x:T:1}")};
        ok &= Expect(log, L"program ref in list", CheckFilterProgram(list).has_value());
        list.expressions = {Regex(L"a {x:DATE}")};
        ok &= Expect(log, L"program date in list", !CheckFilterProgram(list));
        list.expressions = {Regex(L"a {x:T:1")};
        ok &= Expect(log, L"program unclosed", CheckFilterProgram(list).has_value());
    }

    // --- Auswertung ---
    const FilterProgram basic = Scoped({Regex(L"BEGIN"), Regex(L"ERROR"), Regex(L"END")}, true);
    ok &= ExpectRun(log, L"confirmed group", basic, {L"x", L"BEGIN", L"a", L"ERROR", L"b", L"END", L"y"},
                    L"2:0 4:1 6:2");
    ok &= ExpectRun(log, L"unconfirmed group dropped", basic, {L"BEGIN", L"a", L"END", L"ERROR"}, L"");
    ok &= ExpectRun(log, L"no group no hit", basic, {L"ERROR", L"END"}, L"");
    ok &= ExpectRun(log, L"open at end: trigger only when confirmed", basic, {L"BEGIN", L"ERROR", L"BEGIN"},
                    L"1:0 2:1");
    ok &= ExpectRun(log, L"terminator line not general", basic, {L"BEGIN", L"END ERROR"}, L"");
    ok &= ExpectRun(log, L"trigger line not general", basic, {L"BEGIN ERROR", L"END"}, L"");

    // Mehrere allgemeine Elemente: erstes zutreffendes in Listenreihenfolge.
    const FilterProgram two = Scoped({Regex(L"BEGIN"), Regex(L"WARN"), Regex(L"ERROR"), Regex(L"END")}, true);
    ok &= ExpectRun(log, L"general order", two, {L"BEGIN", L"ERROR", L"ERROR WARN", L"END"}, L"1:0 2:2 3:1 4:3");

    // Ohne Terminator: nur ueber die Hoechstzahl Zeilen.
    {
        std::size_t aborts = 0;
        const FilterProgram open = Scoped({Regex(L"BEGIN"), Regex(L"ERROR")}, false, 2);
        const std::wstring result = Run(open, {L"BEGIN", L"a", L"ERROR", L"ERROR", L"BEGIN", L"ERROR"}, &aborts);
        ok &= Expect(log, L"no terminator, max lines: " + result, result == L"1:0 3:1 5:0 6:1");
        ok &= Expect(log, L"no terminator aborts", aborts == 1);
    }
    {
        std::size_t aborts = 0;
        const std::wstring result = Run(Scoped({Regex(L"BEGIN"), Regex(L"ERROR"), Regex(L"END")}, true, 3),
                                        {L"BEGIN", L"a", L"b", L"c", L"ERROR"}, &aborts);
        ok &= Expect(log, L"max lines drops unconfirmed: " + result, result.empty() && aborts == 1);
    }

    // Mehrere offene Gruppen mit eigenen Trigger-Werten.
    const FilterProgram byId =
        Scoped({Regex(L"start id=(?<id>\\d+)"), Regex(L"fail id={x:T:id}\\b"), Regex(L"stop id={x:T:id}\\b")}, true);
    ok &= ExpectRun(log, L"groups by id", byId,
                    {L"start id=1", L"start id=2", L"fail id=2", L"stop id=1", L"stop id=2", L"fail id=1"},
                    L"2:0 3:1 5:2");
    ok &= ExpectRun(log, L"values escaped", Scoped({Regex(L"start (\\S+)"), Regex(L"fail {x:T:1}$")}, false),
                    {L"start a.b", L"fail aXb", L"fail a.b"}, L"1:0 3:1");

    // Zurueckhalten: ein spaeter bestaetigter aelterer Trigger kommt vor den
    // Treffern juengerer Gruppen.
    ok &= ExpectRun(log, L"held back order", byId,
                    {L"start id=1", L"start id=2", L"fail id=2", L"fail id=1", L"stop id=1"},
                    L"1:0 2:0 3:1 4:1 5:2");
    {
        ScopedGroupEvaluator evaluator(byId, WordBoundaryConfig{});
        std::vector<ScopedGroupEvaluator::Output> out;
        const std::vector<std::wstring> lines = {L"start id=1", L"start id=2", L"fail id=2"};
        for (std::size_t i = 0; i < lines.size(); ++i) {
            evaluator.Feed(ScopedGroupEvaluator::Line{static_cast<std::int64_t>(i), 1, i + 1, 0}, lines[i], nullptr,
                           out);
        }
        ok &= Expect(log, L"held while undecided", out.empty() && evaluator.HeldBackCount() == 3 &&
                                                       evaluator.OldestHeldOffset() == 0);
        evaluator.Feed(ScopedGroupEvaluator::Line{3, 1, 4, 0}, L"stop id=1", nullptr, out);
        ok &= Expect(log, L"released after decision", out.size() == 2 && out[0].entry.lineNumber == 2 &&
                                                          out[1].entry.lineNumber == 3);
    }

    // Vorrang: allgemeiner Treffer vor Terminator vor Trigger, keine Zeile doppelt.
    ok &= ExpectRun(log, L"priority general over terminator", byId,
                    {L"start id=1", L"start id=2", L"fail id=1", L"stop id=1 fail id=2", L"stop id=2"},
                    L"1:0 2:0 3:1 4:1 5:2");
    ok &= ExpectRun(log, L"trigger line already hit", byId,
                    {L"start id=1", L"fail id=1 start id=2", L"fail id=2", L"stop id=2"}, L"1:0 2:1 3:1 4:2");

    // Nur eine offene Gruppe.
    const FilterProgram single = Scoped({Regex(L"BEGIN"), Regex(L"ERROR"), Regex(L"END")}, true, 1000, true);
    ok &= ExpectRun(log, L"single open ignores trigger", single, {L"BEGIN", L"BEGIN", L"ERROR", L"END"},
                    L"1:0 3:1 4:2");
    ok &= ExpectRun(log, L"single open: trigger in closing line", single,
                    {L"BEGIN", L"ERROR", L"END BEGIN", L"ERROR"}, L"1:0 2:1 3:2 4:1");

    // Hoechstzahl offener Gruppen: die aelteste weicht.
    {
        std::size_t aborts = 0;
        const FilterProgram few = Scoped({Regex(L"BEGIN"), Regex(L"ERROR"), Regex(L"END")}, true, 1000, false, 2);
        const std::wstring result = Run(few, {L"BEGIN", L"BEGIN", L"BEGIN", L"ERROR", L"END", L"END"}, &aborts);
        ok &= Expect(log, L"max open groups: " + result, result == L"2:0 3:0 4:1 5:2" && aborts == 1);
    }

    // Invert bei einem allgemeinen Element.
    ok &= ExpectRun(log, L"invert general",
                    Scoped({Regex(L"BEGIN"), Regex(L"ok", /*invert=*/true), Regex(L"END")}, true),
                    {L"BEGIN", L"ok", L"bad", L"END"}, L"1:0 3:1 4:2");

    // Reset verwirft alles.
    {
        ScopedGroupEvaluator evaluator(basic, WordBoundaryConfig{});
        std::vector<ScopedGroupEvaluator::Output> out;
        evaluator.Feed(ScopedGroupEvaluator::Line{0, 1, 1, 0}, L"BEGIN", nullptr, out);
        evaluator.Reset();
        evaluator.Feed(ScopedGroupEvaluator::Line{1, 1, 2, 0}, L"ERROR", nullptr, out);
        ok &= Expect(log, L"reset", out.empty() && evaluator.OpenGroupCount() == 0 && evaluator.HeldBackCount() == 0);
    }

    // --- Modell ---
    {
        FilterGroup a;
        a.entries = {FilterEntry{L"BEGIN"}, FilterEntry{L"ERROR"}};
        FilterGroup b = a;
        b.kind = FilterGroupKind::Scoped;
        ok &= Expect(log, L"kind in SameContent", !a.SameContent(b));
        FilterGroup c = b;
        c.maxLines = 5;
        ok &= Expect(log, L"settings in SameContent", !b.SameContent(c));
        const FilterProgram program = c.ToProgram(1000, 7);
        ok &= Expect(log, L"to program", program.IsScoped() && program.maxLines == 5 && program.maxOpenGroups == 7);
        c.maxLines = 0;
        ok &= Expect(log, L"to program default lines", c.ToProgram(1234, 7).maxLines == 1234);
    }

    ok &= RunScopedEngineChecks(log);

    log.push_back(ok ? L"  all passed" : L"  FAILED");
    return ok;
}

}  // namespace avtail
