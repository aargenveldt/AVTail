#include "FileEncoding.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <vector>

#include "CommandLine.h" // CommandLineError
#include "Encoding.h"
#include "ParamDispatch.h" // ToUpperAscii

namespace tdg {

namespace {

bool IsAllDigits(const std::wstring& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](wchar_t c) { return iswdigit(c) != 0; });
}

bool StartsWith(const std::vector<unsigned char>& bytes, std::initializer_list<unsigned char> signature) {
    if (bytes.size() < signature.size()) {
        return false;
    }
    return std::equal(signature.begin(), signature.end(), bytes.begin());
}

std::wstring DecodeCodePage(unsigned int codePage, const unsigned char* data, size_t length) {
    if (length == 0) {
        return {};
    }
    const int needed =
        MultiByteToWideChar(codePage, 0, reinterpret_cast<const char*>(data), static_cast<int>(length), nullptr, 0);
    if (needed <= 0) {
        throw CommandLineError("command file: unsupported or invalid code page, or malformed text");
    }
    std::wstring result(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(codePage, 0, reinterpret_cast<const char*>(data), static_cast<int>(length), result.data(),
                         needed);
    return result;
}

std::wstring DecodeUtf16(const unsigned char* data, size_t length, bool bigEndian) {
    if (length % 2 != 0) {
        throw CommandLineError("command file: odd byte count for a UTF-16 encoding");
    }
    std::wstring result(length / 2, L'\0');
    for (size_t i = 0; i < result.size(); ++i) {
        const unsigned char b0 = data[i * 2];
        const unsigned char b1 = data[i * 2 + 1];
        result[i] = bigEndian ? static_cast<wchar_t>((b0 << 8) | b1) : static_cast<wchar_t>((b1 << 8) | b0);
    }
    return result;
}

void AppendUtf32CodePoint(std::wstring& out, uint32_t codePoint) {
    if (codePoint <= 0xFFFF) {
        out += static_cast<wchar_t>(codePoint);
    } else {
        codePoint -= 0x10000;
        out += static_cast<wchar_t>(0xD800 + (codePoint >> 10));
        out += static_cast<wchar_t>(0xDC00 + (codePoint & 0x3FF));
    }
}

std::wstring DecodeUtf32(const unsigned char* data, size_t length, bool bigEndian) {
    if (length % 4 != 0) {
        throw CommandLineError("command file: byte count is not a multiple of 4 for a UTF-32 encoding");
    }
    std::wstring result;
    result.reserve(length / 4);
    for (size_t i = 0; i < length / 4; ++i) {
        const unsigned char b0 = data[i * 4];
        const unsigned char b1 = data[i * 4 + 1];
        const unsigned char b2 = data[i * 4 + 2];
        const unsigned char b3 = data[i * 4 + 3];
        const uint32_t codePoint = bigEndian
                                        ? (static_cast<uint32_t>(b0) << 24 | static_cast<uint32_t>(b1) << 16 |
                                           static_cast<uint32_t>(b2) << 8 | b3)
                                        : (static_cast<uint32_t>(b3) << 24 | static_cast<uint32_t>(b2) << 16 |
                                           static_cast<uint32_t>(b1) << 8 | b0);
        AppendUtf32CodePoint(result, codePoint);
    }
    return result;
}

std::string EncodeCodePage(unsigned int codePage, const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(codePage, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0,
                                            nullptr, nullptr);
    if (needed <= 0) {
        throw CommandLineError("could not encode generated text for the selected code page");
    }
    std::string result(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(codePage, 0, text.c_str(), static_cast<int>(text.size()), result.data(), needed, nullptr,
                         nullptr);
    return result;
}

// wchar_t is already a UTF-16 code unit on Windows, so this is just an
// endianness swap of each unit - no surrogate-pair handling needed.
std::string EncodeUtf16(const std::wstring& text, bool bigEndian) {
    std::string result(text.size() * 2, '\0');
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned short u = static_cast<unsigned short>(text[i]);
        const unsigned char hi = static_cast<unsigned char>(u >> 8);
        const unsigned char lo = static_cast<unsigned char>(u & 0xFF);
        result[i * 2] = static_cast<char>(bigEndian ? hi : lo);
        result[i * 2 + 1] = static_cast<char>(bigEndian ? lo : hi);
    }
    return result;
}

std::string EncodeUtf32(const std::wstring& text, bool bigEndian) {
    std::string result;
    result.reserve(text.size() * 4);
    for (size_t i = 0; i < text.size(); ++i) {
        uint32_t codePoint = static_cast<unsigned short>(text[i]);
        if (codePoint >= 0xD800 && codePoint <= 0xDBFF && i + 1 < text.size()) {
            const uint32_t low = static_cast<unsigned short>(text[i + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                codePoint = 0x10000 + ((codePoint - 0xD800) << 10) + (low - 0xDC00);
                ++i;
            }
        }
        const unsigned char b0 = static_cast<unsigned char>((codePoint >> 24) & 0xFF);
        const unsigned char b1 = static_cast<unsigned char>((codePoint >> 16) & 0xFF);
        const unsigned char b2 = static_cast<unsigned char>((codePoint >> 8) & 0xFF);
        const unsigned char b3 = static_cast<unsigned char>(codePoint & 0xFF);
        if (bigEndian) {
            result += static_cast<char>(b0);
            result += static_cast<char>(b1);
            result += static_cast<char>(b2);
            result += static_cast<char>(b3);
        } else {
            result += static_cast<char>(b3);
            result += static_cast<char>(b2);
            result += static_cast<char>(b1);
            result += static_cast<char>(b0);
        }
    }
    return result;
}

} // namespace

bool TryParseFileEncoding(const std::wstring& text, FileEncodingSpec& out) {
    const std::wstring upper = ToUpperAscii(text);
    if (upper == L"UTF8") {
        out = FileEncodingSpec{FileEncodingKind::Utf8, 0};
        return true;
    }
    if (upper == L"UTF16" || upper == L"UTF16LE") {
        out = FileEncodingSpec{FileEncodingKind::Utf16LE, 0};
        return true;
    }
    if (upper == L"UTF16BE") {
        out = FileEncodingSpec{FileEncodingKind::Utf16BE, 0};
        return true;
    }
    if (upper == L"UTF32" || upper == L"UTF32LE") {
        out = FileEncodingSpec{FileEncodingKind::Utf32LE, 0};
        return true;
    }
    if (upper == L"UTF32BE") {
        out = FileEncodingSpec{FileEncodingKind::Utf32BE, 0};
        return true;
    }
    if (IsAllDigits(upper)) {
        out = FileEncodingSpec{FileEncodingKind::CodePage, static_cast<unsigned int>(std::wcstoul(upper.c_str(), nullptr, 10))};
        return true;
    }
    return false;
}

std::wstring ReadAndDecodeTextFile(const std::wstring& path, const std::optional<FileEncodingSpec>& hint) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw CommandLineError("could not open command file '" + WideToAnsi(path) + "'");
    }
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    FileEncodingSpec spec = hint.value_or(FileEncodingSpec{FileEncodingKind::Utf8, 0});
    size_t bomLength = 0;

    // A BOM always wins over an explicit encoding, even if one was given.
    // Longer (4-byte) signatures are checked first since UTF-16LE's BOM is a
    // byte-for-byte prefix of UTF-32LE's.
    if (StartsWith(bytes, {0xFF, 0xFE, 0x00, 0x00})) {
        spec = {FileEncodingKind::Utf32LE, 0};
        bomLength = 4;
    } else if (StartsWith(bytes, {0x00, 0x00, 0xFE, 0xFF})) {
        spec = {FileEncodingKind::Utf32BE, 0};
        bomLength = 4;
    } else if (StartsWith(bytes, {0xEF, 0xBB, 0xBF})) {
        spec = {FileEncodingKind::Utf8, 0};
        bomLength = 3;
    } else if (StartsWith(bytes, {0xFF, 0xFE})) {
        spec = {FileEncodingKind::Utf16LE, 0};
        bomLength = 2;
    } else if (StartsWith(bytes, {0xFE, 0xFF})) {
        spec = {FileEncodingKind::Utf16BE, 0};
        bomLength = 2;
    }

    const unsigned char* data = bytes.data() + bomLength;
    const size_t length = bytes.size() - bomLength;

    switch (spec.kind) {
    case FileEncodingKind::Utf8: return DecodeCodePage(CP_UTF8, data, length);
    case FileEncodingKind::CodePage: return DecodeCodePage(spec.codePage, data, length);
    case FileEncodingKind::Utf16LE: return DecodeUtf16(data, length, /*bigEndian=*/false);
    case FileEncodingKind::Utf16BE: return DecodeUtf16(data, length, /*bigEndian=*/true);
    case FileEncodingKind::Utf32LE: return DecodeUtf32(data, length, /*bigEndian=*/false);
    case FileEncodingKind::Utf32BE: return DecodeUtf32(data, length, /*bigEndian=*/true);
    }
    return {};
}

