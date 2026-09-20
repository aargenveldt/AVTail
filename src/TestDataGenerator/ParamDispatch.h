#pragma once

#include <cstdint>
#include <string>

#include "CommandLine.h" // CommandLineError
#include "Options.h"

namespace tdg {

// The set of recognized parameters, shared between command-line tokens and
// command-file lines so both are dispatched identically.
enum class ParamKind {
    Pattern,
    Overwrite,
    Force,
    Size,
    Append,
    CycleTime,
    LineEnd,
    InitialLineNumber,
    Encoding,
    Help,
    Unknown
};

ParamKind IdentifyShort(wchar_t c);
ParamKind IdentifyLong(const std::wstring& word);
bool IsSwitch(ParamKind kind);

std::wstring ToUpperAscii(const std::wstring& s);
std::wstring ToLowerAscii(const std::wstring& s);

long long ParseSignedInt(const std::wstring& text, const char* what);
uint64_t ParseSize(const std::wstring& text);
CycleTimeRange ParseCycleTime(const std::wstring& text);
LineEnding ParseLineEnding(const std::wstring& text);

// Sets the boolean for a switch parameter (Overwrite/Force/Append). Help
// isn't stored on Options - callers handle it separately before reaching
// here (it can short-circuit the whole parse, from either source).
void ApplySwitch(ParamKind kind, Options& options);

// Parses and stores a value parameter (Pattern/Size/CycleTime/LineEnd/
// InitialLineNumber/Encoding). Throws CommandLineError if `value` is
// malformed.
void ApplyValueDirective(ParamKind kind, const std::wstring& value, Options& options);

} // namespace tdg
