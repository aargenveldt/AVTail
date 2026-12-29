// Smoke-Tests der Zuordnung, Pruefung und Uebernahme beim Export/Import
// der Konfiguration ([15]).
#include <string>
#include <vector>

#include "ConfigExchange.h"
#include "ConfigSetReferences.h"
#include "SmokeTests.h"
#include "TomlFormat.h"

namespace avtail {

namespace {

using namespace exchange;

bool Expect(std::vector<std::wstring>& log, const wchar_t* what, bool condition) {
    if (!condition) {
        log.push_back(std::wstring(L"  FAIL ") + what);
    }
    return condition;
}

bool ExpectText(std::vector<std::wstring>& log, const wchar_t* what, const std::wstring& actual,
                const std::wstring& expected) {
    if (actual == expected) {
        return true;
    }
    log.push_back(std::wstring(L"  FAIL ") + what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    return false;
}

bool HasWarning(const std::vector<std::wstring>& warnings, const wchar_t* part) {
    for (const std::wstring& warning : warnings) {
        if (warning.find(part) != std::wstring::npos) {
            return true;
        }
    }
    return false;
}

std::vector<OptionSpec> TestSpecs() {
    std::vector<OptionSpec> specs;
    OptionSpec position;
    position.key = L"TabPosition";
    position.type = OptionSpec::Type::Text;
    position.defaultValue = L"Top";
    position.comment = L"Position of the tabs.\nDefault: Top";
    position.validate = [](const std::wstring& value) -> std::optional<std::wstring> {
        if (value == L"Top" || value == L"Bottom") {
            return std::nullopt;
        }
        return std::wstring(L"not a position");
    };
    specs.push_back(position);
    OptionSpec size;
    size.key = L"FontSize";
    size.type = OptionSpec::Type::Int;
    size.defaultValue = L"10";
    size.minValue = 4;
    size.maxValue = 99;
    specs.push_back(size);
    OptionSpec wrap;
    wrap.key = L"WordWrap";
    wrap.type = OptionSpec::Type::Bool;
    wrap.defaultValue = L"0";
    specs.push_back(wrap);
    OptionSpec level;
    level.key = L"Level";
    level.subkey = L"Logging";
    level.type = OptionSpec::Type::Text;
    level.defaultValue = L"Inf";
    specs.push_back(level);
    // Zwei Optionen, die aus einer frueheren gemeinsamen hervorgingen.
    for (const wchar_t* key : {L"ButtonA", L"ButtonB"}) {
        OptionSpec button;
        button.key = key;
        button.defaultValue = L"both";
        button.legacyKey = L"Buttons";
        specs.push_back(button);
    }
    return specs;
}

NewIdFunction Counter(const wchar_t* prefix) {
    auto next = std::make_shared<int>(0);
    std::wstring text = prefix;
    return [next, text]() { return text + std::to_wstring(++*next); };
}

std::wstring Rename(const std::wstring& name, int n) {
    return n == 1 ? name + L" (Import)" : name + L" (Import " + std::to_wstring(n) + L")";
}

HighlightRuleEntry Rule(const wchar_t* id, const wchar_t* pattern) {
    HighlightRuleEntry entry;
    entry.id = id;
    entry.rule.pattern = pattern;
    entry.rule.mode = SearchMode::Regex;
    return entry;
}

HighlightRuleEntry RuleRef(const wchar_t* id, const wchar_t* set) {
    HighlightRuleEntry entry;
    entry.id = id;
    entry.refSet = set;
    return entry;
}

ConfigSet Set(const wchar_t* id, const wchar_t* name) {
    ConfigSet set;
    set.id = id;
    set.name = name;
    return set;
}

std::vector<ConfigSet> SampleSets() {
    std::vector<ConfigSet> sets;
    ConfigSet standard = MakeDefaultConfigSet();
    standard.description = L"Standard\nzweite Zeile";
    HighlightRuleEntry error = Rule(L"R1", L"ERROR\\s+\\d+");
    error.rule.scope = RuleScope::WholeLine;
    error.rule.caseInsensitive = true;
    error.rule.style.background = RGB(0xFF, 0xCD, 0xD2);
    error.rule.style.decoration = Decoration::Bold | Decoration::Italic;
    error.rule.style.fontSize = ParseFontSizeText(L"+20%");
    error.rule.style.fontFamily = L"Consolas";
    error.customForeground = RGB(1, 2, 3);
    standard.rules.push_back(error);
    FilterGroup favorite;
    favorite.id = L"F1";
    favorite.name = L"Timeouts";
    favorite.description = L"it's \"quoted\"";
    FilterEntry first;
    first.text = L"timeout";
    first.mode = SearchMode::PlainText;
    first.caseInsensitive = true;
    first.wholeWord = true;
    FilterEntry second;
    second.text = L"retry \\d+";
    second.invert = true;
    second.description = L"second";
    favorite.entries = {first, second};
    standard.favorites.push_back(favorite);
    // [20] Scoped group: Typ und Einstellungen muessen die Runde ueberstehen.
    FilterGroup scoped;
    scoped.id = L"F2";
    scoped.name = L"Request";
    scoped.kind = FilterGroupKind::Scoped;
    scoped.hasTerminator = true;
    scoped.maxLines = 250;
    scoped.singleOpen = true;
    FilterEntry trigger;
    trigger.text = L"begin id=(?<id>\\d+)";
    FilterEntry general;
    general.text = L"error id={x:T:id}";
    FilterEntry terminator;
    terminator.text = L"end id={x:TRIGGER:1}";
    scoped.entries = {trigger, general, terminator};
    standard.favorites.push_back(scoped);
    sets.push_back(standard);

    ConfigSet server = Set(L"S1", L"Server logs");
    server.description = L"server";
    server.visible = false;
    server.patternEnabled = true;
    server.patternMode = PatternMode::Glob;
    server.pattern = L"**\\server\\*.log";
    server.display.fontFace = L"Courier New";
    server.display.fontPointSize = 11;
    server.display.foreground = RGB(10, 20, 30);
    server.display.decoration = Decoration::Underline;
    server.display.encoding = ParseEncodingChoice(L"UTF8");
    // [24] Phase 2: Sonderzeichen (Ersatzzeichen als Escape, die Quelle bleibt ASCII).
    server.display.controlChars = specialchars::Mode::Replacement;
    server.display.controlCharReplacement = L"\u2022";
    server.display.showUnicodeFormatChars = false;
    server.display.showTabArrows = true;
    server.display.showLineEnds = true;
    server.rules.push_back(Rule(L"R2", L"WARN"));
    server.rules.push_back(RuleRef(L"R1", kDefaultConfigSetId));
    FilterGroup favoriteRef;
    favoriteRef.id = L"F1";
    favoriteRef.refSet = kDefaultConfigSetId;
    server.favorites.push_back(favoriteRef);
    sets.push_back(server);
    RefreshReferences(sets);
    return sets;
}

std::vector<FastOpenGroup> SampleFastOpen() {
    FastOpenGroup group;
    group.id = L"G1";
    group.name = L"Today";
    group.description = L"logs of today";
    group.baseFolder = L"C:\\logs";
    FastOpenEntry glob;
    glob.pattern = L"*.log";
    FastOpenEntry regex;
    regex.kind = FastOpenEntry::Kind::Regex;
    regex.pattern = L"app-\\d+\\.txt";
    regex.folder = L"sub";
    regex.recursive = true;
    regex.view = 2;  // [17] Zielansicht - geht ueber SameContent() in den Vergleich ein.
    group.entries = {glob, regex};
    FastOpenGroup disabled;
    disabled.id = L"G2";
    disabled.name = L"Old";
    disabled.enabled = false;
    disabled.entries = {glob};
    return {group, disabled};
}

bool SameSets(const std::vector<ConfigSet>& a, const std::vector<ConfigSet>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || !a[i].SameContent(b[i])) {
            return false;
        }
        for (std::size_t r = 0; r < a[i].rules.size(); ++r) {
            if (a[i].rules[r].id != b[i].rules[r].id) {
                return false;
            }
        }
    }
    return true;
}

bool SameGroups(const std::vector<FastOpenGroup>& a, const std::vector<FastOpenGroup>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || !a[i].SameContent(b[i])) {
            return false;
        }
    }
    return true;
}