FileEncodingSpec ParseOutputEncoding(const std::wstring& text) {
    const std::wstring upper = ToUpperAscii(text);
    const bool hasBomSuffix = upper.size() >= 4 && upper.compare(upper.size() - 4, 4, L"+BOM") == 0;
    const std::wstring base = hasBomSuffix ? text.substr(0, text.size() - 4) : text;

    FileEncodingSpec spec;
    if (!TryParseFileEncoding(base, spec)) {
        throw CommandLineError("invalid --encoding value '" + WideToAnsi(text) +
                                "': expected UTF8, UTF16 (or UTF16LE), UTF16BE, UTF32 (or UTF32LE), UTF32BE, or a "
                                "numeric code page, optionally followed by '+bom'");
    }
    if (hasBomSuffix && spec.kind == FileEncodingKind::CodePage) {
        throw CommandLineError("invalid --encoding value '" + WideToAnsi(text) +
                                "': '+bom' is not valid with a numeric code page");
    }
    spec.bom = hasBomSuffix;
    return spec;
}

FileEncodingSpec DefaultOutputEncoding() {
    unsigned int codePage = GetACP();
    if (codePage == 0) {
        codePage = 1252;
    }
    return FileEncodingSpec{FileEncodingKind::CodePage, codePage, false};
}

