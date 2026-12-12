#pragma once

#include <windows.h>

namespace avtail {

// Help -> About ([12] GUI, Phase 1): modaler Dialog mit Icon, Name,
// Autorenschaft, Version und einer scrollbaren Liste der verwendeten Module/
// Bibliotheken (Version, Lizenz, anklickbarer Link). Die Vorlage IDD_ABOUT
// liegt in resources/AVTail.rc.
//
// Waehrend der Dialog offen ist, pumpt seine eigene Nachrichtenschleife
// weiter die Nachrichten der Tabs - die Anzeige aktualisiert sich weiter.
void ShowAboutDialog(HINSTANCE instance, HWND owner);

// Help -> Licenses (auch Button im About-Dialog): die eingebettete Lizenz von
// AVTail (LICENSE, MIT) und danach THIRD-PARTY-NOTICES.txt
// (cmake/GenerateThirdPartyNotices.cmake) im Textfenster von ShowTextPanel().
void ShowThirdPartyNotices(HINSTANCE instance, HWND owner);

}  // namespace avtail
