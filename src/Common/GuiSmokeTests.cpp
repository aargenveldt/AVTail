// Smoke tests for the pure (window-less) helpers behind the GUI ([12] GUI
// (in Phasen).md, Phase 1) - same pattern as SmokeTests.cpp: each test
// appends human-readable lines to `log` and returns overall success.
#include <string>
#include <vector>

#include "DisplayText.h"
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

    log.push_back(ok ? L"  DisplayText OK" : L"  DisplayText FAILED");
    return ok;
}

}  // namespace avtail
