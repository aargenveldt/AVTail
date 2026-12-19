#include "TextDecoder.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <initializer_list>

#include "FileWindow.h"

namespace avtail {

namespace {

constexpr wchar_t kReplacementChar = static_cast<wchar_t>(0xFFFD);  // U+FFFD REPLACEMENT CHARACTER.
constexpr std::size_t kProbeSize = 4096;

bool StartsWith(const std::byte* data, std::size_t length,
                 std::initializer_list<unsigned char> pattern) {
    if (length < pattern.size()) {
        return false;
    }
    std::size_t i = 0;
    for (unsigned char expected : pattern) {
        if (data[i] != std::byte{expected}) {
            return false;
        }
        ++i;
    }
    return true;
}

// Longest patterns first - a UTF-16LE BOM (FF FE) is a strict byte prefix of
// a UTF-32LE BOM (FF FE 00 00); checking the shorter pattern first would
// misdetect every UTF-32LE file as UTF-16LE (docs/Decisions.md #12).
bool TryDetectBom(const std::byte* data, std::size_t length, Encoding& outEncoding,
                   std::size_t& outBomLength) {
    if (StartsWith(data, length, {0xFF, 0xFE, 0x00, 0x00})) {
        outEncoding = Encoding::Utf32LE;
        outBomLength = 4;
        return true;
    }
    if (StartsWith(data, length, {0x00, 0x00, 0xFE, 0xFF})) {
        outEncoding = Encoding::Utf32BE;
        outBomLength = 4;
        return true;
    }
    if (StartsWith(data, length, {0xFF, 0xFE})) {
        outEncoding = Encoding::Utf16LE;
        outBomLength = 2;
        return true;
    }
    if (StartsWith(data, length, {0xFE, 0xFF})) {
        outEncoding = Encoding::Utf16BE;
        outBomLength = 2;
        return true;
    }
    if (StartsWith(data, length, {0xEF, 0xBB, 0xBF})) {
        outEncoding = Encoding::Utf8;
        outBomLength = 3;
        return true;
    }
    return false;
}

// Heuristic used only when no BOM is present (docs/Decisions.md #12): if the
// probed bytes form valid UTF-8, assume UTF-8; a single invalid byte
// anywhere rejects it in favor of the configured fallback. A possibly
// incomplete sequence right at the very end of the probe is not evaluated
// (not an error - the probe is just a prefix of the file) rather than
// rejected.
bool LooksLikeValidUtf8(const std::byte* data, std::size_t length) {
    std::size_t i = 0;
    while (i < length) {
        const unsigned char b = static_cast<unsigned char>(data[i]);
        if (b < 0x80) {
            ++i;
            continue;
        }
        std::size_t extra;
        unsigned char minSecond = 0x80;
        unsigned char maxSecond = 0xBF;
        if ((b & 0xE0) == 0xC0) {
            if (b < 0xC2) {
                return false;  // overlong 2-byte sequence.
            }
            extra = 1;
        } else if ((b & 0xF0) == 0xE0) {
            extra = 2;
            if (b == 0xE0) {
                minSecond = 0xA0;  // overlong guard.
            } else if (b == 0xED) {
                maxSecond = 0x9F;  // surrogate-range guard.
            }
        } else if ((b & 0xF8) == 0xF0) {
            if (b > 0xF4) {
                return false;  // beyond U+10FFFF.
            }
            extra = 3;
            if (b == 0xF0) {
                minSecond = 0x90;  // overlong guard.
            } else if (b == 0xF4) {
                maxSecond = 0x8F;  // beyond U+10FFFF guard.
            }
        } else {
            return false;  // stray continuation byte or otherwise invalid leading byte.
        }

        if (i + extra >= length) {
            return true;  // incomplete trailing sequence - not evaluated, everything else was valid.
        }
        for (std::size_t k = 1; k <= extra; ++k) {
            const unsigned char cont = static_cast<unsigned char>(data[i + k]);
            const unsigned char lo = (k == 1) ? minSecond : 0x80;
            const unsigned char hi = (k == 1) ? maxSecond : 0xBF;
            if (cont < lo || cont > hi) {
                return false;
            }
        }
        i += extra + 1;
    }
    return true;
}

// Writes `codepoint` as one or two UTF-16 units at dst[n] - the caller has
// reserved room for two.
void PutCodepoint(wchar_t* dst, std::size_t& n, char32_t codepoint) {
    if (codepoint <= 0xFFFF) {
        dst[n++] = static_cast<wchar_t>(codepoint);
    } else {
        const char32_t value = codepoint - 0x10000;
        dst[n++] = static_cast<wchar_t>(0xD800 + (value >> 10));
        dst[n++] = static_cast<wchar_t>(0xDC00 + (value & 0x3FF));
    }
}

// [21] Ansatz 1: alle Dekodierer schreiben in einen Puffer des Aufrufers.
// `out` wird zuerst auf die hoechstmoegliche Laenge gebracht (resize ohne
// neue Allokation, solange die Kapazitaet reicht) und am Ende auf die
// tatsaechliche gekuerzt.

// Never more UTF-16 units than input bytes: ASCII and every invalid byte
// give one unit, a 2/3-byte sequence one, a 4-byte sequence two.
void DecodeUtf8(const std::byte* data, std::size_t length, std::wstring& out) {
    out.resize(length);
    wchar_t* dst = out.data();
    std::size_t n = 0;
    std::size_t i = 0;
    while (i < length) {
        // ASCII-Schnellweg: 8 Bytes ohne gesetztes oberstes Bit am Stueck.
        while (i + 8 <= length) {
            std::uint64_t word;
            std::memcpy(&word, data + i, 8);
            if ((word & 0x8080808080808080ull) != 0) {
                break;
            }
            for (std::size_t k = 0; k < 8; ++k) {
                dst[n++] = static_cast<wchar_t>(static_cast<unsigned char>(data[i + k]));
            }
            i += 8;
        }
        if (i >= length) {
            break;
        }
        const unsigned char b = static_cast<unsigned char>(data[i]);
        if (b < 0x80) {
            dst[n++] = static_cast<wchar_t>(b);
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
            dst[n++] = kReplacementChar;
            ++i;
            continue;
        }

        if (i + extra >= length) {
            dst[n++] = kReplacementChar;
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
            dst[n++] = kReplacementChar;
            ++i;
            continue;
        }
        PutCodepoint(dst, n, value);
        i += extra + 1;
    }
    out.resize(n);
}

void DecodeUtf16(const std::byte* data, std::size_t length, bool bigEndian, std::wstring& out) {
    const std::size_t count = length / 2;
    auto unitAt = [&](std::size_t i) {
        const auto b0 = static_cast<unsigned char>(data[i * 2]);
        const auto b1 = static_cast<unsigned char>(data[i * 2 + 1]);
        return bigEndian ? static_cast<std::uint16_t>((b0 << 8) | b1) : static_cast<std::uint16_t>((b1 << 8) | b0);
    };
    out.resize(count);
    wchar_t* dst = out.data();
    std::size_t n = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint16_t unit = unitAt(i);
        if (unit >= 0xD800 && unit <= 0xDBFF) {
            const std::uint16_t next = i + 1 < count ? unitAt(i + 1) : 0;
            if (i + 1 < count && next >= 0xDC00 && next <= 0xDFFF) {
                dst[n++] = static_cast<wchar_t>(unit);
                dst[n++] = static_cast<wchar_t>(next);
                ++i;
            } else {
                dst[n++] = kReplacementChar;  // unpaired high surrogate.
            }
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
            dst[n++] = kReplacementChar;  // unpaired low surrogate.
        } else {
            dst[n++] = static_cast<wchar_t>(unit);
        }
    }
    out.resize(n);
}

void DecodeUtf32(const std::byte* data, std::size_t length, bool bigEndian, std::wstring& out) {
    const std::size_t count = length / 4;
    out.resize(count * 2);
    wchar_t* dst = out.data();
    std::size_t n = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto b0 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4]));
        const auto b1 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4 + 1]));
        const auto b2 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4 + 2]));
        const auto b3 = static_cast<std::uint32_t>(static_cast<unsigned char>(data[i * 4 + 3]));
        const std::uint32_t value =
            bigEndian ? (b0 << 24) | (b1 << 16) | (b2 << 8) | b3 : (b3 << 24) | (b2 << 16) | (b1 << 8) | b0;
        if (value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
            dst[n++] = kReplacementChar;
        } else {
            PutCodepoint(dst, n, static_cast<char32_t>(value));
        }
    }
    out.resize(n);
}

