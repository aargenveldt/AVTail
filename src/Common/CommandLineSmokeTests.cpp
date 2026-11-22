// Smoke-Tests der Kommandozeile und der Logging-Einstellungen ([13]).
#include <string>
#include <vector>

#include "CommandLine.h"
#include "LogOptions.h"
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

std::wstring Yes(bool value) { return value ? L"yes" : L"no"; }

std::wstring LevelText(const std::optional<log::Level>& level) {
    return level ? log::LevelName(*level) : L"-";
}

std::wstring SizeText(const std::optional<std::uint64_t>& size) {
    return size ? std::to_wstring(*size) : L"-";
}

std::wstring IntText(const std::optional<int>& value) { return value ? std::to_wstring(*value) : L"-"; }

// "F:a|G:name" fuer die Liste der zu oeffnenden Eintraege.
std::wstring ItemsText(const std::vector<OpenItem>& items) {
    std::wstring text;
    for (const OpenItem& item : items) {
        if (!text.empty()) {
            text += L"|";
        }
        text += (item.kind == OpenItem::Kind::File ? L"F:" : L"G:") + item.value;
    }
    return text;
}

std::wstring ListText(const std::vector<std::wstring>& list) {
    std::wstring text;
    for (const std::wstring& entry : list) {
        if (!text.empty()) {
            text += L"|";
        }
        text += entry;
    }
    return text;
}

std::wstring ProblemsText(const std::vector<CommandLineProblem>& problems) {
    std::wstring text;
    for (const CommandLineProblem& problem : problems) {
        if (!text.empty()) {
            text += L"|";
        }
        switch (problem.kind) {
            case CommandLineProblem::Kind::MissingValue: text += L"missing:"; break;
            case CommandLineProblem::Kind::UnexpectedValue: text += L"unexpected:"; break;
            case CommandLineProblem::Kind::InvalidLevel: text += L"level:"; break;
            case CommandLineProblem::Kind::InvalidGenerations: text += L"generations:"; break;
            case CommandLineProblem::Kind::InvalidSize: text += L"size:"; break;
        }
        text += problem.argument;
    }
    return text;
}

}  // namespace

