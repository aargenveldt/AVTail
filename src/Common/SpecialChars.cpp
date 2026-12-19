#include "SpecialChars.h"

#include <cwchar>

namespace avtail {

namespace specialchars {

namespace {

constexpr const wchar_t* kC0[32] = {
    L"NUL", L"SOH", L"STX", L"ETX", L"EOT", L"ENQ", L"ACK", L"BEL", L"BS",  L"HT",  L"LF",
    L"VT",  L"FF",  L"CR",  L"SO",  L"SI",  L"DLE", L"DC1", L"DC2", L"DC3", L"DC4", L"NAK",
    L"SYN", L"ETB", L"CAN", L"EM",  L"SUB", L"ESC", L"FS",  L"GS",  L"RS",  L"US",
};

constexpr const wchar_t* kC1[32] = {
    L"PAD", L"HOP", L"BPH", L"NBH", L"IND", L"NEL", L"SSA", L"ESA", L"HTS", L"HTJ", L"VTS",
    L"PLD", L"PLU", L"RI",  L"SS2", L"SS3", L"DCS", L"PU1", L"PU2", L"STS", L"CCH", L"MW",
    L"SPA", L"EPA", L"SOS", L"SGCI", L"SCI", L"CSI", L"ST", L"OSC", L"PM",  L"APC",
};

struct Named {
    char32_t cp;
    const wchar_t* label;
};

// Unsichtbare Unicode-Zeichen mit eigenem Kuerzel ([24] "Erfasste Zeichen").
constexpr Named kFormat[] = {
    {0x00AD, L"SHY"},  {0x061C, L"ALM"},  {0x180E, L"MVS"},  {0x200B, L"ZWSP"}, {0x200C, L"ZWNJ"},
    {0x200D, L"ZWJ"},  {0x200E, L"LRM"},  {0x200F, L"RLM"},  {0x2028, L"LS"},   {0x2029, L"PS"},
    {0x202A, L"LRE"},  {0x202B, L"RLE"},  {0x202C, L"PDF"},  {0x202D, L"LRO"},  {0x202E, L"RLO"},
    {0x2060, L"WJ"},   {0x2066, L"LRI"},  {0x2067, L"RLI"},  {0x2068, L"FSI"},  {0x2069, L"PDI"},
    {0xFEFF, L"BOM"},
};

bool IsFormat(char32_t cp) {
    for (const Named& named : kFormat) {
        if (named.cp == cp) {
            return true;
        }
    }
    return (cp >= 0x2061 && cp <= 0x2064) || (cp >= 0xFFF9 && cp <= 0xFFFB) || (cp >= 0xE0000 && cp <= 0xE007F);
}

// Kann ein UTF-16-Wert Anfang eines Sonderzeichens sein? Grobe, schnelle
// Vorpruefung fuer FindFirst() - At() entscheidet genau.
bool MaybeSpecial(wchar_t c) {
    if (c < 0x20 || (c >= 0x7F && c <= 0x9F)) {
        return true;
    }
    if (c < 0x00AD) {
        return false;
    }
    return c == 0x00AD || c == 0x061C || c == 0x180E || (c >= 0x200B && c <= 0x200F) ||
           (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x2069) || c == 0xFEFF ||
           (c >= 0xFFF9 && c <= 0xFFFB) || c == 0xDB40;  // 0xDB40: hohe Haelfte der Tag-Zeichen.
}

std::wstring Hex(char32_t cp) {
    wchar_t buffer[16]{};
    swprintf_s(buffer, cp > 0xFFFF ? L"U+%05X" : L"U+%04X", static_cast<unsigned>(cp));
    return buffer;
}

}  // namespace

Kind Classify(char32_t cp) {
    if (cp == 0x09) {
        return Kind::Tab;
    }
    if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F)) {
        return Kind::Control;
    }
    return IsFormat(cp) ? Kind::Format : Kind::None;
}

std::wstring Label(char32_t cp) {
    if (cp < 0x20) {
        return kC0[cp];
    }
    if (cp == 0x7F) {
        return L"DEL";
    }
    if (cp >= 0x80 && cp <= 0x9F) {
        return kC1[cp - 0x80];
    }
    for (const Named& named : kFormat) {
        if (named.cp == cp) {
            return named.label;
        }
    }
    if (cp == 0xE007F) {
        return L"TAG END";
    }
    if (cp >= 0xE0020 && cp <= 0xE007E) {
        return std::wstring(L"TAG ") + static_cast<wchar_t>(cp - 0xE0000);
    }
    return Hex(cp);
}

Hit At(const wchar_t* text, std::size_t count, std::size_t i, const Options& options) {
    Hit hit;
    if (i >= count) {
        return hit;
    }
    const wchar_t c = text[i];
    char32_t cp = c;
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < count && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF) {
        cp = 0x10000 + ((static_cast<char32_t>(c) - 0xD800) << 10) + (static_cast<char32_t>(text[i + 1]) - 0xDC00);
        hit.units = 2;
    }
    const Kind kind = Classify(cp);
    hit.cp = cp;
    if (kind == Kind::Tab || (options.mode != Mode::Off && (kind == Kind::Control ||
                                                            (kind == Kind::Format && options.formatChars)))) {
        hit.kind = kind;
    }
    return hit;
}

std::size_t FindFirst(const wchar_t* text, std::size_t count, std::size_t from, const Options& options) {
    if (options.mode == Mode::Off) {
        const wchar_t* tab = from < count ? std::wmemchr(text + from, L'\t', count - from) : nullptr;
        return tab ? static_cast<std::size_t>(tab - text) : count;
    }
    for (std::size_t i = from; i < count; ++i) {
        if (MaybeSpecial(text[i]) && At(text, count, i, options).kind != Kind::None) {
            return i;
        }
    }
    return count;
}

bool IsValidReplacement(const std::wstring& text) {
    if (text.empty() || text.size() > 2) {
        return false;
    }
    const Hit hit = At(text.c_str(), text.size(), 0, Options{});
    if (hit.units != text.size()) {
        return false;  // mehr als ein Codepunkt bzw. ein halbes Ersatzpaar.
    }
    if (text.size() == 1 && text[0] >= 0xD800 && text[0] <= 0xDFFF) {
        return false;
    }
    const Kind kind = Classify(hit.cp);
    if (kind != Kind::None) {
        return false;
    }
    // Leerzeichen und besondere Leerzeichen.
    const char32_t cp = hit.cp;
    return !(cp == 0x20 || cp == 0xA0 || (cp >= 0x2000 && cp <= 0x200A) || cp == 0x202F || cp == 0x205F ||
             cp == 0x3000);
}

int TabStopWidth(int x, int stopPx) {
    if (stopPx <= 0) {
        return 0;
    }
    if (x < 0) {
        x = 0;
    }
    return (x / stopPx + 1) * stopPx - x;
}

const wchar_t* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Off: return L"Off";
        case Mode::Replacement: return L"Replacement";
        case Mode::Abbreviation: return L"Abbreviation";
    }
    return L"Abbreviation";
}

std::optional<Mode> ParseModeName(const std::wstring& name) {
    for (Mode mode : {Mode::Off, Mode::Replacement, Mode::Abbreviation}) {
        if (_wcsicmp(name.c_str(), ModeName(mode)) == 0) {
            return mode;
        }
    }
    return std::nullopt;
}

}  // namespace specialchars

}  // namespace avtail
