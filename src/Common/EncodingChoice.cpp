#include "EncodingChoice.h"

#include <cwctype>

namespace avtail {

namespace {

constexpr unsigned int kCodePageAscii = 20127;
constexpr unsigned int kCodePageUtf8 = 65001;
constexpr unsigned int kCodePageUtf16LE = 1200;
constexpr unsigned int kCodePageUtf16BE = 1201;
constexpr unsigned int kCodePageUtf32LE = 12000;
constexpr unsigned int kCodePageUtf32BE = 12001;

std::wstring Trim(const std::wstring& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::iswspace(text[begin])) {
        ++begin;
    }
    while (end > begin && std::iswspace(text[end - 1])) {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool EqualsIgnoreCase(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::towlower(a[i]) != std::towlower(b[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::wstring EncodingChoiceLabel(const EncodingChoice& choice) {
    switch (choice.kind) {
        case EncodingChoice::Kind::Auto: return L"Auto";
        case EncodingChoice::Kind::Ascii: return L"ASCII";
        case EncodingChoice::Kind::Ansi: return L"ANSI";
        case EncodingChoice::Kind::Utf8: return L"UTF8";
        case EncodingChoice::Kind::Utf16LE: return L"Unicode";
        case EncodingChoice::Kind::Utf16BE: return L"Unicode BigEndian";
        case EncodingChoice::Kind::CodePage: return std::to_wstring(choice.codePage);
    }
    return std::wstring();
}

std::optional<EncodingChoice> ParseEncodingChoice(const std::wstring& input) {
    const std::wstring text = Trim(input);
    if (text.empty()) {
        return std::nullopt;
    }
    // "Auto (UTF-8)" - die Anzeige mit erkannter Kodierung.
    if (text.size() >= 4 && EqualsIgnoreCase(text.substr(0, 4), L"auto") &&
        (text.size() == 4 || text[4] == L' ' || text[4] == L'(')) {
        return EncodingChoice{EncodingChoice::Kind::Auto, 0};
    }
    for (EncodingChoice::Kind kind : {EncodingChoice::Kind::Ascii, EncodingChoice::Kind::Ansi,
                                      EncodingChoice::Kind::Utf8, EncodingChoice::Kind::Utf16LE,
                                      EncodingChoice::Kind::Utf16BE}) {
        const EncodingChoice candidate{kind, 0};
        if (EqualsIgnoreCase(text, EncodingChoiceLabel(candidate))) {
            return candidate;
        }
    }
    // Codepage-Nummer.
    unsigned long value = 0;
    for (wchar_t c : text) {
        if (c < L'0' || c > L'9') {
            return std::nullopt;
        }
        value = value * 10 + static_cast<unsigned long>(c - L'0');
        if (value > 65535) {
            return std::nullopt;
        }
    }
    if (value == 0) {
        return std::nullopt;
    }
    switch (value) {
        case kCodePageUtf8: return EncodingChoice{EncodingChoice::Kind::Utf8, 0};
        case kCodePageUtf16LE: return EncodingChoice{EncodingChoice::Kind::Utf16LE, 0};
        case kCodePageUtf16BE: return EncodingChoice{EncodingChoice::Kind::Utf16BE, 0};
        case kCodePageAscii: return EncodingChoice{EncodingChoice::Kind::Ascii, 0};
        default: return EncodingChoice{EncodingChoice::Kind::CodePage, static_cast<unsigned int>(value)};
    }
}

bool ToDecoderEncoding(const EncodingChoice& choice, Encoding& encoding, unsigned int& ansiCodePage) {
    ansiCodePage = 0;
    switch (choice.kind) {
        case EncodingChoice::Kind::Auto:
            return false;
        case EncodingChoice::Kind::Ascii:
            encoding = Encoding::Ansi;
            ansiCodePage = kCodePageAscii;
            return true;
        case EncodingChoice::Kind::Ansi:
            encoding = Encoding::Ansi;
            return true;
        case EncodingChoice::Kind::Utf8:
            encoding = Encoding::Utf8;
            return true;
        case EncodingChoice::Kind::Utf16LE:
            encoding = Encoding::Utf16LE;
            return true;
        case EncodingChoice::Kind::Utf16BE:
            encoding = Encoding::Utf16BE;
            return true;
        case EncodingChoice::Kind::CodePage:
            // UTF-32 ist nur ueber seine Codepage-Nummer erreichbar (kein
            // eigener Eintrag in [12]) - der Decoder kennt es aber nativ.
            if (choice.codePage == kCodePageUtf32LE) {
                encoding = Encoding::Utf32LE;
            } else if (choice.codePage == kCodePageUtf32BE) {
                encoding = Encoding::Utf32BE;
            } else {
                encoding = Encoding::Ansi;
                ansiCodePage = choice.codePage;
            }
            return true;
    }
    return false;
}

std::wstring EncodingShortName(Encoding encoding, unsigned int ansiCodePage) {
    switch (encoding) {
        case Encoding::Utf8: return L"UTF-8";
        case Encoding::Utf16LE: return L"UTF-16 LE";
        case Encoding::Utf16BE: return L"UTF-16 BE";
        case Encoding::Utf32LE: return L"UTF-32 LE";
        case Encoding::Utf32BE: return L"UTF-32 BE";
        case Encoding::Ansi:
            if (ansiCodePage == 0) {
                return L"ANSI";
            }
            if (ansiCodePage == kCodePageAscii) {
                return L"ASCII";
            }
            return L"CP " + std::to_wstring(ansiCodePage);
    }
    return std::wstring();
}

}  // namespace avtail
