// Smoke-Tests fuer die Zeilen-Filterung (docs/Decisions.md #20) - eigene
// Datei statt SmokeTests.cpp, das mit ueber 2500 Zeilen ohnehin schon sehr
// umfangreich ist. Die drei kleinen Datei-Helfer unten sind bewusst lokal
// dupliziert statt aus SmokeTests.cpps anonymem Namespace herausgezogen.
#include "SmokeTests.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "FileLineScanner.h"
#include "FileViewManager.h"
#include "FilterGroupColumns.h"
#include "FilterLineReader.h"
#include "TextDecoder.h"
#include "FilterResultStore.h"
#include "LineFilterEngine.h"

namespace avtail {

namespace {

void Report(std::vector<std::wstring>& log, bool ok, const std::wstring& what) {
    log.push_back((ok ? L"PASS - " : L"FAIL - ") + what);
}

bool WriteWholeFile(const std::wstring& path, std::string_view content) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const bool ok = content.empty() || (WriteFile(handle, content.data(), static_cast<DWORD>(content.size()),
                                                  &written, nullptr) != 0 &&
                                        written == content.size());
    CloseHandle(handle);
    return ok;
}

bool AppendText(const std::wstring& path, std::string_view content) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    SetFilePointer(handle, 0, nullptr, FILE_END);
    DWORD written = 0;
    const bool ok = WriteFile(handle, content.data(), static_cast<DWORD>(content.size()), &written, nullptr) != 0 &&
                    written == content.size();
    CloseHandle(handle);
    return ok;
}

bool WaitUntil(const std::function<bool()>& predicate, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!predicate()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

bool IsSortedByOffset(const std::vector<FilterResultEntry>& hits) {
    for (std::size_t i = 1; i < hits.size(); ++i) {
        if (hits[i].fileOffset < hits[i - 1].fileOffset) {
            return false;
        }
    }
    return true;
}

FilterResultEntry Hit(std::int64_t offset, int index = 0) {
    FilterResultEntry hit;
    hit.fileOffset = offset;
    hit.lineLength = 10;
    hit.filterIndex = index;
    return hit;
}

// Kleine Seiten fuer ueberschaubare Tests: 64 Bytes = 4 Treffer pro Page,
// 256 Bytes = 4 Pages Maximalgroesse (16 Treffer).
FilterResultStore::Config SmallStoreConfig() {
    FilterResultStore::Config config;
    config.pageBytes = 64;
    config.maxBytes = 256;
    return config;
}

// Testdatei: jede Zeile "<nr> text [ERROR|WARN]\n", Rueckgabe der Offsets
// aller Zeilen, die "ERROR" bzw. "WARN" enthalten (der Reihe nach).
struct GeneratedLines {
    std::string content;
    std::vector<std::int64_t> errorOffsets;
    std::vector<std::int64_t> warnOffsets;
};

GeneratedLines GenerateLines(int firstNumber, int count, int errorEvery, int warnEvery, std::int64_t baseOffset) {
    GeneratedLines result;
    for (int i = firstNumber; i < firstNumber + count; ++i) {
        std::string line = std::to_string(1000000 + i) + " some ordinary log text";
        const bool error = errorEvery > 0 && i % errorEvery == 0;
        const bool warn = warnEvery > 0 && i % warnEvery == 0;
        if (error) line += " ERROR";
        if (warn) line += " WARN";
        const std::int64_t offset = baseOffset + static_cast<std::int64_t>(result.content.size());
        if (error) {
            result.errorOffsets.push_back(offset);
        } else if (warn) {
            result.warnOffsets.push_back(offset);
        }
        result.content += line;
        result.content += '\n';
    }
    return result;
}

std::vector<std::int64_t> OffsetsOf(const std::vector<FilterResultEntry>& hits, bool includeMarkers = false) {
    std::vector<std::int64_t> offsets;
    for (const FilterResultEntry& hit : hits) {
        if (includeMarkers || !hit.IsMarker()) {
            offsets.push_back(hit.fileOffset);
        }
    }
    return offsets;
}

}  // namespace

