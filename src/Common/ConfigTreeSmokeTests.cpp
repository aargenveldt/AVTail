// Smoke-Tests des Zwischenmodells und des TOML-Formats ([15]).
#include <string>
#include <vector>

#include "ConfigTree.h"
#include "SmokeTests.h"
#include "TomlFormat.h"

namespace avtail {

namespace {

using cfg::Node;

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

bool Contains(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

const Node* Path(const Node& root, std::initializer_list<const wchar_t*> keys) {
    const Node* node = &root;
    for (const wchar_t* key : keys) {
        node = node ? node->Find(key) : nullptr;
    }
    return node;
}

}  // namespace

bool RunConfigTreeSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ConfigTree/TOML]");
    bool ok = true;

    Node root = Node::Table();
    root.comment = L"AVTail configuration\nsecond line";
    Node& header = root.Add(L"file", Node::Table());
    header.Add(L"formatVersion", Node::Integer(1));
    header.Add(L"exported", Node::DateTime(L"2026-11-28T14:03:00Z"));
    Node& options = root.Add(L"options", Node::Table());
    Node& tab = options.Add(L"TabPosition", Node::String(L"Top"));
    tab.comment = L"Position of the tabs.\r\nDefault: \"Top\"";
    options.Add(L"FontSize", Node::Integer(12));
    options.Add(L"WordWrap", Node::Boolean(true));
    options.Add(L"WordSeparators", Node::String(L" !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"));
    options.Add(L"Logging", Node::Table()).Add(L"Level", Node::String(L"Inf"));
    Node& sets = root.Add(L"configSet", Node::Array());
    Node& set = sets.Append(Node::Table());
    set.Add(L"id", Node::String(L"[default]"));
    set.Add(L"pattern", Node::String(L"**\\server\\*.log"));
    set.Add(L"description", Node::String(L"zwei\nZeilen äöü €"));
    Node& rules = set.Add(L"rule", Node::Array());
    Node& rule = rules.Append(Node::Table());
    rule.Add(L"text", Node::String(L"ERROR\\s+\\d+"));
    Node& decoration = rule.Add(L"decoration", Node::Array());
    decoration.Append(Node::String(L"bold"));
    decoration.Append(Node::String(L"italic"));
    Node& favorites = set.Add(L"favorite", Node::Array());
    Node& favorite = favorites.Append(Node::Table());
    favorite.Add(L"name", Node::String(L"Timeouts"));
    Node& entries = favorite.Add(L"entries", Node::Array());
    entries.compact = true;
    Node& entry = entries.Append(Node::Table());
    entry.Add(L"text", Node::String(L"it's"));
    entry.Add(L"ignoreCase", Node::Boolean(true));
    entries.Append(Node::Table()).Add(L"text", Node::String(L"retry \\d+"));
    root.Add(L"empty", Node::Array());

    const std::string text = cfg::WriteToml(root);
    ok &= Expect(log, L"comment lines", Contains(text, "# AVTail configuration\n# second line\n"));
    ok &= Expect(log, L"comment CR removed", Contains(text, "# Position of the tabs.\n# Default: \"Top\"\n"));
    ok &= Expect(log, L"literal regex", Contains(text, "text = 'ERROR\\s+\\d+'"));
    ok &= Expect(log, L"plain basic string", Contains(text, "TabPosition = \"Top\""));
    ok &= Expect(log, L"basic with quote escapes", Contains(text, "WordSeparators = \" !\\\"#$%&'()"));
    ok &= Expect(log, L"newline escaped", Contains(text, "description = \"zwei\\nZeilen"));
    ok &= Expect(log, L"nested header indented", Contains(text, "\n  [[configSet.rule]]\n"));
    ok &= Expect(log, L"subtable", Contains(text, "[options.Logging]"));
    ok &= Expect(log, L"date unquoted", Contains(text, "exported = 2026-11-28T14:03:00Z"));
    ok &= Expect(log, L"compact list", Contains(text, "entries = [\n    { text = \"it's\", ignoreCase = true },\n"));
    ok &= Expect(log, L"scalar list", Contains(text, "decoration = [\"bold\", \"italic\"]"));
    ok &= Expect(log, L"no BOM", text.size() > 3 && static_cast<unsigned char>(text[0]) != 0xEF);
    if (!ok) {
        log.push_back(L"  written:\n" + cfg::Utf8ToWide(text));
    }

