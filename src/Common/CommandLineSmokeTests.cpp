// Smoke-Tests der Kommandozeile und der Logging-Einstellungen ([13]).
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "CommandLine.h"
#include "LogConfig.h"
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

// [17] "1:a|2:b" - Zielansicht und Datei.
std::wstring ViewsText(const std::vector<OpenItem>& items) {
    std::wstring text;
    for (const OpenItem& item : items) {
        if (!text.empty()) {
            text += L"|";
        }
        text += std::to_wstring(item.view) + L":" + item.value;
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
            case CommandLineProblem::Kind::InvalidView: text += L"view:"; break;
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
        expect(L"help is not the panel", Yes(o2.helpPanel), L"no");
        const CommandLineOptions o3 = ParseCommandLine({L"--help-panel"});
        expect(L"help panel", Yes(o3.helpPanel), L"yes");
        expect(L"help panel is not plain help", Yes(o3.help), L"no");
        expect(L"help panel not unknown", ListText(o3.unknown), L"");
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
    // [17] Zielansicht als Praefix.
    {
        const CommandLineOptions o =
            ParseCommandLine({L"1:C:\\meine\\Datei.txt", L"2:D:\\meine\\andere\\Datei.txt", L"plain.log"});
        expect(L"view prefixes", ViewsText(o.items), L"1:C:\\meine\\Datei.txt|2:D:\\meine\\andere\\Datei.txt|1:plain.log");
        expect(L"view prefixes no problems", ProblemsText(o.problems), L"");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"2:C:\\logs\\*.log", L"2:relative\\x.log", L"C:\\x.log"});
        expect(L"view prefix wildcard", ViewsText(o.items), L"2:C:\\logs\\*.log|2:relative\\x.log|1:C:\\x.log");
    }
    {
        const CommandLineOptions o =
            ParseCommandLine({L"0:a.log", L"3:b.log", L"12:c.log", L"2:", L"1:stream", L"x1:y.log"});
        expect(L"view prefix invalid", ProblemsText(o.problems), L"view:0:a.log|view:3:b.log|view:12:c.log|view:2:");
        // "1:stream" ist immer das Praefix ("1" mit NTFS-Datenstrom ist nicht
        // erreichbar); "x1:" ist kein Praefix.
        expect(L"view prefix wins", ViewsText(o.items), L"1:stream|1:x1:y.log");
    }
    {
        const CommandLineOptions o = ParseCommandLine({L"--", L"2:a.log", L"--log"});
        expect(L"view prefix after dashdash", ViewsText(o.items), L"2:a.log|1:--log");
    }
    {
        // [15] Export/Import der Konfiguration.
        const CommandLineOptions o =
            ParseCommandLine({L"--export-config=C:\\x y\\a.toml", L"/import-config:b.toml", L"--import-config"});
        expect(L"export-config", o.exportConfig.value_or(L"-"), L"C:\\x y\\a.toml");
        expect(L"import-config", o.importConfig.value_or(L"-"), L"b.toml");
        expect(L"import-config missing", ProblemsText(o.problems), L"missing:--import-config");
        expect(L"config no items", std::to_wstring(o.items.size()), L"0");
    }
    {
        // [15] Phase 2: Konfigurationsdatei, Registry loeschen.
        const CommandLineOptions o =
            ParseCommandLine({L"--config-file=my.config.toml", L"/clear-configuration-from-registry", L"--config-file="});
        expect(L"config-file", o.configFile.value_or(L"-"), L"my.config.toml");
        expect(L"clear registry", Yes(o.clearRegistry), L"yes");
        expect(L"config-file missing", ProblemsText(o.problems), L"missing:--config-file=");
    }

    log.push_back(ok ? L"  CommandLine OK" : L"  CommandLine FAILED");
    return ok;
}

}  // namespace avtail

// ---------------------------------------------------------------------------
// Logging-Konfiguration und gemeinsame Logdatei ([13], docs/Decisions.md #10)
// ---------------------------------------------------------------------------

