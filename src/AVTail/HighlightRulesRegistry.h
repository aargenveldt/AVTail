#pragma once

#include <vector>

#include "HighlightRuleList.h"

namespace avtail {

// Persistenz der Highlighting-Regeln ([12] GUI, Phase 10; [A1];
// docs/Decisions.md #34) unter HKEY_CURRENT_USER\Software\Aargenveldt\AVTail:
//
//   HighlightRules\[default]\0, 1, ...   Regeln des Konfigurationssatzes,
//                                        in Prioritaetsreihenfolge
//
// Je Regel ein Unterschluessel mit
//   Id (REG_SZ, GUID), Text (REG_SZ), Mode (REG_SZ "Regex" | "Text"),
//   IgnoreCase, WholeWord, Invert, HighlightAlways (REG_DWORD 0/1),
//   Scope (REG_SZ "Matches" | "WholeLine"),
//   Foreground, Background, CustomForeground, CustomBackground
//     (REG_DWORD COLORREF; fehlt = nicht gesetzt bzw. "Default"),
//   FontFace (REG_SZ; fehlt = nicht gesetzt),
//   FontSize (REG_SZ wie FontSizeText(): "12", "+10%"; fehlt = nicht gesetzt),
//   Decoration (REG_DWORD, Bitmaske avtail::Decoration; fehlt = nicht gesetzt).
//
// Solange es nur den Konfigurationssatz "[default]" gibt, wird genau dessen
// Liste gespeichert. Fehlt der Schluessel, ist die Liste leer (Rueckfrage 3).
// Fehler (keine Rechte) werden still uebergangen.
std::vector<HighlightRuleEntry> LoadHighlightRules();
void SaveHighlightRules(const std::vector<HighlightRuleEntry>& entries);

}  // namespace avtail
