// Smoke-Tests der Makroexpansion ([13] "Fast Open").
#include <windows.h>

#include <string>
#include <vector>

#include "PathMacros.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

using macros::Problem;
using macros::Target;

// 2026-03-05 14:07:09.1234567 UTC (ein Donnerstag).
FILETIME FixedNow() {
    SYSTEMTIME fields{2026, 3, 4, 5, 14, 7, 9, 0};
    FILETIME time{};
    SystemTimeToFileTime(&fields, &time);
    ULARGE_INTEGER ticks{};
    ticks.LowPart = time.dwLowDateTime;
    ticks.HighPart = time.dwHighDateTime;
    ticks.QuadPart += 1'234'567;
    time.dwLowDateTime = ticks.LowPart;
    time.dwHighDateTime = ticks.HighPart;
    return time;
}

bool ExpectText(std::vector<std::wstring>& log, const std::wstring& input, Target target,
                const std::wstring& expected) {
    const macros::ExpandResult result = macros::Expand(input, target, FixedNow());
    if (!result.problem && result.text == expected) {
        return true;
    }
    log.push_back(L"  FAIL \"" + input + L"\": got \"" + result.text + L"\"" +
                  (result.problem ? L" (problem)" : L"") + L", expected \"" + expected + L"\"");
    return false;
}

bool ExpectProblem(std::vector<std::wstring>& log, const std::wstring& input, Problem::Kind kind,
                   std::size_t offset, const std::wstring& detail = {}) {
    const std::optional<Problem> problem = macros::Validate(input);
    const macros::ExpandResult expanded = macros::Expand(input, Target::Plain, FixedNow());
    const bool ok = problem && problem->kind == kind && problem->offset == offset && problem->detail == detail &&
                    expanded.problem && expanded.problem->kind == kind;
    if (!ok) {
        log.push_back(L"  FAIL problem \"" + input + L"\": " +
                      (problem ? L"kind " + std::to_wstring(static_cast<int>(problem->kind)) + L" at " +
                                     std::to_wstring(problem->offset) + L" \"" + problem->detail + L"\""
                               : std::wstring(L"none")));
    }
    return ok;
}

// Lokales Datum des festen Zeitpunkts plus `days`, als "yyyyMMdd".
SYSTEMTIME LocalDate(int days) {
    const FILETIME now = FixedNow();
    SYSTEMTIME utc{};
    FileTimeToSystemTime(&now, &utc);
    SYSTEMTIME local{};
    SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
    FILETIME localFile{};
    SystemTimeToFileTime(&local, &localFile);
    ULARGE_INTEGER ticks{};
    ticks.LowPart = localFile.dwLowDateTime;
    ticks.HighPart = localFile.dwHighDateTime;
    ticks.QuadPart += static_cast<long long>(days) * 864'000'000'000LL;
    localFile.dwLowDateTime = ticks.LowPart;
    localFile.dwHighDateTime = ticks.HighPart;
    SYSTEMTIME result{};
    FileTimeToSystemTime(&localFile, &result);
    return result;
}

std::wstring Two(int value) {
    return (value < 10 ? L"0" : L"") + std::to_wstring(value);
}

std::wstring Compact(const SYSTEMTIME& date) {
    return std::to_wstring(date.wYear) + Two(date.wMonth) + Two(date.wDay);
}

}  // namespace