bool RunFilterResultStoreSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const wchar_t* what) {
        Report(log, ok, std::wstring(L"FilterResultStore: ") + what);
        allPassed &= ok;
    };

    {
        FilterResultStore store(SmallStoreConfig());
        check(store.EntriesPerPage() == 4 && store.MaxPages() == 4, L"page geometry derived from config");
        store.Reset(FilterMode::CurrentFile);
        bool allStored = true;
        for (int i = 0; i < 16; ++i) {
            allStored &= store.AppendCurrentFile(Hit(i * 10)) == FilterResultStore::AppendOutcome::Stored;
        }
        check(allStored && store.Count() == 16 && store.PageCount() == 4 && !store.MissingAtEnd(),
              L"CF: exactly filling the maximum is not flagged as incomplete");
        const auto outcome = store.AppendCurrentFile(Hit(1000));
        check(outcome == FilterResultStore::AppendOutcome::RejectedFull && store.MissingAtEnd() &&
                  !store.IsCurrentFileOpen() && store.Count() == 16 && !store.EvictedAtStart(),
              L"CF: first hit beyond the maximum is rejected and flags 'missing at end'");
        check(store.At(15).fileOffset == 150 && store.LowerBound(55) == 6 && store.LowerBound(10000) == 16,
              L"random access and LowerBound across pages");
    }

    {
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::Tail);
        for (int i = 0; i < 20; ++i) {
            store.AppendTail(Hit(i * 10));
        }
        // Jede T-Page traegt einen Anker ([16]) - 3 Treffer je Page: Pages
        // 0..6, die ersten drei verdraengt, es bleiben die Treffer 9..19.
        const auto hits = store.CopyRange(0, store.Count());
        check(store.Count() == 11 && store.PageCount() == 4 && store.EvictedAtStart() &&
                  store.EvictedHitCount() == 9 && store.AnchorCount() == 4 && hits.front().fileOffset == 90 &&
                  hits.back().fileOffset == 190,
              L"T: overflow evicts the first page (no block copy of the rest)");
    }

    {
        // CF+T: beide Bereiche parallel, CF-Pages erscheinen immer vor T-Pages.
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::CurrentFileAndTail);
        for (int i = 0; i < 3; ++i) store.AppendTail(Hit(1000 + i));
        for (int i = 0; i < 5; ++i) store.AppendCurrentFile(Hit(i));
        auto hits = store.CopyRange(0, store.Count());
        check(store.Count() == 8 && store.CurrentFilePageCount() == 2 && IsSortedByOffset(hits) &&
                  hits[4].fileOffset == 4 && hits[5].fileOffset == 1000,
              L"CF+T: CF pages are inserted before the T pages, list stays sorted");
        store.CloseCurrentFile();
        store.AppendTail(Hit(1003));
        store.AppendTail(Hit(1004));
        hits = store.CopyRange(0, store.Count());
        check(store.PageCount() == 4 && store.Count() == 10 && IsSortedByOffset(hits),
              L"CF+T: partially filled last CF page stays as-is after CF ends (no copying)");
    }

    {
        // CF+T: T flutet die Liste, waehrend CF noch offen ist.
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::CurrentFileAndTail);
        store.AppendCurrentFile(Hit(1));
        int aborts = 0;
        for (int i = 0; i < 30; ++i) {
            if (store.AppendTail(Hit(1000 + i)) == FilterResultStore::AppendOutcome::CurrentFileAborted) {
                ++aborts;
            }
        }
        const auto hits = store.CopyRange(0, store.Count());
        check(aborts == 1 && !store.IsCurrentFileOpen() && store.EvictedAtStart() && IsSortedByOffset(hits) &&
                  store.PageCount() <= store.MaxPages() + 1 && hits.back().fileOffset == 1029,
              L"CF+T: T overflow evicts CF pages first, then aborts CF before evicting T pages");
    }

    {
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::CurrentFileAndTail);
        for (int i = 0; i < 20; ++i) store.AppendTail(Hit(1000 + i));
        const auto outcome = store.AppendCurrentFile(Hit(1));
        // 5 Pages a 3 T-Treffer (Anker): es bleiben die Treffer 6..19.
        check(outcome == FilterResultStore::AppendOutcome::CurrentFileAborted && store.Count() == 14 &&
                  store.PageCount() == 5,
              L"CF+T: a CF hit never evicts T pages (CF aborted instead), one extra page allowed");
    }

    {
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::CurrentFileAndTail);
        store.AppendCurrentFile(Hit(1));
        store.AppendCurrentFile(Hit(2));
        store.AppendTail(Hit(100));
        store.MarkCurrentFileStopped(3);
        const auto hits = store.CopyRange(0, store.Count());
        check(hits.size() == 4 && hits[2].filterIndex == kFilterMarkerCfStopped && hits[2].fileOffset == 3 &&
                  hits[3].fileOffset == 100 && !store.IsCurrentFileOpen(),
              L"stop marker sits at the end of the CF range, before the T hits");
    }

    {
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::CurrentFile);
        store.AppendCurrentFile(Hit(1));
        store.Clear();
        const bool cfClearOk = store.Count() == 0 && store.EvictedAtStart() && store.IsCurrentFileOpen();
        store.Reset(FilterMode::Tail);
        store.AppendTail(Hit(1));
        store.Clear();
        store.AppendTail(Hit(2));
        check(cfClearOk && store.Count() == 1 && !store.EvictedAtStart(),
              L"Clear(): flags 'missing at start' only while CF is still running");
    }

    // --- [16] Gepackter Record: alle Felder an ihren Grenzen ---
    {
        const FilterHit max = FilterHit::Make(kMaxFilterFileOffset, static_cast<std::uint32_t>(kMaxFilterLineBytes),
                                              static_cast<int>(kMaxFilterExpressions) - 1,
                                              FilterHit::kLineNumberOverflow - 1, FilterHit::kMaxTimeDelta);
        const FilterHit min = FilterHit::Make(0, 0, 0, 0, 0);
        const FilterHit marker = FilterHit::Make(12345, 0, kFilterMarkerTailGap);
        const FilterHit anchor = FilterHit::MakeAnchor(0xFEDC'BA98'7654'3210ull);
        check(sizeof(FilterHit) == 16 && max.FileOffset() == kMaxFilterFileOffset &&
                  max.LineLength() == kMaxFilterLineBytes && max.FilterIndex() == 126 &&
                  max.LineNumber() == FilterHit::kLineNumberOverflow - 1 &&
                  max.TimeDelta() == FilterHit::kMaxTimeDelta && !max.IsMarker() && min.FileOffset() == 0 &&
                  min.LineLength() == 0 && min.FilterIndex() == 0 && min.LineNumber() == 0 && min.TimeDelta() == 0 &&
                  marker.IsMarker() && marker.FilterIndex() == kFilterMarkerTailGap && marker.FileOffset() == 12345 &&
                  anchor.IsAnchor() && anchor.AnchorTime() == 0xFEDC'BA98'7654'3210ull,
              L"FilterHit packs and unpacks every field at its limits (16 bytes)");
        const FilterHit over = FilterHit::Make(kMaxFilterFileOffset + 5, 0x0200'0000u, 0, 0x1'0000'0005ull, 0x1'0000u);
        const FilterHit neighbours = FilterHit::Make(0x1234'5678'9ABCll, 0xABCDEFu, 77, 0x8765'4321u, 0xBEEFu);
        check(over.FileOffset() == kMaxFilterFileOffset && over.LineLength() == kMaxFilterLineBytes &&
                  over.LineNumber() == FilterHit::kLineNumberOverflow && over.TimeDelta() == FilterHit::kMaxTimeDelta &&
                  neighbours.FileOffset() == 0x1234'5678'9ABCll && neighbours.LineLength() == 0xABCDEFu &&
                  neighbours.FilterIndex() == 77 && neighbours.LineNumber() == 0x8765'4321u &&
                  neighbours.TimeDelta() == 0xBEEFu,
              L"FilterHit saturates out-of-range values, fields do not bleed into each other");
    }

    // --- [16] Anker-Marker ---
    constexpr std::uint64_t kSecond = 10'000'000;  // FILETIME-Ticks.
    constexpr std::uint64_t kT0 = 133'000'000'000'000'000ull;
    auto tailHit = [](std::int64_t offset, std::uint64_t time, std::uint64_t line = 0) {
        FilterResultEntry hit = Hit(offset);
        hit.timeUtc = time;
        hit.lineNumber = line;
        return hit;
    };
    {
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::CurrentFileAndTail);
        store.AppendCurrentFile(Hit(5));
        store.AppendTail(tailHit(100, kT0));
        store.AppendTail(tailHit(110, kT0 + 5 * kSecond + 4'000'000));  // 5,4 s -> 5 s
        store.AppendTail(tailHit(120, kT0 + 9 * kSecond));
        store.AppendTail(tailHit(130, kT0 + 9 * kSecond));  // naechste Page: neuer Anker
        const auto hits = store.CopyRange(0, store.Count());
        check(store.Count() == 5 && hits.size() == 5 && store.AnchorCount() == 2 && hits[0].timeUtc == 0 &&
                  hits[1].timeUtc == kT0 && hits[2].timeUtc == kT0 + 5 * kSecond &&
                  hits[3].timeUtc == kT0 + 9 * kSecond && hits[4].timeUtc == kT0 + 9 * kSecond &&
                  store.At(2).fileOffset == 110 && store.LowerBound(101) == 2 && store.LowerBound(130) == 4 &&
                  store.LowerBound(131) == 5 && OffsetsOf(hits) == std::vector<std::int64_t>{5, 100, 110, 120, 130},
              L"anchors are invisible to Count, positions, CopyRange and LowerBound; first T hit of a page gets one");
    }
    {
        FilterResultStore::Config config;
        config.timeStepMs = 1000;
        FilterResultStore store(config);
        store.Reset(FilterMode::Tail);
        store.AppendTail(tailHit(0, kT0));
        store.AppendTail(tailHit(10, kT0 + 65535 * kSecond));  // passt gerade
        const std::size_t anchorsBefore = store.AnchorCount();
        store.AppendTail(tailHit(20, kT0 + 65536 * kSecond));  // Ueberlauf
        store.AppendTail(tailHit(30, kT0 + 65536 * kSecond - kSecond));  // Uhr zurueck
        const auto hits = store.CopyRange(0, 10);
        check(anchorsBefore == 1 && store.AnchorCount() == 3 && store.Count() == 4 &&
                  hits[1].timeUtc == kT0 + 65535 * kSecond && hits[2].timeUtc == kT0 + 65536 * kSecond &&
                  hits[3].timeUtc == kT0 + 65535 * kSecond,
              L"a delta overflow (or a clock set back) writes a new anchor");
        config.timeStepMs = 100;
        FilterResultStore fine(config);
        fine.Reset(FilterMode::Tail);
        fine.AppendTail(tailHit(0, kT0));
        fine.AppendTail(tailHit(10, kT0 + 1'234'5678));  // 123,45678 ms * 10 -> 1,2 s
        fine.AppendTail(tailHit(20, kT0 + 6554 * kSecond));  // > 65535 * 100 ms
        const auto fineHits = fine.CopyRange(0, 10);
        check(fineHits[1].timeUtc == kT0 + 12 * 1'000'000 && fine.AnchorCount() == 2,
              L"100 ms resolution: rounded down to the step, overflow after 1.8 h");
    }
    {
        // Verdraengung nimmt die Anker ihrer Page mit; Clear() verwirft alle.
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::Tail);
        for (int i = 0; i < 40; ++i) {
            store.AppendTail(tailHit(i * 10, kT0 + static_cast<std::uint64_t>(i) * kSecond));
        }
        const bool evictedOk = store.AnchorCount() == store.PageCount() && store.Count() == 10 &&
                               store.CopyRange(0, 100).back().timeUtc == kT0 + 39 * kSecond;
        store.Clear();
        store.AppendTail(tailHit(500, kT0));
        check(evictedOk && store.AnchorCount() == 1 && store.Count() == 1 && store.At(0).timeUtc == kT0,
              L"anchors vanish with their page and with Clear()");
    }

    // --- [16] Zeilennummern im Store ---
    {
        FilterResultStore store(SmallStoreConfig());
        store.Reset(FilterMode::CurrentFileAndTail);
        FilterResultEntry cf = Hit(5);
        cf.lineNumber = 3;
        store.AppendCurrentFile(cf);
        store.AppendTail(tailHit(100, kT0, 7));
        store.AppendTail(tailHit(110, kT0, 0xFFFF'FFFEull));
        auto hits = store.CopyRange(0, 10);
        const bool relativeOk = hits[0].lineNumber == 3 && !hits[0].lineRelative && hits[1].lineNumber == 7 &&
                                hits[1].lineRelative && !store.TailLineBase();
        const std::uint64_t serial = store.ChangeSerial();
        store.SetTailLineBase(1000);
        hits = store.CopyRange(0, 10);
        check(relativeOk && store.ChangeSerial() != serial && hits[0].lineNumber == 3 && hits[1].lineNumber == 1007 &&
                  !hits[1].lineRelative && hits[2].lineOverflow,
              L"line numbers: CF absolute, T relative until the base is known, then base + distance; overflow");
        store.Clear();
        store.AppendTail(tailHit(200, kT0, 9));
        const bool keptBase = store.At(0).lineNumber == 1009;
        store.Reset(FilterMode::Tail);
        store.AppendTail(tailHit(0, kT0, 2));
        check(keptBase && store.At(0).lineRelative && store.At(0).lineNumber == 2,
              L"Clear() keeps the base, Reset() (start/rollover) forgets it");
    }

    return allPassed;
}

bool RunLineFilterEngineSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const std::wstring& what) {
        Report(log, ok, L"LineFilterEngine: " + what);
        allPassed &= ok;
    };

    // --- Invertierte Ausdruecke ([12] Phase 9 "Invert match"): treffen eine
    // Zeile, in der das Suchkriterium NICHT vorkommt. ---
    {
        const CompiledFilterList list(
            {FilterExpression{SearchPattern{SearchMode::PlainText, L"DEBUG", false, false}, /*invertMatch=*/true},
             SearchPattern{SearchMode::PlainText, L"ERROR", false, false}},
            WordBoundaryConfig{});
        check(list.FirstMatch(L"INFO started") == 0 && list.FirstMatch(L"DEBUG ERROR x") == 1 &&
                  list.FirstMatch(L"DEBUG only") == -1,
              L"an inverted expression matches lines without its pattern");
    }

    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength = GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        check(false, L"could not determine a temp directory");
        return false;
    }
    const std::wstring path = std::wstring(tempDirBuffer, tempDirLength) + L"AVTail_LineFilter_SmokeTest.tmp";

    constexpr auto kPollInterval = std::chrono::milliseconds(10);
    constexpr auto kTimeout = std::chrono::milliseconds(10000);

    EncodingConfig encodingConfig;
    encodingConfig.mode = EncodingConfig::Mode::Static;
    encodingConfig.staticEncoding = Encoding::Utf8;

    const std::vector<FilterExpression> errorAndWarn{
        SearchPattern{SearchMode::PlainText, L"ERROR", false, true},
        SearchPattern{SearchMode::Regex, L"\\bwarn\\b", true, false},
    };

    // --- 1. CF: ganze Datei (~2,5 MiB, also mehrere Bloecke), Prioritaet der Ausdruecke ---
    GeneratedLines initial = GenerateLines(0, 80000, 10, 7, 0);
    if (!WriteWholeFile(path, initial.content)) {
        check(false, L"could not create temp test file");
        return false;
    }
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        std::atomic<int> finishedEvents{0};
        std::atomic<int> progressEvents{0};
        std::atomic<int> listResets{0};
        engine.SetEventCallback([&](const FilterEvent& event) {
            if (event.currentFileFinished) ++finishedEvents;
            if (event.progress) ++progressEvents;
            if (event.listReset) ++listResets;
        });
        manager.Start();

        engine.Start(FilterMode::CurrentFile, errorAndWarn);
        const bool finished =
            WaitUntil([&] { return engine.Status().currentFile == FilterPhaseState::Finished; }, kTimeout);
        const FilterStatus status = engine.Status();
        const auto hits = engine.CopyHits(0, status.hitCount);
        std::vector<std::int64_t> expected;
        std::size_t e = 0, w = 0;
        while (e < initial.errorOffsets.size() || w < initial.warnOffsets.size()) {
            if (w >= initial.warnOffsets.size() ||
                (e < initial.errorOffsets.size() && initial.errorOffsets[e] < initial.warnOffsets[w])) {
                expected.push_back(initial.errorOffsets[e++]);
            } else {
                expected.push_back(initial.warnOffsets[w++]);
            }
        }
        bool indicesOk = true;
        for (const FilterResultEntry& hit : hits) {
            const bool isError = std::binary_search(initial.errorOffsets.begin(), initial.errorOffsets.end(),
                                                    hit.fileOffset);
            indicesOk &= hit.filterIndex == (isError ? 0 : 1);
        }
        check(finished && OffsetsOf(hits) == expected && indicesOk && !status.missingAtEnd && !status.evictedAtStart,
              L"CF finds every matching line exactly once, first matching expression wins (" +
                  std::to_wstring(hits.size()) + L" hits)");
        WaitUntil([&] { return finishedEvents.load() > 0; }, kTimeout);
        check(finishedEvents.load() == 1 && progressEvents.load() > 0 && listResets.load() == 1 &&
                  status.currentFilePercent == 100.0,
              L"CF emits progress, a single 'finished' event and a list-reset on start");

        manager.Stop();
    }

    // --- 2. CF+T: T liefert sofort, CF parallel - keine Luecke, keine Dopplung an der Nahtstelle ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();

        const std::vector<FilterExpression> errorOnly{SearchPattern{SearchMode::PlainText, L"ERROR", false, false}};
        engine.Start(FilterMode::CurrentFileAndTail, errorOnly);
        std::vector<std::int64_t> expected = initial.errorOffsets;
        std::int64_t size = static_cast<std::int64_t>(initial.content.size());
        for (int round = 0; round < 20; ++round) {
            GeneratedLines more = GenerateLines(80000 + round * 50, 50, 5, 0, size);
            AppendText(path, more.content);
            size += static_cast<std::int64_t>(more.content.size());
            expected.insert(expected.end(), more.errorOffsets.begin(), more.errorOffsets.end());
            std::this_thread::sleep_for(std::chrono::milliseconds(7));
        }
        const bool settled = WaitUntil(
            [&] {
                const FilterStatus s = engine.Status();
                return s.currentFile == FilterPhaseState::Finished && s.hitCount >= expected.size();
            },
            kTimeout);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const FilterStatus status = engine.Status();
        const auto hits = engine.CopyHits(0, status.hitCount);
        check(settled && OffsetsOf(hits) == expected && status.tail == FilterPhaseState::Running,
              L"CF+T: CF and T together yield every hit exactly once, in file order (" +
                  std::to_wstring(hits.size()) + L" hits)");

        // --- 3. T pausieren/fortsetzen: Luecken-Marker, Pausen-Treffer fehlen ---
        engine.PauseTail();
        GeneratedLines paused = GenerateLines(90000, 20, 2, 0, size);
        AppendText(path, paused.content);
        size += static_cast<std::int64_t>(paused.content.size());
        std::this_thread::sleep_for(std::chrono::milliseconds(150));  // Pause wirken lassen.
        engine.ResumeTail();
        GeneratedLines resumed = GenerateLines(91000, 20, 2, 0, size);
        AppendText(path, resumed.content);
        size += static_cast<std::int64_t>(resumed.content.size());
        const std::size_t expectedAfterResume = expected.size() + 1 + resumed.errorOffsets.size();
        const bool resumedOk =
            WaitUntil([&] { return engine.Status().hitCount >= expectedAfterResume; }, kTimeout);
        const auto afterResume = engine.CopyHits(expected.size(), 1000);
        bool gapOk = resumedOk && afterResume.size() == 1 + resumed.errorOffsets.size() &&
                     afterResume[0].filterIndex == kFilterMarkerTailGap &&
                     afterResume[0].fileOffset > paused.errorOffsets.back() &&
                     afterResume[0].fileOffset <= resumed.errorOffsets.front();
        std::vector<FilterResultEntry> resumedHits(afterResume.begin() + (afterResume.empty() ? 0 : 1), afterResume.end());
        gapOk = gapOk && OffsetsOf(resumedHits) == resumed.errorOffsets;
        check(gapOk, L"T pause drops lines written during the pause and marks the gap on resume");

        // --- 4. Abloeschen bei laufendem T: neue Liste ohne "Anfang fehlt" ---
        engine.ClearResults();
        GeneratedLines afterClear = GenerateLines(92000, 10, 2, 0, size);
        AppendText(path, afterClear.content);
        size += static_cast<std::int64_t>(afterClear.content.size());
        WaitUntil([&] { return engine.Status().hitCount >= afterClear.errorOffsets.size(); }, kTimeout);
        const FilterStatus clearedStatus = engine.Status();
        check(OffsetsOf(engine.CopyHits(0, 1000)) == afterClear.errorOffsets && !clearedStatus.evictedAtStart,
              L"clearing the list while T runs starts a fresh, complete list");

        // --- 5. Rollover (In-Place-Truncate+Rewrite): Liste verworfen, ohne Merker ---
        GeneratedLines rewritten = GenerateLines(0, 30, 3, 0, 0);
        WriteWholeFile(path, rewritten.content);
        const bool rolloverOk = WaitUntil(
            [&] {
                const auto current = engine.CopyHits(0, 1000);
                return OffsetsOf(current) == rewritten.errorOffsets;
            },
            kTimeout);
        check(rolloverOk && !engine.Status().evictedAtStart,
              L"rollover discards the old list; T continues in the new file from its start");

        manager.Stop();
    }

    // --- 6. CF stoppen: Stopp-Marker, Zustand Stopped ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        engine.Start(FilterMode::CurrentFileAndTail, errorAndWarn);
        engine.StopCurrentFile();
        const bool markerPlaced = WaitUntil(
            [&] {
                for (const FilterResultEntry& hit : engine.CopyHits(0, 1000000)) {
                    if (hit.filterIndex == kFilterMarkerCfStopped) return true;
                }
                return false;
            },
            kTimeout);
        const auto hits = engine.CopyHits(0, 1000000);
        int markers = 0;
        for (const FilterResultEntry& hit : hits) markers += hit.filterIndex == kFilterMarkerCfStopped ? 1 : 0;
        check(markerPlaced && markers == 1 && IsSortedByOffset(hits) &&
                  engine.Status().currentFile == FilterPhaseState::Stopped,
              L"stopping CF records exactly one stop marker and keeps the list");
        engine.PauseCurrentFile();
        engine.ResumeCurrentFile();
        check(engine.Status().currentFile == FilterPhaseState::Stopped, L"a stopped CF cannot be resumed");
        manager.Stop();
    }

    // --- 7. Modus CF mit voller Ergebnisliste: endet, "Ende fehlt" ---
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager, WordBoundaryConfig{}, SmallStoreConfig());
        manager.Start();
        engine.Start(FilterMode::CurrentFile, errorAndWarn);
        const bool finished =
            WaitUntil([&] { return engine.Status().currentFile == FilterPhaseState::Finished; }, kTimeout);
        const FilterStatus status = engine.Status();
        check(finished && status.hitCount == 16 && status.missingAtEnd && !status.evictedAtStart &&
                  status.currentFilePosition < static_cast<std::int64_t>(initial.content.size()),
              L"CF with a full result list stops early and flags 'missing at end'");
        manager.Stop();
    }

    // --- 9. T waehrend eines laufenden CF zuschalten ([12] Phase 9,
    // Rueckmeldung zur Pruefung): jeder Treffer genau einmal ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        const std::vector<FilterExpression> errorOnly{SearchPattern{SearchMode::PlainText, L"ERROR", false, false}};
        engine.Start(FilterMode::CurrentFile, errorOnly);
        std::vector<std::int64_t> expected = initial.errorOffsets;
        std::int64_t size = static_cast<std::int64_t>(initial.content.size());
        auto append = [&](int first, int count) {
            GeneratedLines more = GenerateLines(first, count, 5, 0, size);
            AppendText(path, more.content);
            size += static_cast<std::int64_t>(more.content.size());
            expected.insert(expected.end(), more.errorOffsets.begin(), more.errorOffsets.end());
        };
        append(80000, 50);  // vor dem Zuschalten - noch Sache von CF.
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        const bool enabled = engine.EnableTail();
        for (int round = 0; round < 10; ++round) {
            append(80100 + round * 50, 50);
            std::this_thread::sleep_for(std::chrono::milliseconds(7));
        }
        const bool settled = WaitUntil(
            [&] {
                const FilterStatus s = engine.Status();
                return s.currentFile == FilterPhaseState::Finished && s.hitCount >= expected.size();
            },
            kTimeout);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const FilterStatus status = engine.Status();
        const auto hits = engine.CopyHits(0, status.hitCount);
        check(enabled && settled && OffsetsOf(hits, /*includeMarkers=*/true) == expected &&
                  status.tail == FilterPhaseState::Running && status.mode == FilterMode::CurrentFileAndTail,
              L"enabling T while CF runs yields every hit exactly once (" + std::to_wstring(hits.size()) +
                  L" hits)");
        check(!engine.EnableTail(), L"enabling T twice has no effect");
        manager.Stop();
    }

    // --- 10. T nach regulaer beendetem CF zuschalten: CF holt die
    // inzwischen angehaengten Zeilen nach, T uebernimmt nahtlos ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        const std::vector<FilterExpression> errorOnly{SearchPattern{SearchMode::PlainText, L"ERROR", false, false}};
        engine.Start(FilterMode::CurrentFile, errorOnly);
        const bool finished =
            WaitUntil([&] { return engine.Status().currentFile == FilterPhaseState::Finished; }, kTimeout);
        std::vector<std::int64_t> expected = initial.errorOffsets;
        std::int64_t size = static_cast<std::int64_t>(initial.content.size());
        GeneratedLines between = GenerateLines(85000, 40, 4, 0, size);
        AppendText(path, between.content);
        size += static_cast<std::int64_t>(between.content.size());
        expected.insert(expected.end(), between.errorOffsets.begin(), between.errorOffsets.end());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));  // ein Event ohne T vergehen lassen.
        const bool enabled = engine.EnableTail();
        GeneratedLines after = GenerateLines(86000, 40, 4, 0, size);
        AppendText(path, after.content);
        size += static_cast<std::int64_t>(after.content.size());
        expected.insert(expected.end(), after.errorOffsets.begin(), after.errorOffsets.end());
        const bool settled = WaitUntil([&] { return engine.Status().hitCount >= expected.size(); }, kTimeout);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const FilterStatus status = engine.Status();
        const auto hits = engine.CopyHits(0, status.hitCount);
        check(finished && enabled && settled && OffsetsOf(hits, /*includeMarkers=*/true) == expected &&
                  status.currentFile == FilterPhaseState::Finished && status.tail == FilterPhaseState::Running,
              L"enabling T after CF finished catches up on the lines appended in between, no gap, no duplicate");
        manager.Stop();
    }

    // --- 11. Nach Stopp: T laeuft allein weiter, die Liste bleibt; nach
    // einem weiteren Stopp mit Luecken-Marker ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        const std::vector<FilterExpression> errorOnly{SearchPattern{SearchMode::PlainText, L"ERROR", false, false}};
        engine.Start(FilterMode::CurrentFile, errorOnly);
        engine.StopCurrentFile();
        WaitUntil([&] { return engine.Status().currentFile == FilterPhaseState::Stopped; }, kTimeout);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        const std::size_t before = engine.Status().hitCount;
        const bool enabled = engine.EnableTail();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));  // Nahtstelle bestimmen lassen.
        std::int64_t size = static_cast<std::int64_t>(initial.content.size());
        GeneratedLines more = GenerateLines(87000, 40, 4, 0, size);
        AppendText(path, more.content);
        size += static_cast<std::int64_t>(more.content.size());
        const bool arrived = WaitUntil(
            [&] { return engine.Status().hitCount >= before + more.errorOffsets.size(); }, kTimeout);
        const auto tailHits = engine.CopyHits(before, 1000);
        check(enabled && arrived && OffsetsOf(tailHits, /*includeMarkers=*/true) == more.errorOffsets &&
                  engine.Status().tail == FilterPhaseState::Running,
              L"after a stop, enabling T keeps the list and filters the newly appended lines");

        engine.StopTail();
        GeneratedLines skipped = GenerateLines(88000, 20, 4, 0, size);
        AppendText(path, skipped.content);
        size += static_cast<std::int64_t>(skipped.content.size());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const std::size_t beforeSecond = engine.Status().hitCount;
        const bool enabledAgain = engine.EnableTail();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        GeneratedLines again = GenerateLines(89000, 20, 4, 0, size);
        AppendText(path, again.content);
        const bool arrivedAgain = WaitUntil(
            [&] { return engine.Status().hitCount >= beforeSecond + 1 + again.errorOffsets.size(); }, kTimeout);
        const auto secondHits = engine.CopyHits(beforeSecond, 1000);
        const bool gapFirst = !secondHits.empty() && secondHits.front().filterIndex == kFilterMarkerTailGap;
        check(enabledAgain && arrivedAgain && gapFirst && OffsetsOf(secondHits) == again.errorOffsets,
              L"enabling T again after it ran marks the gap and continues");
        manager.Stop();
    }

    // --- 8. Leere Filterliste: keine Filterung ---
    {
        FileViewManager manager(path, encodingConfig, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        const bool started = engine.Start(FilterMode::CurrentFileAndTail, std::vector<FilterExpression>{});
        check(!started && engine.Status().currentFile == FilterPhaseState::Inactive &&
                  engine.Status().tail == FilterPhaseState::Inactive,
              L"an empty filter list does not start any filtering");
        manager.Stop();
    }

    DeleteFileW(path.c_str());
    return allPassed;
}