namespace avtail {

namespace {

std::wstring TempDirectory() {
    wchar_t buffer[MAX_PATH + 1];
    const DWORD length = GetTempPathW(MAX_PATH + 1, buffer);
    return std::wstring(buffer, length);
}

bool ReadAll(const std::wstring& path, std::string& contents) {
    contents.clear();
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    char buffer[65536];
    DWORD read = 0;
    while (ReadFile(handle, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
        contents.append(buffer, read);
    }
    CloseHandle(handle);
    return true;
}

void WriteAllText(const std::wstring& path, const std::string& text) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    WriteFile(handle, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(handle);
}

std::uint64_t SizeOf(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        return 0;
    }
    return (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// Loescht das Verzeichnis samt Inhalt (eine Ebene Unterverzeichnisse reicht
// hier nicht - rekursiv).
void RemoveTree(const std::wstring& directory) {
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = data.cFileName;
            if (name == L"." || name == L"..") {
                continue;
            }
            const std::wstring full = directory + L"\\" + name;
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                RemoveTree(full);
            } else {
                DeleteFileW(full.c_str());
            }
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    RemoveDirectoryW(directory.c_str());
}

std::size_t CountOf(const std::string& text, const std::string& needle) {
    std::size_t count = 0;
    for (std::size_t pos = text.find(needle); pos != std::string::npos; pos = text.find(needle, pos + 1)) {
        ++count;
    }
    return count;
}

// Hat jede Zeile die sieben Felder und endet mit CRLF?
bool AllLinesComplete(const std::string& text, std::size_t& lines) {
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find("\r\n", start);
        if (end == std::string::npos) {
            return false;
        }
        const std::string line = text.substr(start, end - start);
        if (CountOf(line, " | ") < 6) {
            return false;
        }
        ++lines;
        start = end + 2;
    }
    return true;
}

}  // namespace

int RunLogWriterChild(const std::vector<std::wstring>& args) {
    // args: Pfad, Kind-Nummer, Zeilen, maxSize, Generationen.
    if (args.size() < 5) {
        return 2;
    }
    log::Options options;
    options.path = args[0];
    options.minLevel = log::Level::Vbs;
    options.maxSizeBytes = std::stoull(args[3]);
    options.generations = std::stoi(args[4]);
    if (!log::Initialize(options).ok) {
        return 3;
    }
    const int lines = std::stoi(args[2]);
    for (int i = 0; i < lines; ++i) {
        log::Write(log::Level::Inf, "Child::Run",
                   L"child " + args[1] + L" line " + std::to_wstring(i) + L" end " + std::wstring(40, L'x'));
    }
    log::Shutdown();
    return 0;
}

bool RunLogConfigSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[LogConfig]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };
    auto source = [](log::ActivationSource value) {
        switch (value) {
            case log::ActivationSource::None: return std::wstring(L"none");
            case log::ActivationSource::CommandLine: return std::wstring(L"cmd");
            case log::ActivationSource::Registry: return std::wstring(L"reg");
        }
        return std::wstring(L"?");
    };

    const std::wstring defaultPath = log::DefaultLogPath();
    expect(L"default path suffix",
           Yes(defaultPath.size() > 30 &&
               defaultPath.compare(defaultPath.size() - 30, 30, L"\\Aargenveldt\\AVTail\\AVTail.log") == 0),
           L"yes");
    expect(L"default path expanded", Yes(defaultPath.find(L'%') == std::wstring::npos), L"yes");

    {
        const log::Config c = log::ResolveConfig(CommandLineOptions{}, log::RegistryValues{});
        expect(L"nothing disabled", Yes(c.enabled), L"no");
        expect(L"nothing defaults level", log::LevelName(c.options.minLevel), L"Inf");
        expect(L"nothing defaults path", c.options.path, defaultPath);
        expect(L"nothing defaults size", std::to_wstring(c.options.maxSizeBytes), L"10485760");
        expect(L"nothing defaults generations", std::to_wstring(c.options.generations), L"3");
        expect(L"nothing no warnings", std::to_wstring(c.warnings.size()), L"0");
    }
    {
        log::RegistryValues r;
        r.enabled = 1;
        r.level = L"debug";
        r.file = L"%TEMP%\\reg.log";
        r.generations = 500;
        r.maxSize = L"2MB";
        r.overwrite = 1;
        r.openErrorNotice = L"toast";
        const log::Config c = log::ResolveConfig(CommandLineOptions{}, r);
        expect(L"registry enabled", Yes(c.enabled), L"yes");
        expect(L"registry source", source(c.source), L"reg");
        expect(L"registry level", log::LevelName(c.options.minLevel), L"Dbg");
        expect(L"registry path expanded",
               Yes(c.options.path.find(L'%') == std::wstring::npos && c.options.path.size() > 8 &&
                   c.options.path.compare(c.options.path.size() - 8, 8, L"\\reg.log") == 0),
               L"yes");
        expect(L"registry generations clamped", std::to_wstring(c.options.generations), L"100");
        expect(L"registry size", std::to_wstring(c.options.maxSizeBytes), L"2097152");
        expect(L"registry overwrite", Yes(c.options.overwrite), L"yes");
        expect(L"registry toast", Yes(c.openErrorNotice == log::NoticeStyle::Toast), L"yes");
        expect(L"registry no warnings", std::to_wstring(c.warnings.size()), L"0");

        // Kommandozeile vor Registry, Wert fuer Wert.
        const CommandLineOptions cmd = ParseCommandLine({L"--log-level=err", L"--log-maxsize=1KB"});
        const log::Config m = log::ResolveConfig(cmd, r);
        expect(L"merge source", source(m.source), L"cmd");
        expect(L"merge level from cmd", log::LevelName(m.options.minLevel), L"Err");
        expect(L"merge size from cmd", std::to_wstring(m.options.maxSizeBytes), L"1024");
        expect(L"merge generations from reg", std::to_wstring(m.options.generations), L"100");

        // Ungueltiger Level auf der Kommandozeile: Registry-Wert gilt.
        const log::Config inv = log::ResolveConfig(ParseCommandLine({L"--log-level=loud"}), r);
        expect(L"invalid cmd level falls back", log::LevelName(inv.options.minLevel), L"Dbg");

        const log::Config off = log::ResolveConfig(ParseCommandLine({L"--log", L"--no-log"}), r);
        expect(L"no-log wins", Yes(off.enabled), L"no");
    }
    {
        log::RegistryValues r;
        r.enabled = 0;
        const log::Config c = log::ResolveConfig(ParseCommandLine({L"--log-file=rel\\x.log"}), r);
        expect(L"cmd enables despite registry 0", Yes(c.enabled), L"yes");
        expect(L"relative path resolved", c.options.path, log::ResolveLogPath(L"rel\\x.log"));
        expect(L"relative path absolute", Yes(c.options.path.size() > 2 && c.options.path[1] == L':'), L"yes");
    }
    {
        log::RegistryValues r;
        r.enabled = 1;
        r.level = L"loud";
        r.maxSize = L"huge";
        r.generationsInvalid = true;
        r.openErrorNotice = L"popup";
        r.file = L"  ";
        const log::Config c = log::ResolveConfig(CommandLineOptions{}, r);
        expect(L"invalid registry warnings", std::to_wstring(c.warnings.size()), L"4");
        expect(L"invalid registry level default", log::LevelName(c.options.minLevel), L"Inf");
        expect(L"invalid registry size default", std::to_wstring(c.options.maxSizeBytes), L"10485760");
        expect(L"invalid registry generations default", std::to_wstring(c.options.generations), L"3");
        expect(L"blank registry file default", c.options.path, defaultPath);
        expect(L"invalid notice dialog", Yes(c.openErrorNotice == log::NoticeStyle::Dialog), L"yes");

        // Von der Kommandozeile ueberschriebene ungueltige Werte warnen nicht.
        const log::Config m =
            log::ResolveConfig(ParseCommandLine({L"--log-level=inf", L"--log-maxsize=1MB", L"--log-generations=1"}), r);
        expect(L"overridden values no warning", std::to_wstring(m.warnings.size()), L"1");
    }

    log.push_back(ok ? L"  LogConfig OK" : L"  LogConfig FAILED");
    return ok;
}

