#include "HelpDocument.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <map>
#include <set>

#include "FindText.h"

namespace avtail::help {

namespace {

// --- Hilfen ---------------------------------------------------------------

std::wstring Trim(const std::wstring& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && (text[begin] == L' ' || text[begin] == L'\t')) {
        ++begin;
    }
    while (end > begin && (text[end - 1] == L' ' || text[end - 1] == L'\t' || text[end - 1] == L'\r')) {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool StartsWith(const std::wstring& text, const wchar_t* prefix) {
    return text.rfind(prefix, 0) == 0;
}

std::vector<std::wstring> SplitLines(const std::wstring& text) {
    std::vector<std::wstring> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos) {
            end = text.size();
        }
        std::wstring line = text.substr(start, end - start);
        if (!line.empty() && line.back() == L'\r') {
            line.pop_back();
        }
        lines.push_back(std::move(line));
        if (end == text.size()) {
            break;
        }
        start = end + 1;
    }
    return lines;
}

int IndentOf(const std::wstring& line) {
    int indent = 0;
    for (wchar_t c : line) {
        if (c == L' ') {
            ++indent;
        } else if (c == L'\t') {
            indent += 4;
        } else {
            break;
        }
    }
    return indent;
}

bool IsIdChar(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'.' ||
           c == L'-' || c == L'_';
}

// "## Titel {#id}" -> Ebene, Titel, ID. false, wenn keine Ueberschrift.
bool ParseHeading(const std::wstring& line, int& level, std::wstring& title, std::wstring& id) {
    std::size_t hashes = 0;
    while (hashes < line.size() && line[hashes] == L'#') {
        ++hashes;
    }
    if (hashes == 0 || hashes > 4 || hashes >= line.size() || line[hashes] != L' ') {
        return false;
    }
    level = static_cast<int>(hashes);
    std::wstring rest = Trim(line.substr(hashes + 1));
    id.clear();
    if (!rest.empty() && rest.back() == L'}') {
        const std::size_t open = rest.rfind(L"{#");
        if (open != std::wstring::npos) {
            const std::wstring candidate = rest.substr(open + 2, rest.size() - open - 3);
            if (!candidate.empty() && std::all_of(candidate.begin(), candidate.end(), IsIdChar)) {
                id = candidate;
                rest = Trim(rest.substr(0, open));
            }
        }
    }
    title = rest;
    return true;
}

// Listeneintrag: "- x", "* x", "+ x", "1. x", "1) x".
bool ParseListItem(const std::wstring& line, int& indent, bool& ordered, int& number, std::wstring& text) {
    indent = IndentOf(line);
    std::size_t pos = 0;
    while (pos < line.size() && (line[pos] == L' ' || line[pos] == L'\t')) {
        ++pos;
    }
    if (pos >= line.size()) {
        return false;
    }
    const wchar_t c = line[pos];
    if ((c == L'-' || c == L'*' || c == L'+') && pos + 1 < line.size() && line[pos + 1] == L' ') {
        // "---" bzw. "***" ist eine Trennlinie, kein Eintrag.
        ordered = false;
        number = 0;
        text = Trim(line.substr(pos + 2));
        return true;
    }
    std::size_t digits = pos;
    while (digits < line.size() && iswdigit(line[digits])) {
        ++digits;
    }
    if (digits > pos && digits - pos <= 3 && digits + 1 < line.size() &&
        (line[digits] == L'.' || line[digits] == L')') && line[digits + 1] == L' ') {
        ordered = true;
        number = _wtoi(line.substr(pos, digits - pos).c_str());
        text = Trim(line.substr(digits + 2));
        return true;
    }
    return false;
}

bool IsRule(const std::wstring& line) {
    const std::wstring t = Trim(line);
    if (t.size() < 3) {
        return false;
    }
    const wchar_t c = t[0];
    if (c != L'-' && c != L'*' && c != L'_') {
        return false;
    }
    return std::all_of(t.begin(), t.end(), [c](wchar_t x) { return x == c || x == L' '; });
}

std::vector<std::wstring> SplitRow(const std::wstring& line) {
    std::wstring t = Trim(line);
    if (!t.empty() && t.front() == L'|') {
        t.erase(0, 1);
    }
    if (!t.empty() && t.back() == L'|' && (t.size() < 2 || t[t.size() - 2] != L'\\')) {
        t.pop_back();
    }
    std::vector<std::wstring> cells;
    std::wstring cell;
    bool inCode = false;
    for (std::size_t i = 0; i < t.size(); ++i) {
        const wchar_t c = t[i];
        if (c == L'\\' && i + 1 < t.size() && t[i + 1] == L'|') {
            cell += L"\\|";
            ++i;
            continue;
        }
        if (c == L'`') {
            inCode = !inCode;
        }
        if (c == L'|' && !inCode) {
            cells.push_back(Trim(cell));
            cell.clear();
            continue;
        }
        cell += c;
    }
    cells.push_back(Trim(cell));
    return cells;
}

bool IsSeparatorRow(const std::wstring& line, std::vector<Align>& aligns) {
    const std::wstring t = Trim(line);
    if (t.empty() || t.front() != L'|') {
        return false;
    }
    aligns.clear();
    for (const std::wstring& cell : SplitRow(t)) {
        if (cell.empty()) {
            return false;
        }
        for (wchar_t c : cell) {
            if (c != L'-' && c != L':' && c != L' ') {
                return false;
            }
        }
        const bool left = cell.front() == L':';
        const bool right = cell.back() == L':';
        aligns.push_back(left && right ? Align::Center : right ? Align::Right : Align::Left);
    }
    return true;
}

bool IsFileLine(const std::wstring& line, std::wstring& path) {
    const std::wstring t = Trim(line);
    if (!StartsWith(t, L"<!-- @file ") || t.size() < 15 || t.compare(t.size() - 3, 3, L"-->") != 0) {
        return false;
    }
    path = Trim(t.substr(11, t.size() - 14));
    return true;
}

std::wstring Join(const std::vector<std::wstring>& lines, std::size_t from, std::size_t to) {
    std::wstring out;
    for (std::size_t i = from; i < to; ++i) {
        out += lines[i];
        out += L'\n';
    }
    return out;
}

// --- RTF ------------------------------------------------------------------

std::string RtfEscape(const std::wstring& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (wchar_t c : text) {
        if (c == L'\\' || c == L'{' || c == L'}') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c == L'\t') {
            out += "\\tab ";
        } else if (c == L'\n') {
            out += "\\line ";
        } else if (c == 0x00A0) {
            out += "\\~";
        } else if (c < 0x80 && c >= 0x20) {
            out += static_cast<char>(c);
        } else if (c >= 0x80) {
            char buffer[16];
            std::snprintf(buffer, sizeof(buffer), "\\u%d?", static_cast<int>(static_cast<short>(c)));
            out += buffer;
        }
    }
    return out;
}

std::string Num(int value) {
    return std::to_string(value);
}

// Farbtabelle (Index ab 1).
enum RtfColor {
    kColorHeading = 1,
    kColorLink,
    kColorCodeBack,
    kColorKbdBack,
    kColorNote,
    kColorTip,
    kColorCaution,
    kColorTableHead,
    kColorGray,
    kColorBorder,
};