bool RunFilterLineReaderSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const std::wstring& what) {
        Report(log, ok, L"FilterLineReader: " + what);
        allPassed &= ok;
    };

    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength = GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        check(false, L"could not determine a temp directory");
        return false;
    }
    const std::wstring path = std::wstring(tempDirBuffer, tempDirLength) + L"AVTail_FilterLineReader_SmokeTest.tmp";

    // 400 Zeilen "line NNN\n" (9 Bytes Inhalt + LF = 10 Bytes je Zeile ab 000).
    std::string content;
    std::vector<std::int64_t> offsets;
    for (int i = 0; i < 400; ++i) {
        offsets.push_back(static_cast<std::int64_t>(content.size()));
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "line %03d\n", i);
        content += buffer;
    }
    if (!WriteWholeFile(path, content)) {
        check(false, L"could not create temp test file");
        return false;
    }
    auto hitAt = [&](int i) {
        FilterResultEntry hit;
        hit.fileOffset = offsets[i];
        hit.lineLength = 8;
        return hit;
    };
    auto text = [](const std::vector<std::byte>& bytes) {
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    };

    FilterLineReader reader(path);
    {
        // 0,1,2 direkt hintereinander, 5 mit kleiner Luecke, 399 weit weg
        // (> kMaxGapBytes), dazwischen ein Marker.
        FilterResultEntry marker;
        marker.fileOffset = offsets[100];
        marker.filterIndex = kFilterMarkerTailGap;
        const std::vector<FilterResultEntry> hits{hitAt(0), hitAt(1), hitAt(2), hitAt(5), marker, hitAt(399)};
        const FilterLineReader::Result result = reader.Read(hits);
        const bool textOk = result.lines.size() == 6 && text(result.lines[0]) == "line 000" &&
                            text(result.lines[1]) == "line 001" && text(result.lines[2]) == "line 002" &&
                            text(result.lines[3]) == "line 005" && result.lines[4].empty() &&
                            text(result.lines[5]) == "line 399";
        check(textOk && !result.incomplete, L"reads exactly the requested line contents, markers stay empty");
        // 400 Zeilen a 10 Bytes = 4000 Bytes < kMaxGapBytes: alles ein Block.
        check(result.readCalls == 1, L"close hits are coalesced into a single read (" +
                                         std::to_wstring(result.readCalls) + L" read)");
    }

    // Zweite Haelfte weit hinter die erste schieben (> kMaxGapBytes Abstand).
    std::string padded = content + std::string(10000, 'x') + "\nfar away\n";
    WriteWholeFile(path, padded);
    {
        FilterResultEntry farHit;
        farHit.fileOffset = static_cast<std::int64_t>(content.size()) + 10001;
        farHit.lineLength = 8;
        FilterResultEntry beyond;
        beyond.fileOffset = static_cast<std::int64_t>(padded.size()) + 50;
        beyond.lineLength = 8;
        const FilterLineReader::Result result = reader.Read({hitAt(3), farHit, beyond});
        // hitAt(3) einzeln; farHit und beyond liegen dicht beieinander -> ein Block.
        check(result.readCalls == 2 && text(result.lines[0]) == "line 003" && text(result.lines[1]) == "far away",
              L"distant hits get separate reads; the reader follows file growth");
        check(result.incomplete && result.lines[2].empty(),
              L"a hit beyond the current end of file is reported as incomplete, not an error");
    }

    // [24] Phase 4: Bytes hinter der Zeile fuer das Zeilenende - auch bei
    // einer leeren Zeile und am Dateiende (dort weniger als verlangt).
    WriteWholeFile(path, "ab\r\n\ncd\re");
    {
        FilterResultEntry ab;
        ab.fileOffset = 0;
        ab.lineLength = 2;
        FilterResultEntry empty;
        empty.fileOffset = 4;
        empty.lineLength = 0;
        FilterResultEntry cd;
        cd.fileOffset = 5;
        cd.lineLength = 2;
        FilterResultEntry e;
        e.fileOffset = 8;
        e.lineLength = 1;
        const FilterLineReader::Result result = reader.Read({ab, empty, cd, e}, 8);
        const bool sizesOk = result.tails.size() == 4 && result.tails[0].size() == 7 &&
                             result.tails[1].size() == 5 && result.tails[2].size() == 2 && result.tails[3].empty();
        DecoderConfig config;  // UTF-8, CrAndLf
        const bool endsOk =
            sizesOk && DetectLineEnd(result.tails[0].data(), result.tails[0].size(), config) == LineEnd::CrLf &&
            DetectLineEnd(result.tails[1].data(), result.tails[1].size(), config) == LineEnd::Lf &&
            DetectLineEnd(result.tails[2].data(), result.tails[2].size(), config) == LineEnd::Cr &&
            DetectLineEnd(result.tails[3].data(), result.tails[3].size(), config) == LineEnd::None;
        check(endsOk && text(result.lines[0]) == "ab" && result.lines[1].empty() && text(result.lines[2]) == "cd" &&
                  text(result.lines[3]) == "e",
              L"tail bytes give the line end of each hit, also of an empty line and at the end of the file");
    }

    DeleteFileW(path.c_str());
    return allPassed;
}

