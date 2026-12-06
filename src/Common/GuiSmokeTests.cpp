// Smoke tests for the pure (window-less) helpers behind the GUI ([12] GUI
// (in Phasen).md, Phase 1) - same pattern as SmokeTests.cpp: each test
// appends human-readable lines to `log` and returns overall success.
#include <windows.h>

#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "ActivityMeter.h"
#include "ClipboardHtml.h"
#include "ConfigSet.h"
#include "ConfigSetReferences.h"
#include "DisplayText.h"
#include "EncodingChoice.h"
#include "FavoriteList.h"
#include "FileLineScanner.h"
#include "FilterInputModel.h"
#include "HighlightRuleList.h"
#include "LineCaret.h"
#include "LineSelection.h"
#include "RecentFileList.h"
#include "TabStripModel.h"
#include "TextWrap.h"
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

    ok &= Expect(log, L"folder of path", FolderOf(L"C:\\logs\\app.log"), L"C:\\logs");
    ok &= Expect(log, L"folder of drive root file", FolderOf(L"C:\\app.log"), L"C:\\");
    ok &= Expect(log, L"folder of UNC", FolderOf(L"\\\\host\\share\\x.txt"), L"\\\\host\\share");
    ok &= Expect(log, L"folder without separator", FolderOf(L"plain.txt"), L"");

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

bool RunEncodingChoiceSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[EncodingChoice]");
    bool ok = true;
    auto parsed = [](const wchar_t* text) {
        const std::optional<EncodingChoice> choice = ParseEncodingChoice(text);
        return choice ? EncodingChoiceLabel(*choice) : std::wstring(L"<invalid>");
    };
    ok &= Expect(log, L"auto", parsed(L"Auto"), L"Auto");
    ok &= Expect(log, L"auto with detected", parsed(L"Auto (UTF-8)"), L"Auto");
    ok &= Expect(log, L"case-insensitive", parsed(L"  unicode bigendian "), L"Unicode BigEndian");
    ok &= Expect(log, L"utf8", parsed(L"UTF8"), L"UTF8");
    ok &= Expect(log, L"codepage", parsed(L"1252"), L"1252");
    ok &= Expect(log, L"65001 -> UTF8", parsed(L"65001"), L"UTF8");
    ok &= Expect(log, L"1201 -> BE", parsed(L"1201"), L"Unicode BigEndian");
    ok &= Expect(log, L"20127 -> ASCII", parsed(L"20127"), L"ASCII");
    ok &= Expect(log, L"zero invalid", parsed(L"0"), L"<invalid>");
    ok &= Expect(log, L"too big invalid", parsed(L"70000"), L"<invalid>");
    ok &= Expect(log, L"text invalid", parsed(L"Latin1"), L"<invalid>");
    ok &= Expect(log, L"autox invalid", parsed(L"Autox"), L"<invalid>");

    Encoding encoding = Encoding::Utf8;
    unsigned int codePage = 99;
    ok &= Expect(log, L"auto has no override",
                 ToDecoderEncoding(EncodingChoice{EncodingChoice::Kind::Auto, 0}, encoding, codePage) ? L"yes" : L"no",
                 L"no");
    ToDecoderEncoding(EncodingChoice{EncodingChoice::Kind::Ascii, 0}, encoding, codePage);
    ok &= Expect(log, L"ascii -> ansi 20127", EncodingShortName(encoding, codePage), L"ASCII");
    ToDecoderEncoding(EncodingChoice{EncodingChoice::Kind::CodePage, 932}, encoding, codePage);
    ok &= Expect(log, L"cp 932", EncodingShortName(encoding, codePage), L"CP 932");
    ToDecoderEncoding(EncodingChoice{EncodingChoice::Kind::CodePage, 12001}, encoding, codePage);
    ok &= Expect(log, L"12001 -> utf-32 be", EncodingShortName(encoding, codePage), L"UTF-32 BE");
    ToDecoderEncoding(EncodingChoice{EncodingChoice::Kind::Ansi, 0}, encoding, codePage);
    ok &= Expect(log, L"ansi system", EncodingShortName(encoding, codePage), L"ANSI");

    log.push_back(ok ? L"  EncodingChoice OK" : L"  EncodingChoice FAILED");
    return ok;
}

bool RunTabStripModelSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[TabStripModel]");
    bool ok = true;
    auto check = [&](const wchar_t* what, int actual, int expected) {
        ok &= Expect(log, what, std::to_wstring(actual), std::to_wstring(expected));
    };
    using namespace tabstrip;
    // Fuenf Reiter: 100, 50, 80, 120, 60 (gesamt 410), sichtbar 200.
    const std::vector<int> e = {100, 50, 80, 120, 60};
    check(L"total", TotalExtent(e), 410);
    check(L"offset forward", Offset(e, 1, 3), 130);
    check(L"offset backward", Offset(e, 2, 0), -150);
    check(L"max first", MaxFirst(e, 200), 3);              // 120+60 = 180 passt, +80 nicht.
    check(L"max first, all fit", MaxFirst(e, 500), 0);
    check(L"max first, last too long", MaxFirst({300}, 200), 0);
    check(L"visible", IsFullyVisible(e, 0, 1, 200) ? 1 : 0, 1);
    check(L"partly cut", IsFullyVisible(e, 0, 2, 200) ? 1 : 0, 0);    // 150..230
    check(L"before first", IsFullyVisible(e, 2, 1, 200) ? 1 : 0, 0);
    check(L"ensure visible forward", EnsureVisible(e, 0, 3, 200), 2);  // 80+120 = 200
    check(L"ensure visible backward", EnsureVisible(e, 3, 1, 200), 1);
    check(L"ensure visible, already", EnsureVisible(e, 1, 2, 200), 1);
    check(L"center middle", CenterFirst(e, 2, 200), 1);   // vor 80: Platz 60 -> 50 passt.
    check(L"center first", CenterFirst(e, 0, 200), 0);
    check(L"center last clamps", CenterFirst(e, 4, 200), 3);
    check(L"slot before first half", InsertionSlot(e, 0, 40), 0);
    check(L"slot after first half", InsertionSlot(e, 0, 60), 1);
    check(L"slot scrolled", InsertionSlot(e, 2, 10), 2);
    check(L"slot at end", InsertionSlot(e, 0, 1000), 5);
    check(L"move right", MoveTarget(1, 4), 3);
    check(L"move left", MoveTarget(3, 0), 0);
    check(L"no move", MoveTarget(2, 3), 2);

    log.push_back(ok ? L"  TabStripModel OK" : L"  TabStripModel FAILED");
    return ok;
}

bool RunLineSelectionSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[LineSelection]");
    bool ok = true;
    // Zeile k = [10k, 10k + 10).
    auto line = [](int k) { return LineSelection::Range{10 * k, 10 * k + 10}; };
    auto text = [](const LineSelection& selection) {
        std::wstring result;
        for (const LineSelection::Range& range : selection.Ranges()) {
            result += (result.empty() ? L"" : L",") + std::to_wstring(range.start / 10) + L"-" +
                      std::to_wstring(range.end / 10 - 1);
        }
        const auto current = selection.Current();
        return result + L" @" + (current ? std::to_wstring(current->start / 10) : std::wstring(L"-"));
    };
    auto check = [&](const wchar_t* what, const LineSelection& selection, const std::wstring& expected) {
        ok &= Expect(log, what, text(selection), expected);
    };

    LineSelection s;
    check(L"empty", s, L" @-");
    s.Select(line(5));
    check(L"click", s, L"5-5 @5");
    s.ExtendTo(line(2), false);
    check(L"shift-click upwards", s, L"2-5 @2");
    s.ExtendTo(line(8), false);
    check(L"shift-click past the anchor", s, L"5-8 @8");
    s.Add(line(12));
    check(L"ctrl-click adds", s, L"5-8,12-12 @12");
    s.ExtendTo(line(10), true);
    check(L"ctrl+shift extends the new range only", s, L"5-8,10-12 @10");
    s.Add(line(9));
    check(L"adjacent ranges merge", s, L"5-12 @9");
    s.Remove(line(7));
    check(L"ctrl-click on a selected line splits", s, L"5-6,8-12 @7");
    ok &= Expect(log, L"removed line not contained", s.Contains(70) ? L"yes" : L"no", L"no");
    ok &= Expect(log, L"line inside a range contained", s.Contains(110) ? L"yes" : L"no", L"yes");
    s.ExtendTo(line(3), true);
    check(L"shift after deselect starts at that line", s, L"3-12 @3");
    s.SelectSpan(line(20), line(15), true);
    check(L"goto with select range, keeping others", s, L"3-12,15-20 @15");
    s.SelectSpan(line(1), line(2), false);
    check(L"goto with select range, replacing", s, L"1-2 @2");
    s.Select(line(4));
    check(L"plain click drops everything else", s, L"4-4 @4");
    // Letzte Zeile im Puffer: Ende unbekannt (start + 1) - kein Verschmelzen,
    // aber Contains() stimmt.
    LineSelection t;
    t.Select(LineSelection::Range{40, 41});
    t.Add(line(5));
    ok &= Expect(log, L"unknown line end", std::to_wstring(t.Ranges().size()), L"2");
    ok &= Expect(log, L"unknown line end contained", t.Contains(40) ? L"yes" : L"no", L"yes");
    t.Clear();
    ok &= Expect(log, L"cleared", t.Empty() ? L"yes" : L"no", L"yes");

    log.push_back(ok ? L"  LineSelection OK" : L"  LineSelection FAILED");
    return ok;
}

