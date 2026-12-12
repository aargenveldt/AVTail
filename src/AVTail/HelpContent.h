#pragma once

#include <windows.h>

#include <string>

#include "HelpDocument.h"

namespace avtail {

// Die Hilfeinhalte ([23]): RCDATA IDR_HELP_CONTENT der UI-Sprache (Rueckfall
// LANG_NEUTRAL = Englisch, docs/Decisions.md #24), generierte Einfuegungen
// ersetzt, einmal geparst und dann gehalten.
const help::Document& GetHelpDocument(HINSTANCE instance);

// Der Text fuer "{{generated:<name>}}" (leer = unbekannt).
std::wstring GeneratedHelpText(const std::wstring& name);

}  // namespace avtail