// [16] Zeilennummern: CF absolut; T relativ, nach Erreichen von S absolut;
// Zaehldurchlauf; Rollover; zerteilte ueberlange Zeilen; alle Zeilenende-
// Modi und Kodierungen.
bool RunFilterLineNumberSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const std::wstring& what) {
        Report(log, ok, L"Filter line numbers: " + what);
        allPassed &= ok;
    };

    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength = GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        check(false, L"could not determine a temp directory");
        return false;
    }
    const std::wstring path = std::wstring(tempDirBuffer, tempDirLength) + L"AVTail_LineNumber_SmokeTest.tmp";
    constexpr auto kPollInterval = std::chrono::milliseconds(10);
    constexpr auto kTimeout = std::chrono::milliseconds(10000);

    EncodingConfig utf8;
    utf8.mode = EncodingConfig::Mode::Static;
    utf8.staticEncoding = Encoding::Utf8;
    const std::vector<FilterExpression> errorOnly{SearchPattern{SearchMode::PlainText, L"ERROR", false, false}};

    // Zeilen "<n> text [ERROR]\n"; `numbers` = 1-basierte Nummern (ab
    // `linesBefore` + 1) der ERROR-Zeilen.
    struct Lines {
        std::string content;
        std::vector<std::uint64_t> numbers;
    };
    auto makeLines = [](int count, int errorEvery, std::uint64_t linesBefore) {
        Lines result;
        for (int i = 0; i < count; ++i) {
            const bool error = errorEvery > 0 && i % errorEvery == 0;
            result.content += std::to_string(1000000 + i) + " some ordinary log text" + (error ? " ERROR" : "") + "\n";
            if (error) {
                result.numbers.push_back(linesBefore + static_cast<std::uint64_t>(i) + 1);
            }
        }
        return result;
    };
    auto numbersOf = [](const std::vector<FilterResultEntry>& hits, bool wantRelative, bool& kindOk) {
        std::vector<std::uint64_t> numbers;
        kindOk = true;
        for (const FilterResultEntry& hit : hits) {
            if (!hit.IsMarker()) {
                numbers.push_back(hit.lineNumber);
                kindOk &= hit.lineRelative == wantRelative;
            }
        }
        return numbers;
    };

    const Lines initial = makeLines(3000, 7, 0);

    // --- CF: absolute Nummern, keine Zeit ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, utf8, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        engine.Start(FilterMode::CurrentFile, errorOnly);
        const bool finished =
            WaitUntil([&] { return engine.Status().currentFile == FilterPhaseState::Finished; }, kTimeout);
        const auto hits = engine.CopyHits(0, 100000);
        bool absolute = false;
        bool noTime = true;
        for (const FilterResultEntry& hit : hits) noTime &= hit.timeUtc == 0;
        check(finished && numbersOf(hits, false, absolute) == initial.numbers && absolute && noTime,
              L"CF hits carry their absolute line number and no timestamp");
        manager.Stop();
    }

    // --- CF+T: T zunaechst relativ, absolut sobald CF S erreicht ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, utf8, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        engine.SetLineCountPass(false);  // die Basis muss von CF kommen.
        manager.Start();
        engine.Start(FilterMode::CurrentFileAndTail, errorOnly);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const Lines more = makeLines(100, 5, 3000);
        AppendText(path, more.content);
        std::vector<std::uint64_t> expected = initial.numbers;
        expected.insert(expected.end(), more.numbers.begin(), more.numbers.end());
        const bool settled = WaitUntil(
            [&] {
                const FilterStatus s = engine.Status();
                return s.currentFile == FilterPhaseState::Finished && s.lineBaseKnown && s.hitCount >= expected.size();
            },
            kTimeout);
        const auto hits = engine.CopyHits(0, 100000);
        bool absolute = false;
        bool tailTimed = hits.size() == expected.size();
        for (std::size_t i = initial.numbers.size(); tailTimed && i < hits.size(); ++i) tailTimed &= hits[i].timeUtc != 0;
        check(settled && numbersOf(hits, false, absolute) == expected && absolute && tailTimed,
              L"CF+T: tail hits become absolute once CF reaches the tail start, tail hits are timestamped");
        manager.Stop();
    }

    // --- Nur T ohne Zaehldurchlauf: relativ; Rollover: sofort absolut ---
    WriteWholeFile(path, initial.content);
    {
        FileViewManager manager(path, utf8, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        engine.SetLineCountPass(false);
        manager.Start();
        std::this_thread::sleep_for(std::chrono::milliseconds(150));  // Loaded abwarten.
        engine.Start(FilterMode::Tail, errorOnly);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const Lines more = makeLines(50, 5, 0);
        AppendText(path, more.content);
        WaitUntil([&] { return engine.Status().hitCount >= more.numbers.size(); }, kTimeout);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        bool relative = false;
        check(numbersOf(engine.CopyHits(0, 1000), true, relative) == more.numbers && relative &&
                  !engine.Status().lineBaseKnown,
              L"tail only, no count pass: hits keep their distance to the start (\"+n\")");

        // Pause: die Zeilen der Pause zaehlen weiter mit.
        engine.PauseTail();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        AppendText(path, makeLines(10, 0, 0).content);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        engine.ResumeTail();
        const Lines afterPause = makeLines(10, 2, 60);
        AppendText(path, afterPause.content);
        WaitUntil([&] { return engine.Status().hitCount >= more.numbers.size() + afterPause.numbers.size(); }, kTimeout);
        std::vector<std::uint64_t> expected = more.numbers;
        expected.insert(expected.end(), afterPause.numbers.begin(), afterPause.numbers.end());
        check(numbersOf(engine.CopyHits(0, 1000), true, relative) == expected,
              L"lines written while the tail filter is paused are still counted");

        const Lines rewritten = makeLines(30, 3, 0);
        WriteWholeFile(path, rewritten.content);
        bool absolute = false;
        const bool rolloverOk = WaitUntil(
            [&] { return numbersOf(engine.CopyHits(0, 1000), false, absolute) == rewritten.numbers && absolute; },
            kTimeout);
        check(rolloverOk && engine.Status().lineBaseKnown, L"after a rollover the numbers are absolute right away");
        manager.Stop();
    }

    // --- Nur T mit Zaehldurchlauf; CF gestoppt -> Zaehldurchlauf ---
    for (const FilterMode mode : {FilterMode::Tail, FilterMode::CurrentFileAndTail}) {
        WriteWholeFile(path, initial.content);
        FileViewManager manager(path, utf8, LineEndingMode::Lf, kPollInterval, 4096);
        LineFilterEngine engine(manager);
        manager.Start();
        std::this_thread::sleep_for(std::chrono::milliseconds(150));  // Loaded abwarten.
        engine.Start(mode, errorOnly);
        if (mode == FilterMode::CurrentFileAndTail) {
            engine.StopCurrentFile();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const Lines more = makeLines(40, 4, 3000);
        AppendText(path, more.content);
        const bool known = WaitUntil(
            [&] {
                const FilterStatus s = engine.Status();
                return s.lineBaseKnown && s.hitCount > 0;
            },
            kTimeout);
        WaitUntil([&] { return engine.CopyHits(0, 100000).size() >= more.numbers.size(); }, kTimeout);
        std::vector<FilterResultEntry> tailHits;
        for (const FilterResultEntry& hit : engine.CopyHits(0, 100000)) {
            if (!hit.IsMarker() && hit.timeUtc != 0) tailHits.push_back(hit);
        }
        bool absolute = false;
        check(known && numbersOf(tailHits, false, absolute) == more.numbers && absolute,
              mode == FilterMode::Tail ? L"tail only: the count pass supplies the base"
                                       : L"CF stopped: the count pass supplies the base");
        manager.Stop();
    }

    // --- Zaehldurchlauf = Hauptansicht (FileLineScanner) fuer alle
    // Zeilenende-Modi und Kodierungen, mit zerteilten ueberlangen Zeilen ---
    struct Variant {
        const wchar_t* name;
        Encoding encoding;
        const char* eol;
        LineEndingMode mode;
    };
    const Variant variants[] = {
        {L"UTF-8 LF", Encoding::Utf8, "\n", LineEndingMode::Lf},
        {L"UTF-8 CR", Encoding::Utf8, "\r", LineEndingMode::Cr},
        {L"UTF-8 CRLF in CR/LF mode", Encoding::Utf8, "\r\n", LineEndingMode::CrAndLf},
        {L"UTF-8 CR in CR/LF mode", Encoding::Utf8, "\r", LineEndingMode::CrAndLf},
        {L"ANSI LF in CR/LF mode", Encoding::Ansi, "\n", LineEndingMode::CrAndLf},
        {L"UTF-16LE CRLF", Encoding::Utf16LE, "\r\n", LineEndingMode::CrAndLf},
        {L"UTF-16LE LF", Encoding::Utf16LE, "\n", LineEndingMode::Lf},
        {L"UTF-16BE CR", Encoding::Utf16BE, "\r", LineEndingMode::Cr},
    };
    constexpr std::size_t kMaxLine = 1000;
    for (const Variant& variant : variants) {
        // Text in der Kodierung der Variante (ASCII-Inhalt; UTF-16 mit BOM).
        auto encode = [&](const std::string& ascii) {
            if (variant.encoding != Encoding::Utf16LE && variant.encoding != Encoding::Utf16BE) {
                return ascii;
            }
            std::string bytes;
            for (const char c : ascii) {
                if (variant.encoding == Encoding::Utf16LE) {
                    bytes += c;
                    bytes += '\0';
                } else {
                    bytes += '\0';
                    bytes += c;
                }
            }
            return bytes;
        };
        std::string text;
        std::uint64_t lines = 0;
        // Gut 1 MiB (eine Blockgrenze), dazu eine ueberlange Zeile ueber der
        // Blockgrenze - sie wird an kMaxLine zerteilt.
        const std::size_t unit = (variant.encoding == Encoding::Utf16LE || variant.encoding == Encoding::Utf16BE) ? 2 : 1;
        while (text.size() * unit < (std::size_t{1} << 20) - 3000) {
            text += std::to_string(lines) + " ordinary line" + variant.eol;
            ++lines;
        }
        text += std::string(5000, 'x') + variant.eol;
        for (int i = 0; i < 20; ++i) {
            text += "tail " + std::to_string(i) + variant.eol;
        }
        std::string bytes = encode(text);
        if (variant.encoding == Encoding::Utf16LE) bytes = std::string("\xFF\xFE", 2) + bytes;
        if (variant.encoding == Encoding::Utf16BE) bytes = std::string("\xFE\xFF", 2) + bytes;
        WriteWholeFile(path, bytes);

        EncodingConfig encoding;
        encoding.mode = unit == 2 ? EncodingConfig::Mode::Auto : EncodingConfig::Mode::Static;
        encoding.staticEncoding = variant.encoding;
        FileViewManager manager(path, encoding, variant.mode, kPollInterval, 4096, kMaxLine);
        LineFilterEngine engine(manager);
        manager.Start();
        WaitUntil([&] { return manager.CurrentDecoderConfig().encoding == variant.encoding; }, kTimeout);
        std::uint64_t scannerLines = 0;
        FileLineScanner scanner(path, manager.CurrentDecoderConfig(), FileLineScanner::kBlockBytes, kMaxLine);
        scanner.ForEachLine(static_cast<std::int64_t>(manager.CurrentDecoderConfig().contentStartOffset),
                            [&](TextLine&) {
                                ++scannerLines;
                                return true;
                            });
        engine.Start(FilterMode::Tail, errorOnly);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        // Eine Zeile mehr: im Modus CR/LF bleibt ein abschliessendes CR offen,
        // bis das naechste Zeichen kommt.
        AppendText(path, encode(std::string("new ERROR") + variant.eol + "end" + variant.eol));
        const bool known = WaitUntil(
            [&] {
                const FilterStatus s = engine.Status();
                return s.lineBaseKnown && s.hitCount == 1;
            },
            kTimeout);
        const auto hits = engine.CopyHits(0, 10);
        const bool split = scannerLines > lines + 20 + 1;
        check(known && hits.size() == 1 && hits[0].lineNumber == scannerLines + 1 && !hits[0].lineRelative && split,
              std::wstring(L"count pass = main view (") + variant.name + L", " + std::to_wstring(scannerLines) +
                  L" lines incl. split ones; hit at " +
                  std::to_wstring(hits.empty() ? 0 : hits[0].lineNumber) + L")");

        manager.Stop();

        // CF+T (ohne Zaehldurchlauf) liefert dieselbe Basis.
        FileViewManager cfManager(path, encoding, variant.mode, kPollInterval, 4096, kMaxLine);
        LineFilterEngine cfEngine(cfManager);
        cfEngine.SetLineCountPass(false);
        cfManager.Start();
        WaitUntil([&] { return cfManager.CurrentDecoderConfig().encoding == variant.encoding; }, kTimeout);
        cfEngine.Start(FilterMode::CurrentFileAndTail, errorOnly);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        AppendText(path, encode(std::string("second ERROR") + variant.eol + "end" + variant.eol));
        const bool cfKnown = WaitUntil(
            [&] {
                const FilterStatus s = cfEngine.Status();
                return s.lineBaseKnown && s.currentFile == FilterPhaseState::Finished && s.hitCount == 2;
            },
            kTimeout);
        const auto cfHits = cfEngine.CopyHits(0, 10);
        check(cfKnown && cfHits.size() == 2 && cfHits[0].lineNumber == scannerLines + 1 &&
                  cfHits[1].lineNumber == scannerLines + 3 && !cfHits[1].lineRelative,
              std::wstring(L"CF numbering = count pass (") + variant.name + L"; hits " +
                  std::to_wstring(cfHits.size()) + L": " +
                  (cfHits.empty() ? std::wstring() : std::to_wstring(cfHits.front().lineNumber)) + L" / " +
                  (cfHits.size() < 2 ? std::wstring() : std::to_wstring(cfHits[1].lineNumber)) +
                  (cfHits.empty() ? std::wstring() : (cfHits.front().timeUtc ? L" T" : L" CF")) + L")");
        cfManager.Stop();
    }

    DeleteFileW(path.c_str());
    return allPassed;
}


bool RunFilterGroupColumnsSmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const std::wstring& what) {
        Report(log, ok, L"FilterGroupColumns: " + what);
        allPassed = allPassed && ok;
    };
    auto regex = [](const wchar_t* pattern, bool invert = false) {
        return FilterExpression(SearchPattern{SearchMode::Regex, pattern, false, false}, invert);
    };
    auto keys = [](const FilterGroupExtractor& x) {
        std::wstring joined;
        for (const auto& column : x.Layout().columns) {
            joined += (joined.empty() ? L"" : L"|") + column.key;
        }
        return joined;
    };
    auto cells = [](const std::vector<std::wstring>& values) {
        std::wstring joined;
        for (std::size_t i = 0; i < values.size(); ++i) {
            joined += (i ? L"|" : L"") + values[i];
        }
        return joined;
    };

    // CompiledMatcher: Nummern, Namen, nicht erfassende Konstrukte.
    {
        CompiledMatcher m(SearchPattern{SearchMode::Regex, L"(?:x)(a)(?<lvl>b)(?=c)(?>d)?(?i:e)?(f)?", false, false},
                          L"test");
        const auto& groups = m.CaptureGroups();
        check(groups.size() == 3 && groups[0].number == 1 && groups[0].name.empty() && groups[1].name == L"lvl" &&
                  groups[2].number == 3,
              L"only capturing groups are numbered, names from the name table");
        const auto spans = m.FirstMatchGroups(L"zzxabc");
        check(spans.size() == 4 && spans[0] && spans[0]->start == 2 && spans[1] && spans[1]->start == 3 &&
                  spans[2] && spans[2]->length == 1 && !spans[3],
              L"first match groups, unset group is empty");
        check(m.FirstMatchGroups(L"nothing").empty(), L"no match gives no groups");
        CompiledMatcher text(SearchPattern{SearchMode::PlainText, L"(a)", false, false}, L"test");
        check(text.CaptureGroups().empty() && text.FirstMatchGroups(L"(a)").empty(), L"plain text has no groups");
        CompiledMatcher bad(SearchPattern{SearchMode::Regex, L"(a", false, false}, L"test");
        check(bad.CaptureGroups().empty() && bad.FirstMatchGroups(L"a").empty(), L"invalid regex has no groups");
        CompiledMatcher reset(SearchPattern{SearchMode::Regex, L"(?|(a)|(b))(c)", false, false}, L"test");
        check(reset.CaptureGroups().size() == 2, L"branch reset shares a number");
        const auto second = reset.FirstMatchGroups(L"bc");
        check(second.size() == 3 && second[1] && second[1]->start == 0 && second[2] && second[2]->start == 1,
              L"branch reset alternative fills the shared group");
    }

    // Layout: Reihenfolge, gemeinsame Namen, "Nr.Gruppe", Invert/Suchtext.
    {
        const std::vector<FilterExpression> filters = {
            regex(L"(?<level>[A-Z]+) (\\d+)"),
            FilterExpression(SearchPattern{SearchMode::PlainText, L"plain", false, false}),
            regex(L"(x)(?<level>\\w+)", /*invert=*/true),
            regex(L"(?<id>#\\d+) (?<level>[a-z]+) (y)?"),
        };
        FilterGroupExtractor x(filters, FilterGroupScope::AllExpressions, kDefaultMaxFilterGroupColumns);
        check(keys(x) == L"level|1.2|id|4.3", L"layout order and shared names: " + keys(x));
        check(x.Layout().omittedColumns == 0, L"nothing omitted");
        const auto& level = x.Layout().columns[0];
        check(level.named && level.sources.size() == 2 && level.sources[1].expression == 3 &&
                  level.sources[1].group == 2,
              L"shared column has a source per expression");
        check(cells(x.Extract(0, L"at ERROR 42 now")) == L"ERROR|42||", L"expression 1 cells");
        check(cells(x.Extract(3, L"#7 warn z")) == L"warn||#7|", L"expression 4 cells, unset group empty");
        check(cells(x.Extract(1, L"plain")) == L"|||", L"plain text expression gives empty cells");
        check(cells(x.Extract(2, L"x")) == L"|||", L"inverted expression gives empty cells");
        check(cells(x.Extract(-1, L"")) == L"|||" && x.Extract(99, L"").size() == 4, L"marker / bad index");
        check(x.ExpressionPattern(3) == filters[3].pattern.pattern && x.ExpressionPattern(9).empty(),
              L"expression pattern for tooltips");

        FilterGroupExtractor main(filters, FilterGroupScope::MainExpression, kDefaultMaxFilterGroupColumns);
        check(keys(main) == L"level|1.2", L"scope main expression only");
        check(cells(main.Extract(3, L"#7 warn z")) == L"|", L"other expression gives nothing in main scope");

        FilterGroupExtractor limited(filters, FilterGroupScope::AllExpressions, 3);
        check(keys(limited) == L"level|1.2|id" && limited.Layout().omittedColumns == 1, L"maximum column count");
        check(cells(limited.Extract(3, L"#7 warn y")) == L"warn||#7", L"limited extraction");
        FilterGroupExtractor none(filters, FilterGroupScope::AllExpressions, 0);
        check(none.ColumnCount() == 0 && none.Layout().omittedColumns == 4, L"zero columns");
    }

    // (?J): doppelte Namen in einem Ausdruck - eine Spalte, erste beteiligte Gruppe.
    {
        const std::vector<FilterExpression> filters = {regex(L"(?J)(?<v>a)(b)|(?<v>c)")};
        FilterGroupExtractor x(filters, FilterGroupScope::AllExpressions, kDefaultMaxFilterGroupColumns);
        check(keys(x) == L"v|1.2", L"(?J) duplicate name is one column: " + keys(x));
        check(cells(x.Extract(0, L"ab")) == L"a|b", L"(?J) first alternative");
        check(cells(x.Extract(0, L"c")) == L"c|", L"(?J) second alternative fills the shared column");
    }
    return allPassed;
}

