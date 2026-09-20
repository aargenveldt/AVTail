#pragma once

#include <optional>
#include <string>

namespace tdg {

enum class FileEncodingKind { Utf8, Utf16LE, Utf16BE, Utf32LE, Utf32BE, CodePage };

struct FileEncodingSpec {
    FileEncodingKind kind = FileEncodingKind::Utf8;
    unsigned int codePage = 0; // only meaningful when kind == CodePage
    bool bom = false;          // output only: prepend a BOM; only meaningful when kind != CodePage
};

// Parses an encoding name (case-insensitive: UTF8, UTF16, UTF16LE, UTF16BE,
// UTF32, UTF32LE, UTF32BE - UTF16/UTF32 are synonyms for their LE forms) or a
// bare numeric code page (e.g. "1252"). Returns false, leaving `out`
// untouched, if `text` isn't a recognized encoding - callers use this to
// tell an encoding suffix apart from, say, a comma that's just part of a
// file path.
bool TryParseFileEncoding(const std::wstring& text, FileEncodingSpec& out);

// Reads and decodes the whole text file at `path`. A BOM, if present, always
// wins over `hint`; without a BOM, `hint` is used if given, otherwise UTF-8.
// Throws CommandLineError if the file can't be opened, or its byte count
// doesn't fit the resolved encoding (e.g. odd length for UTF-16).
std::wstring ReadAndDecodeTextFile(const std::wstring& path, const std::optional<FileEncodingSpec>& hint);

// Parses a -e/--encoding value: the same grammar as TryParseFileEncoding,
// plus an optional case-insensitive "+bom" suffix (valid only with a UTF
// kind, never with a numeric code page) requesting a byte-order mark at the
// start of a newly generated file. Throws CommandLineError if `text` isn't
// recognized, or if "+bom" is combined with a numeric code page.
FileEncodingSpec ParseOutputEncoding(const std::wstring& text);

// The "-e/--encoding not given" default: the system's default ANSI code
// page (GetACP()), falling back to Windows-1252 if the system reports none.
FileEncodingSpec DefaultOutputEncoding();

// Short display text for the console's "Encoding: ..." line, e.g. "UTF-8
// (with BOM)", "UTF-16LE", "code page 1252".
std::wstring DescribeEncoding(const FileEncodingSpec& spec);

// The BOM byte sequence for `spec` (empty if spec.bom is false, or kind ==
// CodePage).
std::string BomBytes(const FileEncodingSpec& spec);

// Encodes `text` to `spec`'s byte encoding (ignoring spec.bom - see
// BomBytes for that).
std::string EncodeText(const FileEncodingSpec& spec, const std::wstring& text);

// Bytes occupied by one generated {text} placeholder character under `spec`,
// used to size that placeholder against a byte-based --size target: 1 for
// UTF-8 and code pages (the generated pseudo-text is always plain ASCII), 2
// for UTF-16, 4 for UTF-32.
int BytesPerCharForSizing(const FileEncodingSpec& spec);

} // namespace tdg
