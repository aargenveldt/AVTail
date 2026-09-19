#pragma once

#include <string>

namespace tdg {

// Converts a wide string to Windows-1252 (ANSI) bytes. Characters with no
// CP1252 representation are replaced with '?' by WideCharToMultiByte's
// default-char handling.
std::string WideToAnsi(const std::wstring& text);

// Inverse of WideToAnsi - used to print CommandLineError/PatternError
// messages (built as narrow CP1252/ASCII text) on a console switched to
// _O_U16TEXT mode, where only wide output is valid.
std::wstring AnsiToWide(const std::string& text);

} // namespace tdg