constexpr const char* kColorTable =
    "{\\colortbl;"
    "\\red0\\green70\\blue140;"     // Ueberschrift
    "\\red0\\green102\\blue204;"    // Link
    "\\red240\\green240\\blue240;"  // Code-Hintergrund
    "\\red225\\green225\\blue225;"  // Tastenkappe
    "\\red0\\green90\\blue170;"     // Note
    "\\red0\\green130\\blue60;"     // Tip
    "\\red190\\green80\\blue0;"     // Caution
    "\\red226\\green234\\blue244;"  // Tabellenkopf
    "\\red110\\green110\\blue110;"  // grau
    "\\red180\\green180\\blue180;"  // Rahmen
    "}";

class RtfWriter {
public:
    RtfWriter(const Document& doc, const RtfOptions& options) : doc_(doc), options_(options) {}

    RtfResult Render(const std::vector<int>& topics) {
        out_ = "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\fswiss\\fcharset0 " +
               RtfEscape(options_.fontFace) + ";}{\\f1\\fmodern\\fcharset0 " + RtfEscape(options_.monoFace) +
               ";}{\\f2\\fnil\\fcharset2 Symbol;}}" + kColorTable + "\\viewkind4\\f0\\fs" + Num(BaseHalf()) +
               "\n";
        for (int topic : topics) {
            if (topic < 0 || topic >= static_cast<int>(doc_.topics.size())) {
                continue;
            }
            const Topic& t = doc_.topics[static_cast<std::size_t>(topic)];
            for (std::size_t b = 0; b < t.blocks.size(); ++b) {
                WriteBlock(topic, static_cast<int>(b), t.blocks[b]);
            }
            if (options_.childLinks && !t.children.empty()) {
                WriteChildLinks(topic, t);
            }
        }
        out_ += "}";
        RtfResult result;
        result.rtf = std::move(out_);
        result.links = std::move(links_);
        result.blocks = std::move(blocks_);
        return result;
    }

private:
    int BaseHalf() const { return options_.pointSize * 2; }
    int Scaled(double factor) const { return static_cast<int>(options_.pointSize * 2 * factor + 0.5); }

    void BlockMarker(int topic, int block) {
        if (options_.markers) {
            out_ += "\\u-8190?";  // kBlockStart
            blocks_.push_back(BlockRef{topic, block});
        }
    }

    void WriteSpans(const Spans& spans, bool codeContext = false) {
        for (const Span& span : spans) {
            if (span.lineBreak) {
                out_ += "\\line ";
                continue;
            }
            if (!span.image.empty()) {
                std::string pict = options_.picture ? options_.picture(span.image) : std::string();
                if (pict.empty()) {
                    out_ += "{\\cf9 " + RtfEscape(L"[?avtail:" + span.image + L"]") + "}";
                } else {
                    out_ += pict;
                }
                continue;
            }
            out_ += "{";
            if (span.style & kBold) {
                out_ += "\\b";
            }
            if (span.style & kItalic) {
                out_ += "\\i";
            }
            if (span.style & kStrike) {
                out_ += "\\strike";
            }
            if (span.style & kCode && !codeContext) {
                out_ += "\\f1\\fs" + Num(Scaled(0.92)) + "\\highlight" + Num(kColorCodeBack);
            }
            if (span.style & kKbd) {
                out_ += "\\f1\\fs" + Num(Scaled(0.88)) + "\\highlight" + Num(kColorKbdBack);
            }
            const bool link = !span.link.empty();
            if (link) {
                out_ += "\\cf" + Num(kColorLink) + "\\ul";
            }
            // Trenner nur nach einem Steuerwort - "{ " waere ein Leerzeichen.
            if (out_.back() != '{') {
                out_ += " ";
            }
            if (link && options_.markers) {
                out_ += "\\u-8192?";  // kLinkStart
                links_.push_back(span.link);
            }
            // Tastenkappen ohne Fuellzeichen: ein geschuetztes Leerzeichen am
            // Rand bricht in RichEdit sonst als grauer Balken in die naechste
            // Zeile um.
            out_ += RtfEscape(span.text);
            if (link && options_.markers) {
                out_ += "\\u-8191?";  // kLinkEnd
            }
            out_ += "}";
        }
    }

    void WriteBlock(int topic, int index, const Block& block) {
        switch (block.kind) {
            case BlockKind::Heading: {
                static const double kFactor[] = {1.0, 1.8, 1.45, 1.2, 1.05};
                const int level = std::clamp(block.level, 1, 4);
                out_ += "\\pard\\sb" + Num(level <= 2 ? 300 : 200) + "\\sa120\\keepn\\cf" + Num(kColorHeading) +
                        "\\b\\fs" + Num(Scaled(kFactor[level])) + " ";
                BlockMarker(topic, index);
                WriteSpans(block.spans);
                out_ += "\\b0\\cf0\\fs" + Num(BaseHalf()) + "\\par\n";
                break;
            }
            case BlockKind::Paragraph:
                out_ += "\\pard\\sa120 ";
                BlockMarker(topic, index);
                WriteSpans(block.spans);
                out_ += "\\par\n";
                break;
            case BlockKind::ListItem: {
                const int indent = 360 + block.level * 360;
                out_ += "\\pard\\sa60\\fi-280\\li" + Num(indent) + "\\tx" + Num(indent) + " ";
                BlockMarker(topic, index);
                if (block.ordered) {
                    out_ += Num(block.number) + ".\\tab ";
                } else {
                    static const wchar_t* kBullets[] = {L"\u2022", L"\u25E6", L"\u25AA"};
                    out_ += RtfEscape(kBullets[block.level % 3]) + "\\tab ";
                }
                WriteSpans(block.spans);
                out_ += "\\par\n";
                break;
            }
            case BlockKind::Code: {
                const std::size_t count = std::max<std::size_t>(block.code.size(), 1);
                for (std::size_t i = 0; i < count; ++i) {
                    const std::wstring line = i < block.code.size() ? block.code[i] : std::wstring();
                    out_ += "\\pard\\li360\\sa" + std::string(i + 1 == count ? "120" : "0") + "\\f1\\fs" +
                            Num(Scaled(0.92)) + "\\highlight" + Num(kColorCodeBack) + " ";
                    if (i == 0) {
                        BlockMarker(topic, index);
                    }
                    // Volle Zeilenbreite wirkt ruhiger: mindestens ein Zeichen.
                    out_ += RtfEscape(line.empty() ? L" " : line);
                    out_ += "\\highlight0\\f0\\fs" + Num(BaseHalf()) + "\\par\n";
                }
                break;
            }
            case BlockKind::Note: {
                int color = kColorNote;
                const wchar_t* label = L"Note: ";
                switch (block.note) {
                    case NoteKind::Tip: color = kColorTip; label = L"Tip: "; break;
                    case NoteKind::Caution: color = kColorCaution; label = L"Caution: "; break;
                    case NoteKind::Quote: color = kColorGray; label = L""; break;
                    case NoteKind::Note: break;
                }
                out_ += "\\pard\\sb80\\sa120\\li200\\ri360 ";
                BlockMarker(topic, index);
                out_ += "{\\cf" + Num(color) + "\\b\\u9654? " + RtfEscape(label) + "}";
                if (block.note == NoteKind::Quote) {
                    out_ += "{\\i ";
                    WriteSpans(block.spans);
                    out_ += "}";
                } else {
                    WriteSpans(block.spans);
                }
                out_ += "\\par\n";
                break;
            }
            case BlockKind::Rule:
                out_ += "\\pard\\qc\\sa120{\\cf" + Num(kColorGray) + " ";
                BlockMarker(topic, index);
                out_ += RtfEscape(std::wstring(24, L'\u2500')) + "}\\par\n";
                break;
            case BlockKind::Table:
                WriteTable(topic, index, block);
                break;
        }
    }

