#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace avtail {

// Rueckfrage mit eigenen Buttons ([12] Phase 14: "Overwrite", "Break
// References", ...) ueber TaskDialogIndirect (comctl32 v6, ab Windows 7).
// Ergebnis: die Id des gewaehlten Buttons; Esc und Schliessen liefern
// `cancelId` (der Button mit dieser Id sollte "Cancel" sein).
struct ChoiceButton {
    int id;
    std::wstring text;
};
int ShowChoiceDialog(HWND owner, const std::wstring& title, const std::wstring& instruction,
                     const std::wstring& content, const std::vector<ChoiceButton>& buttons, int defaultId,
                     int cancelId, bool warning = false);

// Wie ShowChoiceDialog, mit einer Checkbox unter den Buttons ([15]: "fuer
// alle weiteren Konflikte"); `checked` ist Vorgabe und Ergebnis.
int ShowChoiceDialogWithCheck(HWND owner, const std::wstring& title, const std::wstring& instruction,
                              const std::wstring& content, const std::vector<ChoiceButton>& buttons, int defaultId,
                              int cancelId, const std::wstring& checkText, bool& checked, bool warning = false);

// Meldung mit OK und aufklappbaren Details ([15]: Zusammenfassung des
// Imports mit den Warnungen). `details` leer = ohne Details.
void ShowDetailsDialog(HWND owner, const std::wstring& title, const std::wstring& instruction,
                       const std::wstring& content, const std::wstring& details, bool warning);

// Zweite Warnung mit OK/Cancel (Cancel ist die Vorgabe). true = OK.
bool ConfirmWarning(HWND owner, const std::wstring& title, const std::wstring& instruction,
                    const std::wstring& content);

}  // namespace avtail