bool RunPathMacrosSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[PathMacros]");
    bool ok = true;

    // TIMESTAMPUTC: exakt.
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC}", Target::Plain, L"20260305-140709");
    ok &= ExpectText(log, L"{x:timestamputc::yyyy-MM-ddTHH:mm:ss.fffffff}", Target::Plain,
                     L"2026-03-05T14:07:09.1234567");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC:-1.02:00:00:yyyyMMddHH}", Target::Plain, L"2026030412");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC:+00:00:00.5:ss.FFF}", Target::Plain, L"09.623");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC:00:30:00:HHmm}", Target::Plain, L"1437");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::dddd MMM d, %y h tt K}", Target::Plain, L"Thursday Mar 5, 26 2 PM Z");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::ddd MMMM yyyyy}", Target::Plain, L"Thu March 02026");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::'yyyy'\\H\"MM\"}", Target::Plain, L"yyyyHMM");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::%d}", Target::Plain, L"5");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::HH\\}mm}", Target::Plain, L"14}07");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::F}", Target::Plain, L"1");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC:-00:07:09.1234567:FFFFFFF|ss}", Target::Plain, L"|00");

    // Einfuegen in Glob und Regex.
    ok &= ExpectText(log, L"a_{x:TIMESTAMPUTC::[HH]*}.log", Target::Glob, L"a_[[]14][*].log");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::yyyy.MM(HH)}\\.log", Target::Regex, L"2026\\.03\\(14\\)\\.log");
    ok &= ExpectText(log, L"{x:TIMESTAMPUTC::yyyy.MM}", Target::Plain, L"2026.03");

    // Kein Makro: unveraendert.
    ok &= ExpectText(log, L"{x}{y:DATE}{x-DATE}x:DATE}", Target::Plain, L"{x}{y:DATE}{x-DATE}x:DATE}");
    ok &= ExpectText(log, L"", Target::Plain, L"");

    // DATE: lokal, gegen dieselbe API gerechnet.
    ok &= ExpectText(log, L"{x:DATE::yyyyMMdd}", Target::Plain, Compact(LocalDate(0)));
    ok &= ExpectText(log, L"app_{X:Date:-1:yyyyMMdd}.log", Target::Plain, L"app_" + Compact(LocalDate(-1)) + L".log");
    ok &= ExpectText(log, L"{x:DATE:+30:yyyyMMdd}", Target::Plain, Compact(LocalDate(30)));
    ok &= ExpectText(log, L"{x:DATE:-365:yyyyMMdd}", Target::Plain, Compact(LocalDate(-365)));
    {
        const SYSTEMTIME today = LocalDate(0);
        ok &= ExpectText(log, L"{x:DATE}", Target::Plain,
                         std::to_wstring(today.wYear) + L"-" + Two(today.wMonth) + L"-" + Two(today.wDay));
        ok &= ExpectText(log, L"{x:DATE::d M yy \\d MMM MMMM}", Target::Plain,
                         std::to_wstring(today.wDay) + L" 3 26 d MAR March");
        wchar_t separator[8]{};
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDATE, separator, 8);
        ok &= ExpectText(log, L"{x:DATE::dd.MM}", Target::Plain,
                         Two(today.wDay) + separator + Two(today.wMonth));
        ok &= ExpectText(log, L"{x:DATE::dd\\.MM}", Target::Plain, Two(today.wDay) + L"." + Two(today.wMonth));
    }

    // TIMESTAMP (lokal) gegen TIMESTAMPUTC: nur der Abstand ist bekannt.
    {
        const macros::ExpandResult local = macros::Expand(L"{x:TIMESTAMP::zzz}", Target::Plain, FixedNow());
        const bool zoneOk =
            !local.problem && local.text.size() == 6 && (local.text[0] == L'+' || local.text[0] == L'-');
        ok &= zoneOk;
        if (!zoneOk) {
            log.push_back(L"  FAIL TIMESTAMP zzz: \"" + local.text + L"\"");
        }
    }

    // Probleme.
    ok &= ExpectProblem(log, L"{x:DATE", Problem::Kind::Unclosed, 0);
    ok &= ExpectProblem(log, L"ab{x:DATE::yyyy", Problem::Kind::Unclosed, 2);
    ok &= ExpectProblem(log, L"ab{x:FOO}", Problem::Kind::UnknownMacro, 2, L"FOO");
    ok &= ExpectProblem(log, L"{x:DATE:abc}", Problem::Kind::InvalidParam, 8);
    ok &= ExpectProblem(log, L"{x:DATE:+}", Problem::Kind::InvalidParam, 8);
    ok &= ExpectProblem(log, L"{x:TIMESTAMP:25:00:00}", Problem::Kind::InvalidParam, 13);
    ok &= ExpectProblem(log, L"{x:TIMESTAMP:1:00}", Problem::Kind::InvalidParam, 13);
    ok &= ExpectProblem(log, L"{x:TIMESTAMP:-1:00:00x}", Problem::Kind::InvalidParam, 13);
    ok &= ExpectProblem(log, L"{x:DATE::ddd}", Problem::Kind::InvalidFormat, 9);
    ok &= ExpectProblem(log, L"{x:DATE::yyyy-yyy}", Problem::Kind::InvalidFormat, 14);
    ok &= ExpectProblem(log, L"{x:TIMESTAMP::ffffffff}", Problem::Kind::InvalidFormat, 14);
    ok &= ExpectProblem(log, L"{x:TIMESTAMP::'abc}", Problem::Kind::InvalidFormat, 14);
    ok &= ExpectProblem(log, L"ok {x:DATE} then {x:DATE::MMMMM}", Problem::Kind::InvalidFormat, 26);

    // Validate / ContainsMacro / EscapeRegex.
    ok &= !macros::Validate(L"{x:DATE:-1}").has_value() && !macros::Validate(L"plain").has_value() &&
          !macros::Validate(L"{x:TIMESTAMP:-2.00:00:00:yyyy}").has_value();
    ok &= macros::ContainsMacro(L"a{X:date}") && !macros::ContainsMacro(L"{x}") && !macros::ContainsMacro(L"{y:DATE}");
    ok &= macros::EscapeRegex(L"a.b*c{1}") == L"a\\.b\\*c\\{1\\}";
    if (!ok) {
        log.push_back(L"  FAIL Validate/ContainsMacro/EscapeRegex or earlier");
    }

    // Katalog der Makrohilfe: Einfuegetext und Beispiele gueltig, das
    // Ergebnis ohne ":" und "/" (als Dateiname verwendbar), jedes Makro
    // genau einmal.
    std::vector<std::wstring> names;
    for (const macros::MacroInfo& info : macros::Catalog()) {
        for (const std::wstring& name : names) {
            if (_wcsicmp(name.c_str(), info.name) == 0) {
                log.push_back(L"  FAIL catalog: duplicate " + name);
                ok = false;
            }
        }
        names.push_back(info.name);
        std::vector<const wchar_t*> texts = info.examples;
        texts.push_back(info.insertText);
        if (std::wstring(info.insertText).find(info.name) == std::wstring::npos || info.examples.empty()) {
            log.push_back(std::wstring(L"  FAIL catalog: ") + info.name + L" insert text or examples");
            ok = false;
        }
        for (const wchar_t* text : texts) {
            const macros::ExpandResult result = macros::Expand(text, Target::Plain, FixedNow());
            if (result.problem || result.text.find_first_of(L":/{}") != std::wstring::npos) {
                log.push_back(std::wstring(L"  FAIL catalog example \"") + text + L"\" -> \"" + result.text + L"\"");
                ok = false;
            }
        }
    }
    ok &= names.size() == 3;

    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