std::wstring DescribeEncoding(const FileEncodingSpec& spec) {
    std::wstring base;
    switch (spec.kind) {
    case FileEncodingKind::Utf8: base = L"UTF-8"; break;
    case FileEncodingKind::Utf16LE: base = L"UTF-16LE"; break;
    case FileEncodingKind::Utf16BE: base = L"UTF-16BE"; break;
    case FileEncodingKind::Utf32LE: base = L"UTF-32LE"; break;
    case FileEncodingKind::Utf32BE: base = L"UTF-32BE"; break;
    case FileEncodingKind::CodePage: base = L"code page " + std::to_wstring(spec.codePage); break;
    }
    if (spec.bom) {
        base += L" (with BOM)";
    }
    return base;
}

std::string BomBytes(const FileEncodingSpec& spec) {
    if (!spec.bom) {
        return {};
    }
    switch (spec.kind) {
    case FileEncodingKind::Utf8: return std::string("\xEF\xBB\xBF", 3);
    case FileEncodingKind::Utf16LE: return std::string("\xFF\xFE", 2);
    case FileEncodingKind::Utf16BE: return std::string("\xFE\xFF", 2);
    case FileEncodingKind::Utf32LE: return std::string("\xFF\xFE\x00\x00", 4);
    case FileEncodingKind::Utf32BE: return std::string("\x00\x00\xFE\xFF", 4);
    case FileEncodingKind::CodePage: return {};
    }
    return {};
}

std::string EncodeText(const FileEncodingSpec& spec, const std::wstring& text) {
    switch (spec.kind) {
    case FileEncodingKind::Utf8: return EncodeCodePage(CP_UTF8, text);
    case FileEncodingKind::CodePage: return EncodeCodePage(spec.codePage, text);
    case FileEncodingKind::Utf16LE: return EncodeUtf16(text, /*bigEndian=*/false);
    case FileEncodingKind::Utf16BE: return EncodeUtf16(text, /*bigEndian=*/true);
    case FileEncodingKind::Utf32LE: return EncodeUtf32(text, /*bigEndian=*/false);
    case FileEncodingKind::Utf32BE: return EncodeUtf32(text, /*bigEndian=*/true);
    }
    return {};
}

int BytesPerCharForSizing(const FileEncodingSpec& spec) {
    switch (spec.kind) {
    case FileEncodingKind::Utf16LE:
    case FileEncodingKind::Utf16BE: return 2;
    case FileEncodingKind::Utf32LE:
    case FileEncodingKind::Utf32BE: return 4;
    default: return 1;
    }
}

} // namespace tdg
