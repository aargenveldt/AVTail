// Build-Informationen (About-Dialog, Release-Notes): plausible Versionen aus
// den Makros dieser Uebersetzung, Baseline als Commit-Hash, beide Ausgaben
// (About-Text, Markdown der Release-Notes) mit allen Angaben.

#include <regex>
#include <string>
#include <vector>

#include "BuildInfo.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

bool ExpectMatch(std::vector<std::wstring>& log, const wchar_t* what, const std::wstring& value,
                 const wchar_t* pattern) {
    if (std::regex_match(value, std::wregex(pattern))) {
        log.push_back(std::wstring(L"  ok   ") + what + L": " + value);
        return true;
    }
    log.push_back(std::wstring(L"  FAIL ") + what + L": \"" + value + L"\" does not match " + pattern);
    return false;
}

bool ExpectContainsAll(std::vector<std::wstring>& log, const wchar_t* what, const std::wstring& text,
                       const BuildInfo& info) {
    for (const std::wstring* value : {&info.msvc, &info.pcre2, &info.toml, &info.vcpkgBaseline}) {
        if (text.find(*value) == std::wstring::npos) {
            log.push_back(std::wstring(L"  FAIL ") + what + L" misses \"" + *value + L"\": \"" + text + L"\"");
            return false;
        }
    }
    log.push_back(std::wstring(L"  ok   ") + what + L" names all values");
    return true;
}

}  // namespace

bool RunBuildInfoSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"BuildInfo:");
    const BuildInfo info = CompiledBuildInfo();
    bool ok = true;
    ok &= ExpectMatch(log, L"MSVC", info.msvc, L"[0-9]{2}\\.[0-9]{2}\\.[0-9]{5}");
    ok &= ExpectMatch(log, L"PCRE2", info.pcre2, L"[0-9]+\\.[0-9]+");
    ok &= ExpectMatch(log, L"toml++", info.toml, L"[0-9]+\\.[0-9]+\\.[0-9]+");
    ok &= ExpectMatch(log, L"vcpkg baseline", info.vcpkgBaseline, L"[0-9a-f]{40}");
    ok &= ExpectContainsAll(log, L"About text", FormatBuildInfo(info), info);
    const std::wstring markdown = FormatBuildInfoMarkdown(info);
    ok &= ExpectContainsAll(log, L"Release notes", markdown, info);
    for (wchar_t c : markdown) {
        if (c > 0x7F) {
            log.push_back(L"  FAIL Release notes text is not ASCII");
            ok = false;
            break;
        }
    }
    return ok;
}

}  // namespace avtail