bool RunFileLineScannerSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[FileLineScanner]");
    bool ok = true;
    wchar_t tempDir[MAX_PATH + 1] = {};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring path = std::wstring(tempDir) + L"AVTail_FileLineScanner_SmokeTest.tmp";

    // Zeilen 0..4; die letzte ohne Terminator (noch nicht abgeschlossen),
    // Zeile 2 laenger als die kleinen Testbloecke.
    const std::vector<std::wstring> lines = {L"alpha", L"", L"gamma-a-rather-long-line-spanning-several-blocks",
                                             L"delta", L"eps"};
    struct Variant {
        const wchar_t* name;
        Encoding encoding;
        std::size_t bom;
    };
    for (const Variant& variant : {Variant{L"UTF-8", Encoding::Utf8, 0}, Variant{L"UTF-16LE", Encoding::Utf16LE, 2}}) {
        std::string bytes;
        std::vector<std::int64_t> starts;
        if (variant.encoding == Encoding::Utf16LE) {
            bytes += "\xFF\xFE";
        }
        for (std::size_t i = 0; i < lines.size(); ++i) {
            starts.push_back(static_cast<std::int64_t>(bytes.size()));
            std::wstring text = lines[i] + (i + 1 < lines.size() ? L"\r\n" : L"");
            for (wchar_t c : text) {
                bytes += static_cast<char>(c & 0xFF);
                if (variant.encoding == Encoding::Utf16LE) {
                    bytes += static_cast<char>(c >> 8);
                }
            }
        }
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD written = 0;
        WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
        CloseHandle(file);

        DecoderConfig config;
        config.encoding = variant.encoding;
        config.contentStartOffset = variant.bom;
        for (std::size_t blockBytes : {std::size_t{8}, FileLineScanner::kBlockBytes}) {
            FileLineScanner scanner(path, config, blockBytes);
            const std::wstring what = std::wstring(variant.name) + L", block " + std::to_wstring(blockBytes) + L": ";

            std::wstring read;
            scanner.ForEachLine(starts[1], [&](TextLine& line) {
                const bool leftover = line.isLeftover;
                line.isLeftover = false;
                read += L"[" + DecodeLineText(line, config) + (leftover ? L"]*" : L"]");
                return true;
            });
            ok &= Expect(log, (what + L"lines from line 1").c_str(), read,
                         L"[][gamma-a-rather-long-line-spanning-several-blocks][delta][eps]*");

            auto seek = [&](int from, std::int64_t delta) {
                std::int64_t result = -1;
                scanner.SeekLines(starts[static_cast<std::size_t>(from)], delta, result);
                for (std::size_t i = 0; i < starts.size(); ++i) {
                    if (starts[i] == result) {
                        return std::to_wstring(i);
                    }
                }
                return L"offset " + std::to_wstring(result);
            };
            ok &= Expect(log, (what + L"+2").c_str(), seek(0, 2), L"2");
            ok &= Expect(log, (what + L"+1 onto the unterminated line").c_str(), seek(3, 1), L"4");
            ok &= Expect(log, (what + L"+100 clamps to the last line").c_str(), seek(0, 100), L"4");
            ok &= Expect(log, (what + L"0").c_str(), seek(2, 0), L"2");
            ok &= Expect(log, (what + L"-1").c_str(), seek(4, -1), L"3");
            ok &= Expect(log, (what + L"-3 across the long line").c_str(), seek(4, -3), L"1");
            ok &= Expect(log, (what + L"-4 to the first line").c_str(), seek(4, -4), L"0");
            ok &= Expect(log, (what + L"-100 clamps to the first line").c_str(), seek(4, -100), L"0");
        }
    }
    DeleteFileW(path.c_str());
    log.push_back(ok ? L"  FileLineScanner OK" : L"  FileLineScanner FAILED");
    return ok;
}

bool RunClipboardHtmlSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ClipboardHtml]");
    bool ok = true;
    auto contains = [&](const wchar_t* what, const std::string& html, const std::string& needle) {
        const bool found = html.find(needle) != std::string::npos;
        ok &= Expect(log, what, found ? L"found" : L"missing", L"found");
    };

    std::vector<HtmlLine> lines(3);
    // Zeile 0: "  a<b & c" mit einem roten, fetten Segment auf "b & c".
    lines[0].text = L"  a<b & c";
    StyledSegment red;
    red.start = 4;
    red.length = 5;
    red.style.foreground = RGB(255, 0, 0);
    red.style.decoration = Decoration::Bold | Decoration::DoubleStrikethrough;
    lines[0].segments.push_back(red);
    // Zeile 1: leer.
    // Zeile 2: durchgehend gelber Hintergrund (Regel fuer die ganze Zeile),
    // mit Umlaut und groesserer Schrift auf einem Teil.
    lines[2].text = L"WARN \x00e4x";
    StyledSegment whole;
    whole.start = 0;
    whole.length = 5;
    whole.style.background = RGB(255, 255, 0);
    StyledSegment bigger = whole;
    bigger.start = 5;
    bigger.length = 2;
    bigger.style.fontSize = FontSizeSpec{FontSizeSpec::Kind::RelativeSteps, 0.0f, 2};
    lines[2].segments = {whole, bigger};

    const std::string html = BuildClipboardHtml(lines, L"Cascadia Mono", 10);

    // Kopf: die Offsets zeigen genau auf Dokument und Fragment.
    auto offset = [&](const char* key) {
        const std::size_t at = html.find(key);
        return at == std::string::npos ? std::size_t{0} : std::stoul(html.substr(at + std::strlen(key), 10));
    };
    const std::size_t startHtml = offset("StartHTML:");
    const std::size_t endHtml = offset("EndHTML:");
    const std::size_t startFragment = offset("StartFragment:");
    const std::size_t endFragment = offset("EndFragment:");
    ok &= Expect(log, L"StartHTML points at <html>", std::to_wstring(html.compare(startHtml, 6, "<html>")), L"0");
    ok &= Expect(log, L"EndHTML is the end", std::to_wstring(endHtml), std::to_wstring(html.size()));
    ok &= Expect(log, L"fragment starts after its marker",
                 std::to_wstring(html.compare(startFragment - 20, 20, "<!--StartFragment-->")), L"0");
    ok &= Expect(log, L"fragment ends at its end marker",
                 std::to_wstring(html.compare(endFragment, 18, "<!--EndFragment-->")), L"0");

    contains(L"base font", html, "font-family:'Cascadia Mono',monospace;font-size:10.0pt;");
    contains(L"leading spaces kept, special chars escaped", html, "<div>&nbsp;&nbsp;a&lt;");
    contains(L"segment style", html,
             "<span style=\"color:#ff0000;font-weight:bold;text-decoration:line-through;"
             "text-decoration-style:double;\">b &amp; c</span>");
    contains(L"empty line", html, "<div>&nbsp;</div>");
    contains(L"whole-line background on the div", html, "<div style=\"background-color:#ffff00;\">WARN ");
    contains(L"relative size, UTF-8", html, "<span style=\"font-size:12.0pt;\">\xC3\xA4x</span>");
    ok &= Expect(log, L"no background repeated on spans",
                 html.find("<span style=\"background-color") == std::string::npos ? L"none" : L"found", L"none");

    // [16]: Tabelle mit Spalten - leere Zellen bleiben, Hintergrund der
    // ganzen Zeile an ihrer Zelle.
    std::vector<HtmlTableRow> rows = {{{L"12", L"", L"ERR<1>"}, lines[0]}, {{L"+3", L"x", L""}, lines[2]}};
    const std::string table = BuildClipboardHtmlTable(rows, L"Consolas", 9);
    ok &= Expect(log, L"table EndHTML is the end", std::to_wstring(table.find("EndHTML:") != std::string::npos),
                 L"1");
    contains(L"table base font", table, "<table style=\"border-collapse:collapse;font-family:'Consolas',monospace;");
    contains(L"table cells", table,
             "<tr><td style=\"padding:0 8pt 0 0;vertical-align:top;white-space:pre;\">12</td>"
             "<td style=\"padding:0 8pt 0 0;vertical-align:top;white-space:pre;\"></td>"
             "<td style=\"padding:0 8pt 0 0;vertical-align:top;white-space:pre;\">ERR&lt;1&gt;</td>");
    contains(L"table line with highlighting", table, "&nbsp;&nbsp;a&lt;<span style=\"color:#ff0000;");
    contains(L"table whole-line background on the cell", table,
             "<td style=\"vertical-align:top;white-space:pre;background-color:#ffff00;\">WARN ");
    contains(L"table ends", table, "</td></tr>\r\n</table>");

    log.push_back(ok ? L"  ClipboardHtml OK" : L"  ClipboardHtml FAILED");
    return ok;
}

