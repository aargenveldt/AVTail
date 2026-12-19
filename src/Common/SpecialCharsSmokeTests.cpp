// [24] Anzeige von Steuerzeichen: Klassifizierung, Kuerzel, Ersatzzeichen.
#include <string>
#include <vector>

#include "SmokeTests.h"
#include "SpecialChars.h"
#include "TextDecoder.h"

namespace avtail {

namespace {

using namespace specialchars;

bool Check(std::vector<std::wstring>& log, const wchar_t* what, bool ok) {
    if (!ok) {
        log.push_back(std::wstring(L"  FAIL ") + what);
    }
    return ok;
}

bool Expect(std::vector<std::wstring>& log, const std::wstring& what, const std::wstring& actual,
            const std::wstring& expected) {
    if (actual == expected) {
        return true;
    }
    log.push_back(L"  FAIL " + what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    return false;
}

bool CheckLabel(std::vector<std::wstring>& log, char32_t cp, const wchar_t* expected) {
    const std::wstring actual = Label(cp);
    if (actual == expected) {
        return true;
    }
    log.push_back(L"  FAIL label of U+" + std::to_wstring(static_cast<unsigned>(cp)) + L": got \"" + actual +
                  L"\", expected \"" + expected + L"\"");
    return false;
}

}  // namespace

bool RunSpecialCharsSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[SpecialChars]");
    bool ok = true;

    // Klassifizierung und Bereichsgrenzen.
    ok &= Check(log, L"tab", Classify(0x09) == Kind::Tab);
    ok &= Check(log, L"NUL control", Classify(0x00) == Kind::Control);
    ok &= Check(log, L"US control", Classify(0x1F) == Kind::Control);
    ok &= Check(log, L"space normal", Classify(0x20) == Kind::None);
    ok &= Check(log, L"tilde normal", Classify(0x7E) == Kind::None);
    ok &= Check(log, L"DEL control", Classify(0x7F) == Kind::Control);
    ok &= Check(log, L"PAD control", Classify(0x80) == Kind::Control);
    ok &= Check(log, L"APC control", Classify(0x9F) == Kind::Control);
    ok &= Check(log, L"NBSP normal", Classify(0xA0) == Kind::None);
    ok &= Check(log, L"SHY format", Classify(0xAD) == Kind::Format);
    ok &= Check(log, L"RLO format", Classify(0x202E) == Kind::Format);
    ok &= Check(log, L"U+2062 format", Classify(0x2062) == Kind::Format);
    ok &= Check(log, L"U+2065 normal", Classify(0x2065) == Kind::None);
    ok &= Check(log, L"BOM format", Classify(0xFEFF) == Kind::Format);
    ok &= Check(log, L"VS16 normal", Classify(0xFE0F) == Kind::None);
    ok &= Check(log, L"VS17 normal", Classify(0xE0100) == Kind::None);
    ok &= Check(log, L"tag A format", Classify(0xE0041) == Kind::Format);
    ok &= Check(log, L"U+E0080 normal", Classify(0xE0080) == Kind::None);

    // Kuerzel.
    ok &= CheckLabel(log, 0x00, L"NUL");
    ok &= CheckLabel(log, 0x0A, L"LF");
    ok &= CheckLabel(log, 0x0D, L"CR");
    ok &= CheckLabel(log, 0x1B, L"ESC");
    ok &= CheckLabel(log, 0x1F, L"US");
    ok &= CheckLabel(log, 0x7F, L"DEL");
    ok &= CheckLabel(log, 0x85, L"NEL");
    ok &= CheckLabel(log, 0x9B, L"CSI");
    ok &= CheckLabel(log, 0x9F, L"APC");
    ok &= CheckLabel(log, 0x202E, L"RLO");
    ok &= CheckLabel(log, 0x200B, L"ZWSP");
    ok &= CheckLabel(log, 0xFEFF, L"BOM");
    ok &= CheckLabel(log, 0x2063, L"U+2063");
    ok &= CheckLabel(log, 0xE0041, L"TAG A");
    ok &= CheckLabel(log, 0xE007F, L"TAG END");
    ok &= CheckLabel(log, 0xE0001, L"U+E0001");