// Bildet die Codepage die Bytes 0x00..0x7F auf genau dieselben UTF-16-Werte
// ab? Dann ergibt eine reine ASCII-Zeile ohne MultiByteToWideChar dasselbe
// ([21] Ansatz 1: "nur, wenn sein Ergebnis nachweislich gleich ist"). Je
// Thread fuer die zuletzt gefragte Codepage gemerkt.
bool AnsiAsciiIsIdentity(UINT cp) {
    thread_local UINT cachedCp = 0;
    thread_local bool cachedValid = false;
    thread_local bool cachedResult = false;
    if (cachedValid && cachedCp == cp) {
        return cachedResult;
    }
    char ascii[128];
    for (int i = 0; i < 128; ++i) {
        ascii[i] = static_cast<char>(i);
    }
    wchar_t wide[256];
    const int converted = MultiByteToWideChar(cp, 0, ascii, 128, wide, 256);
    bool identity = converted == 128;
    for (int i = 0; identity && i < 128; ++i) {
        identity = wide[i] == static_cast<wchar_t>(i);
    }
    cachedCp = cp;
    cachedValid = true;
    cachedResult = identity;
    return identity;
}

bool AllAscii(const std::byte* data, std::size_t length) {
    std::size_t i = 0;
    for (; i + 8 <= length; i += 8) {
        std::uint64_t word;
        std::memcpy(&word, data + i, 8);
        if ((word & 0x8080808080808080ull) != 0) {
            return false;
        }
    }
    for (; i < length; ++i) {
        if (static_cast<unsigned char>(data[i]) >= 0x80) {
            return false;
        }
    }
    return true;
}

void DecodeAnsi(const std::byte* data, std::size_t length, unsigned int codePage, std::wstring& out) {
    if (length == 0) {
        out.clear();
        return;
    }
    const UINT cp = codePage == 0 ? CP_ACP : static_cast<UINT>(codePage);
    if (AllAscii(data, length) && AnsiAsciiIsIdentity(cp)) {
        out.resize(length);
        wchar_t* dst = out.data();
        for (std::size_t i = 0; i < length; ++i) {
            dst[i] = static_cast<wchar_t>(static_cast<unsigned char>(data[i]));
        }
        return;
    }
    // Ein Durchgang mit Puffer in Bytelaenge (mehr UTF-16-Einheiten als
    // Bytes liefert keine Codepage); reicht er doch nicht, wie frueher mit
    // vorheriger Groessenabfrage.
    out.resize(length);
    const int written = MultiByteToWideChar(cp, 0, reinterpret_cast<const char*>(data), static_cast<int>(length),
                                            out.data(), static_cast<int>(length));
    if (written > 0) {
        out.resize(static_cast<std::size_t>(written));
        return;
    }
    const int needed = GetLastError() == ERROR_INSUFFICIENT_BUFFER
                           ? MultiByteToWideChar(cp, 0, reinterpret_cast<const char*>(data),
                                                 static_cast<int>(length), nullptr, 0)
                           : 0;
    if (needed <= 0) {
        out.assign(length, kReplacementChar);  // last-resort fallback - should not happen
                                               // for a real single-byte code page.
        return;
    }
    out.resize(static_cast<std::size_t>(needed));
    MultiByteToWideChar(cp, 0, reinterpret_cast<const char*>(data), static_cast<int>(length), out.data(), needed);
}