bool RunLineCaretSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[LineCaret]");
    bool ok = true;
    auto check = [&](const wchar_t* what, std::size_t actual, std::size_t expected) {
        ok &= Expect(log, what, std::to_wstring(actual), std::to_wstring(expected));
    };
    using namespace linecaret;
    // Ersatzpaar an 1..2 (U+1F600).
    const std::wstring pair = L"a\xD83D\xDE00" L"b";
    check(L"next over a surrogate pair", NextChar(pair, 1), 3);
    check(L"prev over a surrogate pair", PrevChar(pair, 3), 1);
    check(L"next at the end stays", NextChar(pair, 4), 4);
    check(L"prev at the start stays", PrevChar(pair, 0), 0);

    // Woerter mit Leerzeichen und Satzzeichen als Trennzeichen.
    const std::wstring words = L"foo bar,  baz";
    const SeparatorTest separator = [](wchar_t c) { return c == L' ' || c == L','; };
    check(L"ctrl+right from a word start", NextWordStart(words, 0, separator), 4);
    check(L"ctrl+right inside a word", NextWordStart(words, 5, separator), 10);
    check(L"ctrl+right on the last word", NextWordStart(words, 11, separator), 13);
    check(L"ctrl+left inside a word", PrevWordStart(words, 6, separator), 4);
    check(L"ctrl+left at a word start", PrevWordStart(words, 10, separator), 4);
    check(L"ctrl+left at the start", PrevWordStart(words, 2, separator), 0);

    // [19] Doppel-/Dreifachklick: Wort an der Klickstelle ("foo bar,  baz").
    auto word = [&](const wchar_t* what, const std::wstring& text, std::size_t pos, const SeparatorTest& test,
                    const wchar_t* expected) {
        const auto range = WordRangeAt(text, pos, test);
        ok &= Expect(log, what, L"[" + std::to_wstring(range.first) + L"," + std::to_wstring(range.second) + L")",
                     expected);
    };
    word(L"word inside", words, 5, separator, L"[4,7)");
    word(L"word at its start", words, 4, separator, L"[4,7)");
    word(L"word at its end prefers the word", words, 7, separator, L"[4,7)");
    word(L"word at the text start", words, 0, separator, L"[0,3)");
    word(L"word at the text end", words, 13, separator, L"[10,13)");
    word(L"separator run", words, 8, separator, L"[7,10)");
    const SeparatorTest whitespace = [](wchar_t c) { return c == L' ' || c == L'\t'; };
    word(L"whitespace word", words, 2, whitespace, L"[0,3)");
    word(L"whitespace word over punctuation", words, 5, whitespace, L"[4,8)");
    word(L"word with a surrogate pair", pair, 1, separator, L"[0,4)");
    word(L"empty text", L"", 0, separator, L"[0,0)");

    // Umbruch: dargestellte Zeilen ab 0, 5, 8 (Text mit 11 Zeichen).
    const std::vector<std::size_t> breaks = {5, 8};
    check(L"row of a position inside row 0", RowOf(breaks, 4), 0);
    check(L"a break position belongs to the next row", RowOf(breaks, 5), 1);
    check(L"row of the text end", RowOf(breaks, 11), 2);
    check(L"row start", RowStart(breaks, 2), 8);
    check(L"last caret position of a continuation row", RowLastPos(breaks, 0, 11), 4);
    check(L"last caret position of the last row", RowLastPos(breaks, 2, 11), 11);

    // Markierte Bereiche.
    CharSelection s;
    s.Reset(3);
    ok &= Expect(log, L"no selection after reset", s.Empty() ? L"empty" : L"not empty", L"empty");
    s.MoveCaret(7, true);
    s.BeginAdditional(10);
    s.MoveCaret(12, true);
    s.BeginAdditional(6);  // ueberlappt den ersten Bereich.
    s.MoveCaret(9, true);
    std::wstring ranges;
    for (const CharSelection::Range& range : s.Ranges()) {
        ranges += L"[" + std::to_wstring(range.start) + L"," + std::to_wstring(range.end) + L")";
    }
    ok &= Expect(log, L"ranges sorted and merged", ranges, L"[3,9)[10,12)");
    s.BeginAdditional(20);  // Ctrl+Klick ohne Ziehen: nur das Caret.
    ok &= Expect(log, L"ctrl-click adds nothing", std::to_wstring(s.Ranges().size()), L"2");
    s.MoveCaret(1, false);
    ok &= Expect(log, L"plain move drops all", std::to_wstring(s.Ranges().size()), L"0");
    s.SelectAll(11);
    ok &= Expect(log, L"select all", std::to_wstring(s.Ranges().front().end - s.Ranges().front().start), L"11");

    log.push_back(ok ? L"  LineCaret OK" : L"  LineCaret FAILED");
    return ok;
}