    // At()/FindFirst() je Modus.
    const Options abbreviation{Mode::Abbreviation, true};
    const Options noFormat{Mode::Abbreviation, false};
    const Options off{Mode::Off, true};
    const std::wstring text = L"a\x1B[0m\tb\u202Ec\U000E0041d";
    ok &= Check(log, L"ESC found", FindFirst(text.c_str(), text.size(), 0, abbreviation) == 1);
    ok &= Check(log, L"tab next", FindFirst(text.c_str(), text.size(), 2, abbreviation) == 5);
    ok &= Check(log, L"RLO next", FindFirst(text.c_str(), text.size(), 6, abbreviation) == 7);
    ok &= Check(log, L"tag next", FindFirst(text.c_str(), text.size(), 8, abbreviation) == 9);
    ok &= Check(log, L"tag units", At(text.c_str(), text.size(), 9, abbreviation).units == 2);
    ok &= Check(log, L"tag cp", At(text.c_str(), text.size(), 9, abbreviation).cp == 0xE0041);
    ok &= Check(log, L"end", FindFirst(text.c_str(), text.size(), 11, abbreviation) == text.size());
    ok &= Check(log, L"no format: RLO skipped", FindFirst(text.c_str(), text.size(), 6, noFormat) == text.size());
    ok &= Check(log, L"off: only tab", FindFirst(text.c_str(), text.size(), 0, off) == 5);
    ok &= Check(log, L"off: ESC normal", At(text.c_str(), text.size(), 1, off).kind == Kind::None);
    const std::wstring lone = L"x\xDB40";  // halbes Ersatzpaar am Ende.
    ok &= Check(log, L"lone surrogate normal", FindFirst(lone.c_str(), lone.size(), 0, abbreviation) == lone.size());
    const std::wstring emoji = L"\u2764\uFE0F";
    ok &= Check(log, L"VS16 not special", FindFirst(emoji.c_str(), emoji.size(), 0, abbreviation) == emoji.size());

    // Ersatzzeichen.
    ok &= Check(log, L"default replacement valid", IsValidReplacement(kDefaultReplacement));
    ok &= Check(log, L"'?' valid", IsValidReplacement(L"?"));
    ok &= Check(log, L"emoji valid", IsValidReplacement(L"\U0001F600"));
    ok &= Check(log, L"empty invalid", !IsValidReplacement(L""));
    ok &= Check(log, L"two chars invalid", !IsValidReplacement(L"ab"));
    ok &= Check(log, L"space invalid", !IsValidReplacement(L" "));
    ok &= Check(log, L"NBSP invalid", !IsValidReplacement(L"\u00A0"));
    ok &= Check(log, L"ESC invalid", !IsValidReplacement(L"\x1B"));
    ok &= Check(log, L"ZWSP invalid", !IsValidReplacement(L"\u200B"));
    ok &= Check(log, L"lone surrogate invalid", !IsValidReplacement(L"\xD83D"));

