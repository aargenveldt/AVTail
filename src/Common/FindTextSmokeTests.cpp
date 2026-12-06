// Smoke tests fuer [22] Find Text (FindText.h): Matcher, Suche in Datei und
// Trefferliste, Treffer-Cache.
#include <windows.h>

#include <string>
#include <vector>

#include "FindText.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

bool Expect(std::vector<std::wstring>& log, const std::wstring& what, const std::wstring& actual,
            const std::wstring& expected) {
    if (actual == expected) {
        return true;
    }
    log.push_back(L"  FAIL " + what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    return false;
}

FilterEntry Entry(const std::wstring& text, SearchMode mode = SearchMode::PlainText, bool invert = false) {
    FilterEntry entry;
    entry.text = text;
    entry.mode = mode;
    entry.invert = invert;
    return entry;
}

// Ergebnis als "L<index>#<Zeilennummer>" (Index der Zeile in `starts`),
// "none", "cancelled" bzw. "failed".
std::wstring Describe(const FindResult& result, const std::vector<std::int64_t>& starts) {
    switch (result.status) {
        case FindResult::Status::NotFound: return L"none";
        case FindResult::Status::Cancelled: return L"cancelled";
        case FindResult::Status::Failed: return L"failed";
        case FindResult::Status::Found: break;
    }
    for (std::size_t i = 0; i < starts.size(); ++i) {
        if (starts[i] == result.fileOffset) {
            return L"L" + std::to_wstring(i) + L"#" + std::to_wstring(result.lineNumber);
        }
    }
    return L"offset " + std::to_wstring(result.fileOffset);
}

}  // namespace