bool RunFilterInputModelSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[FilterInputModel]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };
    auto entry = [](const wchar_t* text, SearchMode mode = SearchMode::Regex) {
        FilterEntry e;
        e.text = text;
        e.mode = mode;
        return e;
    };
    auto group = [&](const wchar_t* text, const wchar_t* name = L"") {
        FilterGroup g;
        g.name = name;
        g.entries.push_back(entry(text));
        return g;
    };

    // Regex-Pruefung mit Fehlertext und Position.
    std::size_t offset = 0;
    const std::optional<std::wstring> error = ValidateRegex(L"ab(cd", false, &offset);
    expect(L"invalid regex reported", error ? L"error" : L"valid", L"error");
    expect(L"error position", std::to_wstring(offset), L"5");
    expect(L"message names the position", error && error->find(L"(at position 6)") != std::wstring::npos ? L"yes" : L"no",
           L"yes");
    expect(L"valid regex", ValidateRegex(L"\\bWARN(ING)?\\b", true) ? L"error" : L"valid", L"valid");

    // Optionen: "ganzes Wort" zaehlt nur bei Textsuche.
    FilterEntry regexWord = entry(L"x");
    regexWord.wholeWord = true;
    expect(L"whole word ignored for regex", regexWord.SameAs(entry(L"x")) ? L"same" : L"different", L"same");
    FilterEntry textWord = entry(L"x", SearchMode::PlainText);
    textWord.wholeWord = true;
    expect(L"whole word counts for text search",
           textWord.SameAs(entry(L"x", SearchMode::PlainText)) ? L"same" : L"different", L"different");

    // Verlauf: zuletzt verwendet zuerst, Duplikate wandern nach vorn, Kapazitaet.
    FilterHistory history(3);
    history.Use(group(L"a"));
    history.Use(group(L"b"));
    history.Use(group(L"c"));
    history.Use(group(L"a"));
    history.Use(group(L"d"));
    std::wstring order;
    for (const FilterGroup& g : history.Entries()) {
        order += g.entries.front().text;
    }
    expect(L"history order and capacity", order, L"dac");

    // [20] Nachtrag: benannte Gruppen sind im Verlauf ueber den Namen gleich;
    // der Gruppendialog ersetzt seinen Ausgangsstand.
    {
        auto named = [&](const std::wstring& text, const std::wstring& name) {
            FilterGroup g = group(text.c_str());
            g.name = name;
            return g;
        };
        auto listOf = [](const FilterHistory& h) {
            std::wstring text;
            for (const FilterGroup& g : h.Entries()) {
                text += (text.empty() ? L"" : L",") + g.entries.front().text + (g.name.empty() ? L"" : L"=" + g.name);
            }
            return text;
        };
        FilterHistory named5(5);
        named5.Use(named(L"a", L"Jobs"));
        named5.Use(group(L"x"));
        named5.Use(named(L"b", L" jobs "));
        expect(L"history: same name replaces", listOf(named5), L"b= jobs ,x");
        named5.Use(group(L"y"));
        named5.Replace(group(L"y"), group(L"y2"));
        expect(L"history: replace unnamed origin", listOf(named5), L"y2,b= jobs ,x");
        named5.Replace(named(L"b", L"Jobs"), named(L"c", L"Batch"));
        expect(L"history: replace renamed origin", listOf(named5), L"c=Batch,y2,x");
        named5.Replace(FilterGroup{}, group(L"z"));
        expect(L"history: replace without origin", listOf(named5), L"z,c=Batch,y2,x");
        named5.Use(named(L"c", L"Batch (2)"));
        expect(L"history: same content, other name stays", listOf(named5), L"c=Batch (2),z,c=Batch,y2,x");
        named5.Use(named(L"z", L"Zed"));
        expect(L"history: named replaces unnamed same content", listOf(named5), L"z=Zed,c=Batch (2),c=Batch,y2,x");

        expect(L"same name caseless/trimmed", SameGroupName(L" Jobs", L"jobs ") ? L"same" : L"different", L"same");
        expect(L"empty names differ", SameGroupName(L"", L"") ? L"same" : L"different", L"different");
        const std::vector<FilterGroup> favs = {named(L"f", L"Jobs"), named(L"g", L"Jobs (2)")};
        const std::vector<FilterGroup> hist = {named(L"h", L"jobs (3)"), named(L"i", L"Other")};
        expect(L"unique name: free", UniqueGroupName(L"Fresh", favs, hist), L"Fresh");
        expect(L"unique name: counter", UniqueGroupName(L"Jobs", favs, hist), L"Jobs (4)");
        expect(L"unique name: continue counter", UniqueGroupName(L"Other", favs, hist), L"Other (2)");
        expect(L"unique name: from (2)", UniqueGroupName(L"Jobs (2)", favs, hist), L"Jobs (4)");
        expect(L"unique name: empty", UniqueGroupName(L"  ", favs, hist), L"");
    }

    // Favoriten ohne Duplikate.
    std::vector<FilterGroup> favorites;
    expect(L"add favorite", AddFavorite(favorites, group(L"ERROR")) ? L"added" : L"not added", L"added");
    expect(L"duplicate favorite", AddFavorite(favorites, group(L"ERROR")) ? L"added" : L"not added", L"not added");
    favorites.push_back(group(L"timeout|refused", L"Network"));

    // Autovervollstaendigung: Favoriten vor Verlauf, Bezeichner zaehlt mit.
    const std::vector<FilterGroup> recent = {group(L"Error in module"), group(L"netstat")};
    std::optional<Completion> completion = AutoComplete(L"err", favorites, recent);
    expect(L"complete from favorites first", completion ? completion->text : L"-", L"ERROR");
    completion = AutoComplete(L"Error ", favorites, recent);
    expect(L"complete from history", completion ? completion->text : L"-", L"Error in module");
    completion = AutoComplete(L"net", favorites, recent);
    expect(L"complete by name", completion ? completion->text + (completion->favorite ? L"*" : L"") : L"-", L"Network*");
    expect(L"nothing longer", AutoComplete(L"ERROR", favorites, {}) ? L"found" : L"none", L"none");

    // Listenfilter: alle Fundstellen, Gross-/Kleinschreibung egal.
    std::wstring spans;
    for (const auto& [start, length] : FindAllCaseless(L"Error: error!", L"ERR")) {
        spans += L"[" + std::to_wstring(start) + L"," + std::to_wstring(length) + L")";
    }
    expect(L"caseless spans", spans, L"[0,3)[7,3)");

    // Gruppen: Listentext und Adressierung.
    FilterGroup multi;
    multi.entries = {entry(L"first"), entry(L"second")};
    expect(L"multi list text", multi.ListText(), L"[2] first");
    expect(L"address without name", multi.AddressText(), L"first");
    multi.name = L"Both";
    expect(L"address by name", multi.AddressText(), L"Both");

    // Rueckgaengig: Schritte, Duplikate, Grenze, Anfangszustand.
    EditUndoStack undo;
    EditState state;
    undo.Begin(state);
    for (int i = 1; i <= 60; ++i) {
        undo.Push(state);
        state.text += L"x";
        state.selectionStart = state.selectionEnd = state.text.size();
    }
    undo.Push(state);
    undo.Push(state);  // gleicher Zustand nur einmal.
    expect(L"undo limited to 50 steps", std::to_wstring(undo.Steps()), L"50");
    const std::optional<EditState> last = undo.Undo();
    expect(L"undo returns the last state", last ? std::to_wstring(last->text.size()) : L"-", L"60");
    expect(L"initial state kept", std::to_wstring(undo.Initial().text.size()), L"0");

    // Ausklappliste: Kopf, Favoriten, Trennzeile, Verlauf; eingeklappt; Filter.
    auto rowsText = [](const std::vector<FilterListRow>& rows) {
        std::wstring text;
        for (const FilterListRow& row : rows) {
            switch (row.kind) {
                case FilterListRow::Kind::FavoritesHeader: text += L"H"; break;
                case FilterListRow::Kind::Favorite: text += L"F" + std::to_wstring(row.index); break;
                case FilterListRow::Kind::Separator: text += L"-"; break;
                case FilterListRow::Kind::Recent: text += L"R" + std::to_wstring(row.index); break;
            }
        }
        return text;
    };
    const std::vector<FilterGroup> listFavorites = {group(L"ERROR"), group(L"x", L"Network")};
    const std::vector<FilterGroup> listRecent = {group(L"warn"), group(L"net timeout")};
    expect(L"list rows", rowsText(BuildFilterListRows(listFavorites, listRecent, false, L"")), L"HF0F1-R0R1");
    expect(L"list rows collapsed", rowsText(BuildFilterListRows(listFavorites, listRecent, true, L"")), L"HR0R1");
    expect(L"list rows without favorites", rowsText(BuildFilterListRows({}, listRecent, false, L"")), L"R0R1");
    const std::vector<FilterListRow> filtered = BuildFilterListRows(listFavorites, listRecent, false, L"NET");
    expect(L"list filter by name and text", rowsText(filtered), L"HF1-R1");
    expect(L"list filter spans", std::to_wstring(filtered[1].nameSpans.size()) + std::to_wstring(filtered[3].textSpans.front().first),
           L"10");

    // Statuszeile ([12] Phase 9).
    FilterStatusLine line;
    expect(L"status: nothing", FilterStatusText(line), L"");
    line.status.currentFile = FilterPhaseState::Running;
    line.status.currentFilePercent = 42.7;
    line.status.hitCount = 7;
    expect(L"status: CF running", FilterStatusText(line), L"[42%] Found 7 matching lines...");
    line.status.tail = FilterPhaseState::Running;
    expect(L"status: CF + tail", FilterStatusText(line), L"[42%] Found 7 matching lines so far...");
    line.status.currentFile = FilterPhaseState::Finished;
    line.status.evictedHitCount = 3;
    expect(L"status: tail only, evicted, true total", FilterStatusText(line),
           L"Found 10 matching lines so far... (Search results were evicted)");
    line.status.tail = FilterPhaseState::Inactive;
    line.status.evictedHitCount = 0;
    line.status.hitCount = 1;
    expect(L"status: finished", FilterStatusText(line), L"Found 1 matching line");
    line.status.currentFile = FilterPhaseState::Paused;
    line.paused = true;
    expect(L"status: paused", FilterStatusText(line), L"[42%] Found 1 matching line... (paused)");
    line.status.currentFile = FilterPhaseState::Stopped;
    line.paused = false;
    line.stopped = true;
    expect(L"status: stopped", FilterStatusText(line), L"Found 1 matching line (stopped)");
    FilterStatusLine rolled;
    rolled.rolledOver = true;
    rolled.status.tail = FilterPhaseState::Running;
    expect(L"status: rolled over, nothing yet", FilterStatusText(rolled),
           L"File rolled over or is deleted - filter results are discarded");
    rolled.status.hitCount = 2;
    expect(L"status: rolled over, new hits", FilterStatusText(rolled),
           L"Found 2 matching lines so far... (rolled over or deleted)");

    log.push_back(ok ? L"  FilterInputModel OK" : L"  FilterInputModel FAILED");
    return ok;
}

bool RunTextWrapSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[TextWrap]");
    bool ok = true;
    auto join = [](const std::vector<std::size_t>& values) {
        std::wstring text;
        for (std::size_t value : values) {
            text += (text.empty() ? L"" : L",") + std::to_wstring(value);
        }
        return text;
    };
    auto check = [&](const wchar_t* what, const std::wstring& text, const std::vector<int>& widths, int first,
                     int continuation, const std::wstring& expected) {
        ok &= Expect(log, what, join(textwrap::ComputeBreaks(text, widths, first, continuation)), expected);
    };
    const std::vector<int> tens(12, 10);
    check(L"empty line", L"", {}, 100, 80, L"");
    check(L"fits exactly", L"abcde", std::vector<int>(5, 10), 50, 30, L"");
    check(L"first row, then narrower continuation rows", L"abcdefghijkl", tens, 50, 30, L"5,8,11");
    check(L"no indent", L"abcdefghijkl", tens, 40, 40, L"4,8");
    check(L"too narrow: one char per row", L"abc", std::vector<int>(3, 10), 5, 0, L"1,2");
    check(L"varying widths", L"aWbW", {5, 20, 5, 20}, 25, 25, L"2");
    // Ersatzpaar (U+1F600) an Index 2/3 bleibt zusammen.
    check(L"surrogate pair not split", L"ab\xD83D\xDE00" L"cd", {10, 10, 10, 0, 10, 10}, 25, 25, L"2,5");
    check(L"surrogate pair wider than row", L"\xD83D\xDE00" L"a", {20, 10, 10}, 15, 15, L"2");
    log.push_back(ok ? L"  TextWrap OK" : L"  TextWrap FAILED");
    return ok;
}

