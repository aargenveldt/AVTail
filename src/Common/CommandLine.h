#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Logging.h"

namespace avtail {

// Kommandozeile von AVTail ([13] Fast Open, Wildcard und Logging
// Argumente.md) - ohne Fensterbezug, damit sie in AVTailSmokeTests geprueft
// werden kann. Die Texte der Meldungen kommen aus der STRINGTABLE.

// Was in der Reihenfolge der Kommandozeile geoeffnet wird.
struct OpenItem {
    enum class Kind { File, FastOpen };
    Kind kind = Kind::File;
    std::wstring value;  // Pfad bzw. Muster, oder Name der Fast-Open-Gruppe.
    // [17] Zielansicht einer Datei aus dem Praefix "1:"/"2:"; ohne Praefix
    // die erste.
    int view = 1;

    bool operator==(const OpenItem& other) const {
        return kind == other.kind && value == other.value && view == other.view;
    }
};

// Ungueltige Angabe zu einem bekannten Parameter.
struct CommandLineProblem {
    enum class Kind {
        MissingValue,     // "--log-level" ohne "=Wert".
        UnexpectedValue,  // "--log=x": der Parameter nimmt keinen Wert.
        InvalidLevel,     // Logging laeuft mit dem Standard-Level.
        InvalidGenerations,
        InvalidSize,
        InvalidView,  // [17] Praefix ausser "1:"/"2:" - das Argument entfaellt.
    };
    Kind kind = Kind::MissingValue;
    std::wstring argument;  // Das Argument, wie es auf der Kommandozeile stand.
};

struct CommandLineOptions {
    bool help = false;       // --help, /?: Hilfe nach StdOut ([19]).
    bool helpPanel = false;  // --help-panel: Hilfe im Fenster ([19]).
    bool noGlob = false;

    // Logging: jede Angabe ausser --no-log schaltet es ein.
    bool logRequested = false;
    bool noLog = false;
    bool logOverwrite = false;
    std::optional<log::Level> logLevel;
    std::optional<std::wstring> logFile;
    std::optional<int> logGenerations;
    std::optional<std::uint64_t> logMaxSize;

    // [15]: Export ohne Rueckfrage (danach Ende) bzw. Import-Dialog beim
    // Start - der Pfad wie angegeben.
    std::optional<std::wstring> exportConfig;
    std::optional<std::wstring> importConfig;
    // [15] Phase 2: Konfigurationsdatei statt Registry (Pfad wie angegeben)
    // bzw. die Registry-Eintraege loeschen (Wartungskommando, danach Ende).
    std::optional<std::wstring> configFile;
    bool clearRegistry = false;

    std::vector<OpenItem> items;
    std::vector<std::wstring> unknown;  // Unbekannte Parameter, wie angegeben.
    std::vector<CommandLineProblem> problems;
};

// `args` ohne den Programmnamen (argv[1..]), wie CommandLineToArgvW sie
// liefert. Parameter beginnen mit "--" oder "/" (ohne Gross-/
// Kleinschreibung); der Wert folgt nach "=" (in der "/"-Form auch nach
// ":"). Ein "/xyz" ist nur dann ein Parameter, wenn der Name aus Buchstaben,
// Ziffern und "-" besteht (oder "?" ist) - "/pfad/datei.log" bleibt eine
// Datei. Nach "--" gilt alles als Datei. Leere Argumente werden ignoriert.
// [17] Einer Datei kann die Zielansicht vorangestellt werden: "1:" bzw.
// "2:" (auch nach "--"; ein Praefix hat immer Vorrang). Andere Ziffern vor
// ":" ("0:", "3:", "12:") und ein Praefix ohne Datei sind ein Fehler
// (InvalidView).
CommandLineOptions ParseCommandLine(const std::vector<std::wstring>& args);

}  // namespace avtail