bool IsLineFeedUnit(const std::byte* p, Encoding encoding) {
    switch (encoding) {
        case Encoding::Utf16LE:
            return p[0] == std::byte{0x0A} && p[1] == std::byte{0x00};
        case Encoding::Utf16BE:
            return p[0] == std::byte{0x00} && p[1] == std::byte{0x0A};
        case Encoding::Utf32LE:
            return p[0] == std::byte{0x0A} && p[1] == std::byte{0} && p[2] == std::byte{0} &&
                   p[3] == std::byte{0};
        case Encoding::Utf32BE:
            return p[0] == std::byte{0} && p[1] == std::byte{0} && p[2] == std::byte{0} &&
                   p[3] == std::byte{0x0A};
        default:
            return *p == std::byte{'\n'};
    }
}

bool IsCarriageReturnUnit(const std::byte* p, Encoding encoding) {
    switch (encoding) {
        case Encoding::Utf16LE:
            return p[0] == std::byte{0x0D} && p[1] == std::byte{0x00};
        case Encoding::Utf16BE:
            return p[0] == std::byte{0x00} && p[1] == std::byte{0x0D};
        case Encoding::Utf32LE:
            return p[0] == std::byte{0x0D} && p[1] == std::byte{0} && p[2] == std::byte{0} &&
                   p[3] == std::byte{0};
        case Encoding::Utf32BE:
            return p[0] == std::byte{0} && p[1] == std::byte{0} && p[2] == std::byte{0} &&
                   p[3] == std::byte{0x0D};
        default:
            return *p == std::byte{'\r'};
    }
}

struct LineBoundary {
    std::size_t contentStart;
    std::size_t contentEnd;  // exclusive, terminator(s) excluded.
    LineEnd lineEnd;         // [24] Phase 3
};

struct ScanResult {
    std::vector<LineBoundary> lines;
    std::size_t remainderStart = 0;  // where the next (not yet terminated) line begins.
};

// Index of the first `value` byte in data[from, length), `length` if none.
std::size_t FindByte(const std::byte* data, std::size_t from, std::size_t length, unsigned char value) {
    if (from >= length) {
        return length;
    }
    const void* hit = std::memchr(data + from, value, length - from);
    return hit ? static_cast<std::size_t>(static_cast<const std::byte*>(hit) - data) : length;
}

// Core, encoding/mode-aware line-terminator scan - shared by
// DecodeWindowedLines(), FindLineStarts(), StreamingTextDecoder::Feed() and
// StreamingTextDecoder::ScanLines() ([21] Ansatz 1: dieselbe Grenzfindung).
// Calls onLine(contentStart, contentEnd, lineEnd) for every complete line, in order,
// and returns where the next (not yet terminated) line begins. `data`/
// `length` must already be aligned to a code-unit boundary of `encoding`
// (callers' responsibility - see AlignmentSkip()).
//
// A CR as the very last unit of `data` in CrAndLf mode is ambiguous: the LF
// of a CRLF may simply not have arrived yet (a writer flushing "\r" and
// "\n" separately, or a block boundary while reading in chunks). Unless
// `endIsLineBoundary`, it is left in the remainder - otherwise the LF in the
// next chunk would end a second, spurious empty line (found while reading
// files in blocks for GUI phase 7, docs/Decisions.md #31).
template <typename OnLine>
std::size_t ScanLineBoundaries(const std::byte* data, std::size_t length, Encoding encoding, LineEndingMode mode,
                               bool endIsLineBoundary, OnLine&& onLine) {
    const std::size_t unit = CodeUnitSize(encoding);
    const std::size_t scanLimit = length - (length % unit);
    const bool checkLf = mode != LineEndingMode::Cr;
    const bool checkCr = mode != LineEndingMode::Lf;

    std::size_t lineStart = 0;
    if (unit == 1) {
        // [21] Ansatz 1: bei Byte-Kodierungen springt memchr von Zeilenende zu
        // Zeilenende - dieselben Entscheidungen wie die allgemeine Schleife
        // unten, nur ohne jedes Byte einzeln anzusehen.
        std::size_t nextLf = checkLf ? FindByte(data, 0, scanLimit, '\n') : scanLimit;
        std::size_t nextCr = checkCr ? FindByte(data, 0, scanLimit, '\r') : scanLimit;
        while (true) {
            if (checkLf && nextLf < lineStart) {
                nextLf = FindByte(data, lineStart, scanLimit, '\n');
            }
            if (checkCr && nextCr < lineStart) {
                nextCr = FindByte(data, lineStart, scanLimit, '\r');
            }
            const std::size_t pos = std::min(nextLf, nextCr);
            if (pos >= scanLimit) {
                break;
            }
            if (pos == nextLf) {
                std::size_t contentEnd = pos;
                LineEnd lineEnd = LineEnd::Lf;
                if (contentEnd >= lineStart + 1 && data[contentEnd - 1] == std::byte{'\r'}) {
                    contentEnd -= 1;
                    lineEnd = LineEnd::CrLf;
                }
                onLine(lineStart, contentEnd, lineEnd);
                lineStart = pos + 1;
                continue;
            }
            std::size_t afterTerminator = pos + 1;
            if (mode == LineEndingMode::CrAndLf && afterTerminator >= scanLimit && !endIsLineBoundary) {
                break;  // possibly the first half of a CRLF - see above.
            }
            LineEnd lineEnd = LineEnd::Cr;
            if (mode == LineEndingMode::CrAndLf && afterTerminator + 1 <= scanLimit &&
                data[afterTerminator] == std::byte{'\n'}) {
                afterTerminator += 1;
                lineEnd = LineEnd::CrLf;
            }
            onLine(lineStart, pos, lineEnd);
            lineStart = afterTerminator;
        }
        return lineStart;
    }

    std::size_t pos = 0;
    while (pos < scanLimit) {
        if (checkLf && IsLineFeedUnit(data + pos, encoding)) {
            std::size_t contentEnd = pos;
            LineEnd lineEnd = LineEnd::Lf;
            // A CR immediately preceding a triggering LF is always stripped,
            // regardless of mode - see LineEndingMode's comment.
            if (contentEnd >= lineStart + unit && IsCarriageReturnUnit(data + contentEnd - unit, encoding)) {
                contentEnd -= unit;
                lineEnd = LineEnd::CrLf;
            }
            onLine(lineStart, contentEnd, lineEnd);
            lineStart = pos + unit;
            pos = lineStart;
            continue;
        }
        if (checkCr && IsCarriageReturnUnit(data + pos, encoding)) {
            std::size_t afterTerminator = pos + unit;
            if (mode == LineEndingMode::CrAndLf && afterTerminator >= scanLimit && !endIsLineBoundary) {
                break;  // possibly the first half of a CRLF - see above.
            }
            // In CrAndLf mode, a following LF is part of the same CRLF
            // terminator, not a second (empty) line.
            LineEnd lineEnd = LineEnd::Cr;
            if (mode == LineEndingMode::CrAndLf && afterTerminator + unit <= scanLimit &&
                IsLineFeedUnit(data + afterTerminator, encoding)) {
                afterTerminator += unit;
                lineEnd = LineEnd::CrLf;
            }
            onLine(lineStart, pos, lineEnd);
            lineStart = afterTerminator;
            pos = lineStart;
            continue;
        }
        pos += unit;
    }
    return lineStart;
}