bool RunActivityMeterSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ActivityMeter]");
    bool ok = true;
    auto expectBars = [&](const wchar_t* what, int actual, int expected) {
        ok &= Expect(log, what, std::to_wstring(actual), std::to_wstring(expected));
    };

    ActivityMeter meter;  // Standardwerte: 10/20/50/100 Zeilen/s, 3 s, 10 s.
    expectBars(L"fresh tab is idle", meter.LitBars(0), ActivityMeter::kIdle);

    meter.OnLinesAppended(1000, 30);  // 30 Zeilen / 3 s = 10/s -> blau.
    expectBars(L"10 lines/s", meter.LitBars(1000), 1);
    meter.OnLinesAppended(1500, 1);  // 31 / 3 s > 10/s -> gruen.
    expectBars(L"just above 10 lines/s", meter.LitBars(1500), 2);
    meter.OnLinesAppended(2000, 120);  // 151 / 3 s ~ 50.3/s -> orange.
    expectBars(L"~50 lines/s", meter.LitBars(2000), 4);
    meter.OnLinesAppended(2500, 200);  // 351 / 3 s = 117/s -> rot.
    expectBars(L">100 lines/s", meter.LitBars(2500), 5);

    // Fenster laeuft weiter: bei 4100 ist der Eintrag von 1000 (> 3 s alt)
    // heraus, 321 / 3 s = 107/s -> noch rot; bei 5100 nur noch 200 -> 66/s.
    expectBars(L"window slides (still red)", meter.LitBars(4100), 5);
    expectBars(L"window slides (orange)", meter.LitBars(5100), 4);
    expectBars(L"no lines in window, recent change", meter.LitBars(6000), 0);
    expectBars(L"idle after 10 s without change", meter.LitBars(12501), ActivityMeter::kIdle);

    meter.OnChange(20000);  // Rotation: aktiv, aber keine Zeilen.
    expectBars(L"change without lines", meter.LitBars(20000), 0);
    meter.OnOverload(21000);
    expectBars(L"overload is red", meter.LitBars(21000), 5);
    expectBars(L"overload expires with the window", meter.LitBars(24001), 0);

    log.push_back(ok ? L"  ActivityMeter OK" : L"  ActivityMeter FAILED");
    return ok;
}

bool RunHighlightRuleListSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[HighlightRuleList]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };
    auto num = [](int value) { return std::to_wstring(value); };
    auto rule = [](const wchar_t* id, const wchar_t* text) {
        HighlightRuleEntry e;
        e.id = id;
        e.rule.pattern = text;
        return e;
    };
    auto order = [](const HighlightRuleList& list) {
        std::wstring ids;
        for (const HighlightRuleEntry& e : list.Entries()) {
            ids += e.id;
        }
        return ids;
    };

    // Schriftgroessen-Texte.
    expect(L"size +20%", FontSizeText(*ParseFontSizeText(L"+20%")), L"+20%");
    expect(L"size -30 %", FontSizeText(*ParseFontSizeText(L" -30 %")), L"-30%");
    expect(L"size 12", FontSizeText(*ParseFontSizeText(L"12")), L"12");
    expect(L"size 10.5", FontSizeText(*ParseFontSizeText(L"10.5")), L"10.5");
    expect(L"size +15% invalid", ParseFontSizeText(L"+15%") ? L"valid" : L"invalid", L"invalid");
    expect(L"size +40% invalid", ParseFontSizeText(L"+40%") ? L"valid" : L"invalid", L"invalid");
    expect(L"size 20% without sign invalid", ParseFontSizeText(L"20%") ? L"valid" : L"invalid", L"invalid");
    expect(L"size 3 invalid", ParseFontSizeText(L"3") ? L"valid" : L"invalid", L"invalid");
    expect(L"size 100 invalid", ParseFontSizeText(L"100") ? L"valid" : L"invalid", L"invalid");
    expect(L"every size choice parses", [&] {
        for (const std::wstring& choice : FontSizeChoices()) {
            const std::optional<FontSizeSpec> size = ParseFontSizeText(choice);
            if (!size || FontSizeText(*size) != choice) {
                return choice;
            }
        }
        return std::wstring(L"all");
    }(), L"all");

    // Benannte Farben.
    expect(L"named colors", num(static_cast<int>(NamedHighlightColors().size())), L"21");
    expect(L"find Dark Cyan", NamedHighlightColors()[static_cast<std::size_t>(FindNamedColor(RGB(0, 128, 128)))].name,
           L"Dark Cyan");
    expect(L"unnamed color", num(FindNamedColor(RGB(1, 2, 3))), L"-1");

    // Add: ohne aktuellen Eintrag ans Ende, sonst dahinter; wird aktuell.
    HighlightRuleList list;
    list.Reset({rule(L"A", L"a"), rule(L"B", L"b"), rule(L"C", L"c")});
    expect(L"no current after reset", num(list.Current()), L"-1");
    expect(L"no changes after reset", num(list.CountChanges()), L"0");
    list.Add(rule(L"D", L"d"));
    expect(L"add without current appends", order(list), L"ABCD");
    expect(L"added is current", num(list.Current()), L"3");
    list.SetCurrent(0);
    list.Add(rule(L"E", L"e"));
    expect(L"add after current", order(list), L"AEBCD");
    expect(L"empty text cannot be added", list.CanAdd(rule(L"F", L"")) ? L"yes" : L"no", L"no");
    list.Add(rule(L"F", L""));
    expect(L"empty text not added", order(list), L"AEBCD");
    expect(L"two additions", num(list.CountChanges()), L"2");

    // Delete: der folgende wird aktuell, am Ende der davor.
    list.Reset({rule(L"A", L"a"), rule(L"B", L"b"), rule(L"C", L"c")});
    expect(L"delete needs current", list.CanDelete() ? L"yes" : L"no", L"no");
    list.SetCurrent(1);
    list.Delete();
    expect(L"delete middle", order(list), L"AC");
    expect(L"next becomes current", list.CurrentEntry() ? list.CurrentEntry()->id : L"-", L"C");
    list.Delete();
    expect(L"delete last: previous becomes current", list.CurrentEntry() ? list.CurrentEntry()->id : L"-", L"A");
    list.Delete();
    expect(L"delete only: none current", num(list.Current()), L"-1");
    expect(L"three deletions", num(list.CountChanges()), L"3");

    // Apply ersetzt den Inhalt, nicht die Id.
    list.Reset({rule(L"A", L"a"), rule(L"B", L"b")});
    expect(L"apply needs current", list.CanApply(rule(L"x", L"new")) ? L"yes" : L"no", L"no");
    list.SetCurrent(1);
    HighlightRuleEntry changed = rule(L"ignored", L"bb");
    changed.rule.style.background = RGB(255, 0, 0);
    changed.customBackground = RGB(1, 2, 3);
    list.Apply(changed);
    expect(L"apply keeps id", list.Entries()[1].id, L"B");
    expect(L"apply sets pattern", list.Entries()[1].rule.pattern, L"bb");
    expect(L"one change", num(list.CountChanges()), L"1");
    list.Apply(rule(L"x", L"b"));
    expect(L"changed back: no change", num(list.CountChanges()), L"0");

    // Move: nur die bewegte Regel zaehlt; zurueckbewegt zaehlt nichts.
    list.Reset({rule(L"A", L"a"), rule(L"B", L"b"), rule(L"C", L"c")});
    list.SetCurrent(0);
    expect(L"move up at top impossible", list.CanMoveUp() ? L"yes" : L"no", L"no");
    list.MoveDown();
    expect(L"move down", order(list), L"BAC");
    expect(L"moved stays current", list.CurrentEntry()->id, L"A");
    expect(L"one move counts once", num(list.CountChanges()), L"1");
    list.MoveDown();
    expect(L"move down again", order(list), L"BCA");
    expect(L"move down at end impossible", list.CanMoveDown() ? L"yes" : L"no", L"no");
    list.MoveUp();
    list.MoveUp();
    expect(L"moved back", order(list), L"ABC");
    expect(L"original order: no change", num(list.CountChanges()), L"0");

    // Clear.
    list.SetCurrent(1);
    list.Clear();
    expect(L"cleared", num(static_cast<int>(list.Entries().size())), L"0");
    expect(L"clear impossible when empty", list.CanClear() ? L"yes" : L"no", L"no");
    expect(L"clear counts every rule", num(list.CountChanges()), L"3");

    // Markierungen ([12] Phase 10A).
    auto marks = [](const HighlightRuleList& l) {
        std::wstring ids;
        for (int i = 0; i < static_cast<int>(l.Entries().size()); ++i) {
            if (l.IsMarked(i)) {
                ids += l.Entries()[static_cast<std::size_t>(i)].id;
            }
        }
        return ids;
    };
    auto current = [](const HighlightRuleList& l) {
        return l.CurrentEntry() ? l.CurrentEntry()->id : std::wstring(L"-");
    };
    auto five = [&] {
        return std::vector<HighlightRuleEntry>{rule(L"A", L"a"), rule(L"B", L"b"), rule(L"C", L"c"), rule(L"D", L"d"),
                                               rule(L"E", L"e")};
    };
    list.Reset(five());
    expect(L"marks: nothing to delete", list.CanDelete() ? L"yes" : L"no", L"no");
    list.SetMarked(1, true);
    list.SetMarked(3, true);
    expect(L"marks: delete without current", list.CanDelete() ? L"yes" : L"no", L"yes");
    expect(L"marks: delete count", num(list.DeleteCount()), L"2");
    expect(L"marks: no change", num(list.CountChanges()), L"0");
    list.ToggleAllMarks();
    expect(L"header clears marks", marks(list), L"");
    list.ToggleAllMarks();
    expect(L"header marks all", list.AllMarked() ? L"yes" : L"no", L"yes");

    // Delete markierter: erster verbleibender hinter dem ersten markierten.
    list.Reset(five());
    list.SetCurrent(4);
    list.SetMarked(1, true);
    list.SetMarked(2, true);
    list.SetMarked(4, true);
    list.Delete();
    expect(L"delete marked", order(list), L"AD");
    expect(L"delete marked: next after first marked", current(list), L"D");
    expect(L"delete marked: marks gone", marks(list), L"");
    expect(L"delete marked: three changes", num(list.CountChanges()), L"3");
    list.Reset(five());
    list.SetMarked(3, true);
    list.SetMarked(4, true);
    list.Delete();
    expect(L"delete marked at end: previous", current(list), L"C");
    list.Reset(five());
    list.ToggleAllMarks();
    list.Delete();
    expect(L"delete all marked = clear", num(static_cast<int>(list.Entries().size())), L"0");
    expect(L"delete all marked: none current", num(list.Current()), L"-1");

    // Move up markierter: ruecken auf, ein Block am Anfang bleibt stehen.
    list.Reset(five());
    list.SetCurrent(2);
    list.SetMarked(2, true);
    list.SetMarked(4, true);
    list.MoveUp();
    expect(L"move marked up", order(list), L"ACBED");
    expect(L"moved marks stay", marks(list), L"CE");
    expect(L"current moves along", current(list), L"C");
    list.MoveUp();
    expect(L"move marked up 2", order(list), L"CAEBD");
    list.MoveUp();
    expect(L"first at top, second closes up", order(list), L"CEABD");
    expect(L"block at top: up impossible", list.CanMoveUp() ? L"yes" : L"no", L"no");
    expect(L"block at top: down possible", list.CanMoveDown() ? L"yes" : L"no", L"yes");
    expect(L"moved marked count", num(list.CountChanges()), L"2");
    // Move down analog.
    list.Reset(five());
    list.SetMarked(0, true);
    list.SetMarked(3, true);
    list.MoveDown();
    expect(L"move marked down", order(list), L"BACED");
    list.MoveDown();
    list.MoveDown();
    expect(L"last at end, first closes up", order(list), L"BCEAD");
    expect(L"block at end: down impossible", list.CanMoveDown() ? L"yes" : L"no", L"no");
    // Unmarkierter aktueller Eintrag bleibt aktuell.
    list.Reset(five());
    list.SetCurrent(0);
    list.SetMarked(2, true);
    list.MoveUp();
    expect(L"unmarked current stays", current(list), L"A");
    expect(L"current moved down by others", num(list.Current()), L"0");
    list.MoveUp();
    expect(L"unmarked current pushed", num(list.Current()), L"1");
    // Rebase: neuer Ausgangsstand, Markierungen und aktueller bleiben.
    list.Rebase();
    expect(L"rebase: no change", num(list.CountChanges()), L"0");
    expect(L"rebase keeps marks", marks(list), L"C");
    expect(L"rebase keeps current", current(list), L"A");

    log.push_back(ok ? L"  HighlightRuleList OK" : L"  HighlightRuleList FAILED");
    return ok;
}

