// [21] Optimierung der Filterengine - Gleichheitstests: der schnelle Weg
// (Zeilen als Ansicht, Dekodierung in einen Puffer, Suche ohne Kopie) muss
// exakt dieselben Ergebnisse liefern wie der bisherige. Referenz sind Kopien
// der bisherigen Implementierungen (Dekodierer, Zeilentrennung) bzw. die
// unveraenderten Wege (StreamingTextDecoder::Feed(), CompiledMatcher::
// FindMatches()). Deterministische Zufallsdaten (feste Seeds).
#include "SmokeTests.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "BytePrefilter.h"
#include "FileViewManager.h"
#include "LineFilterEngine.h"
#include "Matcher.h"
#include "TextDecoder.h"

// Nur fuer den JIT-Stack-Test (CheckJit): pruefen, dass das Testmuster den
// JIT-Stack wirklich reisst.
#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>

namespace avtail {

namespace {

void Report(std::vector<std::wstring>& log, bool ok, const std::wstring& what) {
    log.push_back((ok ? L"PASS - " : L"FAIL - ") + what);
}

// Nicht-ASCII-Zeichen per Code (die Quelltexte bleiben ASCII).
std::wstring Ch(std::uint32_t code) { return std::wstring(1, static_cast<wchar_t>(code)); }

// --- Referenz: die Dekodierer vor [21] (unveraendert kopiert) ---

constexpr wchar_t kRefReplacement = static_cast<wchar_t>(0xFFFD);

void RefAppendCodepoint(std::wstring& out, char32_t codepoint) {
    if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<wchar_t>(codepoint));
    } else {
        const char32_t value = codepoint - 0x10000;
        out.push_back(static_cast<wchar_t>(0xD800 + (value >> 10)));
        out.push_back(static_cast<wchar_t>(0xDC00 + (value & 0x3FF)));
    }
}

std::wstring RefDecodeUtf8(const std::byte* data, std::size_t length) {
    std::wstring result;
    std::size_t i = 0;
    while (i < length) {
        const unsigned char b = static_cast<unsigned char>(data[i]);
        if (b < 0x80) {
            result.push_back(static_cast<wchar_t>(b));
            ++i;
            continue;
        }
        std::size_t extra;
        char32_t codepoint;
        unsigned char minSecond = 0x80;
        unsigned char maxSecond = 0xBF;
        if ((b & 0xE0) == 0xC0 && b >= 0xC2) {
            extra = 1;
            codepoint = b & 0x1F;
        } else if ((b & 0xF0) == 0xE0) {
            extra = 2;
            codepoint = b & 0x0F;
            if (b == 0xE0) {
                minSecond = 0xA0;
            } else if (b == 0xED) {
                maxSecond = 0x9F;
            }
        } else if ((b & 0xF8) == 0xF0 && b <= 0xF4) {
            extra = 3;
            codepoint = b & 0x07;
            if (b == 0xF0) {
                minSecond = 0x90;
            } else if (b == 0xF4) {
                maxSecond = 0x8F;
            }
        } else {
            result.push_back(kRefReplacement);
            ++i;
            continue;
        }
        if (i + extra >= length) {
            result.push_back(kRefReplacement);
            ++i;
            continue;
        }
        bool ok = true;
        char32_t value = codepoint;
        for (std::size_t k = 1; k <= extra; ++k) {
            const unsigned char cont = static_cast<unsigned char>(data[i + k]);
            const unsigned char lo = (k == 1) ? minSecond : 0x80;
            const unsigned char hi = (k == 1) ? maxSecond : 0xBF;
            if (cont < lo || cont > hi) {
                ok = false;
                break;
            }
            value = (value << 6) | (cont & 0x3F);
        }
        if (!ok) {
            result.push_back(kRefReplacement);
            ++i;
            continue;
        }
        RefAppendCodepoint(result, value);
        i += extra + 1;
    }
    return result;
}

std::wstring RefDecodeUtf16(const std::byte* data, std::size_t length, bool bigEndian) {
    const std::size_t count = length / 2;
    std::vector<std::uint16_t> units(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto b0 = static_cast<unsigned char>(data[i * 2]);
        const auto b1 = static_cast<unsigned char>(data[i * 2 + 1]);
        units[i] = bigEndian ? static_cast<std::uint16_t>((b0 << 8) | b1) : static_cast<std::uint16_t>((b1 << 8) | b0);
    }
    std::wstring result;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint16_t unit = units[i];
        if (unit >= 0xD800 && unit <= 0xDBFF) {
            if (i + 1 < count && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF) {
                result.push_back(static_cast<wchar_t>(unit));
                result.push_back(static_cast<wchar_t>(units[i + 1]));
                ++i;
            } else {
                result.push_back(kRefReplacement);
            }
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
            result.push_back(kRefReplacement);
        } else {
            result.push_back(static_cast<wchar_t>(unit));
        }
    }
    return result;
}

std::wstring RefDecodeUtf32(const std::byte* data, std::size_t length, bool bigEndian) {
    const std::size_t count = length / 4;
    std::wstring result;
    for (std::size_t i = 0; i < count; ++i) {
        const auto b0 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4]));
        const auto b1 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4 + 1]));
        const auto b2 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4 + 2]));
        const auto b3 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4 + 3]));
        const std::uint32_t value =
            bigEndian ? (b0 << 24) | (b1 << 16) | (b2 << 8) | b3 : (b3 << 24) | (b2 << 16) | (b1 << 8) | b0;
        if (value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
            result.push_back(kRefReplacement);
        } else {
            RefAppendCodepoint(result, static_cast<char32_t>(value));
        }
    }
    return result;
}