ScanResult FindLineBoundaries(const std::byte* data, std::size_t length, Encoding encoding,
                               LineEndingMode mode, bool endIsLineBoundary = false) {
    ScanResult result;
    result.remainderStart =
        ScanLineBoundaries(data, length, encoding, mode, endIsLineBoundary,
                           [&](std::size_t start, std::size_t end, LineEnd lineEnd) {
                               result.lines.push_back({start, end, lineEnd});
                           });
    return result;
}

// How many leading bytes of a buffer starting at `offset` must be skipped
// before real content begins - either because `offset` lands before
// `contentStartOffset` itself (the buffer still overlaps the BOM, e.g. a
// display window jumped to file offset 0 - those bytes must never leak into
// a line as content, regardless of encoding), or because it lands after it
// but not on a valid code-unit boundary of `encoding` (relevant only for
// multi-byte encodings - see docs/Decisions.md #12). 0 if neither applies.
std::size_t AlignmentSkip(std::int64_t offset, std::size_t contentStartOffset, std::size_t unit) {
    if (offset < static_cast<std::int64_t>(contentStartOffset)) {
        return static_cast<std::size_t>(static_cast<std::int64_t>(contentStartOffset) - offset);
    }
    if (unit <= 1) {
        return 0;
    }
    const std::int64_t relative = offset - static_cast<std::int64_t>(contentStartOffset);
    const std::size_t remainder = static_cast<std::size_t>(relative) % unit;
    return remainder == 0 ? 0 : unit - remainder;
}

}  // namespace

std::size_t CodeUnitSize(Encoding encoding) {
    switch (encoding) {
        case Encoding::Utf16LE:
        case Encoding::Utf16BE:
            return 2;
        case Encoding::Utf32LE:
        case Encoding::Utf32BE:
            return 4;
        default:
            return 1;
    }
}

const wchar_t* EncodingName(Encoding encoding) {
    switch (encoding) {
        case Encoding::Utf8: return L"UTF-8";
        case Encoding::Utf16LE: return L"UTF-16 LE";
        case Encoding::Utf16BE: return L"UTF-16 BE";
        case Encoding::Utf32LE: return L"UTF-32 LE";
        case Encoding::Utf32BE: return L"UTF-32 BE";
        case Encoding::Ansi: return L"ANSI";
    }
    return L"?";
}

std::wstring DescribeDecoderConfig(const DecoderConfig& config) {
    std::wstring text = EncodingName(config.encoding);
    if (config.encoding == Encoding::Ansi) {
        text += L" (code page " +
                (config.ansiCodePage == 0 ? L"system " + std::to_wstring(GetACP())
                                          : std::to_wstring(config.ansiCodePage)) +
                L")";
    }
    if (config.contentStartOffset > 0) {
        text += L", BOM " + std::to_wstring(config.contentStartOffset) + L" bytes";
    }
    switch (config.lineEndingMode) {
        case LineEndingMode::Lf: text += L", line end LF"; break;
        case LineEndingMode::Cr: text += L", line end CR"; break;
        case LineEndingMode::CrAndLf: text += L", line end CR/LF"; break;
    }
    return text;
}

DetectedEncoding DetectEncoding(const std::wstring& path, const EncodingConfig& config) {
    if (config.mode == EncodingConfig::Mode::Static) {
        return DetectedEncoding{config.staticEncoding, 0, L"fixed by configuration"};
    }

    FileWindow probe;
    if (probe.Open(path) && probe.SetWindow(0, kProbeSize) && probe.Size() > 0) {
        Encoding bomEncoding;
        std::size_t bomLength;
        if (TryDetectBom(probe.Data(), probe.Size(), bomEncoding, bomLength)) {
            return DetectedEncoding{bomEncoding, bomLength, L"byte order mark"};
        }
        if (LooksLikeValidUtf8(probe.Data(), probe.Size())) {
            return DetectedEncoding{Encoding::Utf8, 0, L"start of file is valid UTF-8"};
        }
        return DetectedEncoding{config.fallbackEncoding, 0, L"no BOM, not valid UTF-8: fallback"};
    }
    return DetectedEncoding{config.fallbackEncoding, 0, L"file empty or unreadable: fallback"};
}