    void WriteTable(int topic, int index, const Block& block) {
        if (block.rows.empty()) {
            return;
        }
        std::size_t columns = 0;
        for (const auto& row : block.rows) {
            columns = std::max(columns, row.size());
        }
        // Spaltenbreiten aus der Textlaenge (gekappt), bei Platzmangel
        // anteilig verkleinert.
        std::vector<double> lengths(columns, 3.0);
        for (const auto& row : block.rows) {
            for (std::size_t c = 0; c < row.size(); ++c) {
                double length = 0;
                for (const Span& span : row[c]) {
                    length += span.image.empty() ? static_cast<double>(span.text.size()) : 3.0;
                }
                lengths[c] = std::max(lengths[c], std::min(length, 70.0) + 2.0);
            }
        }
        const double charTwips = options_.pointSize * 20.0 * 0.55;
        const int left = 120;
        const int available = std::max(2000, options_.widthTwips - left - 200);
        double natural = 0;
        for (double length : lengths) {
            natural += length * charTwips;
        }
        const double scale = natural > available ? available / natural : 1.0;
        std::vector<int> edges;
        int x = left;
        for (double length : lengths) {
            x += std::max(500, static_cast<int>(length * charTwips * scale));
            edges.push_back(x);
        }
        // Blockmarke vor der Tabelle in einem winzigen Absatz: in der ersten
        // Zelle stoert ihr spaeteres Entfernen die Tabellenstruktur von RichEdit.
        if (options_.markers) {
            out_ += "\\pard\\sb0\\sa0\\fs2 ";
            BlockMarker(topic, index);
            out_ += "\\par\\fs" + Num(BaseHalf()) + "\n";
        }
        for (std::size_t r = 0; r < block.rows.size(); ++r) {
            const bool head = r == 0;
            std::string row = "\\trowd\\trgaph80\\trleft" + Num(left);
            for (std::size_t c = 0; c < columns; ++c) {
                row += "\\clbrdrt\\brdrs\\brdrw10\\brdrcf" + Num(kColorBorder) + "\\clbrdrl\\brdrs\\brdrw10\\brdrcf" +
                       Num(kColorBorder) + "\\clbrdrb\\brdrs\\brdrw10\\brdrcf" + Num(kColorBorder) +
                       "\\clbrdrr\\brdrs\\brdrw10\\brdrcf" + Num(kColorBorder);
                if (head) {
                    row += "\\clcbpat" + Num(kColorTableHead);
                }
                row += "\\cellx" + Num(edges[c]);
            }
            out_ += row + "\n";
            for (std::size_t c = 0; c < columns; ++c) {
                const Align align = c < block.aligns.size() ? block.aligns[c] : Align::Left;
                out_ += std::string("\\pard\\intbl\\sa40") +
                        (align == Align::Center ? "\\qc" : align == Align::Right ? "\\qr" : "\\ql") + " ";
                if (c < block.rows[r].size()) {
                    if (head) {
                        out_ += "{\\b ";
                    }
                    WriteSpans(block.rows[r][c]);
                    if (head) {
                        out_ += "}";
                    }
                }
                out_ += "\\cell\n";
            }
            out_ += row + "\\row\n";
        }
        out_ += "\\pard\\sa60\\par\n";
    }

    void WriteChildLinks(int topic, const Topic& t) {
        out_ += "\\pard\\sb120\\sa60 ";
        BlockMarker(topic, -1);
        out_ += "{\\b " + RtfEscape(L"In this section:") + "}\\par\n";
        for (int child : t.children) {
            const Topic& c = doc_.topics[static_cast<std::size_t>(child)];
            out_ += "\\pard\\sa40\\fi-280\\li640\\tx640 " + RtfEscape(L"\u2022") + "\\tab ";
            Span span;
            span.text = c.title;
            span.link = L"#" + c.id;
            WriteSpans({span});
            out_ += "\\par\n";
        }
    }

    const Document& doc_;
    const RtfOptions& options_;
    std::string out_;
    std::vector<std::wstring> links_;
    std::vector<BlockRef> blocks_;
};

// --- HTML -----------------------------------------------------------------