    // [24] Phase 3: Art des Zeilenendes aus dem Scanner, je Kodierung,
    // Modus und Weg (Fenster, Feed, ScanLines).
    auto encode = [](const std::string& ascii, Encoding encoding) {
        std::vector<std::byte> bytes;
        for (char ch : ascii) {
            const auto b = static_cast<std::byte>(ch);
            switch (encoding) {
                case Encoding::Utf16LE: bytes.insert(bytes.end(), {b, std::byte{0}}); break;
                case Encoding::Utf16BE: bytes.insert(bytes.end(), {std::byte{0}, b}); break;
                case Encoding::Utf32LE:
                    bytes.insert(bytes.end(), {b, std::byte{0}, std::byte{0}, std::byte{0}});
                    break;
                default: bytes.push_back(b); break;
            }
        }
        return bytes;
    };
    auto ends = [](const std::vector<LineEnd>& list) {
        std::wstring text;
        for (LineEnd end : list) {
            text += end == LineEnd::Lf ? L"L" : end == LineEnd::Cr ? L"C" : end == LineEnd::CrLf ? L"W" : L"-";
        }
        return text;
    };
    const std::string sample = "a\r\nb\nc\rd\r\n";
    struct Case {
        LineEndingMode mode;
        const wchar_t* expected;
    };
    // Lf-Modus: ein CR vor dem LF gehoert dazu, ein einzelnes CR ist Inhalt.
    const Case cases[] = {{LineEndingMode::CrAndLf, L"WLCW"}, {LineEndingMode::Lf, L"WLW"}, {LineEndingMode::Cr, L"CCC"}};
    for (Encoding encoding : {Encoding::Utf8, Encoding::Utf16LE, Encoding::Utf16BE, Encoding::Utf32LE}) {
        const std::vector<std::byte> bytes = encode(sample, encoding);
        for (const Case& c : cases) {
            DecoderConfig config;
            config.encoding = encoding;
            config.lineEndingMode = c.mode;
            const std::wstring name = std::wstring(L"line ends ") + EncodingName(encoding) + L" mode " +
                                      std::to_wstring(static_cast<int>(c.mode));
            std::vector<LineEnd> windowed;
            for (const TextLine& line : DecodeWindowedLines(0, bytes.data(), bytes.size(), config, true)) {
                windowed.push_back(line.lineEnd);
            }
            ok &= Expect(log, name + L" window", ends(windowed), c.expected);
            StreamingTextDecoder fed(config, 1 << 20);
            std::vector<LineEnd> streamed;
            for (const TextLine& line : fed.Feed(0, bytes.data(), bytes.size())) {
                streamed.push_back(line.lineEnd);
            }
            // Feed() haelt ein CR am Ende zurueck (halbes CR/LF?) - nur im Cr-Modus nicht.
            ok &= Expect(log, name + L" feed", ends(streamed), c.expected);
            StreamingTextDecoder scanned(config, 1 << 20);
            std::vector<LineEnd> viewed;
            scanned.ScanLines(0, bytes.data(), bytes.size(), [&](const TextLineView& line) { viewed.push_back(line.lineEnd); });
            ok &= Expect(log, name + L" scan", ends(viewed), c.expected);
        }
    }

    // [24] Phase 6: Tabstopps.
    ok &= Check(log, L"tab stop from 0", TabStopWidth(0, 32) == 32);
    ok &= Check(log, L"tab stop mid", TabStopWidth(10, 32) == 22);
    ok &= Check(log, L"tab stop on stop = next", TabStopWidth(32, 32) == 32);
    ok &= Check(log, L"tab stop just before", TabStopWidth(63, 32) == 1);
    ok &= Check(log, L"tab stop raster 0", TabStopWidth(5, 0) == 0);
    ok &= Check(log, L"tab stop negative x", TabStopWidth(-4, 8) == 8);

    // [24] Phase 4: DetectLineEnd() - dieselben Regeln wie der Scanner.
    {
        DecoderConfig config;
        auto detect = [&](const std::string& ascii, Encoding encoding, LineEndingMode mode) {
            config.encoding = encoding;
            config.lineEndingMode = mode;
            const std::vector<std::byte> bytes = encode(ascii, encoding);
            return ends({DetectLineEnd(bytes.data(), bytes.size(), config)});
        };
        for (Encoding encoding : {Encoding::Utf8, Encoding::Utf16LE, Encoding::Utf16BE, Encoding::Utf32LE}) {
            const std::wstring name = std::wstring(L"detect ") + EncodingName(encoding);
            std::wstring got;
            for (LineEndingMode mode : {LineEndingMode::CrAndLf, LineEndingMode::Lf, LineEndingMode::Cr}) {
                got += detect("\r\nx", encoding, mode) + detect("\nx", encoding, mode) + detect("\rx", encoding, mode) +
                       detect("\r", encoding, mode) + detect("x", encoding, mode) + detect("", encoding, mode) + L"|";
            }
            ok &= Expect(log, name, got, L"WLCC--|WL----|C-CC--|");
        }
    }

    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