DetectedEncoding RedetectEncodingOnRotation(const std::wstring& path, const EncodingConfig& config,
                                             Encoding previousEncoding) {
    if (config.mode == EncodingConfig::Mode::Static) {
        return DetectedEncoding{config.staticEncoding, 0, L"fixed by configuration"};
    }

    FileWindow probe;
    if (probe.Open(path) && probe.SetWindow(0, kProbeSize) && probe.Size() > 0) {
        Encoding bomEncoding;
        std::size_t bomLength;
        if (TryDetectBom(probe.Data(), probe.Size(), bomEncoding, bomLength)) {
            return DetectedEncoding{bomEncoding, bomLength, L"byte order mark"};
        }
    }
    // No BOM (or an unreadable/empty file) - keep the previous encoding
    // rather than re-running the heuristic or falling back; see
    // docs/Decisions.md #12.
    return DetectedEncoding{previousEncoding, 0, L"no BOM: previous encoding kept"};
}

void DecodeBytesToWide(const std::byte* data, std::size_t length, const DecoderConfig& config, std::wstring& out) {
    switch (config.encoding) {
        case Encoding::Utf8:
            DecodeUtf8(data, length, out);
            return;
        case Encoding::Utf16LE:
            DecodeUtf16(data, length, /*bigEndian=*/false, out);
            return;
        case Encoding::Utf16BE:
            DecodeUtf16(data, length, /*bigEndian=*/true, out);
            return;
        case Encoding::Utf32LE:
            DecodeUtf32(data, length, /*bigEndian=*/false, out);
            return;
        case Encoding::Utf32BE:
            DecodeUtf32(data, length, /*bigEndian=*/true, out);
            return;
        case Encoding::Ansi:
            DecodeAnsi(data, length, config.ansiCodePage, out);
            return;
    }
    out.clear();
}

std::wstring DecodeLineText(const TextLine& line, const DecoderConfig& config) {
    std::wstring text;
    DecodeBytesToWide(line.bytes.data(), line.bytes.size(), config, text);
    if (line.isLeftover) {
        text += L"...";
    } else if (line.isTruncated) {
        // Distinct from the plain "..." leftover marker: this line was
        // deliberately, permanently cut short by AVTail itself (see
        // TextLine::isTruncated) - a leftover is still growing and will
        // resolve on its own, a truncated line never will.
        text += L"...[gekuerzt]";
    }
    return text;
}

LineEnd DetectLineEnd(const std::byte* data, std::size_t length, const DecoderConfig& config) {
    const std::size_t unit = CodeUnitSize(config.encoding);
    if (length < unit) {
        return LineEnd::None;
    }
    const LineEndingMode mode = config.lineEndingMode;
    if (mode != LineEndingMode::Cr && IsLineFeedUnit(data, config.encoding)) {
        return LineEnd::Lf;
    }
    if (!IsCarriageReturnUnit(data, config.encoding)) {
        return LineEnd::None;
    }
    // Lf-Modus: ein CR zaehlt nur vor einem LF; Cr-Modus: ein LF danach
    // gehoert schon zur naechsten Zeile.
    const bool lfFollows = length >= 2 * unit && IsLineFeedUnit(data + unit, config.encoding);
    if (lfFollows && mode != LineEndingMode::Cr) {
        return LineEnd::CrLf;
    }
    return mode == LineEndingMode::Lf ? LineEnd::None : LineEnd::Cr;
}

std::vector<TextLine> DecodeWindowedLines(std::int64_t windowStartOffset, const std::byte* data,
                                           std::size_t length, const DecoderConfig& config,
                                           bool endIsLineBoundary) {
    const std::size_t unit = CodeUnitSize(config.encoding);
    const std::size_t skip = AlignmentSkip(windowStartOffset, config.contentStartOffset, unit);
    if (skip >= length) {
        return {};
    }
    const std::byte* alignedData = data + skip;
    const std::size_t alignedLength = length - skip;
    const std::int64_t alignedStart = windowStartOffset + static_cast<std::int64_t>(skip);

    const ScanResult scan = FindLineBoundaries(alignedData, alignedLength, config.encoding,
                                                config.lineEndingMode, endIsLineBoundary);

    // Not a confirmed real line start unless this window happens to begin
    // exactly at the file's actual content start - so the first found line
    // (a fragment of one we cannot see the start of) is dropped, same as
    // the trailing remainder (see this function's header comment).
    const bool dropFirst = alignedStart != static_cast<std::int64_t>(config.contentStartOffset);

    std::vector<TextLine> result;
    result.reserve(scan.lines.size());
    for (std::size_t i = 0; i < scan.lines.size(); ++i) {
        if (i == 0 && dropFirst) {
            continue;
        }
        const LineBoundary& boundary = scan.lines[i];
        TextLine line;
        line.fileOffset = alignedStart + static_cast<std::int64_t>(boundary.contentStart);
        line.bytes.assign(alignedData + boundary.contentStart, alignedData + boundary.contentEnd);
        line.lineEnd = boundary.lineEnd;
        result.push_back(std::move(line));
    }
    return result;
}

LineStartScan FindLineStarts(std::int64_t windowStartOffset, const std::byte* data, std::size_t length,
                             const DecoderConfig& config, bool startIsLineBoundary, bool endIsLineBoundary) {
    LineStartScan result;
    const std::size_t unit = CodeUnitSize(config.encoding);
    const std::size_t skip = AlignmentSkip(windowStartOffset, config.contentStartOffset, unit);
    const std::int64_t alignedStart = windowStartOffset + static_cast<std::int64_t>(skip);
    result.remainderStart = windowStartOffset + static_cast<std::int64_t>(length);
    if (skip >= length) {
        return result;
    }
    const ScanResult scan =
        FindLineBoundaries(data + skip, length - skip, config.encoding, config.lineEndingMode, endIsLineBoundary);
    const bool dropFirst = !startIsLineBoundary && alignedStart != static_cast<std::int64_t>(config.contentStartOffset);
    result.lineStarts.reserve(scan.lines.size());
    for (std::size_t i = dropFirst ? 1 : 0; i < scan.lines.size(); ++i) {
        result.lineStarts.push_back(alignedStart + static_cast<std::int64_t>(scan.lines[i].contentStart));
    }
    result.remainderStart = alignedStart + static_cast<std::int64_t>(scan.remainderStart);
    return result;
}