bool RunFavoriteListSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[FavoriteList]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };
    auto num = [](int value) { return std::to_wstring(value); };
    auto favorite = [](const wchar_t* id, const wchar_t* text, const wchar_t* name = L"",
                       const wchar_t* description = L"") {
        FilterGroup g;
        g.id = id;
        g.name = name;
        g.description = description;
        FilterEntry e;
        e.text = text;
        g.entries.push_back(e);
        return g;
    };

    FavoriteList list;
    list.Reset({favorite(L"A", L"error"), favorite(L"B", L"warn", L"Warnings"), favorite(L"C", L"debug")});
    expect(L"empty text invalid", list.CanAdd(favorite(L"X", L"")) ? L"yes" : L"no", L"no");
    // Name und Beschreibung zaehlen als Aenderung.
    list.SetCurrent(0);
    list.Apply(favorite(L"ignored", L"error", L"Errors"));
    expect(L"update keeps id", list.Entries()[0].id, L"A");
    expect(L"renamed counts", num(list.CountChanges()), L"1");
    list.Apply(favorite(L"ignored", L"error", L"", L"all errors"));
    expect(L"described counts", num(list.CountChanges()), L"1");
    list.Apply(favorite(L"ignored", L"error"));
    expect(L"back to original", num(list.CountChanges()), L"0");
    // Markieren und Verschieben wie bei den Highlighting-Regeln.
    list.SetMarked(2, true);
    list.MoveUp();
    expect(L"moved favorite counts", num(list.CountChanges()), L"1");
    expect(L"marked moved", list.Entries()[1].id, L"C");
    // Von aussen hinzugefuegt: am Ende, keine Aenderung.
    list.AppendUnchanged(favorite(L"D", L"fatal"));
    expect(L"appended last", list.Entries().back().id, L"D");
    expect(L"appended not counted", num(list.CountChanges()), L"1");

    // Doppelte Favoriten: nur Ausdruck und Optionen zaehlen.
    const std::vector<FilterGroup>& entries = list.Entries();
    expect(L"duplicate found", num(FindSameFavorite(entries, favorite(L"X", L"warn", L"Other"), L"")), L"2");
    expect(L"duplicate of itself ignored", num(FindSameFavorite(entries, favorite(L"X", L"warn"), L"B")), L"-1");
    FilterGroup ignoreCase = favorite(L"X", L"warn");
    ignoreCase.entries[0].caseInsensitive = true;
    expect(L"other options: no duplicate", num(FindSameFavorite(entries, ignoreCase, L"")), L"-1");

    // Tooltips der Ausklappliste.
    expect(L"tip recent", FilterListTipText(favorite(L"X", L"err.*", L"Errors", L"All"), false), L"err.*");
    expect(L"tip name+description", FilterListTipText(favorite(L"X", L"err.*", L"Errors", L"All"), true),
           L"Errors: All\nerr.*");
    expect(L"tip name", FilterListTipText(favorite(L"X", L"err.*", L"Errors"), true), L"Errors\nerr.*");
    expect(L"tip description", FilterListTipText(favorite(L"X", L"err.*", L"", L"All"), true), L"All\nerr.*");
    expect(L"tip plain favorite", FilterListTipText(favorite(L"X", L"err.*"), true), L"err.*");
    FilterGroup multi = favorite(L"X", L"a", L"Pair");
    multi.entries.push_back(multi.entries[0]);
    multi.entries[1].text = L"b";
    expect(L"tip group", FilterListTipText(multi, true), L"Pair\nList of expressions:\n1 (regex): a\n2 (regex): b");
    // [20] Scoped group: Rollen statt Nummern.
    FilterGroup scoped = multi;
    scoped.kind = FilterGroupKind::Scoped;
    scoped.entries.push_back(multi.entries[0]);
    scoped.entries[2].text = L"c";
    scoped.entries[2].mode = SearchMode::PlainText;
    scoped.entries[2].caseInsensitive = true;
    scoped.hasTerminator = true;
    expect(L"tip scoped group", FilterListTipText(scoped, false),
           L"Scoped group:\nTrigger (regex): a\n    Expression (regex): b\nTerminator (text, ignore case): c");

    log.push_back(ok ? L"  FavoriteList OK" : L"  FavoriteList FAILED");
    return ok;
}

