// Smoke tests fuer [23] Hilfe und Cheat-Sheets (HelpDocument.h): Parser,
// Themenbaum, RTF/HTML/Markdown-Ausgabe, Suche, Pruefung, Base64.
#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

#include "HelpDocument.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

using namespace help;

bool Check(std::vector<std::wstring>& log, bool condition, const std::wstring& what) {
    if (!condition) {
        log.push_back(L"  FAIL " + what);
    }
    return condition;
}

bool Contains(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }
bool Contains(const std::wstring& text, const wchar_t* part) { return text.find(part) != std::wstring::npos; }

const wchar_t* kSample =
    L"# Overview {#overview}\n"
    L"\n"
    L"AVTail **shows** *log files* with `code` and <kbd>Ctrl</kbd>+<kbd>F</kbd>.\n"
    L"See [Filter](#filter) or [web](https://example.org).\n"
    L"\n"
    L"## Start {#overview.start}\n"
    L"\n"
    L"- first\n"
    L"- second with { braces } and \\ backslash\n"
    L"  - nested\n"
    L"1. one\n"
    L"2. two\n"
    L"\n"
    L"> **Note:** a note.\n"
    L"\n"
    L"```\n"
    L"code line <tag> & more\n"
    L"```\n"
    L"\n"
    L"| Key | Function |\n"
    L"|---|:---:|\n"
    L"| F1 | Help |\n"
    L"\n"
    L"# Filter {#filter}\n"
    L"\n"
    L"Filter text with the symbol ![trigger](avtail:gutter/trigger) and umlaut \x00e4.\n"
    L"\n"
    L"---\n";

bool TestParse(std::vector<std::wstring>& log) {
    bool ok = true;
    const std::wstring joined = JoinSources({SourceFile{L"10-overview.md", kSample},
                                             SourceFile{L"cheatsheets/regex.md",
                                                        L"## Regular expressions {#cheat.regex}\n\nText.\n"}});
    const Document doc = Parse(joined);
    ok &= Check(log, doc.topics.size() == 4, L"parse: 4 topics, got " + std::to_wstring(doc.topics.size()));
    if (doc.topics.size() != 4) {
        return false;
    }
    ok &= Check(log, doc.Find(L"overview") == 0 && doc.Find(L"overview.start") == 1 && doc.Find(L"filter") == 2,
                L"parse: topic ids");
    ok &= Check(log, doc.topics[1].parent == 0 && doc.topics[0].children.size() == 1, L"parse: hierarchy");
    ok &= Check(log, doc.topics[0].file == L"10-overview.md", L"parse: file of topic");
    ok &= Check(log, doc.topics[3].cheatSheet && !doc.topics[0].cheatSheet, L"parse: cheat sheet flag");
    ok &= Check(log, doc.CheatSheets().size() == 1 && doc.CheatSheets()[0] == 3, L"parse: CheatSheets()");
    ok &= Check(log, doc.Subtree(0).size() == 2, L"parse: Subtree(overview)");
    ok &= Check(log, Contains(doc.PathOf(1), L"Overview") && Contains(doc.PathOf(1), L"Start"), L"parse: PathOf");
    ok &= Check(log, Contains(doc.topics[0].plainText, L"shows log files"), L"parse: plain text without markup");

    // Eine Datei, die mit einem Absatz endet: die Dateizeile der naechsten
    // gehoert nicht zum Absatz.
    {
        const Document two = Parse(JoinSources({SourceFile{L"a.md", L"# A {#a}\n\nlast paragraph\n"},
                                                SourceFile{L"cheatsheets/b.md", L"## B {#b}\n\nText.\n"}}));
        ok &= Check(log, two.topics.size() == 2 && two.topics[1].file == L"cheatsheets/b.md" &&
                             two.topics[1].parent == 0 && two.topics[0].plainText.find(L"@file") == std::wstring::npos,
                    L"parse: file line after a paragraph");
    }

    // Bloecke des Themas "Start".
    int lists = 0, code = 0, tables = 0, notes = 0;
    for (const Block& block : doc.topics[1].blocks) {
        lists += block.kind == BlockKind::ListItem ? 1 : 0;
        code += block.kind == BlockKind::Code ? 1 : 0;
        tables += block.kind == BlockKind::Table ? 1 : 0;
        notes += block.kind == BlockKind::Note ? 1 : 0;
    }
    ok &= Check(log, lists == 5, L"parse: 5 list items, got " + std::to_wstring(lists));
    ok &= Check(log, code == 1 && tables == 1 && notes == 1, L"parse: code, table, note");

    // Inline.
    const Spans spans = ParseInline(L"a **b** *c* `d` [e](#f) <kbd>G</kbd>");
    bool bold = false, italic = false, mono = false, link = false, kbd = false;
    for (const Span& span : spans) {
        bold |= span.text == L"b" && (span.style & kBold) != 0;
        italic |= span.text == L"c" && (span.style & kItalic) != 0;
        mono |= span.text == L"d" && (span.style & kCode) != 0;
        link |= span.text == L"e" && span.link == L"#f";
        kbd |= span.text == L"G" && (span.style & kKbd) != 0;
    }
    ok &= Check(log, bold && italic && mono && link && kbd, L"inline: bold, italic, code, link, kbd");
    ok &= Check(log, PlainOf(ParseInline(L"x ![sym](avtail:gutter/hit) y")) == L"x [sym] y",
                L"inline: image as alt text, got \"" + PlainOf(ParseInline(L"x ![sym](avtail:gutter/hit) y")) + L"\"");
    return ok;
}