StreamingTextDecoder::StreamingTextDecoder(DecoderConfig config, std::size_t maxLineBytes)
    // Clamped to at least 1: Feed()'s truncation loop advances by exactly
    // maxLineBytes_ bytes each iteration, so a caller-supplied 0 would spin
    // forever making no progress instead of enforcing "no cap at all" (which
    // is not an option this class offers - see kDefaultMaxLineBytes's
    // comment on why a bound always applies).
    : config_(config), maxLineBytes_(std::max<std::size_t>(maxLineBytes, 1)) {}

bool StreamingTextDecoder::ReconcileOffset(std::int64_t& fileOffset, const std::byte*& data, std::size_t& length) {
    const std::int64_t nextExpected = pendingStartOffset_ + static_cast<std::int64_t>(pendingBytes_.size());
    if (fileOffset > nextExpected) {
        // A gap - should not happen given FileWatchHandler's gap-free
        // design (docs/Decisions.md #11/#12), but recover rather than stay
        // mis-aligned forever: the pending leftover can never be completed
        // now, so drop it and start fresh here.
        pendingBytes_.clear();
        pendingStartOffset_ = fileOffset;
        aligned_ = false;
        // Resuming at an arbitrary, unverified offset - same reasoning as
        // Reset(), see discardLeadingFragment_'s declaration. Recomputed for
        // real once alignment completes below.
        discardLeadingFragment_ = false;
    } else if (fileOffset < nextExpected) {
        // Overlap with what has already been processed - the common case
        // for an ordinary (non-rapid-growth) follow update, whose window is
        // almost entirely a repeat of the previous one (docs/Decisions.md
        // #12). Only the genuinely new tail beyond nextExpected matters.
        const std::int64_t skip = nextExpected - fileOffset;
        if (skip >= static_cast<std::int64_t>(length)) {
            return false;  // entirely within what has already been processed.
        }
        data += skip;
        length -= static_cast<std::size_t>(skip);
        fileOffset = nextExpected;
    }

    return true;
}

std::vector<TextLine> StreamingTextDecoder::Feed(std::int64_t fileOffset, const std::byte* data,
                                                  std::size_t length) {
    if (!ReconcileOffset(fileOffset, data, length)) {
        return {};
    }

    if (pendingBytes_.empty()) {
        pendingStartOffset_ = fileOffset;
    }
    pendingBytes_.insert(pendingBytes_.end(), data, data + length);

    const std::size_t unit = CodeUnitSize(config_.encoding);
    if (!aligned_) {
        const std::size_t skip = AlignmentSkip(pendingStartOffset_, config_.contentStartOffset, unit);
        if (skip > pendingBytes_.size()) {
            return {};  // not enough bytes yet even to reach a code-unit boundary.
        }
        pendingBytes_.erase(pendingBytes_.begin(), pendingBytes_.begin() + static_cast<std::ptrdiff_t>(skip));
        pendingStartOffset_ += static_cast<std::int64_t>(skip);
        aligned_ = true;
        // Decided exactly once per Reset()/gap-recovery cycle, right here -
        // not in Reset() itself - because AlignmentSkip() may have just
        // moved pendingStartOffset_ forward (past a BOM/stray partial code
        // unit) onto exactly config_.contentStartOffset, which makes this a
        // genuinely confirmed line start even though the original Reset()
        // base offset was not (e.g. a display window jumped to file offset
        // 0 ahead of a multi-byte BOM). See class comment / the field's
        // declaration in the header.
        discardLeadingFragment_ = pendingStartOffset_ != static_cast<std::int64_t>(config_.contentStartOffset);
    }

    const ScanResult scan =
        FindLineBoundaries(pendingBytes_.data(), pendingBytes_.size(), config_.encoding, config_.lineEndingMode);

    std::vector<TextLine> result;
    result.reserve(scan.lines.size());
    for (std::size_t i = 0; i < scan.lines.size(); ++i) {
        if (i == 0 && discardLeadingFragment_) {
            // The unconfirmed leading fragment (see class comment) - its
            // bytes are still consumed normally below (pendingStartOffset_
            // advances past it via scan.remainderStart exactly as if it had
            // been reported), only the line itself is not handed back.
            discardLeadingFragment_ = false;
            continue;
        }
        const LineBoundary& boundary = scan.lines[i];
        TextLine line;
        line.fileOffset = pendingStartOffset_ + static_cast<std::int64_t>(boundary.contentStart);
        line.bytes.assign(pendingBytes_.begin() + static_cast<std::ptrdiff_t>(boundary.contentStart),
                           pendingBytes_.begin() + static_cast<std::ptrdiff_t>(boundary.contentEnd));
        line.lineEnd = boundary.lineEnd;
        maxObservedLineBytes_ = std::max<std::int64_t>(maxObservedLineBytes_,
                                                          static_cast<std::int64_t>(line.bytes.size()));
        result.push_back(std::move(line));
    }

    pendingBytes_.erase(pendingBytes_.begin(),
                         pendingBytes_.begin() + static_cast<std::ptrdiff_t>(scan.remainderStart));
    pendingStartOffset_ += static_cast<std::int64_t>(scan.remainderStart);

    if (!result.empty()) {
        // At least one genuine, terminator-bounded line completed this call
        // (or was correctly discarded as a leading fragment, in which case
        // this branch is not reached for it - only real completions land in
        // `result`) - whatever remains in pendingBytes_ now is the START of
        // a fresh line, never a continuation of a previously truncated one.
        currentLineTruncated_ = false;
    }

    // docs/Decisions.md #17 - "Robustheit bei extrem langen Zeilen": bound
    // how large an in-progress, still-unterminated line's accumulation may
    // grow. A runaway writer that never emits a line break (or a binary
    // file mistakenly opened as text) must never be allowed to grow
    // pendingBytes_ without limit - this is an explicit memory-safety
    // requirement ("AVTail darf auf keinen Fall Speicher akkumulieren" - an
    // unattended-production-system concern, not just a display-quality
    // one), so it is enforced as a genuine loop rather than a single check:
    // a single Feed() call is normally bounded by the caller's own chunk
    // size (at most one follow window's worth, e.g. 1 MiB - see
    // FileWatchHandler), but nothing in this class's own contract requires
    // that, and a hard bound must hold regardless of how a caller chunks
    // its input, not just for the one call pattern this codebase happens
    // to use today.
    while (pendingBytes_.size() > maxLineBytes_) {
        if (!discardLeadingFragment_) {
            // A confirmed line start, just one that has grown too large -
            // cut it here as a genuine (if incomplete) TextLine rather than
            // silently dropping it like an unconfirmed leading fragment:
            // the content is real and worth showing, marked isTruncated so
            // a renderer/DecodeLineText() can say so - it simply never got
            // a terminator within the size budget (yet - if the underlying
            // line eventually does terminate, IsCurrentLineTruncated()
            // clears above and a normal, non-truncated TextLine follows).
            // Exactly maxLineBytes_ bytes, never more, regardless of how
            // much overshoot triggered this iteration - see
            // IsCurrentLineTruncated()'s header comment.
            TextLine truncated;
            truncated.fileOffset = pendingStartOffset_;
            truncated.bytes.assign(pendingBytes_.begin(),
                                    pendingBytes_.begin() + static_cast<std::ptrdiff_t>(maxLineBytes_));
            truncated.isTruncated = true;
            maxObservedLineBytes_ =
                std::max<std::int64_t>(maxObservedLineBytes_, static_cast<std::int64_t>(truncated.bytes.size()));
            result.push_back(std::move(truncated));
            currentLineTruncated_ = true;
        }
        // Either way (reported as a truncated line, or silently dropped as
        // an oversized unconfirmed fragment) - advance past exactly
        // maxLineBytes_ bytes and loop again if that still was not enough.
        // For the discardLeadingFragment_ case this also means there is no
        // point ever accumulating megabytes of a fragment that was always
        // going to be dropped once a real boundary is found - discarding it
        // in maxLineBytes_-sized pieces instead of one single (unbounded)
        // piece is exactly what keeps memory bounded here too.
        pendingBytes_.erase(pendingBytes_.begin(),
                             pendingBytes_.begin() + static_cast<std::ptrdiff_t>(maxLineBytes_));
        pendingStartOffset_ += static_cast<std::int64_t>(maxLineBytes_);
    }

    return result;
}

