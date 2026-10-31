#pragma once

#include <windows.h>

#include <string>

namespace avtail {

// Aktionen aus dem Kontextmenue eines Tab-Reiters ([12] GUI, Phase 2;
// docs/Decisions.md #25). Alle liefern false, wenn die Aktion nicht
// ausgefuehrt werden konnte - die Fehlermeldung zeigt der Aufrufer.

// Legt `text` als CF_UNICODETEXT in die Zwischenablage - und, falls
// angegeben, `html` zusaetzlich im Format "HTML Format" (CF_HTML, UTF-8 mit
// Kopf - siehe BuildClipboardHtml(); [12] Phase 7 "Copy with
// Highlighting"). Das Zielprogramm waehlt beim Einfuegen das reichste
// Format, das es versteht.
bool CopyTextToClipboard(HWND owner, const std::wstring& text, const std::string* html = nullptr);

// Explorer-Fenster im Verzeichnis von `filePath`, die Datei markiert
// (SHOpenFolderAndSelectItems). Gibt es die Datei nicht mehr, wird nur das
// Verzeichnis geoeffnet.
bool OpenFileLocation(const std::wstring& filePath);

// CMD.EXE (%ComSpec%) in einem neuen Konsolenfenster mit `folder` als
// aktuellem Verzeichnis. UNC-Verzeichnisse kann CMD nicht als aktuelles
// Verzeichnis verwenden - dort per "pushd", das dafuer einen temporaeren
// Laufwerksbuchstaben verbindet.
bool OpenConsole(const std::wstring& folder);

// Pfad zu wt.exe (Windows Terminal, ueber dessen App-Ausfuehrungsalias im
// PATH), leer, wenn nicht installiert - dann erscheint "Open Terminal" gar
// nicht erst im Menue ([12]).
std::wstring FindWindowsTerminal();

// Windows Terminal mit `folder` als Startverzeichnis.
bool OpenTerminal(const std::wstring& terminalPath, const std::wstring& folder);

}  // namespace avtail
