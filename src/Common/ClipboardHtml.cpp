#include "ClipboardHtml.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <optional>

namespace avtail {

namespace {

std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr,
                        nullptr);
    return result;
}

std::wstring Color(COLORREF color) {
    wchar_t buffer[8];
    swprintf_s(buffer, L"#%02x%02x%02x", GetRValue(color), GetGValue(color), GetBValue(color));
    return buffer;
}

std::wstring Points(float points) {
    wchar_t buffer[32];
    swprintf_s(buffer, L"%.1fpt", points);
    return buffer;
}

// Text fuer HTML: Sonderzeichen maskiert; Leerzeichenfolgen bleiben
// erhalten, indem jedes Leerzeichen nach einem Leerzeichen (und am
// Zeilenanfang) ein &nbsp; wird - die uebrigen bleiben normale Leerzeichen
// (white-space:pre beachten nicht alle Zielprogramme, z.B. Word).
std::wstring EscapeText(const std::wstring& text, std::size_t start, std::size_t end, bool& previousWasSpace) {
    std::wstring out;
    out.reserve((end - start) + 16);
    for (std::size_t i = start; i < end; ++i) {
        const wchar_t c = text[i];
        if (c == L' ') {
            out += previousWasSpace ? L"&nbsp;" : L" ";
            previousWasSpace = true;
            continue;
        }
        previousWasSpace = false;
        switch (c) {
            case L'&': out += L"&amp;"; break;
            case L'<': out += L"&lt;"; break;
            case L'>': out += L"&gt;"; break;
            case L'"': out += L"&quot;"; break;
            case L'\t': out += L"&#9;"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::wstring SpanStyle(const HighlightStyle& style, int basePointSize, bool skipBackground) {
    std::wstring css;
    if (style.foreground) {
        css += L"color:" + Color(*style.foreground) + L";";
    }
    if (style.background && !skipBackground) {
        css += L"background-color:" + Color(*style.background) + L";";
    }
    if (style.fontFamily) {
        css += L"font-family:'" + *style.fontFamily + L"';";
    }
    if (style.fontSize) {
        // Wie TextViewBase::ResolveFont(): absolut oder relativ in Stufen
        // von 10 % zur Grundgroesse.
        const float points = style.fontSize->kind == FontSizeSpec::Kind::Absolute
                                 ? style.fontSize->absolutePoints
                                 : basePointSize * (1.0f + 0.10f * style.fontSize->relativeSteps);
        css += L"font-size:" + Points(points) + L";";
    }
    if (style.decoration) {
        const Decoration decoration = *style.decoration;
        if (HasDecoration(decoration, Decoration::Bold)) {
            css += L"font-weight:bold;";
        }
        if (HasDecoration(decoration, Decoration::Italic)) {
            css += L"font-style:italic;";
        }
        std::wstring lines;
        if (HasDecoration(decoration, Decoration::Underline)) {
            lines += L" underline";
        }
        const bool doubleStrike = HasDecoration(decoration, Decoration::DoubleStrikethrough);
        if (HasDecoration(decoration, Decoration::Strikethrough) || doubleStrike) {
            lines += L" line-through";
        }
        if (!lines.empty()) {
            css += L"text-decoration:" + lines.substr(1) + L";";
            if (doubleStrike) {
                css += L"text-decoration-style:double;";
            }
        }
        if (HasDecoration(decoration, Decoration::LetterSpaced)) {
            css += L"letter-spacing:0.25em;";
        }
    }
    return css;
}

// Der Hintergrund, den die Zeile durchgehend traegt - nur wenn die Segmente
// den ganzen Text lueckenlos mit demselben Hintergrund abdecken.
std::optional<COLORREF> LineBackground(const HtmlLine& line) {
    if (line.text.empty() || line.segments.empty() || !line.segments.front().style.background) {
        return std::nullopt;
    }
    const COLORREF background = *line.segments.front().style.background;
    std::size_t covered = 0;
    for (const StyledSegment& segment : line.segments) {
        if (segment.start != covered || segment.style.background != background) {
            return std::nullopt;
        }
        covered = segment.start + segment.length;
    }
    return covered >= line.text.size() ? std::optional<COLORREF>(background) : std::nullopt;
}

// Der Inhalt einer Zeile (ohne umschliessendes Element); `background`: die
// Zeile hat einen durchgehenden Hintergrund, der am Element steht.
std::wstring LineContentHtml(const HtmlLine& line, int basePointSize, bool background) {
    std::wstring html;
    bool previousWasSpace = true;  // Leerzeichen am Zeilenanfang erhalten.
    std::size_t pos = 0;
    auto plain = [&](std::size_t end) {
        if (end > pos) {
            html += EscapeText(line.text, pos, end, previousWasSpace);
        }
    };
    for (const StyledSegment& segment : line.segments) {
        plain(segment.start);
        const std::size_t end = std::min(segment.start + segment.length, line.text.size());
        const std::wstring css = SpanStyle(segment.style, basePointSize, background);
        const std::wstring text = EscapeText(line.text, segment.start, end, previousWasSpace);
        html += css.empty() ? text : L"<span style=\"" + css + L"\">" + text + L"</span>";
        pos = end;
    }
    plain(line.text.size());
    return html;
}

std::wstring LineHtml(const HtmlLine& line, int basePointSize) {
    const std::optional<COLORREF> background = LineBackground(line);
    std::wstring html = background ? L"<div style=\"background-color:" + Color(*background) + L";\">" : L"<div>";
    if (line.text.empty()) {
        return html + L"&nbsp;</div>";
    }
    return html + LineContentHtml(line, basePointSize, background.has_value()) + L"</div>";
}

// CF_HTML: Kopf mit den Byte-Offsets (UTF-8) von Dokument und Fragment.
std::string WrapCfHtml(const std::wstring& fragment) {
    const std::string prefix = "<html><body>\r\n<!--StartFragment-->";
    const std::string body = ToUtf8(fragment);
    const std::string suffix = "<!--EndFragment-->\r\n</body></html>";
    constexpr const char* kHeaderFormat =
        "Version:0.9\r\nStartHTML:%010zu\r\nEndHTML:%010zu\r\nStartFragment:%010zu\r\nEndFragment:%010zu\r\n";
    char header[160];
    const int headerLength = std::snprintf(header, sizeof(header), kHeaderFormat, std::size_t{0}, std::size_t{0},
                                           std::size_t{0}, std::size_t{0});
    const std::size_t startHtml = static_cast<std::size_t>(headerLength);
    const std::size_t startFragment = startHtml + prefix.size();
    const std::size_t endFragment = startFragment + body.size();
    const std::size_t endHtml = endFragment + suffix.size();
    std::snprintf(header, sizeof(header), kHeaderFormat, startHtml, endHtml, startFragment, endFragment);
    return std::string(header) + prefix + body + suffix;
}

}  // namespace

std::string BuildClipboardHtmlFragment(const std::wstring& fragment) {
    return WrapCfHtml(fragment);
}

std::string BuildClipboardHtml(const std::vector<HtmlLine>& lines, const std::wstring& fontFace, int fontPointSize) {
    std::wstring fragment = L"<div style=\"font-family:'" + fontFace + L"',monospace;font-size:" +
                            Points(static_cast<float>(fontPointSize)) + L";\">";
    for (const HtmlLine& line : lines) {
        fragment += LineHtml(line, fontPointSize);
        fragment += L"\r\n";
    }
    fragment += L"</div>";
    return WrapCfHtml(fragment);
}

std::string BuildClipboardHtmlTable(const std::vector<HtmlTableRow>& rows, const std::wstring& fontFace,
                                    int fontPointSize) {
    std::wstring fragment = L"<table style=\"border-collapse:collapse;font-family:'" + fontFace +
                            L"',monospace;font-size:" + Points(static_cast<float>(fontPointSize)) + L";\">";
    const std::wstring cellStyle = L"padding:0 8pt 0 0;vertical-align:top;white-space:pre;";
    for (const HtmlTableRow& row : rows) {
        fragment += L"<tr>";
        for (const std::wstring& cell : row.cells) {
            bool previousWasSpace = true;
            fragment += L"<td style=\"" + cellStyle + L"\">" + EscapeText(cell, 0, cell.size(), previousWasSpace) +
                        L"</td>";
        }
        const std::optional<COLORREF> background = LineBackground(row.line);
        fragment += L"<td style=\"vertical-align:top;white-space:pre;" +
                    (background ? L"background-color:" + Color(*background) + L";" : std::wstring()) + L"\">" +
                    LineContentHtml(row.line, fontPointSize, background.has_value()) + L"</td></tr>\r\n";
    }
    fragment += L"</table>";
    return WrapCfHtml(fragment);
}

}  // namespace avtail
