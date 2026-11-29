#pragma once

#include <windows.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace avtail {

// Welche Dateien ein Oeffnen-Auftrag meint ([13] "Wildcards beim Oeffnen
// von Dateien", "Fast Open") - ohne Fensterbezug, damit es in
// AVTailSmokeTests geprueft werden kann. Das Oeffnen selbst (Rueckfragen,
// Tabs) macht MainWindow::OpenFiles().

struct OpenSpec {
    enum class Kind {
        Path,   // Eine Datei, unveraendert (existiert sie nicht, meldet das Oeffnen den Fehler).
        Glob,   // Muster, im Dateisystem expandiert (src/Common/Glob.h).
        Regex,  // Regulaerer Ausdruck auf den Pfad relativ zu `folder` (Fast Open).
    };
    Kind kind = Kind::Path;
    std::wstring text;           // Pfad, Glob-Muster bzw. regulaerer Ausdruck.
    std::wstring baseDirectory;  // Bezug relativer Angaben; leer = aktuelles Verzeichnis.
    std::wstring folder;         // Regex: der durchsuchte Ordner.
    bool recursive = false;      // Regex: Unterordner einbeziehen.
    // Fast Open: bereits geoeffnete Dateien nie erneut oeffnen und nicht
    // nachfragen.
    bool neverReopen = false;
    // [17] Zielansicht: 0 = die fokussierte, 1 = erste, 2 = zweite.
    int view = 0;
};

// Fuer Logmeldungen: 'glob "C:\x\*.log"', 'regex "a.*" in "C:\x" with
// subfolders', 'file "C:\x\a.log"'.
std::wstring DescribeOpenSpec(const OpenSpec& spec);

// Ein Argument der Kommandozeile, aus dem Oeffnen-Dialog oder per Drag &
// Drop: ein Muster, wenn es "*", "?" oder "[" enthaelt - ausser es gibt eine
// Datei mit genau diesem Namen ("[" ist in Dateinamen erlaubt) oder
// `noGlob`. Umgebungsvariablen eines Musters werden ersetzt.
OpenSpec ClassifyArgument(const std::wstring& argument, bool noGlob, const std::wstring& baseDirectory);

// %VAR% ersetzen.
std::wstring ExpandEnvironment(const std::wstring& text);

struct CollectedFile {
    std::wstring path;        // Voller Pfad.
    bool fromPattern = false;  // Treffer eines Musters (nicht ausdruecklich genannt).
    bool neverReopen = false;
    int view = 0;  // [17] wie OpenSpec::view.
};

struct CollectResult {
    // In der Reihenfolge der Angaben, je Muster natuerlich sortiert; jede
    // Datei hoechstens einmal - je Zielansicht ([17]).
    std::vector<CollectedFile> files;
    std::vector<std::wstring> patternsWithoutHits;  // Wie angegeben.
    std::vector<std::wstring> duplicates;           // Uebergangene Dubletten (fuer das Log).
    bool cancelled = false;
};

struct CollectOptions {
    std::function<bool()> cancelled;
    std::function<void(std::size_t directories, std::size_t files)> progress;
    std::function<void(const std::wstring& directory, DWORD error)> unreadable;
};

CollectResult CollectFiles(const std::vector<OpenSpec>& specs, const CollectOptions& options = {});

}  // namespace avtail