    Node back;
    cfg::ReadError error;
    const bool parsed = cfg::ReadToml(text, back, error);
    ok &= Expect(log, L"round trip parses", parsed);
    if (!parsed) {
        log.push_back(L"  " + error.message + L" at " + std::to_wstring(error.position.line) + L":" +
                      std::to_wstring(error.position.column));
        log.push_back(L"  " + cfg::Utf8ToWide(text));
        return false;
    }
    const Node* font = Path(back, {L"options", L"FontSize"});
    ok &= Expect(log, L"integer back", font && font->type == cfg::NodeType::Integer && font->integer == 12);
    const Node* wrap = Path(back, {L"options", L"WordWrap"});
    ok &= Expect(log, L"bool back", wrap && wrap->type == cfg::NodeType::Boolean && wrap->boolean);
    const Node* separators = Path(back, {L"options", L"WordSeparators"});
    ok &= ExpectText(log, L"separators back", separators ? separators->text : L"",
                     L" !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~");
    const Node* level = Path(back, {L"options", L"Logging", L"Level"});
    ok &= ExpectText(log, L"subtable back", level ? level->text : L"", L"Inf");
    const Node* backSets = back.Find(L"configSet");
    ok &= Expect(log, L"array of tables back", backSets && backSets->IsArrayOfTables() && backSets->children.size() == 1);
    if (backSets && !backSets->children.empty()) {
        const Node& s = backSets->children[0];
        ok &= ExpectText(log, L"unicode back", s.Find(L"description") ? s.Find(L"description")->text : L"",
                         L"zwei\nZeilen äöü €");
        const Node* r = Path(s, {L"rule"});
        ok &= Expect(log, L"nested rule back", r && r->children.size() == 1);
        if (r && !r->children.empty()) {
            ok &= ExpectText(log, L"regex back", r->children[0].Find(L"text")->text, L"ERROR\\s+\\d+");
            const Node* d = r->children[0].Find(L"decoration");
            ok &= Expect(log, L"scalar list back", d && d->children.size() == 2 && d->children[1].text == L"italic");
            ok &= Expect(log, L"position known", r->children[0].position.line > 0);
        }
        const Node* f = Path(s, {L"favorite"});
        const Node* e = f && !f->children.empty() ? f->children[0].Find(L"entries") : nullptr;
        ok &= Expect(log, L"compact list back", e && e->children.size() == 2 && e->children[0].Find(L"text")->text == L"it's");
    }
    const Node* exported = Path(back, {L"file", L"exported"});
    ok &= Expect(log, L"date type back", exported && exported->type == cfg::NodeType::DateTime);
    ok &= ExpectText(log, L"date text back", exported ? exported->text : L"", L"2026-11-28T14:03:00Z");

    // Gleitkomma und Datum/Zeit als Text (eigene Formatierung, ohne die
    // Formatierer von toml++).
    Node values;
    ok &= Expect(log, L"value kinds parse",
                 cfg::ReadToml("f = 1.5\nn = -inf\nd = 2026-01-02\nt = 07:08:09.25\n"
                               "o = 2026-11-28T14:03:00+01:30\nl = 2026-11-28T14:03:00\n",
                               values, error));
    const auto valueText = [&values](const wchar_t* key) {
        const Node* item = values.Find(key);
        return item ? item->text : std::wstring(L"<missing>");
    };
    ok &= ExpectText(log, L"float text", valueText(L"f"), L"1.5");
    ok &= ExpectText(log, L"inf text", valueText(L"n"), L"-inf");
    ok &= ExpectText(log, L"local date text", valueText(L"d"), L"2026-01-02");
    ok &= ExpectText(log, L"local time text", valueText(L"t"), L"07:08:09.25");
    ok &= ExpectText(log, L"offset text", valueText(L"o"), L"2026-11-28T14:03:00+01:30");
    ok &= ExpectText(log, L"local date-time text", valueText(L"l"), L"2026-11-28T14:03:00");

    // Syntaxfehler mit Zeile und Spalte.
    Node broken;
    ok &= Expect(log, L"syntax error detected", !cfg::ReadToml("a = 1\nb = \"open\n", broken, error));
    ok &= Expect(log, L"syntax error line", error.position.line == 2);
    ok &= Expect(log, L"syntax error message", !error.message.empty());
    ok &= Expect(log, L"duplicate key detected", !cfg::ReadToml("a = 1\na = 2\n", broken, error));

    // Hand geschrieben: Kommentare, BOM, CRLF.
    Node hand;
    ok &= Expect(log, L"hand written parses",
                 cfg::ReadToml("\xEF\xBB\xBF# c\r\n[options] # x\r\nFontSize = 9\r\n", hand, error));
    const Node* handFont = Path(hand, {L"options", L"FontSize"});
    ok &= Expect(log, L"hand written value", handFont && handFont->integer == 9);

    if (ok) {
        log.push_back(L"  OK");
    }
    return ok;
}

}  // namespace avtail