bool RunConfigSetSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ConfigSet]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };
    auto yes = [](bool value) { return std::wstring(value ? L"yes" : L"no"); };
    auto num = [](int value) { return std::to_wstring(value); };
    auto glob = [](const wchar_t* pattern, const wchar_t* path) {
        return PathPatternMatches(PatternMode::Glob, pattern, path);
    };
    auto regex = [](const wchar_t* pattern, const wchar_t* path) {
        return PathPatternMatches(PatternMode::Regex, pattern, path);
    };

    // Glob ohne Trennzeichen: der Dateiname.
    expect(L"glob name", yes(glob(L"*.log", L"C:\\logs\\a.log")), L"yes");
    expect(L"glob name ignores case", yes(glob(L"*.LOG", L"C:\\logs\\a.log")), L"yes");
    expect(L"glob name not dir", yes(glob(L"logs*", L"C:\\logs\\a.txt")), L"no");
    expect(L"glob question", yes(glob(L"a?.log", L"C:\\x\\ab.log")), L"yes");
    expect(L"glob question one char", yes(glob(L"a?.log", L"C:\\x\\a.log")), L"no");
    expect(L"glob literal", yes(glob(L"a.log", L"C:\\x\\a.log")), L"yes");
    expect(L"glob literal whole name", yes(glob(L"a.log", L"C:\\x\\ba.log")), L"no");
    // Mit Trennzeichen: der komplette Pfad, "*" nicht ueber Trennzeichen.
    expect(L"glob path", yes(glob(L"C:\\logs\\*.log", L"c:\\LOGS\\a.log")), L"yes");
    expect(L"glob path slash", yes(glob(L"C:/logs/*.log", L"C:\\logs\\a.log")), L"yes");
    expect(L"glob star no separator", yes(glob(L"C:\\*.log", L"C:\\logs\\a.log")), L"no");
    expect(L"glob star prefix", yes(glob(L"*\\services\\*.log", L"C:\\logs\\services\\a.log")), L"no");
    expect(L"glob double star", yes(glob(L"**\\services\\*.log", L"C:\\logs\\services\\a.log")), L"yes");
    expect(L"glob double star zero dirs", yes(glob(L"C:\\logs\\**\\*.log", L"C:\\logs\\a.log")), L"yes");
    expect(L"glob double star dirs", yes(glob(L"C:\\logs\\**\\*.log", L"C:\\logs\\x\\y\\a.log")), L"yes");
    expect(L"glob double star end", yes(glob(L"C:\\logs\\**", L"C:\\logs\\x\\a.txt")), L"yes");
    expect(L"glob empty", yes(glob(L"", L"C:\\a.log")), L"no");
    expect(L"glob invalid char", yes(ValidatePathPattern(PatternMode::Glob, L"a|b").has_value()), L"yes");
    expect(L"glob invalid never matches", yes(glob(L"a|b", L"a|b")), L"no");
    expect(L"glob valid", yes(ValidatePathPattern(PatternMode::Glob, L"**\\*.log").has_value()), L"no");
    // Zeichenklassen ([13], gemeinsame Glob-Implementierung).
    expect(L"glob class", yes(glob(L"app[0-9].log", L"C:\\x\\app7.log")), L"yes");
    expect(L"glob class literal bracket", yes(glob(L"[[]x].log", L"C:\\x\\[x].log")), L"yes");
    {
        const std::optional<PathPatternProblem> unclosed = ValidatePathPattern(PatternMode::Glob, L"a[b");
        expect(L"glob unclosed class",
               yes(unclosed && unclosed->kind == PathPatternProblem::Kind::UnclosedClass && unclosed->offset == 1),
               L"yes");
    }
    // Regex: Suche im kompletten Pfad, ohne Gross-/Kleinschreibung.
    expect(L"regex path", yes(regex(L"\\\\services\\\\", L"C:\\logs\\Services\\a.log")), L"yes");
    expect(L"regex anchored", yes(regex(L"^c:\\\\logs", L"C:\\logs\\a.log")), L"yes");
    expect(L"regex no match", yes(regex(L"\\.txt$", L"C:\\logs\\a.log")), L"no");
    expect(L"regex invalid", yes(ValidatePathPattern(PatternMode::Regex, L"(a").has_value()), L"yes");
    expect(L"regex invalid never matches", yes(regex(L"(a", L"(a")), L"no");

    // Auswahl beim Oeffnen: erster passender in Listenreihenfolge.
    auto set = [](const wchar_t* id, const wchar_t* name, const wchar_t* pattern, bool enabled = true,
                  bool visible = true) {
        ConfigSet s;
        s.id = id;
        s.name = name;
        s.pattern = pattern;
        s.patternEnabled = enabled;
        s.visible = visible;
        return s;
    };
    std::vector<ConfigSet> sets = {MakeDefaultConfigSet(), set(L"A", L"zeta", L"*.log"),
                                   set(L"B", L"Alpha", L"a*.log"), set(L"C", L"beta", L"*.txt", false),
                                   set(L"D", L"Gamma", L"", true, false)};
    expect(L"choose first match", num(ChooseConfigSet(sets, L"C:\\x\\a.log")), L"1");
    expect(L"choose disabled skipped", num(ChooseConfigSet(sets, L"C:\\x\\a.txt")), L"0");
    expect(L"choose fallback", num(ChooseConfigSet(sets, L"C:\\x\\a.csv")), L"0");
    std::swap(sets[1], sets[2]);
    expect(L"choose order counts", num(ChooseConfigSet(sets, L"C:\\x\\a.log")), L"1");
    expect(L"choose default pattern ignored", num(ChooseConfigSet({MakeDefaultConfigSet()}, L"a.log")), L"0");

    // Auswahllisten: [default], dann sichtbare alphabetisch.
    auto order = [&](const std::wstring& current) {
        std::wstring text;
        for (int index : ConfigSetSelectionOrder(sets, current)) {
            text += sets[static_cast<std::size_t>(index)].id + L" ";
        }
        return text;
    };
    expect(L"selection order", order(L"A"), L"[default] B C A ");
    expect(L"selection includes hidden current", order(L"D"), L"[default] B C D A ");

    // Namen.
    expect(L"name taken ignores case", yes(ConfigSetNameTaken(sets, L" ALPHA ", L"")), L"yes");
    expect(L"name taken except self", yes(ConfigSetNameTaken(sets, L"alpha", L"B")), L"no");
    expect(L"default name taken", yes(ConfigSetNameTaken(sets, L"[Default]", L"")), L"yes");
    auto copyName = [](int n) {
        return n == 1 ? std::wstring(L"Alpha (Copy)") : L"Alpha (Copy " + std::to_wstring(n) + L")";
    };
    expect(L"unique copy name", UniqueConfigSetName(sets, copyName), L"Alpha (Copy)");
    sets.push_back(set(L"E", L"Alpha (copy)", L""));
    expect(L"unique copy name 2", UniqueConfigSetName(sets, copyName), L"Alpha (Copy 2)");

    // Liste im Dialog: [default] bleibt vorn.
    ConfigSetList list;
    list.Reset(sets);
    list.SetCurrent(0);
    expect(L"default not deletable", yes(list.CanDeleteSet()), L"no");
    expect(L"default not movable", yes(list.CanMoveSetDown()), L"no");
    list.SetCurrent(1);
    expect(L"not before default", yes(list.CanMoveSetUp()), L"no");
    expect(L"second movable down", yes(list.CanMoveSetDown()), L"yes");
    list.MoveDown();
    expect(L"moved counts", num(list.CountChanges()), L"1");
    expect(L"moved marked changed", yes(list.EntryChanged(2)), L"yes");
    expect(L"other not changed", yes(list.EntryChanged(1)), L"no");
    list.MoveUp();
    expect(L"moved back", num(list.CountChanges()), L"0");
    expect(L"moved back not changed", yes(list.EntryChanged(1)), L"no");
    ConfigSet renamed = list.Entries()[3];
    renamed.display.fontPointSize = 12;
    list.SetCurrent(3);
    list.Apply(renamed);
    expect(L"display change counts", num(list.CountChanges()), L"1");
    expect(L"display change marked", yes(list.EntryChanged(3)), L"yes");
    list.AddAtEnd(set(L"F", L"New", L""));
    expect(L"new at end", list.Entries().back().id, L"F");
    expect(L"new is current", num(list.Current()), num(static_cast<int>(list.Entries().size()) - 1));
    expect(L"new counts", num(list.CountChanges()), L"2");
    ConfigSet withRule = list.Entries()[1];
    HighlightRuleEntry rule;
    rule.id = L"R1";
    rule.rule.pattern = L"error";
    withRule.rules.push_back(rule);
    expect(L"rules count as content", yes(withRule.SameContent(list.Entries()[1])), L"no");

    // Eintrags-Ids programmweit eindeutig (Phase 14).
    int counter = 0;
    auto newId = [&counter]() { return L"N" + std::to_wstring(++counter); };
    std::vector<ConfigSet> dup = {MakeDefaultConfigSet(), set(L"A", L"a", L""), set(L"B", L"b", L"")};
    dup[0].rules.push_back(rule);
    dup[1].rules.push_back(rule);  // gleiche Id wie in [default] (Kopie bis Phase 13).
    FilterGroup fav;
    fav.entries.push_back(FilterEntry{L"x"});
    dup[2].favorites.push_back(fav);  // ohne Id.
    expect(L"dedupe changed", yes(DeduplicateEntryIds(dup, newId)), L"yes");
    expect(L"dedupe keeps first", dup[0].rules[0].id, L"R1");
    expect(L"dedupe renews second", dup[1].rules[0].id, L"N1");
    expect(L"dedupe fills empty", dup[2].favorites[0].id, L"N2");
    expect(L"dedupe stable", yes(DeduplicateEntryIds(dup, newId)), L"no");
    RenewEntryIds(dup[1], newId);
    expect(L"copy renews ids", dup[1].rules[0].id, L"N3");

    log.push_back(ok ? L"  ConfigSet OK" : L"  ConfigSet FAILED");
    return ok;
}