std::wstring HtmlEscape(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size() + 8);
    for (wchar_t c : text) {
        switch (c) {
            case L'&': out += L"&amp;"; break;
            case L'<': out += L"&lt;"; break;
            case L'>': out += L"&gt;"; break;
            case L'"': out += L"&quot;"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::wstring HtmlSpans(const Spans& spans, const HtmlPicture& picture) {
    std::wstring out;
    for (const Span& span : spans) {
        if (span.lineBreak) {
            out += L"<br>";
            continue;
        }
        if (!span.image.empty()) {
            std::wstring img = picture ? picture(span.image, span.text) : std::wstring();
            out += img.empty() ? L"<em>[" + HtmlEscape(span.text) + L"]</em>" : img;
            continue;
        }
        std::wstring text = HtmlEscape(span.text);
        if (span.style & kCode) {
            text = L"<code>" + text + L"</code>";
        }
        if (span.style & kKbd) {
            text = L"<kbd>" + text + L"</kbd>";
        }
        if (span.style & kStrike) {
            text = L"<s>" + text + L"</s>";
        }
        if (span.style & kItalic) {
            text = L"<em>" + text + L"</em>";
        }
        if (span.style & kBold) {
            text = L"<strong>" + text + L"</strong>";
        }
        if (!span.link.empty()) {
            text = L"<a href=\"" + HtmlEscape(span.link) + L"\">" + text + L"</a>";
        }
        out += text;
    }
    return out;
}

std::wstring HtmlBody(const Document& doc, const std::vector<int>& topics, const HtmlPicture& picture) {
    std::wstring out;
    for (int topic : topics) {
        if (topic < 0 || topic >= static_cast<int>(doc.topics.size())) {
            continue;
        }
        const Topic& t = doc.topics[static_cast<std::size_t>(topic)];
        std::vector<std::pair<int, bool>> openLists;  // Tiefe, nummeriert
        auto closeLists = [&](int depth) {
            while (!openLists.empty() && openLists.back().first >= depth) {
                out += openLists.back().second ? L"</ol>\n" : L"</ul>\n";
                openLists.pop_back();
            }
        };
        for (std::size_t b = 0; b < t.blocks.size(); ++b) {
            const Block& block = t.blocks[b];
            if (block.kind != BlockKind::ListItem) {
                closeLists(0);
            }
            switch (block.kind) {
                case BlockKind::Heading: {
                    const std::wstring tag = L"h" + std::to_wstring(std::clamp(block.level, 1, 4));
                    out += L"<" + tag + (b == 0 ? L" id=\"" + HtmlEscape(t.id) + L"\"" : L"") + L">" +
                           HtmlSpans(block.spans, picture) + L"</" + tag + L">\n";
                    break;
                }
                case BlockKind::Paragraph:
                    out += L"<p>" + HtmlSpans(block.spans, picture) + L"</p>\n";
                    break;
                case BlockKind::ListItem: {
                    closeLists(block.level + 1);
                    if (openLists.empty() || openLists.back().first < block.level) {
                        out += block.ordered ? L"<ol>\n" : L"<ul>\n";
                        openLists.emplace_back(block.level, block.ordered);
                    }
                    out += L"<li>" + HtmlSpans(block.spans, picture) + L"</li>\n";
                    break;
                }
                case BlockKind::Code: {
                    out += L"<pre>";
                    for (std::size_t i = 0; i < block.code.size(); ++i) {
                        out += HtmlEscape(block.code[i]);
                        out += L"\n";
                    }
                    out += L"</pre>\n";
                    break;
                }
                case BlockKind::Note: {
                    const wchar_t* cls = L"note";
                    const wchar_t* label = L"Note:";
                    switch (block.note) {
                        case NoteKind::Tip: cls = L"tip"; label = L"Tip:"; break;
                        case NoteKind::Caution: cls = L"caution"; label = L"Caution:"; break;
                        case NoteKind::Quote: cls = L"quote"; label = L""; break;
                        case NoteKind::Note: break;
                    }
                    out += std::wstring(L"<div class=\"") + cls + L"\">" +
                           (*label ? std::wstring(L"<strong>") + label + L"</strong> " : std::wstring()) +
                           HtmlSpans(block.spans, picture) + L"</div>\n";
                    break;
                }
                case BlockKind::Rule:
                    out += L"<hr>\n";
                    break;
                case BlockKind::Table: {
                    out += L"<table>\n";
                    for (std::size_t r = 0; r < block.rows.size(); ++r) {
                        out += L"<tr>";
                        for (std::size_t c = 0; c < block.rows[r].size(); ++c) {
                            const Align align = c < block.aligns.size() ? block.aligns[c] : Align::Left;
                            const std::wstring tag = r == 0 ? L"th" : L"td";
                            const std::wstring style = align == Align::Center ? L" style=\"text-align:center\""
                                                       : align == Align::Right ? L" style=\"text-align:right\""
                                                                               : L"";
                            out += L"<" + tag + style + L">" + HtmlSpans(block.rows[r][c], picture) + L"</" +
                                   tag + L">";
                        }
                        out += L"</tr>\n";
                    }
                    out += L"</table>\n";
                    break;
                }
            }
        }
        closeLists(0);
    }
    return out;
}

constexpr const wchar_t* kHtmlStyle =
    L"body{font-family:'Segoe UI',Arial,sans-serif;font-size:10.5pt;line-height:1.4;max-width:60em;"
    L"margin:2em auto;padding:0 1em;color:#202020}"
    L"h1,h2,h3,h4{color:#00468c;margin:1.2em 0 .4em}"
    L"code,kbd,pre{font-family:Consolas,monospace;font-size:9.5pt}"
    L"code{background:#f0f0f0;padding:0 .2em}"
    L"kbd{background:#e1e1e1;border:1px solid #b4b4b4;border-radius:3px;padding:0 .3em}"
    L"pre{background:#f0f0f0;padding:.5em .8em;overflow:auto}"
    L"table{border-collapse:collapse;margin:.4em 0 1em}"
    L"th,td{border:1px solid #b4b4b4;padding:.2em .5em;vertical-align:top}"
    L"th{background:#e2eaf4;text-align:left}"
    L".note,.tip,.caution,.quote{margin:.6em 0;padding:.4em .8em;border-left:4px solid #005aaa;"
    L"background:#f3f7fb}"
    L".tip{border-color:#00823c;background:#f2f9f4}.caution{border-color:#be5000;background:#fdf5ee}"
    L".quote{border-color:#909090;background:#f6f6f6;font-style:italic}"
    L"img{vertical-align:middle}";

// --- Inline-Parser --------------------------------------------------------

class InlineParser {
public:
    explicit InlineParser(const std::wstring& text) : text_(text) {}

    Spans Run() {
        std::size_t i = 0;
        while (i < text_.size()) {
            const wchar_t c = text_[i];
            if (c == L'\\' && i + 1 < text_.size() && std::wcschr(L"\\`*_{}[]()#+-.!|<>~", text_[i + 1])) {
                current_ += text_[i + 1];
                i += 2;
                continue;
            }
            if (c == L'`') {
                std::size_t ticks = 0;
                while (i + ticks < text_.size() && text_[i + ticks] == L'`') {
                    ++ticks;
                }
                const std::wstring fence(ticks, L'`');
                const std::size_t close = text_.find(fence, i + ticks);
                if (close != std::wstring::npos) {
                    std::wstring code = text_.substr(i + ticks, close - i - ticks);
                    if (ticks > 1 && code.size() >= 2 && code.front() == L' ' && code.back() == L' ') {
                        code = code.substr(1, code.size() - 2);
                    }
                    Flush();
                    Push(code, style_ | kCode);
                    i = close + ticks;
                    continue;
                }
            }
            if (c == L'<' && text_.compare(i, 5, L"<kbd>") == 0) {
                const std::size_t close = text_.find(L"</kbd>", i + 5);
                if (close != std::wstring::npos) {
                    Flush();
                    Push(text_.substr(i + 5, close - i - 5), style_ | kKbd);
                    i = close + 6;
                    continue;
                }
            }
            if (c == L'!' && i + 1 < text_.size() && text_[i + 1] == L'[') {
                std::wstring label;
                std::wstring target;
                std::size_t next = 0;
                if (ParseLink(i + 1, label, target, next)) {
                    Flush();
                    Span span;
                    span.text = label;
                    span.style = style_;
                    if (StartsWith(target, L"avtail:")) {
                        span.image = target.substr(7);
                    } else {
                        span.text = L"[" + label + L"]";
                    }
                    spans_.push_back(std::move(span));
                    i = next;
                    continue;
                }
            }
            if (c == L'[') {
                std::wstring label;
                std::wstring target;
                std::size_t next = 0;
                if (ParseLink(i, label, target, next)) {
                    Flush();
                    // Der Linktext selbst kann formatiert sein.
                    Spans inner = InlineParser(label).Run();
                    for (Span& span : inner) {
                        span.style |= style_;
                        span.link = target;
                        spans_.push_back(std::move(span));
                    }
                    i = next;
                    continue;
                }
            }
            if (c == L'~' && i + 1 < text_.size() && text_[i + 1] == L'~') {
                if (Toggle(i, 2, kStrike)) {
                    i += 2;
                    continue;
                }
            }
            if (c == L'*') {
                const std::size_t run = (i + 1 < text_.size() && text_[i + 1] == L'*') ? 2 : 1;
                if (Toggle(i, run, run == 2 ? kBold : kItalic)) {
                    i += run;
                    continue;
                }
            }
            current_ += c;
            ++i;
        }
        Flush();
        return std::move(spans_);
    }

private:
    // "[label](target)" ab `open` ('['); `next` hinter ')'.
    bool ParseLink(std::size_t open, std::wstring& label, std::wstring& target, std::size_t& next) const {
        int depth = 0;
        std::size_t close = std::wstring::npos;
        for (std::size_t j = open; j < text_.size(); ++j) {
            if (text_[j] == L'\\') {
                ++j;
                continue;
            }
            if (text_[j] == L'[') {
                ++depth;
            } else if (text_[j] == L']') {
                if (--depth == 0) {
                    close = j;
                    break;
                }
            }
        }
        if (close == std::wstring::npos || close + 1 >= text_.size() || text_[close + 1] != L'(') {
            return false;
        }
        const std::size_t end = text_.find(L')', close + 2);
        if (end == std::wstring::npos) {
            return false;
        }
        label = text_.substr(open + 1, close - open - 1);
        target = Trim(text_.substr(close + 2, end - close - 2));
        next = end + 1;
        return !target.empty();
    }

    // Oeffnet bzw. schliesst eine Hervorhebung, wenn die Begrenzer passen
    // (oeffnend: danach kein Leerzeichen und ein schliessender Begrenzer
    // folgt; schliessend: davor kein Leerzeichen).
    bool Toggle(std::size_t pos, std::size_t run, std::uint8_t flag) {
        const bool open = (style_ & flag) != 0;
        if (open) {
            if (pos == 0 || text_[pos - 1] == L' ') {
                return false;
            }
            Flush();
            style_ = static_cast<std::uint8_t>(style_ & ~flag);
            return true;
        }
        if (pos + run >= text_.size() || text_[pos + run] == L' ') {
            return false;
        }
        const std::wstring delimiter = text_.substr(pos, run);
        std::size_t search = pos + run;
        while (true) {
            const std::size_t close = text_.find(delimiter, search);
            if (close == std::wstring::npos) {
                return false;
            }
            // Ein einzelner '*' ist nicht Teil von "**".
            const bool partOfDouble = run == 1 && ((close + 1 < text_.size() && text_[close + 1] == L'*') ||
                                                   (close > 0 && text_[close - 1] == L'*'));
            if (!partOfDouble && text_[close - 1] != L' ') {
                break;
            }
            search = close + (partOfDouble ? 2 : 1);
        }
        Flush();
        style_ = static_cast<std::uint8_t>(style_ | flag);
        return true;
    }

    void Push(const std::wstring& text, std::uint8_t style) {
        Span span;
        span.text = text;
        span.style = style;
        spans_.push_back(std::move(span));
    }

    void Flush() {
        if (!current_.empty()) {
            Push(current_, style_);
            current_.clear();
        }
    }

    const std::wstring& text_;
    Spans spans_;
    std::wstring current_;
    std::uint8_t style_ = 0;
};

// Absatztext mit harten Umbruechen (zwei Leerzeichen oder '\' am Ende).
Spans ParseParagraph(const std::vector<std::wstring>& lines) {
    Spans out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::wstring line = lines[i];
        bool hardBreak = false;
        if (line.size() >= 2 && line.compare(line.size() - 2, 2, L"  ") == 0) {
            hardBreak = true;
        } else if (!line.empty() && line.back() == L'\\') {
            hardBreak = true;
            line.pop_back();
        }
        line = Trim(line);
        Spans spans = ParseInline(line);
        if (!out.empty() && !out.back().lineBreak && !spans.empty()) {
            Span space;
            space.text = L" ";
            out.push_back(space);
        }
        out.insert(out.end(), spans.begin(), spans.end());
        if (hardBreak && i + 1 < lines.size()) {
            Span br;
            br.lineBreak = true;
            out.push_back(br);
        }
    }
    return out;
}

std::wstring PlainOfBlock(const Block& block) {
    switch (block.kind) {
        case BlockKind::Code: {
            std::wstring out;
            for (const std::wstring& line : block.code) {
                out += line;
                out += L'\n';
            }
            return out;
        }
        case BlockKind::Table: {
            std::wstring out;
            for (const auto& row : block.rows) {
                for (std::size_t c = 0; c < row.size(); ++c) {
                    if (c > 0) {
                        out += L'\t';
                    }
                    out += PlainOf(row[c]);
                }
                out += L'\n';
            }
            return out;
        }
        case BlockKind::Rule:
            return L"\n";
        default:
            return PlainOf(block.spans) + L"\n";
    }
}

}  // namespace