bool TestOutput(std::vector<std::wstring>& log) {
    bool ok = true;
    const Document doc = Parse(JoinSources({SourceFile{L"10-overview.md", kSample}}));
    RtfOptions options;
    options.markers = true;
    options.picture = [](const std::wstring& name) {
        return name == L"gutter/trigger" ? std::string("{\\pict PICTURE}") : std::string();
    };
    const RtfResult rtf = RenderRtf(doc, {0, 1, 2}, options);
    ok &= Check(log, rtf.rtf.rfind("{\\rtf1", 0) == 0 && rtf.rtf.back() == '}', L"rtf: document frame");
    ok &= Check(log, Contains(rtf.rtf, "\\{ braces \\}") && Contains(rtf.rtf, "\\\\ backslash"), L"rtf: escaping");
    ok &= Check(log, Contains(rtf.rtf, "{AVTail }") && !Contains(rtf.rtf, "{ AVTail"), L"rtf: no extra space in a plain span");
    ok &= Check(log, Contains(rtf.rtf, "\\u228?"), L"rtf: non-ASCII as \\u");
    ok &= Check(log, Contains(rtf.rtf, "{\\pict PICTURE}"), L"rtf: runtime picture");
    ok &= Check(log, rtf.links.size() == 2 && rtf.links[0] == L"#filter", L"rtf: link targets");
    ok &= Check(log, !rtf.blocks.empty() && rtf.blocks[0].topic == 0, L"rtf: block markers");
    options.markers = false;
    const RtfResult plain = RenderRtf(doc, {0}, options);
    ok &= Check(log, plain.links.empty() && !Contains(plain.rtf, "\\u-8192?"), L"rtf: no markers for export");

    const std::wstring html = RenderHtml(doc, {0, 1, 2}, L"T<1>", nullptr);
    ok &= Check(log, Contains(html, L"<title>T&lt;1&gt;</title>"), L"html: escaped title");
    ok &= Check(log, Contains(html, L"code line &lt;tag&gt; &amp; more"), L"html: escaped code");
    ok &= Check(log, Contains(html, L"<table") && Contains(html, L"<kbd>Ctrl</kbd>"), L"html: table and kbd");
    ok &= Check(log, Contains(html, L"href=\"#filter\""), L"html: internal link");

    const std::wstring md = RenderMarkdown(doc, {2});
    ok &= Check(log, Contains(md, L"*[Symbol: trigger]*"), L"markdown: picture placeholder, got " + md);
    ok &= Check(log, Contains(md, L"# Filter"), L"markdown: heading");
    const std::wstring blocks = MarkdownOfBlocks(doc, {BlockRef{0, 1}});
    ok &= Check(log, Contains(blocks, L"**shows**"), L"markdown: blocks as source");

    const std::wstring text = RenderPlain(doc, {0});
    ok &= Check(log, Contains(text, L"Overview") && !Contains(text, L"**"), L"plain: text without markup");
    return ok;
}