bool RunCommandLineSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[CommandLine]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };

    // Level.
    expect(L"level short", LevelText(log::ParseLevel(L"dbg")), L"Dbg");
    expect(L"level long", LevelText(log::ParseLevel(L"Warning")), L"Wrn");
    expect(L"level upper", LevelText(log::ParseLevel(L"VERBOSE")), L"Vbs");
    expect(L"level trimmed", LevelText(log::ParseLevel(L" trc ")), L"Trc");
    expect(L"level invalid", LevelText(log::ParseLevel(L"warn")), L"-");
    expect(L"level empty", LevelText(log::ParseLevel(L"")), L"-");

    // Groessen.
    expect(L"size bytes", SizeText(log::ParseByteSize(L"1000")), L"1000");
    expect(L"size b", SizeText(log::ParseByteSize(L"12b")), L"12");
    expect(L"size kb", SizeText(log::ParseByteSize(L"2KB")), L"2048");
    expect(L"size mb fraction", SizeText(log::ParseByteSize(L"1.5MB")), L"1572864");
    expect(L"size exponent", SizeText(log::ParseByteSize(L"1e3KB")), L"1024000");
    expect(L"size space unit", SizeText(log::ParseByteSize(L"10 mb")), L"10485760");
    expect(L"size gb", SizeText(log::ParseByteSize(L"1GB")), L"1073741824");
    expect(L"size rounds up", SizeText(log::ParseByteSize(L"0.1")), L"1");
    expect(L"size leading dot", SizeText(log::ParseByteSize(L".5KB")), L"512");
    expect(L"size zero", SizeText(log::ParseByteSize(L"0")), L"-");
    expect(L"size negative", SizeText(log::ParseByteSize(L"-1MB")), L"-");
    expect(L"size unit only", SizeText(log::ParseByteSize(L"MB")), L"-");
    expect(L"size unknown unit", SizeText(log::ParseByteSize(L"1TB")), L"-");
    expect(L"size inf", SizeText(log::ParseByteSize(L"inf")), L"-");
    expect(L"size hex", SizeText(log::ParseByteSize(L"0x10")), L"-");
    expect(L"size two dots", SizeText(log::ParseByteSize(L"1.2.3")), L"-");
    expect(L"size empty", SizeText(log::ParseByteSize(L"")), L"-");

    // Generationen.
    expect(L"generations", IntText(log::ParseGenerations(L"5")), L"5");
    expect(L"generations zero", IntText(log::ParseGenerations(L"0")), L"0");
    expect(L"generations clamp", IntText(log::ParseGenerations(L"250")), L"100");
    expect(L"generations huge", IntText(log::ParseGenerations(L"99999999999999999999")), L"100");
    expect(L"generations negative", IntText(log::ParseGenerations(L"-1")), L"-");
    expect(L"generations text", IntText(log::ParseGenerations(L"abc")), L"-");
    expect(L"generations dword clamp", std::to_wstring(log::ClampGenerations(0xFFFFFFFFu)), L"100");

    // Dateien und Parameter.
    {
        const CommandLineOptions o = ParseCommandLine({L"a.log", L"", L"C:\\x y\\b.log"});
        expect(L"plain files", ItemsText(o.items), L"F:a.log|F:C:\\x y\\b.log");
        expect(L"plain no log", Yes(o.logRequested), L"no");
        expect(L"plain no unknown", ListText(o.unknown), L"");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--log"});
        expect(L"log flag", Yes(o.logRequested), L"yes");
        expect(L"log flag level", LevelText(o.logLevel), L"-");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"/LOG", L"/Log-Level:dbg", L"/log-file=C:\\a b\\x.log"});
        expect(L"slash log", Yes(o.logRequested), L"yes");
        expect(L"slash level colon", LevelText(o.logLevel), L"Dbg");
        expect(L"slash file equals", o.logFile.value_or(L"-"), L"C:\\a b\\x.log");
        expect(L"slash no problems", ProblemsText(o.problems), L"");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--log-file=C:\\Temp\\Mein Log.log"});
        expect(L"log-file enables", Yes(o.logRequested), L"yes");
        expect(L"log-file value", o.logFile.value_or(L"-"), L"C:\\Temp\\Mein Log.log");
    }
    {
        // "--log-file:x" ist in der "--"-Form kein Wert - ein unbekannter
        // Parameter.
        const CommandLineOptions o = ParseCommandLine({L"--log-file:C:\\x.log"});
        expect(L"dashdash colon unknown", ListText(o.unknown), L"--log-file:C:\\x.log");
        expect(L"dashdash colon no log", Yes(o.logRequested), L"no");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--log-level=warning", L"--log-generations=7",
                                                       L"--log-maxsize=1.5MB", L"--log-overwrite"});
        expect(L"level value", LevelText(o.logLevel), L"Wrn");
        expect(L"generations value", IntText(o.logGenerations), L"7");
        expect(L"maxsize value", SizeText(o.logMaxSize), L"1572864");
        expect(L"overwrite", Yes(o.logOverwrite), L"yes");
        expect(L"values enable", Yes(o.logRequested), L"yes");
    }
    {
        const CommandLineOptions o =
            ParseCommandLine({L"--log-level=loud", L"--log-generations=-2", L"--log-maxsize=big", L"--log-file",
                              L"--log=1", L"--log-level="});
        expect(L"invalid values",
               ProblemsText(o.problems),
               L"level:--log-level=loud|generations:--log-generations=-2|size:--log-maxsize=big|"
               L"missing:--log-file|unexpected:--log=1|missing:--log-level=");
        expect(L"invalid level stays default", LevelText(o.logLevel), L"-");
        expect(L"invalid generations default", IntText(o.logGenerations), L"-");
        expect(L"invalid still enables", Yes(o.logRequested), L"yes");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--no-log", L"--log"});
        expect(L"no-log set", Yes(o.noLog), L"yes");
        expect(L"no-log with log", Yes(o.logRequested), L"yes");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--frobnicate", L"a.log", L"/x-y", L"--foo.log"});
        expect(L"unknown list", ListText(o.unknown), L"--frobnicate|/x-y|--foo.log");
        expect(L"unknown files kept", ItemsText(o.items), L"F:a.log");
    }
    {
        // "/" mit weiteren Trennzeichen oder Punkt: eine Datei.
        const CommandLineOptions o = ParseCommandLine({L"/var/log/a.log", L"/a.log", L"/\\x", L"/"});
        expect(L"slash paths are files", ItemsText(o.items), L"F:/var/log/a.log|F:/a.log|F:/\\x|F:/");
        expect(L"slash paths not unknown", ListText(o.unknown), L"");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"/?"});
        expect(L"help slash question", Yes(o.help), L"yes");
        const CommandLineOptions o2 = ParseCommandLine({L"--HELP"});
        expect(L"help dashdash", Yes(o2.help), L"yes");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--no-glob", L"*.log"});
        expect(L"no-glob", Yes(o.noGlob), L"yes");
        expect(L"no-glob file", ItemsText(o.items), L"F:*.log");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--", L"--log", L"/?", L"--"});
        expect(L"after dashdash files", ItemsText(o.items), L"F:--log|F:/?|F:--");
        expect(L"after dashdash no log", Yes(o.logRequested), L"no");
        expect(L"after dashdash no help", Yes(o.help), L"no");
    }
    {
        const CommandLineOptions o =
            ParseCommandLine({L"a.log", L"--fast-open=Server Logs", L"b.log", L"/fast-open:x", L"--fast-open"});
        expect(L"fast-open order", ItemsText(o.items), L"F:a.log|G:Server Logs|F:b.log|G:x");
        expect(L"fast-open missing", ProblemsText(o.problems), L"missing:--fast-open");
        expect(L"fast-open no log", Yes(o.logRequested), L"no");
    }

    log.push_back(ok ? L"  CommandLine OK" : L"  CommandLine FAILED");
    return ok;
}

}  // namespace avtail