// --- Oeffentliche Funktionen ----------------------------------------------

Spans ParseInline(const std::wstring& text) {
    return InlineParser(text).Run();
}

std::wstring PlainOf(const Spans& spans) {
    std::wstring out;
    for (const Span& span : spans) {
        if (span.lineBreak) {
            out += L'\n';
        } else if (!span.image.empty()) {
            out += L"[" + span.text + L"]";
        } else {
            out += span.text;
        }
    }
    return out;
}

int Document::Find(const std::wstring& id) const {
    for (std::size_t i = 0; i < topics.size(); ++i) {
        if (topics[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::wstring Document::PathOf(int topic) const {
    std::wstring path;
    for (int t = topic; t >= 0; t = topics[static_cast<std::size_t>(t)].parent) {
        path = topics[static_cast<std::size_t>(t)].title + (path.empty() ? L"" : L" \u203A " + path);
    }
    return path;
}

std::vector<int> Document::Subtree(int topic) const {
    std::vector<int> out;
    if (topic < 0 || topic >= static_cast<int>(topics.size())) {
        return out;
    }
    out.push_back(topic);
    for (int child : topics[static_cast<std::size_t>(topic)].children) {
        const std::vector<int> sub = Subtree(child);
        out.insert(out.end(), sub.begin(), sub.end());
    }
    return out;
}

std::vector<int> Document::CheatSheets() const {
    std::vector<int> out;
    for (std::size_t i = 0; i < topics.size(); ++i) {
        const Topic& t = topics[i];
        if (t.cheatSheet && (t.parent < 0 || !topics[static_cast<std::size_t>(t.parent)].cheatSheet)) {
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

std::wstring JoinSources(const std::vector<SourceFile>& files) {
    std::wstring out;
    for (const SourceFile& file : files) {
        out += L"<!-- @file " + file.path + L" -->\n";
        out += file.text;
        if (!file.text.empty() && file.text.back() != L'\n') {
            out += L'\n';
        }
    }
    return out;
}

std::wstring ExpandGenerated(const std::wstring& text, const GeneratedProvider& provider) {
    std::wstring out;
    out.reserve(text.size());
    for (const std::wstring& line : SplitLines(text)) {
        const std::wstring t = Trim(line);
        if (StartsWith(t, L"{{generated:") && t.size() > 14 && t.compare(t.size() - 2, 2, L"}}") == 0 && provider) {
            const std::wstring name = t.substr(12, t.size() - 14);
            const std::wstring replacement = provider(name);
            if (!replacement.empty()) {
                out += replacement;
                if (replacement.back() != L'\n') {
                    out += L'\n';
                }
                continue;
            }
        }
        out += line;
        out += L'\n';
    }
    return out;
}

Document Parse(const std::wstring& text) {
    Document doc;
    const std::vector<std::wstring> lines = SplitLines(text);
    std::wstring file;
    int current = -1;          // aktuelles Thema
    std::vector<int> stack;    // offene Themen (Vorfahren)
    std::size_t topicStart = 0;

    auto finishSource = [&](std::size_t end) {
        if (current >= 0) {
            Topic& t = doc.topics[static_cast<std::size_t>(current)];
            std::size_t last = end;
            while (last > topicStart && Trim(lines[last - 1]).empty()) {
                --last;
            }
            t.source = Join(lines, topicStart, last);
        }
    };
    auto addBlock = [&](Block block, std::size_t from, std::size_t to) {
        if (current < 0) {
            if (block.kind != BlockKind::Rule) {
                doc.problems.push_back(L"text before the first topic in " + file + L": " +
                                       Trim(lines[from]).substr(0, 60));
            }
            return;
        }
        block.source = Join(lines, from, to);
        doc.topics[static_cast<std::size_t>(current)].blocks.push_back(std::move(block));
    };

    std::size_t i = 0;
    while (i < lines.size()) {
        const std::wstring& line = lines[i];
        std::wstring path;
        if (IsFileLine(line, path)) {
            finishSource(i);
            current = -1;
            // Der Themenstapel bleibt: Cheat-Sheets (Ebene 2) haengen unter
            // dem Kapitel "Cheat sheets" (Ebene 1) der Datei davor.
            file = path;
            ++i;
            continue;
        }
        if (Trim(line).empty()) {
            ++i;
            continue;
        }
        // Kommentar <!-- ... --> (auch mehrzeilig) - ueberspringen.
        if (StartsWith(Trim(line), L"<!--")) {
            std::size_t j = i;
            while (j < lines.size() && lines[j].find(L"-->") == std::wstring::npos) {
                ++j;
            }
            i = std::min(j + 1, lines.size());
            continue;
        }
        int level = 0;
        std::wstring title;
        std::wstring id;
        if (ParseHeading(line, level, title, id)) {
            Block block;
            block.kind = BlockKind::Heading;
            block.level = level;
            block.spans = ParseInline(title);
            if (!id.empty()) {
                finishSource(i);
                Topic topic;
                topic.id = id;
                topic.title = PlainOf(block.spans);
                topic.level = level;
                topic.file = file;
                topic.cheatSheet = StartsWith(file, L"cheatsheets/");
                while (!stack.empty() && doc.topics[static_cast<std::size_t>(stack.back())].level >= level) {
                    stack.pop_back();
                }
                topic.parent = stack.empty() ? -1 : stack.back();
                doc.topics.push_back(std::move(topic));
                current = static_cast<int>(doc.topics.size()) - 1;
                if (doc.topics[static_cast<std::size_t>(current)].parent >= 0) {
                    doc.topics[static_cast<std::size_t>(doc.topics[static_cast<std::size_t>(current)].parent)]
                        .children.push_back(current);
                }
                stack.push_back(current);
                topicStart = i;
            }
            addBlock(std::move(block), i, i + 1);
            ++i;
            continue;
        }
        // Codeblock.
        if (StartsWith(Trim(line), L"```")) {
            Block block;
            block.kind = BlockKind::Code;
            block.codeLanguage = Trim(Trim(line).substr(3));
            const int indent = IndentOf(line);
            std::size_t j = i + 1;
            while (j < lines.size() && !StartsWith(Trim(lines[j]), L"```")) {
                std::wstring codeLine = lines[j];
                // Einrueckung des Zauns entfernen (Codeblock in einer Liste).
                int remove = 0;
                while (remove < indent && remove < static_cast<int>(codeLine.size()) && codeLine[remove] == L' ') {
                    ++remove;
                }
                block.code.push_back(codeLine.substr(static_cast<std::size_t>(remove)));
                ++j;
            }
            addBlock(std::move(block), i, std::min(j + 1, lines.size()));
            i = std::min(j + 1, lines.size());
            continue;
        }
        if (IsRule(line)) {
            Block block;
            block.kind = BlockKind::Rule;
            addBlock(std::move(block), i, i + 1);
            ++i;
            continue;
        }
        // Tabelle: Kopfzeile + Trennzeile.
        std::vector<Align> aligns;
        if (Trim(line).front() == L'|' && i + 1 < lines.size() && IsSeparatorRow(lines[i + 1], aligns)) {
            Block block;
            block.kind = BlockKind::Table;
            block.aligns = aligns;
            std::vector<Spans> head;
            for (const std::wstring& cell : SplitRow(line)) {
                head.push_back(ParseInline(cell));
            }
            block.rows.push_back(std::move(head));
            std::size_t j = i + 2;
            while (j < lines.size() && !Trim(lines[j]).empty() && Trim(lines[j]).front() == L'|') {
                std::vector<Spans> row;
                for (const std::wstring& cell : SplitRow(lines[j])) {
                    row.push_back(ParseInline(cell));
                }
                block.rows.push_back(std::move(row));
                ++j;
            }
            addBlock(std::move(block), i, j);
            i = j;
            continue;
        }
        // Hinweis/Zitat.
        if (Trim(line).front() == L'>') {
            std::vector<std::wstring> body;
            std::size_t j = i;
            while (j < lines.size() && !Trim(lines[j]).empty() && Trim(lines[j]).front() == L'>') {
                std::wstring content = Trim(lines[j]).substr(1);
                if (!content.empty() && content.front() == L' ') {
                    content.erase(0, 1);
                }
                body.push_back(content);
                ++j;
            }
            Block block;
            block.kind = BlockKind::Note;
            block.note = NoteKind::Quote;
            if (!body.empty()) {
                static const struct {
                    const wchar_t* label;
                    NoteKind kind;
                } kLabels[] = {{L"**Note:**", NoteKind::Note}, {L"**Tip:**", NoteKind::Tip},
                               {L"**Caution:**", NoteKind::Caution}};
                for (const auto& label : kLabels) {
                    if (StartsWith(body.front(), label.label)) {
                        block.note = label.kind;
                        body.front() = Trim(body.front().substr(std::wcslen(label.label)));
                        break;
                    }
                }
            }
            // Leere ">"-Zeilen trennen Absaetze -> harter Umbruch.
            std::vector<std::wstring> paragraph;
            for (std::size_t k = 0; k < body.size(); ++k) {
                if (body[k].empty()) {
                    Spans spans = ParseParagraph(paragraph);
                    block.spans.insert(block.spans.end(), spans.begin(), spans.end());
                    Span br;
                    br.lineBreak = true;
                    block.spans.push_back(br);
                    paragraph.clear();
                } else {
                    paragraph.push_back(body[k]);
                }
            }
            Spans spans = ParseParagraph(paragraph);
            block.spans.insert(block.spans.end(), spans.begin(), spans.end());
            addBlock(std::move(block), i, j);
            i = j;
            continue;
        }
        // Liste: aufeinanderfolgende Eintraege (Leerzeilen dazwischen erlaubt),
        // Fortsetzungszeilen eingerueckt.
        int indent = 0;
        bool ordered = false;
        int number = 0;
        std::wstring itemText;
        if (ParseListItem(line, indent, ordered, number, itemText)) {
            std::vector<int> indents;  // Einrueckung je Tiefe
            std::size_t j = i;
            while (j < lines.size()) {
                if (Trim(lines[j]).empty()) {
                    // Leerzeile: Liste geht weiter, wenn ein Eintrag oder eine
                    // eingerueckte Fortsetzung folgt.
                    std::size_t k = j + 1;
                    while (k < lines.size() && Trim(lines[k]).empty()) {
                        ++k;
                    }
                    int nextIndent = 0;
                    bool nextOrdered = false;
                    int nextNumber = 0;
                    std::wstring nextText;
                    if (k < lines.size() && ParseListItem(lines[k], nextIndent, nextOrdered, nextNumber, nextText)) {
                        j = k;
                        continue;
                    }
                    break;
                }
                if (!ParseListItem(lines[j], indent, ordered, number, itemText)) {
                    break;
                }
                while (!indents.empty() && indents.back() > indent) {
                    indents.pop_back();
                }
                if (indents.empty() || indents.back() < indent) {
                    indents.push_back(indent);
                }
                const int depth = static_cast<int>(indents.size()) - 1;
                std::vector<std::wstring> textLines{itemText};
                const std::size_t from = j;
                std::size_t k = j + 1;
                while (k < lines.size() && !Trim(lines[k]).empty()) {
                    int ci = 0;
                    bool co = false;
                    int cn = 0;
                    std::wstring ct;
                    if (ParseListItem(lines[k], ci, co, cn, ct) || IndentOf(lines[k]) <= indent ||
                        StartsWith(Trim(lines[k]), L"```") || Trim(lines[k]).front() == L'|' ||
                        Trim(lines[k]).front() == L'>') {
                        break;
                    }
                    textLines.push_back(lines[k]);
                    ++k;
                }
                Block block;
                block.kind = BlockKind::ListItem;
                block.level = depth;
                block.ordered = ordered;
                block.number = number;
                block.spans = ParseParagraph(textLines);
                addBlock(std::move(block), from, k);
                j = k;
                // Eingerueckter Codeblock bzw. Tabelle in der Liste: als
                // eigener Block (die Schleife oben bricht dort ab).
                if (j < lines.size() && IndentOf(lines[j]) > 0 &&
                    (StartsWith(Trim(lines[j]), L"```") || Trim(lines[j]).front() == L'|' ||
                     Trim(lines[j]).front() == L'>')) {
                    break;
                }
            }
            i = j;
            continue;
        }
        // Absatz.
        std::vector<std::wstring> paragraph;
        std::size_t j = i;
        while (j < lines.size()) {
            const std::wstring t = Trim(lines[j]);
            int l2 = 0;
            std::wstring t2;
            std::wstring id2;
            int ii = 0;
            bool oo = false;
            int nn = 0;
            std::wstring tt;
            // Auch die Dateizeile der naechsten Datei bzw. ein Kommentar
            // beendet den Absatz (eine Datei kann ohne Leerzeile enden).
            if (t.empty() || (j > i && (ParseHeading(lines[j], l2, t2, id2) || StartsWith(t, L"```") ||
                                        StartsWith(t, L"<!--") ||
                                        t.front() == L'>' || t.front() == L'|' || IsRule(lines[j]) ||
                                        ParseListItem(lines[j], ii, oo, nn, tt)))) {
                break;
            }
            paragraph.push_back(lines[j]);
            ++j;
        }
        Block block;
        block.kind = BlockKind::Paragraph;
        block.spans = ParseParagraph(paragraph);
        addBlock(std::move(block), i, j);
        i = j;
    }
    finishSource(lines.size());

    for (Topic& topic : doc.topics) {
        std::wstring plain;
        for (const Block& block : topic.blocks) {
            plain += PlainOfBlock(block);
        }
        topic.plainText = std::move(plain);
    }
    return doc;
}

RtfResult RenderRtf(const Document& doc, const std::vector<int>& topics, const RtfOptions& options) {
    return RtfWriter(doc, options).Render(topics);
}

std::wstring RenderHtmlFragment(const Document& doc, const std::vector<int>& topics, const HtmlPicture& picture) {
    return HtmlBody(doc, topics, picture);
}

std::wstring RenderHtml(const Document& doc, const std::vector<int>& topics, const std::wstring& title,
                        const HtmlPicture& picture) {
    return L"<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n<title>" + HtmlEscape(title) +
           L"</title>\n<style>" + kHtmlStyle + L"</style>\n</head>\n<body>\n" + HtmlBody(doc, topics, picture) +
           L"</body>\n</html>\n";
}

std::wstring RenderPlain(const Document& doc, const std::vector<int>& topics) {
    std::wstring out;
    for (int topic : topics) {
        if (topic < 0 || topic >= static_cast<int>(doc.topics.size())) {
            continue;
        }
        const Topic& t = doc.topics[static_cast<std::size_t>(topic)];
        for (const Block& block : t.blocks) {
            switch (block.kind) {
                case BlockKind::Heading: {
                    const std::wstring text = PlainOf(block.spans);
                    if (!out.empty()) {
                        out += L"\r\n";
                    }
                    out += text + L"\r\n";
                    if (block.level <= 2) {
                        out += std::wstring(text.size(), block.level == 1 ? L'=' : L'-') + L"\r\n";
                    }
                    out += L"\r\n";
                    break;
                }
                case BlockKind::Paragraph:
                    out += PlainOf(block.spans) + L"\r\n\r\n";
                    break;
                case BlockKind::ListItem:
                    out += std::wstring(static_cast<std::size_t>(2 + block.level * 4), L' ') +
                           (block.ordered ? std::to_wstring(block.number) + L". " : std::wstring(L"\u2022 ")) +
                           PlainOf(block.spans) + L"\r\n";
                    break;
                case BlockKind::Code:
                    for (const std::wstring& line : block.code) {
                        out += L"    " + line + L"\r\n";
                    }
                    out += L"\r\n";
                    break;
                case BlockKind::Note: {
                    const wchar_t* label = block.note == NoteKind::Tip       ? L"Tip: "
                                           : block.note == NoteKind::Caution ? L"Caution: "
                                           : block.note == NoteKind::Note    ? L"Note: "
                                                                             : L"";
                    out += L"  " + std::wstring(label) + PlainOf(block.spans) + L"\r\n\r\n";
                    break;
                }
                case BlockKind::Rule:
                    out += L"----------\r\n\r\n";
                    break;
                case BlockKind::Table:
                    for (const auto& row : block.rows) {
                        std::wstring line;
                        for (std::size_t c = 0; c < row.size(); ++c) {
                            line += (c > 0 ? L"  |  " : L"  ") + PlainOf(row[c]);
                        }
                        out += line + L"\r\n";
                    }
                    out += L"\r\n";
                    break;
            }
        }
    }
    // Einfache Zeilenenden des Inhalts (harte Umbrueche) angleichen.
    std::wstring normalized;
    normalized.reserve(out.size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i] == L'\n' && (i == 0 || out[i - 1] != L'\r')) {
            normalized += L"\r\n";
        } else {
            normalized += out[i];
        }
    }
    return normalized;
}

namespace {

// "![Alt](avtail:x)" -> "*[Symbol: Alt]*".
std::wstring ReplacePictures(const std::wstring& text) {
    std::wstring out;
    std::size_t pos = 0;
    while (true) {
        const std::size_t open = text.find(L"![", pos);
        if (open == std::wstring::npos) {
            break;
        }
        const std::size_t close = text.find(L"](avtail:", open);
        const std::size_t end = close == std::wstring::npos ? std::wstring::npos : text.find(L')', close);
        if (close == std::wstring::npos || end == std::wstring::npos ||
            text.find(L'\n', open) < close) {
            out += text.substr(pos, open + 2 - pos);
            pos = open + 2;
            continue;
        }
        out += text.substr(pos, open - pos);
        out += L"*[Symbol: " + text.substr(open + 2, close - open - 2) + L"]*";
        pos = end + 1;
    }
    out += text.substr(pos);
    return out;
}

}  // namespace

std::wstring RenderMarkdown(const Document& doc, const std::vector<int>& topics) {
    std::wstring out;
    for (int topic : topics) {
        if (topic < 0 || topic >= static_cast<int>(doc.topics.size())) {
            continue;
        }
        if (!out.empty()) {
            out += L"\n";
        }
        out += ReplacePictures(doc.topics[static_cast<std::size_t>(topic)].source);
    }
    return out;
}

std::wstring MarkdownOfBlocks(const Document& doc, const std::vector<BlockRef>& blocks) {
    std::wstring out;
    for (const BlockRef& ref : blocks) {
        if (ref.topic < 0 || ref.topic >= static_cast<int>(doc.topics.size())) {
            continue;
        }
        const Topic& t = doc.topics[static_cast<std::size_t>(ref.topic)];
        if (ref.block < 0) {
            for (int child : t.children) {
                const Topic& c = doc.topics[static_cast<std::size_t>(child)];
                out += L"* [" + c.title + L"](#" + c.id + L")\n";
            }
            continue;
        }
        if (ref.block >= static_cast<int>(t.blocks.size())) {
            continue;
        }
        const Block& block = t.blocks[static_cast<std::size_t>(ref.block)];
        // Bloecke durch Leerzeilen trennen - ausser zwischen Listeneintraegen.
        if (!out.empty() && block.kind != BlockKind::ListItem) {
            out += L"\n";
        }
        out += ReplacePictures(block.source);
    }
    return out;
}

// --- Suche ----------------------------------------------------------------

std::vector<TextRange> FindAll(const std::wstring& text, const FilterEntry& query,
                               const WordBoundaryConfig& boundaries) {
    std::vector<TextRange> out;
    if (query.text.empty()) {
        return out;
    }
    FilterEntry entry = query;
    entry.invert = false;
    FindMatcher matcher(entry, boundaries);
    if (!matcher.IsValid()) {
        return out;
    }
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = start;
        while (end < text.size() && text[end] != L'\r' && text[end] != L'\n') {
            ++end;
        }
        if (end > start) {
            const std::wstring line = text.substr(start, end - start);
            for (const MatchSpan& span : matcher.Spans(line)) {
                if (span.length > 0) {
                    out.push_back(TextRange{static_cast<long>(start + span.start), static_cast<long>(span.length)});
                }
            }
        }
        if (end >= text.size()) {
            break;
        }
        start = end + 1;
    }
    return out;
}

std::vector<SearchHit> Search(const Document& doc, const FilterEntry& query, const WordBoundaryConfig& boundaries,
                              bool* valid) {
    std::vector<SearchHit> hits;
    if (valid) {
        *valid = true;
    }
    if (query.text.empty()) {
        return hits;
    }
    {
        FilterEntry entry = query;
        entry.invert = false;
        FindMatcher check(entry, boundaries);
        if (!check.IsValid()) {
            if (valid) {
                *valid = false;
            }
            return hits;
        }
    }
    for (std::size_t i = 0; i < doc.topics.size(); ++i) {
        const Topic& t = doc.topics[i];
        const std::vector<TextRange> inTitle = FindAll(t.title, query, boundaries);
        const std::vector<TextRange> inText = FindAll(t.plainText, query, boundaries);
        if (inTitle.empty() && inText.empty()) {
            continue;
        }
        SearchHit hit;
        hit.topic = static_cast<int>(i);
        hit.inTitle = !inTitle.empty();
        hit.count = static_cast<int>(inTitle.size() + inText.size());
        // Ausschnitt: die Zeile der ersten Fundstelle im Text (gekuerzt).
        const TextRange& first = !inText.empty() ? inText.front() : inTitle.front();
        const std::wstring& source = !inText.empty() ? t.plainText : t.title;
        std::size_t lineStart = static_cast<std::size_t>(first.start);
        while (lineStart > 0 && source[lineStart - 1] != L'\n') {
            --lineStart;
        }
        std::size_t lineEnd = static_cast<std::size_t>(first.start);
        while (lineEnd < source.size() && source[lineEnd] != L'\n') {
            ++lineEnd;
        }
        std::size_t from = lineStart;
        std::size_t to = lineEnd;
        if (static_cast<std::size_t>(first.start) > lineStart + 40) {
            from = static_cast<std::size_t>(first.start) - 40;
        }
        if (to > from + 120) {
            to = from + 120;
        }
        std::wstring snippet = source.substr(from, to - from);
        std::replace(snippet.begin(), snippet.end(), L'\t', L' ');
        hit.snippet = (from > lineStart ? L"\u2026" : L"") + snippet + (to < lineEnd ? L"\u2026" : L"");
        hits.push_back(std::move(hit));
    }
    std::stable_sort(hits.begin(), hits.end(), [](const SearchHit& a, const SearchHit& b) {
        if (a.inTitle != b.inTitle) {
            return a.inTitle;
        }
        return a.count > b.count;
    });
    return hits;
}

// --- Pruefung -------------------------------------------------------------

namespace {

void CheckSpans(const Document& doc, const Topic& topic, const Spans& spans,
                const std::function<bool(const std::wstring&)>& knownPicture, std::vector<std::wstring>& problems) {
    for (const Span& span : spans) {
        if (!span.image.empty() && (!knownPicture || !knownPicture(span.image))) {
            problems.push_back(topic.id + L": unknown picture avtail:" + span.image);
        }
        if (!span.link.empty() && span.link.front() == L'#' && doc.Find(span.link.substr(1)) < 0) {
            problems.push_back(topic.id + L": unresolved link " + span.link);
        }
        if (!span.link.empty() && span.link.front() != L'#' && !StartsWith(span.link, L"https://") &&
            !StartsWith(span.link, L"http://")) {
            problems.push_back(topic.id + L": unsupported link target " + span.link);
        }
        if (span.image.empty() && !(span.style & kCode)) {
            const std::wstring& text = span.text;
            for (std::size_t i = 0; i + 1 < text.size(); ++i) {
                if (text[i] == L'<' && (iswalpha(text[i + 1]) || text[i + 1] == L'/')) {
                    problems.push_back(topic.id + L": HTML is not supported: " + text.substr(i, 20));
                    break;
                }
            }
        }
    }
}

}  // namespace

std::vector<std::wstring> Validate(const Document& doc, const std::function<bool(const std::wstring&)>& knownPicture) {
    std::vector<std::wstring> problems = doc.problems;
    std::set<std::wstring> ids;
    for (const Topic& topic : doc.topics) {
        if (!ids.insert(topic.id).second) {
            problems.push_back(L"duplicate topic id " + topic.id);
        }
        if (topic.title.empty()) {
            problems.push_back(topic.id + L": empty title");
        }
        if (topic.source.find(L"{{generated:") != std::wstring::npos) {
            problems.push_back(topic.id + L": generated content not expanded");
        }
        for (const Block& block : topic.blocks) {
            CheckSpans(doc, topic, block.spans, knownPicture, problems);
            for (const auto& row : block.rows) {
                for (const Spans& cell : row) {
                    CheckSpans(doc, topic, cell, knownPicture, problems);
                }
            }
        }
    }
    return problems;
}

const std::vector<std::wstring>& PictureNames() {
    static const std::vector<std::wstring> kNames = {
        // Statussymbol und Aktivitaetsanzeige (Reiter, Filterkopf).
        L"indicator/tail", L"indicator/cf-tail", L"indicator/cf", L"indicator/paused", L"indicator/none",
        L"indicator/spool", L"meter/idle", L"meter/low", L"meter/full",
        // Knoepfe im Filterkopf.
        L"button/start", L"button/pause", L"button/stop", L"button/restart", L"button/clear", L"button/favorites",
        L"button/add", L"button/collapse", L"button/expand", L"button/follow-auto", L"button/follow-always",
        L"button/follow-never", L"button/word-wrap",
        // Eingabezeile.
        L"input/regex", L"input/text", L"input/ignore-case", L"input/whole-word", L"input/invert", L"input/list",
        L"input/group-list", L"input/group-scoped", L"input/edit-group", L"input/favorite",
        // Gutter.
        L"gutter/hit", L"gutter/number", L"gutter/trigger", L"gutter/terminator", L"gutter/line-start",
    };
    return kNames;
}

bool IsKnownPicture(const std::wstring& name) {
    const auto& names = PictureNames();
    return std::find(names.begin(), names.end(), name) != names.end();
}

std::wstring Base64(const std::string& bytes) {
    static const wchar_t kAlphabet[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::wstring out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    std::size_t i = 0;
    while (i + 2 < bytes.size()) {
        const unsigned v = (static_cast<unsigned char>(bytes[i]) << 16) |
                           (static_cast<unsigned char>(bytes[i + 1]) << 8) | static_cast<unsigned char>(bytes[i + 2]);
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += kAlphabet[v & 63];
        i += 3;
    }
    if (i < bytes.size()) {
        unsigned v = static_cast<unsigned char>(bytes[i]) << 16;
        if (i + 1 < bytes.size()) {
            v |= static_cast<unsigned char>(bytes[i + 1]) << 8;
        }
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += i + 1 < bytes.size() ? kAlphabet[(v >> 6) & 63] : L'=';
        out += L'=';
    }
    return out;
}

}  // namespace avtail::help