// [16] Messung des Zaehldurchlaufs (docs/Decisions.md #47): nur Tail auf
// einer grossen Datei - Zeit vom Start bis zur bekannten Basis -, zum
// Vergleich CF ueber dieselbe Datei. Aufruf: AVTailSmokeTests --bench-line-count <Datei>.
int RunLineCountBenchmark(const std::wstring& path) {
    EncodingConfig utf8;
    utf8.mode = EncodingConfig::Mode::Static;
    utf8.staticEncoding = Encoding::Utf8;
    // [21]: dieselben Ausdruecke wie in den Messungen von "[21] Optimierung
    // Filterengine" - der erste trifft nie (reine Zeilenarbeit).
    struct Case {
        const char* label;
        SearchPattern pattern;
    };
    const Case cases[] = {
        {"text 'no such text'", SearchPattern{SearchMode::PlainText, L"no such text in the file", false, false}},
        {"regex 'ERROR'      ", SearchPattern{SearchMode::Regex, L"ERROR", false, false}},
        {"text 'error' (ic)  ", SearchPattern{SearchMode::PlainText, L"error", true, false}},
        {"regex 'id=' (all)  ", SearchPattern{SearchMode::Regex, L"id=", false, false}},
        {"regex time+ERROR   ", SearchPattern{SearchMode::Regex, L"\\d{2}:\\d{2}\\.\\d{3}\\s+ERROR", false, false}},
        {"regex a.{0,40}b    ", SearchPattern{SearchMode::Regex, L"connection.{0,40}socket", false, false}},
        {"regex a.*b (ic)    ", SearchPattern{SearchMode::Regex, L"error.*session", true, false}},
        {"regex no literal   ", SearchPattern{SearchMode::Regex, L"\\b\\w{11,}\\b", false, false}},
    };
    constexpr auto kTimeout = std::chrono::minutes(30);
    for (int round = 0; round < 3; ++round) {
        for (int c = -1; c < static_cast<int>(std::size(cases)); ++c) {
            // c == -1: Zaehldurchlauf (Modus T, Basis der Zeilennummern).
            const FilterMode mode = c < 0 ? FilterMode::Tail : FilterMode::CurrentFile;
            const std::vector<FilterExpression> filters{c < 0 ? cases[0].pattern : cases[c].pattern};
            FileViewManager manager(path, utf8, LineEndingMode::CrAndLf, std::chrono::milliseconds(100), 1 << 20);
            LineFilterEngine engine(manager);
            manager.Start();
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            const auto start = std::chrono::steady_clock::now();
            engine.Start(mode, filters);
            const bool done = WaitUntil(
                [&] {
                    const FilterStatus s = engine.Status();
                    return mode == FilterMode::Tail ? s.lineBaseKnown : s.currentFile == FilterPhaseState::Finished;
                },
                kTimeout);
            const auto ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            const std::int64_t size = manager.CurrentDisplayWindow().fileSize;
            std::printf("%s %s %s: %lld ms, %.1f MiB/s, %zu hit(s)\n", c < 0 ? "count pass" : "CF filter ",
                        c < 0 ? "                   " : cases[c].label, done ? "done" : "TIMEOUT",
                        static_cast<long long>(ms),
                        ms > 0 ? (static_cast<double>(size) / (1 << 20)) / (static_cast<double>(ms) / 1000.0) : 0.0,
                        engine.Status().hitCount);
            manager.Stop();
        }
    }
    return 0;
}

}  // namespace avtail
