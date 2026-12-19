// [24] Anzeige von Steuerzeichen: Klassifizierung, Kuerzel, Ersatzzeichen.
#include <string>
#include <vector>

#include "SmokeTests.h"
#include "SpecialChars.h"

namespace avtail {

namespace {

using namespace specialchars;

bool Check(std::vector<std::wstring>& log, const wchar_t* what, bool ok) {
    if (!ok) {
        log.push_back(std::wstring(L"  FAIL ") + what);
    }
    return ok;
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

    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
