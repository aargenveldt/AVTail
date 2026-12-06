#pragma once

#include <windows.h>

#include <string>

namespace avtail {

// Hilfefenster und Cheat-Sheets ([23] "Hilfefenster", "Cheat-Sheets",
// docs/Decisions.md #53). Beide sind nicht modal und gehoeren dem
// Hauptfenster; es gibt hoechstens ein Hilfefenster und je Cheat-Sheet
// hoechstens ein Fenster.
//
// Tastatur: jedes Steuerelement der Fenster ist unterklassiert und gibt
// seine Tasten an das Fenster - kein IsDialogMessage. So wirken die Tasten
// auch, waehrend ein modaler Dialog seine eigene Nachrichtenschleife hat.
// MainWindow::PreTranslateMessage laesst Nachrichten dieser Fenster
// deshalb unberuehrt (OwnsHelpWindowMessage).
//
// Position, Groesse, Splitter und Zoom gelten fuer die Sitzung (wie bei
// den uebrigen Dialogen nicht gespeichert, [23] Nachtrag).

void InitHelpWindows(HINSTANCE instance, HWND owner, HFONT uiFont);

// Hilfefenster mit dem Thema `topicId` (leer bzw. unbekannt: das zuletzt
// gezeigte Thema bzw. "overview"); `focusSearch`: Fokus ins Suchfeld.
void ShowHelpTopic(const std::wstring& topicId, bool focusSearch = false);

// Cheat-Sheet mit der Themen-ID `topicId` ("cheat.regex" ...).
void ShowCheatSheet(const std::wstring& topicId);

// true: `hwnd` ist ein Hilfe-/Cheat-Sheet-Fenster oder liegt darin.
bool OwnsHelpWindowMessage(HWND hwnd);

void CloseHelpWindows();

}  // namespace avtail
