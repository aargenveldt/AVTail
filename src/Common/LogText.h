#pragma once

#include <windows.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

// Bausteine fuer Logmeldungen (requirements/[08] "Inhalt der Meldungen"):
// Meldungen sind englisch, Werte einheitlich formatiert, damit sich das Log
// gut durchsuchen laesst.
namespace avtail::log {

// Win32-/HRESULT-Fehler als "Text (Code)", bevorzugt englisch - das Log soll
// nicht von der Sprache des Zielsystems abhaengen. Ohne englische
// Systemtexte: Sprache des Systems.
std::wstring ErrorText(DWORD error);
std::wstring HResultText(HRESULT hr);

// GetLastError() sofort als Text - vor allen weiteren API-Aufrufen nutzen.
std::wstring LastErrorText();

// Schmaler Text (std::exception::what(), UTF-8 oder ANSI) als wstring.
std::wstring Narrow(const char* text);

// "\"text\"" - macht Leerzeichen am Rand und leere Werte sichtbar.
std::wstring Quote(std::wstring_view text);

// 1234567 -> "1234567 bytes (1.2 MB)"; unter 1 KB nur "n bytes".
std::wstring Bytes(std::uint64_t bytes);

// "on" / "off".
const wchar_t* OnOff(bool value);

// Dauer in Millisekunden, z.B. "125 ms".
std::wstring Millis(std::chrono::steady_clock::duration duration);

// Kennung einer Ansicht in Meldungen: "[tab 3] ".
std::wstring TabTag(unsigned id);

}  // namespace avtail::log
