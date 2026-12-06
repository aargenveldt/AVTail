#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "HelpDocument.h"

namespace avtail {

class HelpTextView;

// Gemeinsame Aktionen von Hilfefenster und Cheat-Sheets ([23] "Kopieren und
// Export", "Druck und PDF").

// Umfang fuer Drucken und Export.
enum class HelpScope { Topic, Subtree, All, Sheet };

// Popup-Menue mit den Umfaengen an `anchor` (Bildschirm); nullopt-artig:
// false = abgebrochen. `sheet`: nur "Cheat sheet".
bool ChooseHelpScope(HWND owner, POINT anchor, bool sheet, HelpScope& scope);

// Themen eines Umfangs (Ausgangspunkt `topic`).
std::vector<int> TopicsForScope(const help::Document& doc, int topic, HelpScope scope);

// Speichern-Dialog (Markdown, HTML, RTF) und Schreiben.
void ExportHelp(HWND owner, HINSTANCE instance, const help::Document& doc, const std::vector<int>& topics,
                const std::wstring& baseName, const std::wstring& title);

// Druckdialog und Drucken (Kopfzeile: Titel, Fusszeile: AVTail-Version und
// Seite). `view`: bietet "Markierung" an, wenn dort markiert ist.
void PrintHelp(HWND owner, HINSTANCE instance, const help::Document& doc, const std::vector<int>& topics,
               const std::wstring& title, const HelpTextView* view);

// Zwischenablage: Markdown bzw. HTML (mit Text als Rueckfall).
void CopyHelpMarkdown(HWND owner, const help::Document& doc, const std::vector<help::BlockRef>& blocks);
void CopyHelpHtml(HWND owner, HINSTANCE instance, const help::Document& doc, const std::vector<help::BlockRef>& blocks);

// Externer Link: Rueckfrage, dann im Browser oeffnen.
void OpenExternalHelpLink(HWND owner, const std::wstring& url);

}  // namespace avtail