bool RunSharedLogSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[SharedLog]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };

    const std::wstring root = TempDirectory() + L"AVTail_SharedLog_" + std::to_wstring(GetCurrentProcessId());
    RemoveTree(root);

    expect(L"generation path", log::GenerationPath(L"C:\\x.y\\AVTail.log", 2), L"C:\\x.y\\AVTail.2.log");
    expect(L"generation path no ext", log::GenerationPath(L"C:\\x.y\\AVTail", 1), L"C:\\x.y\\AVTail.1");

    // --- Mehrere Prozesse schreiben gleichzeitig, mit Rotation. Fehlende
    // Verzeichnisse legt Initialize() an.
    {
        const std::wstring path = root + L"\\a\\b\\shared.log";
        constexpr int kChildren = 3;
        constexpr int kLines = 1500;
        constexpr std::uint64_t kMaxSize = 32 * 1024;
        constexpr int kGenerations = 60;  // Genug, dass nichts verloren geht.

        wchar_t self[MAX_PATH];
        GetModuleFileNameW(nullptr, self, MAX_PATH);
        std::vector<HANDLE> processes;
        for (int child = 0; child < kChildren; ++child) {
            std::wstring commandLine = L"\"" + std::wstring(self) + L"\" --log-writer \"" + path + L"\" " +
                                       std::to_wstring(child) + L" " + std::to_wstring(kLines) + L" " +
                                       std::to_wstring(kMaxSize) + L" " + std::to_wstring(kGenerations);
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION info{};
            if (CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup,
                               &info)) {
                CloseHandle(info.hThread);
                processes.push_back(info.hProcess);
            }
        }
        expect(L"children started", std::to_wstring(processes.size()), std::to_wstring(kChildren));
        bool allExited = true;
        for (HANDLE process : processes) {
            DWORD exitCode = 1;
            allExited &= WaitForSingleObject(process, 60000) == WAIT_OBJECT_0;
            GetExitCodeProcess(process, &exitCode);
            allExited &= exitCode == 0;
            CloseHandle(process);
        }
        expect(L"children exit 0", Yes(allExited), L"yes");

        std::string all;
        std::size_t lines = 0;
        bool complete = true;
        bool sizesOk = true;
        int files = 0;
        for (int generation = 0; generation <= kGenerations; ++generation) {
            const std::wstring file = generation == 0 ? path : log::GenerationPath(path, generation);
            std::string contents;
            if (!ReadAll(file, contents)) {
                continue;
            }
            ++files;
            complete &= AllLinesComplete(contents, lines);
            sizesOk &= SizeOf(file) <= kMaxSize;
            all += contents;
        }
        expect(L"shared all lines complete", Yes(complete), L"yes");
        expect(L"shared line count", std::to_wstring(lines), std::to_wstring(kChildren * kLines));
        expect(L"shared rotated", Yes(files > 1), L"yes");
        expect(L"shared sizes within limit", Yes(sizesOk), L"yes");
        bool everyLineOnce = true;
        for (int child = 0; child < kChildren && everyLineOnce; ++child) {
            for (int i = 0; i < kLines; ++i) {
                const std::string needle = "child " + std::to_string(child) + " line " + std::to_string(i) + " end";
                if (CountOf(all, needle) != 1) {
                    everyLineOnce = false;
                    log.push_back(L"  missing/duplicate: child " + std::to_wstring(child) + L" line " +
                                  std::to_wstring(i));
                    break;
                }
            }
        }
        expect(L"shared every line once", Yes(everyLineOnce), L"yes");
    }

    // --- Rotation mit wenigen Generationen: die aelteste faellt weg, keine
    // Reste der Umbenennung.
    {
        const std::wstring path = root + L"\\rot.log";
        log::Options options;
        options.path = path;
        options.maxSizeBytes = 2048;
        options.generations = 2;
        expect(L"rotation init", Yes(log::Initialize(options).ok), L"yes");
        for (int i = 0; i < 200; ++i) {
            log::Write(log::Level::Inf, "Rot::Run", L"line " + std::to_wstring(i) + std::wstring(60, L'y'));
        }
        log::Shutdown();
        expect(L"rotation gen 1", Yes(Exists(log::GenerationPath(path, 1))), L"yes");
        expect(L"rotation gen 2", Yes(Exists(log::GenerationPath(path, 2))), L"yes");
        expect(L"rotation no gen 3", Yes(Exists(log::GenerationPath(path, 3))), L"no");
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileW((root + L"\\*.del-*").c_str(), &data);
        expect(L"rotation no leftovers", Yes(find == INVALID_HANDLE_VALUE), L"yes");
        if (find != INVALID_HANDLE_VALUE) {
            FindClose(find);
        }
        std::string contents;
        ReadAll(path, contents);
        expect(L"rotation newest in current", Yes(contents.find("line 199") != std::string::npos), L"yes");
    }

    // --- 0 Generationen: an der Grenze neu beginnen.
    {
        const std::wstring path = root + L"\\zero.log";
        log::Options options;
        options.path = path;
        options.maxSizeBytes = 4096;
        options.generations = 0;
        log::Initialize(options);
        for (int i = 0; i < 300; ++i) {
            log::Write(log::Level::Inf, "Zero::Run", L"line " + std::to_wstring(i) + std::wstring(60, L'z'));
        }
        log::Shutdown();
        std::string contents;
        ReadAll(path, contents);
        expect(L"zero generations within limit", Yes(SizeOf(path) <= 4096), L"yes");
        expect(L"zero generations keeps newest", Yes(contents.find("line 299") != std::string::npos), L"yes");
        expect(L"zero generations dropped oldest", Yes(contents.find("line 0z") == std::string::npos), L"yes");
        expect(L"zero generations no gen 1", Yes(Exists(log::GenerationPath(path, 1))), L"no");
    }

    // --- Ueberschreiben nur, wenn keine andere Instanz schreibt.
    {
        const std::wstring path = root + L"\\over.log";
        WriteAllText(path, "OLD CONTENT\r\n");
        HANDLE other = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        log::Options options;
        options.path = path;
        options.overwrite = true;
        const log::InitializeResult busy = log::Initialize(options);
        log::WriteAlways("Over::Run", L"second");
        log::Shutdown();
        CloseHandle(other);
        std::string contents;
        ReadAll(path, contents);
        expect(L"overwrite busy ok", Yes(busy.ok), L"yes");
        expect(L"overwrite busy skipped", Yes(busy.overwriteSkipped), L"yes");
        expect(L"overwrite busy appended", Yes(contents.find("OLD CONTENT") == 0), L"yes");

        const log::InitializeResult free = log::Initialize(options);
        log::WriteAlways("Over::Run", L"third");
        log::Shutdown();
        ReadAll(path, contents);
        expect(L"overwrite free not skipped", Yes(free.overwriteSkipped), L"no");
        expect(L"overwrite free cleared", Yes(contents.find("OLD CONTENT") == std::string::npos), L"yes");
        expect(L"overwrite free has new", Yes(contents.find("Over | Run | third") != std::string::npos), L"yes");
    }

    // --- WriteAlways schreibt unabhaengig vom Level; PID-Spalte.
    {
        const std::wstring path = root + L"\\header.log";
        log::Options options;
        options.path = path;
        options.minLevel = log::Level::Err;
        log::Initialize(options);
        log::WriteAlways("Head::Run", L"header line");
        log::Write(log::Level::Inf, "Head::Run", L"filtered");
        log::Shutdown();
        std::string contents;
        ReadAll(path, contents);
        const std::string pid = " | INF | " + std::to_string(GetCurrentProcessId()) + " | ";
        expect(L"header always written", Yes(contents.find("header line") != std::string::npos), L"yes");
        expect(L"header level filter still applies", Yes(contents.find("filtered") == std::string::npos), L"yes");
        expect(L"pid column", Yes(contents.find(pid) != std::string::npos), L"yes");
    }

    // --- Nicht oeffenbar: der Pfad liegt "unter" einer Datei.
    {
        const std::wstring blocker = root + L"\\blocker";
        WriteAllText(blocker, "x");
        log::Options options;
        options.path = blocker + L"\\x.log";
        const log::InitializeResult result = log::Initialize(options);
        expect(L"unopenable fails", Yes(result.ok), L"no");
        expect(L"unopenable error set", Yes(result.error != ERROR_SUCCESS), L"yes");
        expect(L"unopenable logging off", Yes(log::IsEnabled(log::Level::Err)), L"no");
        log::Shutdown();
    }

    RemoveTree(root);
    log.push_back(ok ? L"  SharedLog OK" : L"  SharedLog FAILED");
    return ok;
}

}  // namespace avtail
