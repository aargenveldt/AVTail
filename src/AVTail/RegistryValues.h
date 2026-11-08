#pragma once

#include <windows.h>

#include <cstddef>
#include <optional>
#include <string>

namespace avtail {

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
