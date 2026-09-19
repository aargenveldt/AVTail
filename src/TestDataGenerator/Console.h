#pragma once

#include <string>

#include "Options.h"

namespace tdg {

constexpr const wchar_t* kProgramName = L"TestDataGenerator";
constexpr const wchar_t* kProgramVersion = L"1.0.0";

void PrintBanner();
void PrintHelp();
void PrintNoArgumentsHint();

// Prints `message` prefixed with the current local timestamp, e.g.
// "2026-09-19 13:15:35 - Start of generation...".
void PrintTimestamped(const std::wstring& message);

// Asks the user at the console whether to overwrite `path`. Returns true only
// if the answer starts with 'y'/'Y'.
bool PromptOverwrite(const std::wstring& path);

// Waits up to `totalMs` milliseconds (polled every 100ms), returning true as
// soon as any key is pressed at the console (and consuming it), or false once
// the full wait elapsed with no key press.
bool WaitForCycleOrKeyPress(int totalMs);

} // namespace tdg
