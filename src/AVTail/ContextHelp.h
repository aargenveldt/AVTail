#pragma once

#include <windows.h>

#include <functional>
#include <string>

namespace avtail {

// Kontexthilfe ([23] "Kontexthilfe", docs/Decisions.md #53).
//
// F1 und Shift+F1 werden von einem WH_GETMESSAGE-Hook des UI-Threads
// abgefangen - so wirken sie in jeder Nachrichtenschleife (Hauptfenster,
// modale und nicht modale Dialoge), ohne dass jeder Dialog sie selbst
// behandeln muss. Ausser bei geoeffnetem Menue: dort erzeugt Windows
// WM_HELP (HELPINFO_MENUITEM), das das Hauptfenster an HandleHelpMessage()
// gibt. Der Hook selbst zeigt nichts an; er stellt das Thema nur fest und
// schickt eine Nachricht an ein eigenes Fenster (keine Fenster oder
// Nachrichtenschleifen innerhalb des Hooks).
//
// Thema eines Fensters: das erste Fenster der Eltern- und danach der
// Besitzerkette mit einer Fenstereigenschaft (SetHelpTopic) oder einer
// bekannten Fensterklasse (HelpContextTable.h); sonst "overview".

using ShowTopicCallback = std::function<void(const std::wstring& topic)>;

void InstallContextHelp(HINSTANCE instance, HWND mainWindow, ShowTopicCallback showTopic);
void UninstallContextHelp();

// Thema fuer ein Fenster - `topic` muss ein statisches Literal sein.
void SetHelpTopic(HWND hwnd, const wchar_t* topic);

std::wstring TopicForWindow(HWND hwnd);
// Leer, wenn der Befehl nicht in der Tabelle steht.
std::wstring TopicForCommand(int command);

// Hilfemodus ("What's this?", Shift+F1): der naechste Klick zeigt das
// Thema des angeklickten Bereichs, ESC/Rechtsklick bricht ab.
void StartHelpMode();
bool InHelpMode();

// Aus dem Fenster des Hauptmenues: WM_MENUSELECT merken (Thema eines
// Untermenues) und WM_HELP auswerten. true = behandelt.
void NoteMenuSelect(WPARAM wParam, LPARAM lParam);
bool HandleHelpMessage(LPARAM lParam);

}  // namespace avtail
