#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

#include "CommandLine.h"
#include "Logging.h"

namespace avtail::log {

// Die Werte unter HKCU\Software\Aargenveldt\AVTail\Logging, wie gelesen
// (Lesen: src/AVTail/LoggingRegistry.cpp). nullopt = Wert fehlt; *Invalid =
// Wert vorhanden, aber vom falschen Typ.
struct RegistryValues {
    std::optional<DWORD> enabled;
    bool enabledInvalid = false;
    std::optional<std::wstring> level;
    bool levelInvalid = false;
    std::optional<std::wstring> file;  // REG_SZ oder REG_EXPAND_SZ, nicht expandiert.
    bool fileInvalid = false;
    std::optional<DWORD> generations;
    bool generationsInvalid = false;
    std::optional<std::wstring> maxSize;
    bool maxSizeInvalid = false;
    std::optional<DWORD> overwrite;
    bool overwriteInvalid = false;
    std::optional<std::wstring> openErrorNotice;  // "Dialog" oder "Toast".
    bool openErrorNoticeInvalid = false;
};

enum class ActivationSource { None, CommandLine, Registry };
// Wie "Logdatei nicht oeffenbar" gemeldet wird (Konfigurationsoption,
// Standard Dialog).
enum class NoticeStyle { Dialog, Toast };

struct Config {
    bool enabled = false;
    ActivationSource source = ActivationSource::None;
    Options options;
    NoticeStyle openErrorNotice = NoticeStyle::Dialog;
    // Ungueltige Registry-Werte, die tatsaechlich zum Tragen kamen (durch
    // den Standard ersetzt) - sobald das Logging laeuft, als Warnung ins Log.
    std::vector<std::wstring> warnings;
};

// "%LOCALAPPDATA%\Aargenveldt\AVTail\AVTail.log", expandiert.
std::wstring DefaultLogPath();

// Umgebungsvariablen expandieren, relative Pfade gegen das aktuelle
// Verzeichnis aufloesen (beim Programmstart aufgerufen).
std::wstring ResolveLogPath(const std::wstring& path);

// Jeder Wert einzeln: Kommandozeile vor Registry vor Standard. Eine
// ungueltige Angabe auf der Kommandozeile zaehlt als nicht angegeben.
// --no-log schlaegt alles.
Config ResolveConfig(const CommandLineOptions& commandLine, const RegistryValues& registry);

}  // namespace avtail::log