bool RunFindTextSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[FindText]");
    bool ok = true;

    // --- Matcher ---
    {
        const WordBoundaryConfig boundaries;
        FindMatcher text(Entry(L"error"), boundaries);
        ok &= Expect(log, L"text match", text.Matches(L"an error here") ? L"1" : L"0", L"1");
        ok &= Expect(log, L"text no match", text.Matches(L"an Error here") ? L"1" : L"0", L"0");
        FindMatcher invert(Entry(L"error", SearchMode::PlainText, true), boundaries);
        ok &= Expect(log, L"invert", invert.Matches(L"all fine") ? L"1" : L"0", L"1");
        FindMatcher regex(Entry(L"^id=\\d+$", SearchMode::Regex), boundaries);
        ok &= Expect(log, L"regex", regex.Matches(L"id=42") ? L"1" : L"0", L"1");
        FindMatcher broken(Entry(L"(", SearchMode::Regex), boundaries);
        ok &= Expect(log, L"invalid regex", broken.IsValid() ? L"1" : L"0", L"0");
        // Fundstellen zum Hervorheben der Trefferzeile.
        auto describe = [](const std::vector<MatchSpan>& spans) {
            std::wstring out;
            for (const MatchSpan& span : spans) {
                out += std::to_wstring(span.start) + L"+" + std::to_wstring(span.length) + L";";
            }
            return out;
        };
        ok &= Expect(log, L"spans", describe(text.Spans(L"error, no error")), L"0+5;10+5;");
        ok &= Expect(log, L"spans invert", describe(invert.Spans(L"all fine")), L"");
        FindMatcher digits(Entry(L"\\d+", SearchMode::Regex), boundaries);
        ok &= Expect(log, L"spans regex", describe(digits.Spans(L"a12b3")), L"1+2;4+1;");
    }

    // --- Suche in der Datei ---
    wchar_t tempDir[MAX_PATH + 1] = {};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring path = std::wstring(tempDir) + L"AVTail_FindText_SmokeTest.tmp";
    // Zeile i (0-basiert); Treffer "hit" in 1, 4, 5 und 9 (letzte, ohne
    // Terminator).
    std::vector<std::wstring> lines;
    for (int i = 0; i < 10; ++i) {
        const bool hit = i == 1 || i == 4 || i == 5 || i == 9;
        lines.push_back(L"line " + std::to_wstring(i) + (hit ? L" hit" : L" miss"));
    }
    std::string bytes;
    std::vector<std::int64_t> starts;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        starts.push_back(static_cast<std::int64_t>(bytes.size()));
        const std::wstring text = lines[i] + (i + 1 < lines.size() ? L"\r\n" : L"");
        for (wchar_t c : text) {
            bytes += static_cast<char>(c);
        }
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);

    const WordBoundaryConfig boundaries;
    FindMatcher hit(Entry(L"hit"), boundaries);
    for (std::size_t blockBytes : {std::size_t{8}, FileLineScanner::kBlockBytes}) {
        for (std::int64_t chunk : {std::int64_t{1}, std::int64_t{3}, std::int64_t{4096}}) {
            const std::wstring what =
                L"block " + std::to_wstring(blockBytes) + L", chunk " + std::to_wstring(chunk) + L": ";
            auto find = [&](FindDirection direction, std::optional<int> from, std::uint64_t fromLine = 0) {
                FileFindParams params;
                params.path = path;
                params.blockBytes = blockBytes;
                params.backwardChunkLines = chunk;
                params.direction = direction;
                if (from) {
                    params.from = starts[static_cast<std::size_t>(*from)];
                }
                params.fromLineNumber = fromLine;
                params.endOffset = static_cast<std::int64_t>(bytes.size());
                FindProgress progress;
                return Describe(FindInFile(params, hit, progress), starts);
            };
            ok &= Expect(log, what + L"forward from start", find(FindDirection::Forward, std::nullopt), L"L1#2");
            ok &= Expect(log, what + L"forward from hit", find(FindDirection::Forward, 1, 2), L"L4#5");
            ok &= Expect(log, what + L"forward from 4 (unnumbered)", find(FindDirection::Forward, 4), L"L5#0");
            ok &= Expect(log, what + L"forward to the open last line", find(FindDirection::Forward, 6, 7), L"L9#10");
            ok &= Expect(log, what + L"forward past the last", find(FindDirection::Forward, 9), L"none");
            ok &= Expect(log, what + L"backward from end", find(FindDirection::Backward, std::nullopt), L"L9#0");
            ok &= Expect(log, what + L"backward from 9", find(FindDirection::Backward, 9, 10), L"L5#6");
            ok &= Expect(log, what + L"backward from 4", find(FindDirection::Backward, 4, 5), L"L1#2");
            ok &= Expect(log, what + L"backward from 1", find(FindDirection::Backward, 1), L"none");
            ok &= Expect(log, what + L"backward from 0", find(FindDirection::Backward, 0), L"none");
        }
    }
    {
        FileFindParams params;
        params.path = path;
        params.direction = FindDirection::Forward;
        FindProgress progress;
        progress.cancel = true;
        ok &= Expect(log, L"cancelled", Describe(FindInFile(params, hit, progress), starts), L"cancelled");
        params.path = path + L".missing";
        FindProgress fresh;
        ok &= Expect(log, L"missing file", Describe(FindInFile(params, hit, fresh), starts), L"failed");
    }
    DeleteFileW(path.c_str());

    // --- Suche in der Trefferliste ---
    {
        // Eintraege mit Offsets 10, 20, ... 100; Text "e<offset>", ein Marker
        // bei 50; "x" in 20, 50 (Marker), 70.
        std::vector<FilterResultEntry> list;
        for (int i = 1; i <= 10; ++i) {
            FilterResultEntry entry;
            entry.fileOffset = i * 10;
            entry.lineNumber = static_cast<std::uint64_t>(i * 100);
            entry.filterIndex = i == 5 ? -1 : 0;
            list.push_back(entry);
        }
        HitListAccess access;
        access.lowerBound = [&](std::int64_t offset) {
            std::size_t index = 0;
            while (index < list.size() && list[index].fileOffset < offset) {
                ++index;
            }
            return index;
        };
        access.copy = [&](std::size_t first, std::size_t count, std::size_t& total) {
            total = list.size();
            std::vector<FilterResultEntry> out;
            for (std::size_t i = first; i < list.size() && i < first + count; ++i) {
                out.push_back(list[i]);
            }
            return out;
        };
        access.loadTexts = [&](const std::vector<FilterResultEntry>& entries) {
            std::vector<std::wstring> texts;
            for (const FilterResultEntry& entry : entries) {
                const bool x = entry.fileOffset == 20 || entry.fileOffset == 50 || entry.fileOffset == 70;
                texts.push_back(L"e" + std::to_wstring(entry.fileOffset) + (x ? L"x" : L""));
            }
            return texts;
        };
        FindMatcher x(Entry(L"x"), boundaries);
        auto find = [&](FindDirection direction, std::optional<std::int64_t> from) {
            FindProgress progress;
            const FindResult result = FindInHitList(access, direction, from, x, progress);
            if (result.status != FindResult::Status::Found) {
                return std::wstring(result.status == FindResult::Status::NotFound ? L"none" : L"other");
            }
            return std::to_wstring(result.fileOffset) + L"#" + std::to_wstring(result.lineNumber);
        };
        ok &= Expect(log, L"list forward from start", find(FindDirection::Forward, std::nullopt), L"20#200");
        ok &= Expect(log, L"list forward skips marker", find(FindDirection::Forward, 20), L"70#700");
        ok &= Expect(log, L"list forward past last", find(FindDirection::Forward, 70), L"none");
        ok &= Expect(log, L"list backward from end", find(FindDirection::Backward, std::nullopt), L"70#700");
        ok &= Expect(log, L"list backward skips marker", find(FindDirection::Backward, 70), L"20#200");
        ok &= Expect(log, L"list backward from 20", find(FindDirection::Backward, 20), L"none");
        ok &= Expect(log, L"list forward from a gap", find(FindDirection::Forward, 25), L"70#700");
    }

    // --- Treffer-Cache ---
    {
        FindHitCache cache(3);
        auto next = [&](std::int64_t from, FindDirection direction) {
            const std::optional<FindHit> hit = cache.Next(from, direction);
            return hit ? std::to_wstring(hit->fileOffset) : std::wstring(L"-");
        };
        auto content = [&]() {
            std::wstring text;
            for (const FindHit& hit : cache.Hits()) {
                text += std::to_wstring(hit.fileOffset) + L" ";
            }
            return text;
        };
        cache.Record(std::nullopt, FindDirection::Forward, {100, 1});
        cache.Record(100, FindDirection::Forward, {200, 2});
        cache.Record(200, FindDirection::Forward, {300, 3});
        ok &= Expect(log, L"cache chain", content(), L"100 200 300 ");
        ok &= Expect(log, L"cache next forward", next(100, FindDirection::Forward), L"200");
        ok &= Expect(log, L"cache next forward from between", next(150, FindDirection::Forward), L"200");
        ok &= Expect(log, L"cache next forward at the end", next(300, FindDirection::Forward), L"-");
        ok &= Expect(log, L"cache next backward", next(300, FindDirection::Backward), L"200");
        ok &= Expect(log, L"cache next backward at the start", next(100, FindDirection::Backward), L"-");
        ok &= Expect(log, L"cache next outside", next(50, FindDirection::Forward), L"-");
        cache.Record(300, FindDirection::Forward, {400, 0});
        ok &= Expect(log, L"cache capacity drops the front", content(), L"200 300 400 ");
        cache.Record(200, FindDirection::Backward, {150, 0});
        ok &= Expect(log, L"cache prepend drops the back", content(), L"150 200 300 ");
        cache.Record(300, FindDirection::Backward, {200, 2});
        ok &= Expect(log, L"cache known hit", content(), L"150 200 300 ");
        cache.Record(1000, FindDirection::Forward, {1100, 0});
        ok &= Expect(log, L"cache unconnected starts anew", content(), L"1100 ");
        ok &= Expect(log, L"cache line number", std::to_wstring(cache.At(1100) ? 1 : 0), L"1");
    }

    // --- Verlauf fuer den Dialog ---
    {
        FilterGroup single;
        single.entries.push_back(Entry(L"a"));
        FilterGroup multi = single;
        multi.entries.push_back(Entry(L"b"));
        FilterGroup scoped = single;
        scoped.kind = FilterGroupKind::Scoped;
        FilterGroup empty;
        empty.entries.push_back(Entry(L""));
        const std::vector<FilterGroup> filtered = SingleExpressionGroups({multi, single, scoped, empty, single});
        ok &= Expect(log, L"single expressions only", std::to_wstring(filtered.size()), L"2");
    }

    // --- Anzeige ---
    {
        bool absolute = false;
        ok &= Expect(log, L"position absolute", FormatFindPosition(1234567, 5, FindDirection::Forward, absolute),
                     L"1,234,567");
        ok &= Expect(log, L"position relative", FormatFindPosition(0, 1234, FindDirection::Backward, absolute),
                     L"-1,234");
        ok &= Expect(log, L"digits", GroupDigits(999), L"999");
    }

    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