bool RunConfigSetReferenceSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ConfigSetReferences]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };
    auto yes = [](bool value) { return std::wstring(value ? L"yes" : L"no"); };
    auto num = [](int value) { return std::to_wstring(value); };
    int counter = 0;
    auto newId = [&counter]() { return L"N" + std::to_wstring(++counter); };
    auto rule = [](const wchar_t* id, const wchar_t* pattern) {
        HighlightRuleEntry entry;
        entry.id = id;
        entry.rule.pattern = pattern;
        return entry;
    };
    auto ref = [](const wchar_t* id, const wchar_t* set) {
        HighlightRuleEntry entry;
        entry.id = id;
        entry.refSet = set;
        return entry;
    };
    auto set = [](const wchar_t* id, const wchar_t* name) {
        ConfigSet s;
        s.id = id;
        s.name = name;
        return s;
    };
    auto patterns = [](const std::vector<HighlightRuleEntry>& entries) {
        std::wstring text;
        for (const HighlightRuleEntry& entry : entries) {
            text += entry.id + (entry.IsReference() ? L">" + entry.refSet : std::wstring()) + L"=" +
                    entry.rule.pattern + L" ";
        }
        return text;
    };
    auto names = [](const ReferenceUsage& usage) {
        std::wstring text = std::to_wstring(usage.count) + L":";
        for (const std::wstring& name : usage.setNames) {
            text += L" " + name;
        }
        return text;
    };

    // [default] definiert R1, R2; "beta" referenziert R1, "Alpha" R1 und R2.
    std::vector<ConfigSet> sets = {MakeDefaultConfigSet(), set(L"B", L"beta"), set(L"A", L"Alpha")};
    sets[0].rules = {rule(L"R1", L"error"), rule(L"R2", L"warn")};
    sets[1].rules = {rule(L"L1", L"local"), ref(L"R1", L"[default]")};
    sets[2].rules = {ref(L"R2", L"[default]"), ref(L"R1", L"[default]"), ref(L"X", L"[default]")};
    expect(L"refresh drops dangling", num(RefreshReferences(sets)), L"1");
    expect(L"refresh copies content", patterns(sets[1].rules), L"L1=local R1>[default]=error ");
    expect(L"refresh keeps order", patterns(sets[2].rules), L"R2>[default]=warn R1>[default]=error ");
    expect(L"usage R1", names(FindReferences<HighlightRuleEntry>(sets, L"[default]", {L"R1"})), L"2: Alpha beta");
    expect(L"usage R1 R2", names(FindReferences<HighlightRuleEntry>(sets, L"[default]", {L"R1", L"R2"})),
           L"3: Alpha beta");
    expect(L"usage local", names(FindReferences<HighlightRuleEntry>(sets, L"B", {L"L1"})), L"0:");
    expect(L"usage set", names(FindReferencesToSet(sets, L"[default]")), L"3: Alpha beta");
    expect(L"original found", yes(FindOriginal<HighlightRuleEntry>(sets, L"[default]", L"R1") != nullptr), L"yes");
    expect(L"no original of reference", yes(FindOriginal<HighlightRuleEntry>(sets, L"B", L"R1") != nullptr), L"no");

    // Referenz und Original vergleichen.
    HighlightRuleEntry changedCopy = sets[1].rules[1];
    changedCopy.rule.pattern = L"other";
    expect(L"reference content ignored", yes(changedCopy.SameContent(sets[1].rules[1])), L"yes");
    expect(L"reference differs from local", yes(rule(L"R1", L"error").SameContent(sets[1].rules[1])), L"no");

    // Update ueber die Referenz: das Original aendert sich, nach dem Refresh
    // auch alle Kopien.
    HighlightRuleEntry edited = sets[1].rules[1];
    edited.rule.pattern = L"fatal";
    expect(L"update original", yes(UpdateOriginal(sets, edited)), L"yes");
    RefreshReferences(sets);
    expect(L"original updated", patterns(sets[0].rules), L"R1=fatal R2=warn ");
    expect(L"copies updated", patterns(sets[2].rules), L"R2>[default]=warn R1>[default]=fatal ");

    // Add References: nur neue, Referenz auf Referenz -> Original, keine
    // Referenz auf den eigenen Satz.
    std::vector<HighlightRuleEntry> added = NewReferences(sets[1].rules, L"B", sets[2], {L"R1", L"R2"});
    expect(L"new references", patterns(added), L"R2>[default]=warn ");
    added = NewReferences(sets[0].rules, L"[default]", sets[1], {L"L1", L"R1"});
    expect(L"no reference to own set", patterns(added), L"L1>B=local ");
    HighlightRuleList list;
    list.Reset(sets[2].rules);
    list.SetCurrent(0);
    list.InsertAfterCurrent({ref(L"Y", L"B"), ref(L"Z", L"B")});
    expect(L"insert after current", patterns(list.Entries()), L"R2>[default]=warn Y>B= Z>B= R1>[default]=fatal ");
    expect(L"last inserted current", num(list.Current()), L"2");
    list.SetCurrent(-1);
    list.InsertAfterCurrent({ref(L"W", L"B")});
    expect(L"insert at end", num(list.IndexOf(L"W")), L"4");

    // Break Reference einzeln (ReplaceAt) und fuer alle.
    list.Reset(sets[1].rules);
    list.SetMarked(1, true);
    list.ReplaceAt(1, MakeLocalCopy(sets[1].rules[1], newId()));
    expect(L"break one", patterns(list.Entries()), L"L1=local N1=fatal ");
    expect(L"break keeps mark", yes(list.IsMarked(1)), L"yes");
    expect(L"break counts", num(list.CountChanges()), L"2");
    std::vector<ConfigSet> broken = sets;
    BreakReferences(broken, L"[default]", L"R1", broken[0].rules[0], newId);
    expect(L"break all beta", patterns(broken[1].rules), L"L1=local N2=fatal ");
    expect(L"break all Alpha", patterns(broken[2].rules), L"R2>[default]=warn N3=fatal ");
    expect(L"break all done", names(FindReferences<HighlightRuleEntry>(broken, L"[default]", {L"R1"})), L"0:");

    // Loeschen samt Referenzen.
    broken = sets;
    DeleteReferences<HighlightRuleEntry>(broken, L"[default]", {L"R1", L"R2"});
    expect(L"delete references beta", patterns(broken[1].rules), L"L1=local ");
    expect(L"delete references Alpha", patterns(broken[2].rules), L"");
    expect(L"delete keeps original", patterns(broken[0].rules), L"R1=fatal R2=warn ");

    // Satz loeschen: alle Referenzen auf ihn werden lokale Kopien.
    broken = sets;
    FilterGroup fav;
    fav.id = L"F1";
    fav.entries.push_back(FilterEntry{L"timeout"});
    broken[1].favorites.push_back(fav);
    FilterGroup favRef;
    favRef.id = L"F1";
    favRef.refSet = L"B";
    broken[2].favorites.push_back(favRef);
    RefreshReferences(broken);
    expect(L"favorite copy", broken[2].favorites[0].entries.empty() ? std::wstring() : broken[2].favorites[0].entries[0].text,
           L"timeout");
    expect(L"usage B", names(FindReferencesToSet(broken, L"B")), L"1: Alpha");
    BreakReferencesToSet(broken, L"B", newId);
    expect(L"set broken", broken[2].favorites[0].id + broken[2].favorites[0].refSet, L"N4");
    expect(L"set broken favorite text", broken[2].favorites[0].entries[0].text, L"timeout");

    // Dialog "Add References": [default], dann alphabetisch, ohne den eigenen.
    auto order = [&](const std::wstring& except) {
        std::wstring text;
        for (int index : ReferenceSourceOrder(sets, except)) {
            text += sets[static_cast<std::size_t>(index)].id + L" ";
        }
        return text;
    };
    expect(L"source order", order(L"B"), L"[default] A ");
    expect(L"source order default", order(L"[default]"), L"A B ");

    // Kopie eines Satzes: lokale Eintraege neu, Referenzen bleiben.
    ConfigSet copy = sets[1];
    RenewEntryIds(copy, newId);
    expect(L"copy ids", patterns(copy.rules), L"N5=local R1>[default]=fatal ");

    // Aenderungen anderer Saetze (Highlighting-/Favoriten-Dialog): veraendert,
    // hinzugefuegt, geloescht; der eigene Satz und Referenz-Inhalte zaehlen
    // nicht.
    std::vector<ConfigSet> after = sets;
    after[1].rules.push_back(rule(L"X1", L"new"));
    after[0].rules.clear();
    expect(L"other changes", num(CountOtherChanges<HighlightRuleEntry>(sets, after, L"[default]")), L"1");
    after[2].rules.clear();
    expect(L"other changes 2", num(CountOtherChanges<HighlightRuleEntry>(sets, after, L"[default]")),
           num(1 + static_cast<int>(sets[2].rules.size())));
    after = sets;
    for (HighlightRuleEntry& entry : after[1].rules) {
        if (entry.IsReference()) {
            entry.rule.pattern = L"stale";
        }
    }
    expect(L"other changes refs", num(CountOtherChanges<HighlightRuleEntry>(sets, after, L"")), L"0");

    log.push_back(ok ? L"  ConfigSetReferences OK" : L"  ConfigSetReferences FAILED");
    return ok;
}

}  // namespace avtail