FILETIME Now() {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    return now;
}

// Text -> Modell -> ImportData; false = Syntax- oder Formatfehler.
bool Parse(const std::string& text, ImportData& data, std::wstring& error) {
    cfg::Node root;
    cfg::ReadError readError;
    if (!cfg::ReadToml(text, root, readError)) {
        error = readError.message;
        return false;
    }
    return ParseImport(root, TestSpecs(), Counter(L"N"), Now(), data, error);
}

}  // namespace

bool RunConfigExchangeSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ConfigExchange]");
    bool ok = true;
    const std::vector<OptionSpec> specs = TestSpecs();

    // --- Hin und zurueck ---
    SettingsValues options = {{L"TabPosition", L"Bottom"}, {L"FontSize", L"12"}, {L"WordWrap", L"1"}, {L"Level", L"Dbg"},
                              {L"ButtonA", L"icon"}, {L"ButtonB", L"both"}};
    const std::vector<ConfigSet> sets = SampleSets();
    const std::vector<FastOpenGroup> groups = SampleFastOpen();
    ExportContent content;
    content.options = &options;
    content.configSets = &sets;
    content.fastOpen = &groups;
    ExportHeader header;
    header.program = L"AVTail 1.0.0";
    header.timestamp = L"2026-11-28T14:03:00Z";
    for (const bool comments : {true, false}) {
        header.comments = comments;
        const std::string text = cfg::WriteToml(BuildExportTree(content, specs, header));
        ImportData data;
        std::wstring error;
        const bool parsed = Parse(text, data, error);
        ok &= Expect(log, comments ? L"round trip parses (comments)" : L"round trip parses", parsed);
        if (!parsed) {
            log.push_back(L"  " + error);
            log.push_back(cfg::Utf8ToWide(text));
            return false;
        }
        ok &= Expect(log, L"round trip: no warnings", data.warnings.empty());
        for (const std::wstring& warning : data.warnings) {
            log.push_back(L"    " + warning);
        }
        ok &= Expect(log, L"round trip: options", data.options == options);
        ok &= Expect(log, L"round trip: header", data.program == L"AVTail 1.0.0" && data.formatVersion == 1);
        ok &= Expect(log, L"round trip: comments", (text.find("# Position of the tabs.") != std::string::npos) == comments);

        std::vector<ConfigSet> empty = {MakeDefaultConfigSet()};
        ApplyConfigSets(empty, data.configSets, ImportMode::Replace, nullptr, Rename, Counter(L"X"));
        ok &= Expect(log, L"round trip: config sets identical", SameSets(empty, sets));
        std::vector<FastOpenGroup> emptyGroups;
        ApplyFastOpenGroups(emptyGroups, data.fastOpen, ImportMode::Replace, nullptr, Rename, Counter(L"X"));
        ok &= Expect(log, L"round trip: Fast Open identical", SameGroups(emptyGroups, groups));
        SettingsValues current = {{L"TabPosition", L"Top"}, {L"FontSize", L"10"}, {L"WordWrap", L"0"}, {L"Level", L"Inf"}};
        ApplyOptions(current, data.options);
        ok &= Expect(log, L"round trip: options applied", current == options);
    }

    // --- Leerer Bereich: nur in "sections" ---
    {
        const std::vector<FastOpenGroup> none;
        ExportContent onlyEmpty;
        onlyEmpty.fastOpen = &none;
        header.comments = true;
        const std::string text = cfg::WriteToml(BuildExportTree(onlyEmpty, specs, header));
        ok &= Expect(log, L"empty area not written", text.find("fastOpenGroup") == std::string::npos);
        ImportData data;
        std::wstring error;
        ok &= Expect(log, L"empty area parses", Parse(text, data, error));
        ok &= Expect(log, L"empty area present", data.hasFastOpen && data.fastOpen.empty() && !data.hasConfigSets);
    }

    // --- [16]: hoechstens 127 Ausdruecke je Filtergruppe ---
    {
        std::string text = "[[configSet]]\nname = 'Many'\n  [[configSet.favorite]]\n  name = 'Big'\n  entries = [";
        for (int i = 0; i < 130; ++i) {
            text += (i ? ", " : " ") + std::string("{ text = 'e") + std::to_string(i) + "' }";
        }
        text += " ]\n";
        ImportData data;
        std::wstring error;
        const bool parsed = Parse(text, data, error);
        ok &= Expect(log, L"127 limit: parses", parsed);
        ok &= Expect(log, L"127 limit: group truncated",
                     parsed && data.configSets.size() == 1 && data.configSets[0].favorites.size() == 1 &&
                         data.configSets[0].favorites[0].entries.size() == 127 &&
                         data.configSets[0].favorites[0].entries.back().text == L"e126");
        ok &= Expect(log, L"127 limit: warning", HasWarning(data.warnings, L"only the first 127 are kept"));
    }

    // --- Von Hand bearbeitet: umsortiert, ohne Kommentare, Fehler ---
    {
        const std::string text =
            "[[fastOpenGroup]]\n"
            "entries = [ { pattern = '*.txt' }, { pattern = 'b.txt', view = 2 }, { pattern = 'c.txt', view = 3 } ]\n"
            "name = 'Hand'\n"
            "\n"
            "[options]\n"
            "FontSize = 120\n"          // ausserhalb -> 99
            "WordWrap = \"yes\"\n"      // falscher Typ
            "TabPosition = 'Left'\n"    // ungueltig
            "Unknown = 1\n"             // unbekannt
            "[options.Logging]\n"
            "Level = 'Wrn'\n"
            "\n"
            "[[configSet]]\n"
            "name = 'Hand set'\n"
            "pattern = '*.log'\n"
            "patternEnabled = true\n"
            "  [[configSet.rule]]\n"
            "  text = 'bad('\n"         // ungueltiger Ausdruck -> Regel entfaellt
            "  [[configSet.rule]]\n"
            "  mode = 'TEXT'\n"
            "  text = 'ok'\n"
            "  color = 'red'\n"         // unbekannt
            "  background = '#12'\n";   // ungueltige Farbe
        ImportData data;
        std::wstring error;
        ok &= Expect(log, L"hand: parses", Parse(text, data, error));
        ok &= Expect(log, L"hand: version assumed", HasWarning(data.warnings, L"formatVersion: missing"));
        ok &= ExpectText(log, L"hand: clamped", data.options[L"FontSize"], L"99");
        ok &= Expect(log, L"hand: clamp warning", HasWarning(data.warnings, L"outside 4 - 99, set to 99"));
        ok &= Expect(log, L"hand: wrong type skipped", data.options.count(L"WordWrap") == 0);
        ok &= Expect(log, L"hand: wrong type warning", HasWarning(data.warnings, L"options.WordWrap: expected boolean"));
        ok &= Expect(log, L"hand: invalid skipped", data.options.count(L"TabPosition") == 0);
        ok &= Expect(log, L"hand: unknown warning", HasWarning(data.warnings, L"options.Unknown: unknown option"));
        ok &= ExpectText(log, L"hand: subtable", data.options[L"Level"], L"Wrn");
        ok &= Expect(log, L"hand: line in warning", HasWarning(data.warnings, L"line 6: options.FontSize"));
        ok &= Expect(log, L"hand: set read", data.configSets.size() == 1 && data.configSets[0].name == L"Hand set");
        if (data.configSets.size() == 1) {
            const ConfigSet& set = data.configSets[0];
            ok &= Expect(log, L"hand: set id assigned", !set.id.empty());
            ok &= Expect(log, L"hand: bad rule dropped", set.rules.size() == 1 && set.rules[0].rule.pattern == L"ok");
            ok &= Expect(log, L"hand: rule id assigned", !set.rules.empty() && !set.rules[0].id.empty());
            ok &= Expect(log, L"hand: mode case-insensitive",
                         !set.rules.empty() && set.rules[0].rule.mode == SearchMode::PlainText);
        }
        ok &= Expect(log, L"hand: regex warning", HasWarning(data.warnings, L"invalid regular expression"));
        ok &= Expect(log, L"hand: color warning", HasWarning(data.warnings, L"invalid color \"#12\""));
        ok &= Expect(log, L"hand: unknown rule key", HasWarning(data.warnings, L"configSet[1].rule[2].color: unknown key"));
        ok &= Expect(log, L"hand: fast open", data.fastOpen.size() == 1 && data.fastOpen[0].entries.size() == 3);
        // [17] Zielansicht je Eintrag: fehlt = erste, 2 = zweite, sonst Warnung.
        ok &= Expect(log, L"hand: fast open views",
                     data.fastOpen.size() == 1 && data.fastOpen[0].entries.size() == 3 &&
                         data.fastOpen[0].entries[0].view == 1 && data.fastOpen[0].entries[1].view == 2 &&
                         data.fastOpen[0].entries[2].view == 1);
        ok &= Expect(log, L"hand: fast open view warning", HasWarning(data.warnings, L"expected 1 or 2"));

        // Optionen, die fehlen, behalten ihren Wert.
        SettingsValues current = {{L"TabPosition", L"Bottom"}, {L"FontSize", L"10"}, {L"WordWrap", L"1"}, {L"Level", L"Inf"}};
        ApplyOptions(current, data.options);
        ok &= Expect(log, L"hand: options merged",
                     current[L"TabPosition"] == L"Bottom" && current[L"WordWrap"] == L"1" &&
                         current[L"FontSize"] == L"99" && current[L"Level"] == L"Wrn");
    }

    // --- Frueherer Schluessel gilt fuer die Nachfolger, deren eigener fehlt ---
    {
        ImportData data;
        std::wstring error;
        ok &= Expect(log, L"legacy key: parses",
                     Parse("[options]\nButtonB = 'text'\nButtons = 'icon'\n", data, error));
        ok &= ExpectText(log, L"legacy key: used", data.options[L"ButtonA"], L"icon");
        ok &= ExpectText(log, L"legacy key: own value wins", data.options[L"ButtonB"], L"text");
        ok &= Expect(log, L"legacy key: not imported itself", data.options.count(L"Buttons") == 0);
        ok &= Expect(log, L"legacy key: no warning", !HasWarning(data.warnings, L"Buttons"));
    }

    // --- Formatversion ---
    {
        ImportData data;
        std::wstring error;
        ok &= Expect(log, L"newer version rejected", !Parse("[file]\nformatVersion = 2\n[options]\n", data, error));
        ok &= Expect(log, L"newer version message", error.find(L"newer version") != std::wstring::npos);
        ok &= Expect(log, L"no section rejected", !Parse("[file]\nformatVersion = 1\n", data, error));
        ok &= Expect(log, L"version type rejected", !Parse("[file]\nformatVersion = '1'\n[options]\n", data, error));
    }

    // --- Zusammenfuehren ---
    {
        std::vector<ConfigSet> current = SampleSets();
        // Importiert: [default] (Konflikt), "server LOGS" (Konflikt), "New"
        // mit kollidierender Satz-Id S1 und Regel-Id R2 sowie einer Referenz
        // auf die eigene Regel.
        std::vector<ConfigSet> imported;
        ConfigSet importedDefault = MakeDefaultConfigSet();
        importedDefault.rules.push_back(Rule(L"R9", L"FATAL"));
        imported.push_back(importedDefault);
        ConfigSet conflicting = Set(L"S7", L"server LOGS");
        conflicting.rules.push_back(Rule(L"R7", L"x"));
        imported.push_back(conflicting);
        ConfigSet fresh = Set(L"S1", L"New");
        fresh.rules.push_back(Rule(L"R2", L"y"));
        imported.push_back(fresh);
        ConfigSet referencing = Set(L"S8", L"Referencing");
        referencing.rules.push_back(RuleRef(L"R2", L"S1"));
        imported.push_back(referencing);

        std::vector<ConfigSet> skipCase = current;
        ApplyStats stats = ApplyConfigSets(
            skipCase, imported, ImportMode::Merge, [](Area, const std::wstring&) { return ConflictChoice::Skip; },
            Rename, Counter(L"M"));
        ok &= Expect(log, L"merge skip: counts", stats.skipped == 2 && stats.added == 2);
        ok &= Expect(log, L"merge skip: default kept", skipCase[0].rules.size() == 1 && skipCase[0].rules[0].id == L"R1");
        const int newIndex = FindConfigSet(skipCase, L"M1");
        ok &= Expect(log, L"merge: colliding set id renewed", newIndex >= 0 && skipCase[newIndex].name == L"New");
        if (newIndex >= 0) {
            ok &= Expect(log, L"merge: colliding rule id renewed", skipCase[newIndex].rules[0].id != L"R2");
            const int refIndex = FindConfigSet(skipCase, L"S8");
            ok &= Expect(log, L"merge: reference rewritten",
                         refIndex >= 0 && skipCase[refIndex].rules.size() == 1 &&
                             skipCase[refIndex].rules[0].refSet == L"M1" &&
                             skipCase[refIndex].rules[0].id == skipCase[newIndex].rules[0].id &&
                             skipCase[refIndex].rules[0].rule.pattern == L"y");
        }

        std::vector<ConfigSet> overwriteCase = current;
        stats = ApplyConfigSets(
            overwriteCase, imported, ImportMode::Merge,
            [](Area, const std::wstring&) { return ConflictChoice::Overwrite; }, Rename, Counter(L"M"));
        ok &= Expect(log, L"merge overwrite: counts", stats.overwritten == 2 && stats.added == 2);
        ok &= Expect(log, L"merge overwrite: default replaced",
                     overwriteCase[0].rules.size() == 1 && overwriteCase[0].rules[0].rule.pattern == L"FATAL");
        const int serverIndex = FindConfigSet(overwriteCase, L"S1");
        ok &= Expect(log, L"merge overwrite: existing id and name kept",
                     serverIndex >= 0 && overwriteCase[serverIndex].name == L"Server logs" &&
                         overwriteCase[serverIndex].rules.size() == 1 &&
                         overwriteCase[serverIndex].rules[0].rule.pattern == L"x");

        std::vector<ConfigSet> renameCase = current;
        stats = ApplyConfigSets(
            renameCase, imported, ImportMode::Merge, [](Area, const std::wstring&) { return ConflictChoice::Rename; },
            Rename, Counter(L"M"));
        ok &= Expect(log, L"merge rename: counts", stats.renamed == 2 && stats.added == 2);
        ok &= Expect(log, L"merge rename: names",
                     FindConfigSet(renameCase, L"S7") >= 0 &&
                         renameCase[FindConfigSet(renameCase, L"S7")].name == L"server LOGS (Import)");
        bool defaultCopy = false;
        for (const ConfigSet& set : renameCase) {
            defaultCopy = defaultCopy || (set.name == L"[default] (Import)" && !set.IsDefault());
        }
        ok &= Expect(log, L"merge rename: default becomes a normal set", defaultCopy);
        ok &= Expect(log, L"merge rename: default untouched", renameCase[0].rules[0].id == L"R1");

        // Referenz auf ein Original, das es nirgends gibt.
        std::vector<ConfigSet> dangling = current;
        ConfigSet lost = Set(L"S9", L"Lost");
        lost.rules.push_back(RuleRef(L"RX", L"SX"));
        stats = ApplyConfigSets(dangling, {lost}, ImportMode::Merge, nullptr, Rename, Counter(L"M"));
        ok &= Expect(log, L"merge: dangling reference dropped", stats.droppedReferences == 1);

        // Ersetzen ohne [default]: der bisherige bleibt.
        std::vector<ConfigSet> replaced = current;
        ApplyConfigSets(replaced, {fresh}, ImportMode::Replace, nullptr, Rename, Counter(L"M"));
        ok &= Expect(log, L"replace: default kept", replaced.size() == 2 && replaced[0].rules.size() == 1 &&
                                                        replaced[1].name == L"New");

        // Fast Open.
        std::vector<FastOpenGroup> fastOpen = SampleFastOpen();
        FastOpenGroup again = fastOpen[0];
        again.id = L"G2";  // kollidiert mit "Old"
        again.name = L" today ";
        FastOpenGroup other;
        other.id = L"G1";
        other.name = L"Other";
        std::vector<FastOpenGroup> renamedGroups = fastOpen;
        stats = ApplyFastOpenGroups(renamedGroups, {again, other}, ImportMode::Merge,
                                    [](Area, const std::wstring&) { return ConflictChoice::Rename; }, Rename,
                                    Counter(L"M"));
        ok &= Expect(log, L"fast open rename", renamedGroups.size() == 4 && renamedGroups[2].name == L"today (Import)" &&
                                                   renamedGroups[2].id == L"M1" && renamedGroups[3].id == L"M2");
        std::vector<FastOpenGroup> overwrittenGroups = fastOpen;
        stats = ApplyFastOpenGroups(overwrittenGroups, {again}, ImportMode::Merge,
                                    [](Area, const std::wstring&) { return ConflictChoice::Overwrite; }, Rename,
                                    Counter(L"M"));
        ok &= Expect(log, L"fast open overwrite", overwrittenGroups.size() == 2 && overwrittenGroups[0].id == L"G1" &&
                                                      overwrittenGroups[0].name == L"Today");
    }

    // State-Datei ([15] Phase 2): hin und zurueck, fehlende Bereiche.
    {
        StateData state;
        state.hasRecentFiles = true;
        state.recentFiles = {L"C:\\logs\\a.log", L"D:\\x 'y'\\b.log"};
        state.hasFilterHistory = true;
        FilterGroup quick;
        FilterEntry entry;
        entry.text = L"err\\d+";
        entry.mode = SearchMode::Regex;
        entry.caseInsensitive = true;
        quick.entries.push_back(entry);
        state.filterHistory.push_back(quick);
        state.hasOptionsDialog = true;
        state.searchMode = SettingsSearchMode::Exact;
        state.hideNonMatches = false;
        ExportHeader header;
        header.program = L"AVTail 1.0.0";
        header.timestamp = L"2026-11-28T14:03:00Z";
        const std::string text = cfg::WriteToml(BuildStateTree(state, header));
        cfg::Node root;
        cfg::ReadError readError;
        StateData back;
        std::wstring error;
        const bool parsed = cfg::ReadToml(text, root, readError) && ParseState(root, back, error);
        ok &= Expect(log, L"state round trip parses", parsed);
        if (parsed) {
            ok &= Expect(log, L"state: no warnings", back.warnings.empty());
            ok &= Expect(log, L"state: recent files", back.hasRecentFiles && back.recentFiles == state.recentFiles);
            ok &= Expect(log, L"state: filter history",
                         back.hasFilterHistory && back.filterHistory.size() == 1 &&
                             back.filterHistory[0].entries.size() == 1 &&
                             back.filterHistory[0].entries[0].text == L"err\\d+" &&
                             back.filterHistory[0].entries[0].caseInsensitive);
            ok &= Expect(log, L"state: no highlight history", !back.hasHighlightHistory && back.highlightHistory.empty());
            ok &= Expect(log, L"state: dialog", back.hasOptionsDialog &&
                                                    back.searchMode == SettingsSearchMode::Exact &&
                                                    !back.hideNonMatches);
        }
        StateData newer;
        const bool rejected = cfg::ReadToml("[file]\nformatVersion = 9\n", root, readError) &&
                              !ParseState(root, newer, error);
        ok &= Expect(log, L"state: newer version rejected", rejected);
    }

    // --- Zeitstempel des Dateikopfs (Importdialog, [15] Phase 3) ---
    {
        const auto utc = ParseTimestamp(L"2026-11-28T14:03:05Z");
        ok &= Expect(log, L"timestamp: UTC", utc && utc->year == 2026 && utc->month == 11 && utc->day == 28 &&
                                                 utc->hour == 14 && utc->minute == 3 && utc->second == 5 &&
                                                 utc->offsetMinutes == 0);
        const auto offset = ParseTimestamp(L"2026-11-28 14:03:00.123-01:30");
        ok &= Expect(log, L"timestamp: offset and fraction", offset && offset->offsetMinutes == -90);
        const auto local = ParseTimestamp(L"2026-11-28T14:03:00");
        ok &= Expect(log, L"timestamp: local", local && !local->offsetMinutes);
        ok &= Expect(log, L"timestamp: date only rejected", !ParseTimestamp(L"2026-11-28"));
        ok &= Expect(log, L"timestamp: garbage rejected", !ParseTimestamp(L"2026-13-28T14:03:00Z"));
        ok &= Expect(log, L"timestamp: trailing text rejected", !ParseTimestamp(L"2026-11-28T14:03:00Zx"));
    }

    if (ok) {
        log.push_back(L"  OK");
    }
    return ok;
}

}  // namespace avtail
