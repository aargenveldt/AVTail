#pragma once

#include <windows.h>

#include <atomic>
#include <string>
#include <thread>

namespace avtail {

// [15] Phase 3: meldet Aenderungen im Verzeichnis der Konfigurationsdatei
// (Dateinamen, Schreibzeit, Groesse - das atomare Schreiben ersetzt die
// Datei per Umbenennen) per PostMessage an das Hauptfenster. Welche Datei
// sich wirklich geaendert hat, prueft der Empfaenger (Zeitstempel und
// Groesse, ConfigStore::CheckExternalChange()).
//
// Bis zum Acknowledge() wird hoechstens eine Nachricht gepostet - eine
// Folge von Aenderungen flutet die Nachrichtenschlange nicht.
class ConfigFileWatcher {
public:
    ConfigFileWatcher() = default;
    ~ConfigFileWatcher();
    ConfigFileWatcher(const ConfigFileWatcher&) = delete;
    ConfigFileWatcher& operator=(const ConfigFileWatcher&) = delete;

    // Startet (bzw. wechselt) die Ueberwachung von `folder`.
    void Start(HWND target, UINT message, const std::wstring& folder);
    void Stop();
    bool Running() const { return thread_.joinable(); }
    const std::wstring& Folder() const { return folder_; }
    // Der Empfaenger hat die Nachricht verarbeitet.
    void Acknowledge() { posted_ = false; }

private:
    void Run(HANDLE change);

    std::thread thread_;
    HANDLE stop_ = nullptr;
    HWND target_ = nullptr;
    UINT message_ = 0;
    std::wstring folder_;
    std::atomic<bool> posted_{false};
};

}  // namespace avtail