void StreamingTextDecoder::ScanLines(std::int64_t fileOffset, const std::byte* data, std::size_t length,
                                     const std::function<void(const TextLineView&)>& visitor) {
    if (!ReconcileOffset(fileOffset, data, length)) {
        return;
    }
    const std::size_t unit = CodeUnitSize(config_.encoding);
    const bool checkLf = config_.lineEndingMode != LineEndingMode::Cr;
    const bool checkCr = config_.lineEndingMode != LineEndingMode::Lf;

    // Wie Feed(): die erste gefundene Zeile eines unbestaetigten Anfangs
    // wird verworfen; "reported" entspricht dort `!result.empty()`.
    bool reported = false;
    auto emit = [&](std::int64_t offset, const std::byte* bytes, std::size_t count, LineEnd lineEnd) {
        if (discardLeadingFragment_) {
            discardLeadingFragment_ = false;
            return;
        }
        maxObservedLineBytes_ = std::max<std::int64_t>(maxObservedLineBytes_, static_cast<std::int64_t>(count));
        reported = true;
        visitor(TextLineView{offset, bytes, count, false, lineEnd});
    };
    // Zerlegt pendingBytes_ wie Feed() und behaelt den Rest.
    auto scanPending = [&](bool endIsLineBoundary) {
        const std::size_t remainder = ScanLineBoundaries(
            pendingBytes_.data(), pendingBytes_.size(), config_.encoding, config_.lineEndingMode, endIsLineBoundary,
            [&](std::size_t start, std::size_t end, LineEnd lineEnd) {
                emit(pendingStartOffset_ + static_cast<std::int64_t>(start), pendingBytes_.data() + start, end - start,
                     lineEnd);
            });
        pendingBytes_.erase(pendingBytes_.begin(), pendingBytes_.begin() + static_cast<std::ptrdiff_t>(remainder));
        pendingStartOffset_ += static_cast<std::int64_t>(remainder);
    };

    std::size_t consumed = 0;  // Bytes von `data`, die schon verarbeitet sind.
    if (!aligned_) {
        // Erster Block nach Reset()/Luecke: wie Feed() komplett ueber
        // pendingBytes_ (Ausrichtung, BOM) - kommt je Durchlauf einmal vor.
        if (pendingBytes_.empty()) {
            pendingStartOffset_ = fileOffset;
        }
        pendingBytes_.insert(pendingBytes_.end(), data, data + length);
        consumed = length;
        const std::size_t skip = AlignmentSkip(pendingStartOffset_, config_.contentStartOffset, unit);
        if (skip > pendingBytes_.size()) {
            return;  // not enough bytes yet even to reach a code-unit boundary (Feed(): kein Kuerzen).
        }
        pendingBytes_.erase(pendingBytes_.begin(), pendingBytes_.begin() + static_cast<std::ptrdiff_t>(skip));
        pendingStartOffset_ += static_cast<std::int64_t>(skip);
        aligned_ = true;
        discardLeadingFragment_ = pendingStartOffset_ != static_cast<std::int64_t>(config_.contentStartOffset);
        scanPending(false);
    } else if (!pendingBytes_.empty()) {
        // Die angefangene Zeile vom letzten Mal: nur bis zu ihrem Ende aus
        // `data` anhaengen. Gesucht wird auf Code-Einheiten, gezaehlt ab dem
        // Anfang von pendingBytes_ (wie Feed() es ueber den ganzen Puffer tut).
        std::size_t take = length;
        bool endIsLineBoundary = false;
        const std::size_t pendingSize = pendingBytes_.size();
        for (std::size_t i = (unit - pendingSize % unit) % unit; i + unit <= length; i += unit) {
            if (checkLf && IsLineFeedUnit(data + i, config_.encoding)) {
                take = i + unit;
                break;
            }
            if (checkCr && IsCarriageReturnUnit(data + i, config_.encoding)) {
                if (config_.lineEndingMode != LineEndingMode::CrAndLf) {
                    take = i + unit;
                } else if (i + 2 * unit <= length) {
                    // CR/LF zusammen; ein CR ohne folgendes LF endet die Zeile
                    // (die naechste Einheit ist bekannt, also kein halbes CR/LF).
                    if (IsLineFeedUnit(data + i + unit, config_.encoding)) {
                        take = i + 2 * unit;
                    } else {
                        take = i + unit;
                        endIsLineBoundary = true;
                    }
                }
                // Sonst: CR als letzte Einheit des Blocks - alles nehmen, der
                // Scan haelt es wie Feed() zurueck.
                break;
            }
        }
        pendingBytes_.insert(pendingBytes_.end(), data, data + take);
        consumed = take;
        scanPending(endIsLineBoundary);
        if (consumed < length && !pendingBytes_.empty()) {
            // Sollte nicht vorkommen (die Zeile endete mit `take`) - dann eben
            // wie Feed(): den Rest anhaengen und weiter ueber pendingBytes_.
            pendingBytes_.insert(pendingBytes_.end(), data + consumed, data + length);
            consumed = length;
            scanPending(false);
        }
    }

    if (consumed < length) {
        // Ab einem Zeilenanfang: Zeilen direkt als Ansicht auf `data`.
        const std::byte* base = data + consumed;
        const std::size_t count = length - consumed;
        const std::int64_t baseOffset = fileOffset + static_cast<std::int64_t>(consumed);
        const std::size_t remainder =
            ScanLineBoundaries(base, count, config_.encoding, config_.lineEndingMode, false,
                               [&](std::size_t start, std::size_t end, LineEnd lineEnd) {
                                   emit(baseOffset + static_cast<std::int64_t>(start), base + start, end - start,
                                        lineEnd);
                               });
        pendingStartOffset_ = baseOffset + static_cast<std::int64_t>(remainder);
        pendingBytes_.assign(base + remainder, base + count);
    }

    if (reported) {
        currentLineTruncated_ = false;  // siehe Feed().
    }
    // Wie Feed(): eine zu lange angefangene Zeile zerteilen (docs/Decisions.md #17).
    while (pendingBytes_.size() > maxLineBytes_) {
        if (!discardLeadingFragment_) {
            maxObservedLineBytes_ =
                std::max<std::int64_t>(maxObservedLineBytes_, static_cast<std::int64_t>(maxLineBytes_));
            visitor(TextLineView{pendingStartOffset_, pendingBytes_.data(), maxLineBytes_, true});
            currentLineTruncated_ = true;
        }
        pendingBytes_.erase(pendingBytes_.begin(),
                             pendingBytes_.begin() + static_cast<std::ptrdiff_t>(maxLineBytes_));
        pendingStartOffset_ += static_cast<std::int64_t>(maxLineBytes_);
    }
}