bool TestSearch(std::vector<std::wstring>& log) {
    bool ok = true;
    const Document doc = Parse(JoinSources({SourceFile{L"10-overview.md", kSample}}));
    FilterEntry query;
    query.text = L"filter";
    query.mode = SearchMode::PlainText;
    query.caseInsensitive = true;
    const std::vector<SearchHit> hits = Search(doc, query, WordBoundaryConfig{});
    ok &= Check(log, !hits.empty() && hits[0].topic == 2 && hits[0].inTitle, L"search: title hit first");
    query.caseInsensitive = false;
    query.text = L"FILTER";
    ok &= Check(log, Search(doc, query, WordBoundaryConfig{}).empty(), L"search: match case");
    query.text = L"(";
    query.mode = SearchMode::Regex;
    bool valid = true;
    ok &= Check(log, Search(doc, query, WordBoundaryConfig{}, &valid).empty() && !valid, L"search: invalid regex");
    FilterEntry word;
    word.text = L"ab";
    word.mode = SearchMode::PlainText;
    word.wholeWord = true;
    const std::vector<TextRange> ranges = FindAll(L"ab abc\rxab ab", word, WordBoundaryConfig{});
    ok &= Check(log, ranges.size() == 2 && ranges[0].start == 0 && ranges[1].start == 11,
                L"search: FindAll whole word, got " + std::to_wstring(ranges.size()));
    return ok;
}

bool TestValidate(std::vector<std::wstring>& log) {
    bool ok = true;
    const Document good = Parse(JoinSources({SourceFile{L"10-overview.md", kSample}}));
    const std::vector<std::wstring> none = Validate(good, &IsKnownPicture);
    ok &= Check(log, none.empty(), L"validate: sample is clean" + (none.empty() ? L"" : L", got: " + none[0]));
    const Document bad = Parse(JoinSources({SourceFile{
        L"x.md", L"# A {#a}\n\n[x](#missing) ![p](avtail:no/such) <b>raw</b>\n\n# B {#a}\n\n{{generated:nothing}}\n"}}));
    const std::vector<std::wstring> problems = Validate(bad, &IsKnownPicture);
    ok &= Check(log, problems.size() >= 5, L"validate: expected >= 5 problems, got " + std::to_wstring(problems.size()));

    int calls = 0;
    const std::wstring expanded =
        ExpandGenerated(L"a\n{{generated:x}}\nb\n", [&calls](const std::wstring& name) {
            ++calls;
            return name == L"x" ? std::wstring(L"X1\nX2\n") : std::wstring();
        });
    ok &= Check(log, calls == 1 && Contains(expanded, L"X1\nX2") && !Contains(expanded, L"{{"),
                L"generated: expansion");
    ok &= Check(log, Base64("Man") == L"TWFu" && Base64("Ma") == L"TWE=" && Base64("M") == L"TQ==", L"base64");
    ok &= Check(log, IsKnownPicture(L"gutter/trigger") && !IsKnownPicture(L"gutter/none"), L"picture names");
    return ok;
}

}  // namespace

bool RunHelpDocumentSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[HelpDocument]");
    bool ok = TestParse(log);
    ok &= TestOutput(log);
    ok &= TestSearch(log);
    ok &= TestValidate(log);
    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
