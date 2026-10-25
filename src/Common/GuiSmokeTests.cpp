// Smoke tests for the pure (window-less) helpers behind the GUI ([12] GUI
// (in Phasen).md, Phase 1) - same pattern as SmokeTests.cpp: each test
// appends human-readable lines to `log` and returns overall success.
#include <string>
#include <vector>

#include "DisplayText.h"
#include "RecentFileList.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

bool Expect(std::vector<std::wstring>& log, const wchar_t* what, const std::wstring& actual,
            const std::wstring& expected) {
    if (actual == expected) {
        return true;
    }
    log.push_back(std::wstring(L"  FAIL ") + what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    return false;
}

}  // namespace

bool RunDisplayTextSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[DisplayText]");
    bool ok = true;

    ok &= Expect(log, L"size 0", FormatFileSize(0), L"0 B");
    ok &= Expect(log, L"size 1023", FormatFileSize(1023), L"1023 B");
    ok &= Expect(log, L"size 1024", FormatFileSize(1024), L"1.0 KiB");
    ok &= Expect(log, L"size 1536", FormatFileSize(1536), L"1.5 KiB");
    ok &= Expect(log, L"size just below 1 MiB rounds up a unit", FormatFileSize(1024 * 1024 - 1), L"1.0 MiB");
    ok &= Expect(log, L"size 80.3 MiB", FormatFileSize(static_cast<std::int64_t>(80.3 * 1024 * 1024)),
                 L"80.3 MiB");
    ok &= Expect(log, L"size 5 GiB", FormatFileSize(std::int64_t{5} << 30), L"5.0 GiB");
    ok &= Expect(log, L"size 2 TiB stays GiB", FormatFileSize(std::int64_t{2} << 40), L"2048.0 GiB");
    ok &= Expect(log, L"size negative", FormatFileSize(-5), L"0 B");

    ok &= Expect(log, L"name of path", FileNameOf(L"C:\\logs\\app.log"), L"app.log");
    ok &= Expect(log, L"name of UNC", FileNameOf(L"\\\\host\\share\\x.txt"), L"x.txt");
    ok &= Expect(log, L"name of forward slashes", FileNameOf(L"C:/a/b.txt"), L"b.txt");
    ok &= Expect(log, L"name without separator", FileNameOf(L"plain.txt"), L"plain.txt");

    // Tab-Reiter ([12]: n = 30, Minimum 20).
    ok &= Expect(log, L"tab name short", AbbreviateFileName(L"short.log", 30), L"short.log");
    ok &= Expect(log, L"tab name long", AbbreviateFileName(L"averyverylongfilename_20251025_01.log", 30),
                 L"averyverylong...0251025_01.log");
    ok &= Expect(log, L"tab name below minimum", AbbreviateFileName(L"averyverylongfilename_20251025_01.log", 10),
                 L"ave...0251025_01.log");
    ok &= Expect(log, L"tab name without extension", AbbreviateFileName(L"noextension_but_quite_long_name_here", 25),
                 L"noextension_..._name_here");
    ok &= Expect(log, L"tab name huge extension", AbbreviateFileName(L"x.averyveryveryveryverylongextension", 25),
                 L"x.averyveryveryveryver...");

    // Recent-Liste ([12]: x = 50).
    ok &= Expect(log, L"path short", AbbreviatePath(L"C:\\logs\\app.log", 50), L"C:\\logs\\app.log");
    ok &= Expect(log, L"path drive",
                 AbbreviatePath(L"C:\\Program Files\\Vendor\\Product\\logs\\2026\\october\\service.log", 50),
                 L"C:\\...\\Product\\logs\\2026\\october\\service.log");
    ok &= Expect(log, L"path UNC",
                 AbbreviatePath(L"\\\\fileserver\\share\\department\\team\\project\\logs\\service.log", 50),
                 L"\\\\fil...\\department\\team\\project\\logs\\service.log");
    ok &= Expect(log, L"path long name",
                 AbbreviatePath(L"C:\\a\\averyveryveryverylongfilename_with_many_parts_20261025.log", 50),
                 L"C:\\...\\averyveryv...s_20261025.log");
    ok &= Expect(log, L"path long name, dirs kept",
                 AbbreviatePath(L"D:\\data\\x\\y\\z\\a_file_name_that_is_exactly_long_enough_to_need_cut.txt", 40),
                 L"D:\\...\\x\\y\\z\\a_file_nam...o_need_cut.txt");

    log.push_back(ok ? L"  DisplayText OK" : L"  DisplayText FAILED");
    return ok;
}

bool RunRecentFileListSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[RecentFileList]");
    bool ok = true;
    auto joined = [](const RecentFileList& list) {
        std::wstring text;
        for (const std::wstring& item : list.Items()) {
            text += (text.empty() ? L"" : L"|") + item;
        }
        return text;
    };

    RecentFileList list(3);
    list.Add(L"C:\\a.log");
    list.Add(L"C:\\b.log");
    ok &= Expect(log, L"newest first", joined(list), L"C:\\b.log|C:\\a.log");
    list.Add(L"c:\\A.LOG");
    ok &= Expect(log, L"re-add moves to front (case-insensitive)", joined(list), L"c:\\A.LOG|C:\\b.log");
    list.Add(L"C:\\c.log");
    list.Add(L"C:\\d.log");
    ok &= Expect(log, L"capacity", joined(list), L"C:\\d.log|C:\\c.log|c:\\A.LOG");
    list.Add(L"");
    ok &= Expect(log, L"empty ignored", joined(list), L"C:\\d.log|C:\\c.log|c:\\A.LOG");

    list.Assign({L"C:\\x.log", L"", L"C:\\X.log", L"C:\\y.log", L"C:\\z.log", L"C:\\w.log"});
    ok &= Expect(log, L"assign drops empty/duplicates, trims", joined(list), L"C:\\x.log|C:\\y.log|C:\\z.log");

    log.push_back(ok ? L"  RecentFileList OK" : L"  RecentFileList FAILED");
    return ok;
}

}  // namespace avtail
