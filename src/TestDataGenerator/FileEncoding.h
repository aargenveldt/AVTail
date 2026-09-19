#pragma once

#include <optional>
#include <string>

namespace tdg {

enum class FileEncodingKind { Utf8, Utf16LE, Utf16BE, Utf32LE, Utf32BE, CodePage };

struct FileEncodingSpec {
    FileEncodingKind kind = FileEncodingKind::Utf8;
    unsigned int codePage = 0; // only meaningful when kind == CodePage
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

} // namespace tdg