std::wstring RefDecodeAnsi(const std::byte* data, std::size_t length, unsigned int codePage) {
    if (length == 0) {
        return {};
    }
    const UINT cp = codePage == 0 ? CP_ACP : static_cast<UINT>(codePage);
    const int needed =
        MultiByteToWideChar(cp, 0, reinterpret_cast<const char*>(data), static_cast<int>(length), nullptr, 0);
    if (needed <= 0) {
        return std::wstring(length, kRefReplacement);
    }
    std::wstring result(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(cp, 0, reinterpret_cast<const char*>(data), static_cast<int>(length), result.data(), needed);
    return result;
}

std::wstring RefDecode(const std::byte* data, std::size_t length, const DecoderConfig& config) {
    switch (config.encoding) {
        case Encoding::Utf8: return RefDecodeUtf8(data, length);
        case Encoding::Utf16LE: return RefDecodeUtf16(data, length, false);
        case Encoding::Utf16BE: return RefDecodeUtf16(data, length, true);
        case Encoding::Utf32LE: return RefDecodeUtf32(data, length, false);
        case Encoding::Utf32BE: return RefDecodeUtf32(data, length, true);
        case Encoding::Ansi: return RefDecodeAnsi(data, length, config.ansiCodePage);
    }
    return {};
}

// --- Referenz: die Zeilentrennung vor [21] (allgemeine Schleife) ---

bool RefIsUnit(const std::byte* p, Encoding encoding, unsigned char value) {
    switch (encoding) {
        case Encoding::Utf16LE: return p[0] == std::byte{value} && p[1] == std::byte{0};
        case Encoding::Utf16BE: return p[0] == std::byte{0} && p[1] == std::byte{value};
        case Encoding::Utf32LE:
            return p[0] == std::byte{value} && p[1] == std::byte{0} && p[2] == std::byte{0} && p[3] == std::byte{0};
        case Encoding::Utf32BE:
            return p[0] == std::byte{0} && p[1] == std::byte{0} && p[2] == std::byte{0} && p[3] == std::byte{value};
        default: return *p == std::byte{value};
    }
}

struct RefLine {
    std::size_t start = 0;
    std::size_t end = 0;
};

std::vector<RefLine> RefFindLines(const std::byte* data, std::size_t length, Encoding encoding, LineEndingMode mode,
                                  bool endIsLineBoundary) {
    const std::size_t unit = CodeUnitSize(encoding);
    const std::size_t scanLimit = length - (length % unit);
    const bool checkLf = mode != LineEndingMode::Cr;
    const bool checkCr = mode != LineEndingMode::Lf;
    std::vector<RefLine> lines;
    std::size_t lineStart = 0;
    std::size_t pos = 0;
    while (pos < scanLimit) {
        if (checkLf && RefIsUnit(data + pos, encoding, '\n')) {
            std::size_t contentEnd = pos;
            if (contentEnd >= lineStart + unit && RefIsUnit(data + contentEnd - unit, encoding, '\r')) {
                contentEnd -= unit;
            }
            lines.push_back({lineStart, contentEnd});
            lineStart = pos + unit;
            pos = lineStart;
            continue;
        }
        if (checkCr && RefIsUnit(data + pos, encoding, '\r')) {
            std::size_t afterTerminator = pos + unit;
            if (mode == LineEndingMode::CrAndLf && afterTerminator >= scanLimit && !endIsLineBoundary) {
                break;
            }
            if (mode == LineEndingMode::CrAndLf && afterTerminator + unit <= scanLimit &&
                RefIsUnit(data + afterTerminator, encoding, '\n')) {
                afterTerminator += unit;
            }
            lines.push_back({lineStart, pos});
            lineStart = afterTerminator;
            pos = lineStart;
            continue;
        }
        pos += unit;
    }
    return lines;
}

// --- Zufallsdaten ---

const Encoding kAllEncodings[] = {Encoding::Utf8,    Encoding::Ansi,    Encoding::Utf16LE,
                                  Encoding::Utf16BE, Encoding::Utf32LE, Encoding::Utf32BE};
const LineEndingMode kAllModes[] = {LineEndingMode::Lf, LineEndingMode::Cr, LineEndingMode::CrAndLf};

std::wstring EncodingText(Encoding encoding) { return EncodingName(encoding); }

std::wstring ModeText(LineEndingMode mode) {
    switch (mode) {
        case LineEndingMode::Lf: return L"LF";
        case LineEndingMode::Cr: return L"CR";
        case LineEndingMode::CrAndLf: return L"CR/LF";
    }
    return L"?";
}

void PutUnit(std::vector<std::byte>& out, Encoding encoding, std::uint32_t value) {
    auto b = [&](std::uint32_t v) { out.push_back(static_cast<std::byte>(v & 0xFF)); };
    switch (encoding) {
        case Encoding::Utf16LE: b(value); b(value >> 8); break;
        case Encoding::Utf16BE: b(value >> 8); b(value); break;
        case Encoding::Utf32LE: b(value); b(value >> 8); b(value >> 16); b(value >> 24); break;
        case Encoding::Utf32BE: b(value >> 24); b(value >> 16); b(value >> 8); b(value); break;
        default: b(value); break;
    }
}

// Inhalt mit vielen Zeilenenden, Mehrbyte-Folgen und Ungueltigem; bei
// Mehrbyte-Kodierungen gelegentlich ein angefangenes Code-Unit am Ende.
std::vector<std::byte> RandomContent(std::mt19937& rng, Encoding encoding, std::size_t units) {
    static const std::uint32_t kByteAlphabet[] = {'a', 'b', ' ', 'E', 'R', 'O', '\r', '\n', '\r', '\n',
                                                  0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xFF, 0x80, 0xF0, 0x9F};
    static const std::uint32_t kWideAlphabet[] = {'a', 'b',    ' ',    'E',    '\r',   '\n',      '\r', '\n',
                                                  0xE9, 0xD83D, 0xDE00, 0x0A0D, 0x0D00, 0x110000u, 0xDC00};
    std::vector<std::byte> out;
    const bool bytes = CodeUnitSize(encoding) == 1;
    for (std::size_t i = 0; i < units; ++i) {
        if (bytes) {
            PutUnit(out, encoding, kByteAlphabet[rng() % std::size(kByteAlphabet)]);
        } else {
            std::uint32_t value = kWideAlphabet[rng() % std::size(kWideAlphabet)];
            if (CodeUnitSize(encoding) == 2) {
                value &= 0xFFFF;
            }
            PutUnit(out, encoding, value);
        }
    }
    if (!bytes && rng() % 4 == 0) {
        out.push_back(std::byte{0x0A});
    }
    return out;
}

struct SeenLine {
    std::int64_t fileOffset = 0;
    std::vector<std::byte> bytes;
    bool isTruncated = false;
    bool isLeftover = false;
    bool operator==(const SeenLine& other) const {
        return fileOffset == other.fileOffset && bytes == other.bytes && isTruncated == other.isTruncated &&
               isLeftover == other.isLeftover;
    }
};

SeenLine Seen(const TextLine& line) {
    return SeenLine{line.fileOffset, line.bytes, line.isTruncated, line.isLeftover};
}

// --- Die einzelnen Pruefungen ---

// DecodeWindowedLines() (jetzt mit memchr-Schnellweg fuer Byte-Kodierungen)
// gegen die bisherige allgemeine Schleife.
bool CheckLineBoundaries(std::mt19937& rng) {
    for (const Encoding encoding : kAllEncodings) {
        for (const LineEndingMode mode : kAllModes) {
            for (int round = 0; round < 300; ++round) {
                const std::vector<std::byte> content = RandomContent(rng, encoding, rng() % 60);
                const bool endIsLineBoundary = rng() % 2 == 0;
                DecoderConfig config;
                config.encoding = encoding;
                config.lineEndingMode = mode;
                const std::vector<TextLine> lines =
                    DecodeWindowedLines(0, content.data(), content.size(), config, endIsLineBoundary);
                const std::vector<RefLine> expected =
                    RefFindLines(content.data(), content.size(), encoding, mode, endIsLineBoundary);
                if (lines.size() != expected.size()) {
                    return false;
                }
                for (std::size_t i = 0; i < lines.size(); ++i) {
                    if (lines[i].fileOffset != static_cast<std::int64_t>(expected[i].start) ||
                        lines[i].bytes != std::vector<std::byte>(content.begin() + expected[i].start,
                                                                 content.begin() + expected[i].end)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

// DecodeBytesToWide() mit einem ueber alle Aufrufe wiederverwendeten Puffer
// gegen die bisherigen Dekodierer.
bool CheckDecoding(std::mt19937& rng, std::wstring& failure) {
    std::wstring buffer;
    struct Case {
        Encoding encoding;
        unsigned int codePage;
    };
    const Case cases[] = {{Encoding::Utf8, 0},     {Encoding::Utf16LE, 0}, {Encoding::Utf16BE, 0},
                          {Encoding::Utf32LE, 0},  {Encoding::Utf32BE, 0}, {Encoding::Ansi, 0},
                          {Encoding::Ansi, 1252},  {Encoding::Ansi, 437},  {Encoding::Ansi, 932},
                          {Encoding::Ansi, 65001}, {Encoding::Ansi, 12345}};
    for (const Case& c : cases) {
        DecoderConfig config;
        config.encoding = c.encoding;
        config.ansiCodePage = c.codePage;
        for (int round = 0; round < 400; ++round) {
            std::vector<std::byte> bytes(rng() % (round % 10 == 0 ? 300 : 40));
            const int flavor = round % 3;  // 0: reines ASCII, 1: meist ASCII, 2: beliebig.
            for (std::byte& b : bytes) {
                const unsigned value = rng() % 256;
                const bool ascii = flavor == 0 || (flavor == 1 && rng() % 8 != 0);
                b = static_cast<std::byte>(ascii ? value % 128 : value);
            }
            DecodeBytesToWide(bytes.data(), bytes.size(), config, buffer);
            if (buffer != RefDecode(bytes.data(), bytes.size(), config)) {
                failure = EncodingText(c.encoding) + L" code page " + std::to_wstring(c.codePage);
                return false;
            }
        }
    }
    return true;
}

// StreamingTextDecoder::ScanLines() gegen Feed(): dieselben Zeilen und
// derselbe Zustand nach jedem Aufruf - mit Ueberlappungen, Luecken, Bloecken
// beliebiger Groesse, BOM, unbestaetigtem Anfang und ueberlangen Zeilen.
bool CheckScanLines(std::mt19937& rng, std::wstring& failure) {
    const std::size_t kMaxLineBytesChoices[] = {3, 8, 17, 64, std::size_t{1} << 20};
    for (const Encoding encoding : kAllEncodings) {
        for (const LineEndingMode mode : kAllModes) {
            for (int round = 0; round < 120; ++round) {
                DecoderConfig config;
                config.encoding = encoding;
                config.lineEndingMode = mode;
                config.contentStartOffset = rng() % 3 == 0 ? CodeUnitSize(encoding) * (1 + rng() % 2) : 0;
                const std::size_t maxLineBytes = kMaxLineBytesChoices[rng() % std::size(kMaxLineBytesChoices)];

                std::vector<std::byte> file(config.contentStartOffset, std::byte{0xEF});
                const std::vector<std::byte> content = RandomContent(rng, encoding, 50 + rng() % 400);
                file.insert(file.end(), content.begin(), content.end());

                StreamingTextDecoder feedDecoder(config, maxLineBytes);
                StreamingTextDecoder scanDecoder(config, maxLineBytes);
                const std::int64_t base =
                    rng() % 3 == 0 ? static_cast<std::int64_t>(rng() % (config.contentStartOffset + 5))
                                   : static_cast<std::int64_t>(config.contentStartOffset);
                feedDecoder.Reset(base, config);
                scanDecoder.Reset(base, config);

                std::int64_t position = base;
                const std::int64_t size = static_cast<std::int64_t>(file.size());
                int step = 0;
                while (position < size) {
                    std::int64_t start = position;
                    const unsigned pick = rng() % 20;
                    if (pick == 0 && position > base) {
                        start = std::max<std::int64_t>(base, position - 1 - rng() % 16);  // Ueberlappung.
                    } else if (pick == 1) {
                        start = position + 1 + rng() % 5;  // Luecke.
                    }
                    if (start >= size) {
                        break;
                    }
                    const std::size_t length = static_cast<std::size_t>(
                        std::min<std::int64_t>(size - start, rng() % 3 == 0 ? 1 + rng() % 4 : 1 + rng() % 90));
                    const std::byte* data = file.data() + start;

                    std::vector<SeenLine> fed;
                    for (const TextLine& line : feedDecoder.Feed(start, data, length)) {
                        fed.push_back(Seen(line));
                    }
                    std::vector<SeenLine> scanned;
                    scanDecoder.ScanLines(start, data, length, [&](const TextLineView& line) {
                        scanned.push_back(SeenLine{line.fileOffset,
                                                   std::vector<std::byte>(line.data, line.data + line.length),
                                                   line.isTruncated, false});
                    });

                    const std::optional<TextLine> fedLeftover = feedDecoder.PendingLeftover();
                    const std::optional<TextLine> scannedLeftover = scanDecoder.PendingLeftover();
                    const bool leftoverSame = fedLeftover.has_value() == scannedLeftover.has_value() &&
                                              (!fedLeftover || Seen(*fedLeftover) == Seen(*scannedLeftover));
                    if (fed != scanned || !leftoverSame ||
                        feedDecoder.IsCurrentLineTruncated() != scanDecoder.IsCurrentLineTruncated() ||
                        feedDecoder.MaxObservedLineBytes() != scanDecoder.MaxObservedLineBytes()) {
                        failure = EncodingText(encoding) + L", " + ModeText(mode) + L", round " +
                                  std::to_wstring(round) + L", step " + std::to_wstring(step);
                        return false;
                    }
                    position = std::max(position, start + static_cast<std::int64_t>(length));
                    ++step;
                }
            }
        }
    }
    return true;
}

// CompiledMatcher::HasMatch(Zeiger, Laenge) gegen FindMatches(stopAtFirst).
bool CheckHasMatch(std::mt19937& rng, std::wstring& failure) {
    const std::wstring eAcute = Ch(0xE9);
    std::vector<SearchPattern> patterns;
    for (const bool ic : {false, true}) {
        for (const bool word : {false, true}) {
            for (const std::wstring& text :
                 {std::wstring(L"ab"), std::wstring(L"a a"), eAcute, Ch(0xC4) + L"B", std::wstring(L"aa"),
                  std::wstring(L"b."), std::wstring()}) {
                patterns.push_back(SearchPattern{SearchMode::PlainText, text, ic, word});
            }
        }
        for (const std::wstring& regex :
             {std::wstring(L"a.b"), std::wstring(L"^b"), std::wstring(L"\\bab\\b"), std::wstring(L"(?i)x"),
              std::wstring(L"a*"), eAcute + L"+$", std::wstring(L"("), std::wstring(L"\\d")}) {
            patterns.push_back(SearchPattern{SearchMode::Regex, regex, ic, false});
        }
    }
    const wchar_t kAlphabet[] = {L'a', L'b', L'A', L'B', L' ', L'.', L'x', L'1',
                                 static_cast<wchar_t>(0xE9), static_cast<wchar_t>(0xC9),
                                 static_cast<wchar_t>(0xDF), static_cast<wchar_t>(0xC4)};
    const WordBoundaryClassifier boundaries{WordBoundaryConfig{}};
    for (const SearchPattern& pattern : patterns) {
        const CompiledMatcher matcher(pattern, L"Equality test");
        for (int round = 0; round < 300; ++round) {
            std::wstring line(rng() % 20, L' ');
            for (wchar_t& ch : line) {
                ch = kAlphabet[rng() % std::size(kAlphabet)];
            }
            const bool expected = !matcher.FindMatches(line, /*stopAtFirst=*/true, boundaries).empty();
            if (matcher.HasMatch(line.data(), line.size(), boundaries) != expected) {
                failure = DescribeSearchPattern(pattern) + L", line \"" + line + L"\"";
                return false;
            }
        }
    }
    return true;
}

// [21] Ansatz 3: ein JIT-kompilierter Matcher liefert dieselben Ergebnisse
// wie der Interpreter (HasMatch, alle Fundstellen, Gruppen des ersten
// Treffers); die Schwelle greift beim richtigen Aufruf; reisst eine Zeile den
// JIT-Stack, wird sie ohne JIT geprueft.
bool CheckJit(std::mt19937& rng, std::wstring& failure) {
    const std::uint32_t savedThreshold = RegexJitThreshold();
    struct RestoreThreshold {
        std::uint32_t value;
        ~RestoreThreshold() { SetRegexJitThreshold(value); }
    } restore{savedThreshold};
    const WordBoundaryClassifier boundaries{WordBoundaryConfig{}};

    // Ein Matcher, der vor dem ersten Aufruf JIT-kompiliert wurde.
    auto makeJitted = [&](const SearchPattern& pattern) {
        auto matcher = std::make_unique<CompiledMatcher>(pattern, L"Equality test");
        SetRegexJitThreshold(0);
        matcher->HasMatch(L"", 0, boundaries);
        SetRegexJitThreshold(kRegexJitNever);
        return matcher;
    };
    SetRegexJitThreshold(kRegexJitNever);

    const std::wstring eAcute = Ch(0xE9);
    std::vector<SearchPattern> patterns;
    for (const bool ic : {false, true}) {
        for (const std::wstring& regex :
             {std::wstring(L"ab"), std::wstring(L"a.*b"), std::wstring(L"a.{0,3}b"), std::wstring(L"x\\w+ ?b"),
              std::wstring(L"ab|ba"), std::wstring(L"\\b\\w{3,}\\b"), std::wstring(L"a*"), std::wstring(L"^b|a$"),
              std::wstring(L"(a)(?<two>b)?|(x)"), std::wstring(L"(ab)\\1"), std::wstring(L"a(?=b)"),
              std::wstring(L"(?<!a)b"), eAcute + L"+", std::wstring(L"\\d{2}"), std::wstring(L"[^ ]+")}) {
            patterns.push_back(SearchPattern{SearchMode::Regex, regex, ic, false});
        }
    }
    const wchar_t kAlphabet[] = {L'a', L'b', L'A', L'B', L' ', L'.', L'x', L'1',
                                 static_cast<wchar_t>(0xE9), static_cast<wchar_t>(0xC9),
                                 static_cast<wchar_t>(0xDF), static_cast<wchar_t>(0xC4)};
    for (const SearchPattern& pattern : patterns) {
        const CompiledMatcher interpreted(pattern, L"Equality test");
        const auto jitted = makeJitted(pattern);
        if (!jitted->IsJitCompiled() || interpreted.IsJitCompiled()) {
            failure = DescribeSearchPattern(pattern) + L": JIT state not as expected (is JIT built in?)";
            return false;
        }
        for (int round = 0; round < 300; ++round) {
            std::wstring line(rng() % 24, L' ');
            for (wchar_t& ch : line) {
                ch = kAlphabet[rng() % std::size(kAlphabet)];
            }
            const auto spans = [](const std::vector<MatchSpan>& v) {
                std::vector<std::pair<std::size_t, std::size_t>> out;
                for (const MatchSpan& s : v) out.emplace_back(s.start, s.length);
                return out;
            };
            const auto groups = [](const std::vector<std::optional<MatchSpan>>& v) {
                std::vector<std::pair<std::size_t, std::size_t>> out;
                for (const auto& g : v) out.emplace_back(g ? g->start : SIZE_MAX, g ? g->length : SIZE_MAX);
                return out;
            };
            if (interpreted.HasMatch(line, boundaries) != jitted->HasMatch(line, boundaries) ||
                spans(interpreted.FindMatches(line, false, boundaries)) !=
                    spans(jitted->FindMatches(line, false, boundaries)) ||
                groups(interpreted.FirstMatchGroups(line)) != groups(jitted->FirstMatchGroups(line))) {
                failure = DescribeSearchPattern(pattern) + L", line \"" + line + L"\"";
                return false;
            }
        }
    }

    // Schwelle 3: drei Aufrufe interpretiert, beim vierten JIT.
    SetRegexJitThreshold(3);
    const CompiledMatcher counted(SearchPattern{SearchMode::Regex, L"a.b", false, false}, L"Equality test");
    for (int call = 1; call <= 4; ++call) {
        counted.HasMatch(L"axb", 3, boundaries);
        if (counted.IsJitCompiled() != (call == 4)) {
            failure = L"threshold 3: JIT state wrong after call " + std::to_wstring(call);
            return false;
        }
    }
    SetRegexJitThreshold(kRegexJitNever);

    // JIT-Stack: (a|b)*c auf einer langen Zeile braucht mehr als die 32 KiB
    // des Standard-JIT-Stacks - direkt mit PCRE2 geprueft, damit der Test den
    // Rueckfall wirklich durchlaeuft. Erwartet: das Ergebnis des Interpreters.
    const std::wstring deepPattern = L"(a|b)*c";
    std::wstring deepLine(200000, L'a');
    deepLine += L'c';
    {
        int errorCode = 0;
        PCRE2_SIZE errorOffset = 0;
        pcre2_code* code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(deepPattern.c_str()), deepPattern.size(),
                                         PCRE2_UTF | PCRE2_UCP | PCRE2_MULTILINE, &errorCode, &errorOffset, nullptr);
        pcre2_match_data* matchData = code ? pcre2_match_data_create_from_pattern(code, nullptr) : nullptr;
        const int jitRc = code ? pcre2_jit_compile(code, PCRE2_JIT_COMPLETE) : -1;
        const int rc = matchData ? pcre2_match(code, reinterpret_cast<PCRE2_SPTR>(deepLine.data()), deepLine.size(),
                                               0, 0, matchData, nullptr)
                                 : 0;
        pcre2_match_data_free(matchData);
        pcre2_code_free(code);
        if (jitRc != 0 || rc != PCRE2_ERROR_JIT_STACKLIMIT) {
            failure = L"(a|b)*c on 200000 characters does not exceed the JIT stack (rc " + std::to_wstring(rc) +
                      L") - the fallback is not exercised";
            return false;
        }
    }
    const SearchPattern deep{SearchMode::Regex, deepPattern, false, false};
    const CompiledMatcher deepInterpreted(deep, L"Equality test");
    const auto deepJitted = makeJitted(deep);
    const auto deepExpected = deepInterpreted.FindMatches(deepLine, true, boundaries);
    const auto deepActual = deepJitted->FindMatches(deepLine, true, boundaries);
    if (deepExpected.size() != 1 || deepActual.size() != 1 || deepActual[0].start != deepExpected[0].start ||
        deepActual[0].length != deepExpected[0].length || !deepJitted->HasMatch(deepLine, boundaries) ||
        !deepJitted->IsJitCompiled()) {
        failure = L"(a|b)*c on 200000 characters: JIT stack fallback differs from the interpreter";
        return false;
    }
    return true;
}

// [21] Ansatz 2: BytePrefilter::LineHasCandidate() gegen eine naive Suche je
// Zeile (Horspool ab drei Bytes, memchr darunter; mit und ohne Ignore case).
bool CheckPrefilterSearch(std::mt19937& rng, std::wstring& failure) {
    DecoderConfig config;  // UTF-8.
    const char kAlphabet[] = {'a', 'b', 'A', 'B', 'c', ' ', '\n'};
    for (int round = 0; round < 600; ++round) {
        std::wstring needle(1 + rng() % 5, L'a');
        for (wchar_t& ch : needle) {
            ch = static_cast<wchar_t>("abAB"[rng() % 4]);
        }
        const bool ic = rng() % 2 == 0;
        const std::unique_ptr<BytePrefilter> prefilter =
            BytePrefilter::Create({SearchPattern{SearchMode::PlainText, needle, ic, false}}, config);
        if (!prefilter) {
            failure = L"no prefilter for text \"" + needle + L"\"";
            return false;
        }
        std::string block(rng() % 300, 'a');
        for (char& ch : block) {
            ch = kAlphabet[rng() % std::size(kAlphabet)];
        }
        prefilter->SetBlock(reinterpret_cast<const std::byte*>(block.data()), block.size());
        std::string folded;
        for (const wchar_t ch : needle) {
            folded.push_back(static_cast<char>(ch));  // nur ASCII.
        }
        auto lower = [](std::string s) {
            for (char& ch : s) {
                ch = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch + 32) : ch;
            }
            return s;
        };
        // Zeilen: Bereiche zwischen '\n' (aufsteigend, wie in der Engine).
        std::size_t lineStart = 0;
        while (lineStart <= block.size()) {
            std::size_t lineEnd = block.find('\n', lineStart);
            if (lineEnd == std::string::npos) {
                lineEnd = block.size();
            }
            const std::string line = block.substr(lineStart, lineEnd - lineStart);
            const bool expected = ic ? lower(line).find(lower(folded)) != std::string::npos
                                     : line.find(folded) != std::string::npos;
            if (prefilter->LineHasCandidate(lineStart, lineEnd) != expected) {
                failure = L"needle \"" + needle + (ic ? L"\" (ic)" : L"\"") + L", round " + std::to_wstring(round);
                return false;
            }
            lineStart = lineEnd + 1;
        }
    }
    return true;
}

// [21] Ansatz 2: welche Literale die Regex-Analyse liefert (bzw. keines).
bool CheckRegexLiterals(std::wstring& failure) {
    struct Case {
        const wchar_t* pattern;
        const wchar_t* literal;  // nullptr = keines.
    };
    const Case cases[] = {
        {L"ERROR", L"ERROR"},
        {L"\\d{2}:\\d{2}\\.\\d{3}\\s+ERROR", L"ERROR"},
        {L"abc+d", L"abc"},
        {L"ab?cd", L"cd"},
        {L"abc*d", L"ab"},
        {L"abc{2}de", L"ab"},
        {L"a\\.b\\ c", L"a.b c"},
        {L"[abc\\]x]def", L"def"},
        {L"foo(bar|baz)?qux", L"foo"},
        {L"(?:x|y)hello(?=z)", L"hello"},
        {L"^id=\\d+$", L"id="},
        {L"a|b", nullptr},
        {L"(?i)abc", nullptr},
        {L"\\Qabc\\E", nullptr},
        {L"abc\\x41", nullptr},
        {L"(*CR)abc", nullptr},
        {L"(?#c)abc", nullptr},
        {L".*", nullptr},
        {L"\\d+", nullptr},
    };
    for (const Case& c : cases) {
        const std::optional<std::wstring> literal = RequiredRegexLiteral(c.pattern);
        const bool ok = c.literal ? literal && *literal == c.literal : !literal.has_value();
        if (!ok) {
            failure = std::wstring(L"regex \"") + c.pattern + L"\" gave " + (literal ? L"\"" + *literal + L"\"" : L"none");
            return false;
        }
    }
    return true;
}

// Die CF-Suche der Engine gegen den bisherigen Weg (Feed() in Bloecken der
// Engine, Dekodierung je Zeile, FindMatches()): Eintrag fuer Eintrag gleich -
// fuer mehrere Ausdruckslisten, mit und ohne Byte-Vorfilter.
bool CheckEngine(std::vector<std::wstring>& log, Encoding encoding, unsigned int codePage) {
    wchar_t tempDirBuffer[4096];
    const DWORD tempDirLength = GetTempPathW(static_cast<DWORD>(std::size(tempDirBuffer)), tempDirBuffer);
    if (tempDirLength == 0 || tempDirLength >= std::size(tempDirBuffer)) {
        Report(log, false, L"Filter equality: could not determine a temp directory");
        return false;
    }
    const std::wstring path = std::wstring(tempDirBuffer, tempDirLength) + L"AVTail_FilterEquality_SmokeTest.tmp";

    // ~2,5 MiB Text: Zeilen mit CR/LF, LF und einzelnem CR, ein CR genau am
    // Ende des ersten Blocks, eine ueberlange Zeile ueber die zweite
    // Blockgrenze (wird zerteilt), angefangene letzte Zeile. Abschnittsweise
    // seltene und haeufige Woerter (Rueckfallregel des Vorfilters).
    constexpr std::size_t kMaxLineBytes = 5000;
    constexpr std::size_t kChunk = LineFilterEngine::kCurrentFileChunkBytes;
    std::mt19937 rng(4711);
    std::vector<std::byte> file;
    const std::size_t unit = CodeUnitSize(encoding);
    auto put = [&](std::wstring_view text) {
        for (const wchar_t ch : text) {
            if (encoding == Encoding::Ansi || encoding == Encoding::Utf8) {
                if (ch == 0x01) {
                    PutUnit(file, encoding, 0xE9);  // UTF-8: ungueltiges Byte, ANSI: ein Zeichen.
                } else if (ch < 0x80) {
                    PutUnit(file, encoding, ch);
                } else if (encoding == Encoding::Utf8) {
                    PutUnit(file, encoding, 0xC0 | (ch >> 6));
                    PutUnit(file, encoding, 0x80 | (ch & 0x3F));
                } else {
                    PutUnit(file, encoding, 0xE9);
                }
            } else {
                PutUnit(file, encoding, ch == 0x01 ? 0xE9 : ch);
            }
        }
    };
    const std::wstring rareWords[] = {L"ERROR", L"warn7", L"WARN3", L"info", L"ERRORS", L"abc", L"bad\x01",
                                      L"t" + Ch(0xE9), Ch(0xE9) + L"t" + Ch(0xE9), L"x", L"kelvin", L"ID"};
    const std::wstring denseWords[] = {L"ERROR", L"ERROR", L"warn1", L"abc", L"x"};
    const std::size_t target = (std::size_t{5} << 19) / unit * unit;
    bool boundaryCrPlaced = false;
    bool longLinePlaced = false;
    while (file.size() < target) {
        if (!boundaryCrPlaced && file.size() + 40 * unit >= kChunk) {
            while (file.size() + unit < kChunk) {
                put(L"y");
            }
            put(L"\r");
            put(L"z ERROR\n");
            boundaryCrPlaced = true;
            continue;
        }
        if (!longLinePlaced && file.size() + 7000 * unit >= 2 * kChunk) {
            put(std::wstring(20000, L'q') + L" ERROR\r\n");
            longLinePlaced = true;
            continue;
        }
        // Im zweiten Block fast nur haeufige Woerter.
        const bool dense = file.size() >= kChunk && file.size() < 2 * kChunk;
        const std::size_t count = rng() % 8;
        for (std::size_t i = 0; i < count; ++i) {
            put(dense ? denseWords[rng() % std::size(denseWords)] : rareWords[rng() % std::size(rareWords)]);
            put(L" ");
        }
        const unsigned ending = rng() % 10;
        put(ending < 6 ? L"\r\n" : ending < 9 ? L"\n" : L"\r");
    }
    put(L"tail ERROR without terminator");

    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    const bool writeOk = handle != INVALID_HANDLE_VALUE &&
                         WriteFile(handle, file.data(), static_cast<DWORD>(file.size()), &written, nullptr) &&
                         written == file.size();
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
    }
    if (!writeOk) {
        Report(log, false, L"Filter equality: could not write the test file");
        return false;
    }

    DecoderConfig config;
    config.encoding = encoding;
    config.lineEndingMode = LineEndingMode::CrAndLf;
    config.ansiCodePage = codePage;

    struct FilterCase {
        const wchar_t* label;
        std::vector<FilterExpression> filters;
        bool prefilterExpected;  // fuer UTF-8 und ANSI.
        // Mehr als die Haelfte der Zeilen des zweiten Blocks treffen (bei
        // einem Text-Ausdruck: enthalten das Literal) - Rueckfallregel.
        bool denseSecondBlock = false;
    };
    const std::vector<FilterCase> cases{
        {L"list with inverted regex 'k' ic",
         {SearchPattern{SearchMode::PlainText, L"ERROR", false, true},
          SearchPattern{SearchMode::Regex, L"warn\\d", true, false},
          FilterExpression{SearchPattern{SearchMode::Regex, L"k", true, false}, /*invertMatch=*/true}},
         false},
        {L"list with inverted 'abc' third",
         {SearchPattern{SearchMode::PlainText, L"ERROR", false, true},
          SearchPattern{SearchMode::Regex, L"warn\\d", true, false},
          FilterExpression{SearchPattern{SearchMode::PlainText, L"abc", false, false}, /*invertMatch=*/true}},
         true},
        {L"regex ERRORS? and text 'warn' ic",
         {SearchPattern{SearchMode::Regex, L"ERRORS?\\b", false, false},
          SearchPattern{SearchMode::PlainText, L"warn", true, false}},
         true},
        // Im zweiten Block stehen in ~80 % der Zeilen Kandidaten: Rueckfallregel.
        {L"'ERROR' dense in block 2 (fallback)",
         {SearchPattern{SearchMode::PlainText, L"ERROR", false, false}},
         true,
         true},
        {L"text 'x'", {SearchPattern{SearchMode::PlainText, L"x", false, false}}, true},
        {L"non-ASCII text (prefilter only in UTF-8)",
         {SearchPattern{SearchMode::PlainText, L"t" + Ch(0xE9), false, false}},
         encoding == Encoding::Utf8},
        {L"regex 'kel' ic (Kelvin sign)", {SearchPattern{SearchMode::Regex, L"kel", true, false}}, false},
    };

    bool allSame = true;
    for (const FilterCase& filterCase : cases) {
        const bool hasPrefilter = BytePrefilter::Create(filterCase.filters, config) != nullptr;
        const bool prefilterOk = hasPrefilter == (filterCase.prefilterExpected &&
                                                  (encoding == Encoding::Utf8 || encoding == Encoding::Ansi));

        // Referenz: der bisherige Weg.
        std::vector<CompiledMatcher> matchers;
        for (const FilterExpression& filter : filterCase.filters) {
            matchers.emplace_back(filter.pattern, L"Equality test");
        }
        const WordBoundaryClassifier boundaries{WordBoundaryConfig{}};
        std::vector<FilterResultEntry> expected;
        StreamingTextDecoder decoder(config, kMaxLineBytes);
        decoder.Reset(0, config);
        std::uint64_t lineNumber = 0;
        std::size_t secondBlockLines = 0;
        std::size_t secondBlockHits = 0;
        for (std::size_t offset = 0; offset < file.size(); offset += kChunk) {
            const std::size_t length = std::min(kChunk, file.size() - offset);
            for (const TextLine& line : decoder.Feed(static_cast<std::int64_t>(offset), file.data() + offset, length)) {
                ++lineNumber;
                const bool inSecondBlock = line.fileOffset >= static_cast<std::int64_t>(kChunk) &&
                                           line.fileOffset < static_cast<std::int64_t>(2 * kChunk);
                secondBlockLines += inSecondBlock ? 1 : 0;
                const std::wstring text = RefDecode(line.bytes.data(), line.bytes.size(), config);
                for (std::size_t i = 0; i < matchers.size(); ++i) {
                    if (matchers[i].FindMatches(text, true, boundaries).empty() == filterCase.filters[i].invert) {
                        FilterResultEntry hit;
                        hit.fileOffset = line.fileOffset;
                        hit.lineLength = static_cast<std::uint32_t>(line.bytes.size());
                        hit.filterIndex = static_cast<int>(i);
                        hit.lineNumber = lineNumber;
                        expected.push_back(hit);
                        secondBlockHits += inSecondBlock ? 1 : 0;
                        break;
                    }
                }
            }
        }
        const bool denseOk = !filterCase.denseSecondBlock || secondBlockHits * 2 > secondBlockLines;

        // Die Engine.
        EncodingConfig encodingConfig;
        encodingConfig.mode = EncodingConfig::Mode::Static;
        encodingConfig.staticEncoding = encoding;
        encodingConfig.ansiCodePage = codePage;
        FileViewManager manager(path, encodingConfig, LineEndingMode::CrAndLf, std::chrono::milliseconds(10), 4096,
                                kMaxLineBytes);
        LineFilterEngine engine(manager);
        manager.Start();
        engine.Start(FilterMode::CurrentFile, filterCase.filters);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (engine.Status().currentFile != FilterPhaseState::Finished &&
               std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        const FilterStatus status = engine.Status();
        const std::vector<FilterResultEntry> hits = engine.CopyHits(0, status.hitCount);
        manager.Stop();

        bool same = status.currentFile == FilterPhaseState::Finished && hits.size() == expected.size() &&
                    !status.missingAtEnd && !status.evictedAtStart && !expected.empty();
        for (std::size_t i = 0; same && i < hits.size(); ++i) {
            same = hits[i].fileOffset == expected[i].fileOffset && hits[i].lineLength == expected[i].lineLength &&
                   hits[i].filterIndex == expected[i].filterIndex && hits[i].lineNumber == expected[i].lineNumber;
        }
        Report(log, same && prefilterOk && denseOk,
               L"Filter equality: current-file search, " + EncodingText(encoding) +
                   (encoding == Encoding::Ansi ? L" " + std::to_wstring(codePage) : std::wstring()) + L", " +
                   filterCase.label + (hasPrefilter ? L" [prefilter]" : L" [no prefilter]") + L": " +
                   std::to_wstring(hits.size()) + L" of " + std::to_wstring(expected.size()) +
                   L" expected entries, all equal (offset, length, expression, line number)");
        allSame &= same && prefilterOk && denseOk;
    }
    DeleteFileW(path.c_str());
    return allSame;
}

}  // namespace

bool RunFilterEqualitySmokeTest(std::vector<std::wstring>& log) {
    bool allPassed = true;
    auto check = [&](bool ok, const std::wstring& what) {
        Report(log, ok, L"Filter equality: " + what);
        allPassed &= ok;
    };
    std::mt19937 rng(20261206);
    std::wstring failure;

    check(CheckLineBoundaries(rng), L"line boundaries (memchr path) equal the general scan, all encodings and modes");
    failure.clear();
    check(CheckDecoding(rng, failure), L"decoding into a reused buffer equals the previous decoders" +
                                           (failure.empty() ? std::wstring() : L" - differs: " + failure));
    failure.clear();
    check(CheckScanLines(rng, failure),
          L"ScanLines() delivers the same lines and state as Feed() (overlaps, gaps, BOM, fragments, long lines)" +
              (failure.empty() ? std::wstring() : L" - differs: " + failure));
    failure.clear();
    check(CheckHasMatch(rng, failure),
          L"HasMatch() without copy equals FindMatches() (text, regex, ignore case, whole word)" +
              (failure.empty() ? std::wstring() : L" - differs: " + failure));
    failure.clear();
    check(CheckJit(rng, failure),
          L"regex with JIT equals the interpreter (matches, groups), threshold, JIT stack fallback" +
              (failure.empty() ? std::wstring() : L" - differs: " + failure));
    failure.clear();
    check(CheckRegexLiterals(failure), L"required literals of regular expressions (conservative)" +
                                           (failure.empty() ? std::wstring() : L" - " + failure));
    failure.clear();
    check(CheckPrefilterSearch(rng, failure), L"byte prefilter finds exactly the lines containing the literal" +
                                                  (failure.empty() ? std::wstring() : L" - differs: " + failure));
    check(!CaseInsensitiveAsciiIsClosed(L'k', SearchMode::Regex) && !CaseInsensitiveAsciiIsClosed(L'S', SearchMode::Regex) &&
              CaseInsensitiveAsciiIsClosed(L'a', SearchMode::Regex) && CaseInsensitiveAsciiIsClosed(L'E', SearchMode::PlainText) &&
              CaseInsensitiveAsciiIsClosed(L'=', SearchMode::PlainText),
          L"ignore case: 'k'/'s' match non-ASCII characters in a regex (Kelvin sign, long s), 'a'/'E' do not");
    allPassed &= CheckEngine(log, Encoding::Utf8, 0);
    allPassed &= CheckEngine(log, Encoding::Utf16LE, 0);
    allPassed &= CheckEngine(log, Encoding::Ansi, 1252);
    return allPassed;
}

}  // namespace avtail
