#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

namespace avtail {

struct OpenFileDialogResult {
    std::vector<std::wstring> paths;  // vollstaendige Pfade, mindestens einer.
    bool followTail = true;
};

// [12] GUI, Phase 1 "Open...": der Datei-oeffnen-Dialog mit den Filtern
// "Text files (*.txt)", "Log files (*.log)", "All files (*.*)" (Letzterer
// voreingestellt), Mehrfachauswahl und der zusaetzlichen Checkbox
// "Follow Tail" (Vorgabe `followTailDefault`).
//
// Umsetzung ueber IFileOpenDialog + IFileDialogCustomize (ab Vista, also
// auch Windows 7) statt GetOpenFileName mit Hook-Vorlage: die Checkbox ist
// damit ein einzeiliger Aufruf, und die gelieferten Pfade sind nicht auf
// MAX_PATH begrenzt (docs/Decisions.md #8). Setzt ein mit
// COINIT_APARTMENTTHREADED initialisiertes COM voraus (wWinMain).
//
// Modal zu `owner`; der Dialog pumpt waehrenddessen die Nachrichten des
// Threads, die Tabs aktualisieren sich also weiter ([12]: "Der Dialog ist
// modal - aber der Inhalt des Hauptfensters aktualisiert sich weiter").
// std::nullopt bei Abbruch oder Fehler.
std::optional<OpenFileDialogResult> ShowOpenFileDialog(HWND owner, bool followTailDefault);

}  // namespace avtail