std::optional<TextLine> StreamingTextDecoder::PendingLeftover() const {
    // While discardLeadingFragment_ is still set, pendingBytes_ (if any) is
    // an unconfirmed leading fragment, not a genuine in-progress trailing
    // line - reporting it as a leftover would display the same missing-
    // beginning content this whole mechanism exists to suppress, just via
    // PendingLeftover() instead of Feed()'s return value. This matters in
    // particular for a follow window whose very first line is still being
    // written (no terminator seen at all yet): without this check it would
    // otherwise show up immediately as a "live" leftover line.
    if (pendingBytes_.empty() || discardLeadingFragment_) {
        return std::nullopt;
    }
    TextLine line;
    line.fileOffset = pendingStartOffset_;
    line.bytes = pendingBytes_;
    // A trailing CR left pending by FindLineBoundaries() (possibly half of a
    // CRLF) is a terminator, not content - not shown.
    const std::size_t unit = CodeUnitSize(config_.encoding);
    if (config_.lineEndingMode == LineEndingMode::CrAndLf && line.bytes.size() >= unit &&
        IsCarriageReturnUnit(line.bytes.data() + line.bytes.size() - unit, config_.encoding)) {
        line.bytes.resize(line.bytes.size() - unit);
    }
    line.isLeftover = true;
    return line;
}

void StreamingTextDecoder::Reset(std::int64_t newBaseOffset, DecoderConfig newConfig) {
    config_ = newConfig;
    pendingBytes_.clear();
    pendingStartOffset_ = newBaseOffset;
    aligned_ = false;
    // Recomputed for real once alignment completes in Feed() - see that
    // field's declaration in the header for why it cannot be decided here.
    discardLeadingFragment_ = false;
    // See Reset()'s header comment on why this resets too (Loaded/Rotated/
    // TruncatedInPlace are a fresh file as far as this decoder is
    // concerned; an encoding-only change resets it purely for simplicity).
    currentLineTruncated_ = false;
    maxObservedLineBytes_ = 0;
}

}  // namespace avtail
