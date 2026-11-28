#pragma once

#include <windows.h>

#include <cstddef>
#include <optional>
#include <string>

// Der Root-Schluessel der Anwendung unter HKEY_CURRENT_USER - die einzige
// Stelle mit dem Pfad ([15] Phase 2, Architektur). Als Makro, damit die
// Module ihre Unterschluessel als konstante Literale zusammensetzen koennen:
//   constexpr wchar_t kKey[] = AVTAIL_REGISTRY_ROOT L"\\Sub";
#define AVTAIL_REGISTRY_ROOT L"Software\\Aargenveldt\\AVTail"

namespace avtail {

inline constexpr wchar_t kRegistryRootKey[] = AVTAIL_REGISTRY_ROOT;

// Kleine Helfer fuer die Registry-Persistenz (Filterdaten, Highlighting-
// Regeln). Fehler werden still uebergangen - wie bei der Recent-Liste.

std::wstring ReadString(HKEY key, const wchar_t* name);
bool ReadFlag(HKEY key, const wchar_t* name);
// REG_DWORD; leer, wenn der Wert fehlt oder einen anderen Typ hat.
std::optional<DWORD> ReadDword(HKEY key, const wchar_t* name);
bool ValueExists(HKEY key, const wchar_t* name);
void WriteString(HKEY key, const wchar_t* name, const std::wstring& value);
void WriteFlag(HKEY key, const wchar_t* name, bool value);
void WriteDword(HKEY key, const wchar_t* name, DWORD value);
// Unterschluessel "0", "1", ... (nullptr, wenn er fehlt) bzw. anlegen.
HKEY OpenSub(HKEY parent, std::size_t index);
HKEY CreateSub(HKEY parent, const std::wstring& name);

}  // namespace avtail
