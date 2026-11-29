#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ConfigSet.h"
#include "EditableList.h"
#include "FileCollector.h"
#include "PathMacros.h"

namespace avtail {

// Fast-Open-Gruppen ([13] "Fast Open") - das Modell ohne Fensterbezug, damit
// es in AVTailSmokeTests geprueft werden kann. Persistenz:
// src/AVTail/FastOpenRegistry.h.

struct FastOpenEntry {
    enum class Kind { Glob, Regex };
    Kind kind = Kind::Glob;
    // Glob: Pfad oder Muster (relativ zum Basisordner der Gruppe).
    // Regex: der Ausdruck, unverankert gegen den Pfad relativ zu `folder`.
    std::wstring pattern;
    std::wstring folder;     // Regex: durchsuchter Ordner (leer = Basisordner).
    bool recursive = false;  // Regex: Unterordner einbeziehen.
    // [17] Zielansicht: 1 = erste (Standard), 2 = zweite.
    int view = 1;

    bool operator==(const FastOpenEntry& other) const {
        return kind == other.kind && pattern == other.pattern && folder == other.folder &&
               recursive == other.recursive && view == other.view;
    }
    bool operator!=(const FastOpenEntry& other) const { return !(*this == other); }
};

struct FastOpenGroup {
    std::wstring id;  // GUID (Zuordnung im Dialog).
    std::wstring name;
    std::wstring description;
    bool enabled = true;
    // Bezug relativer Eintraege; Makros und Umgebungsvariablen erlaubt;
    // leer = aktuelles Verzeichnis beim Programmstart.
    std::wstring baseFolder;
    std::vector<FastOpenEntry> entries;

    // Alles gleich ausser der Id.
    bool SameContent(const FastOpenGroup& other) const {
        return name == other.name && description == other.description && enabled == other.enabled &&
               baseFolder == other.baseFolder && entries == other.entries;
    }
};

// Die Liste im Dialog (Markierungen werden nicht genutzt). Der Name wird im
// Dialog geprueft - auch ein (noch) leerer Name muss sich uebernehmen
// lassen.
struct FastOpenGroupTraits {
    static bool Valid(const FastOpenGroup& group) { return !group.id.empty(); }
    static bool Same(const FastOpenGroup& a, const FastOpenGroup& b) { return a.SameContent(b); }
};
using FastOpenGroupList = EditableList<FastOpenGroup, FastOpenGroupTraits>;

// Ohne Leerzeichen am Rand.
std::wstring TrimFastOpenName(const std::wstring& name);
// Namen sind eindeutig, ohne Gross-/Kleinschreibung und ohne Leerzeichen am
// Rand verglichen. `exceptId`: die Gruppe, deren Name geprueft wird.
bool FastOpenNameTaken(const std::vector<FastOpenGroup>& groups, const std::wstring& name,
                       const std::wstring& exceptId);
// Erster freier Name `candidate(1)`, `candidate(2)`, ...
std::wstring UniqueFastOpenName(const std::vector<FastOpenGroup>& groups,
                                const std::function<std::wstring(int)>& candidate);
// Index der Gruppe (Name wie bei FastOpenNameTaken verglichen) bzw. -1.
int FindFastOpenGroupByName(const std::vector<FastOpenGroup>& groups, const std::wstring& name);
int FindFastOpenGroupById(const std::vector<FastOpenGroup>& groups, const std::wstring& id);

// Indizes nach Name aufsteigend (natuerlich, ohne Gross-/Kleinschreibung,
// bei Gleichheit nach Id); `enabledOnly` fuer das Menue.
std::vector<int> FastOpenSortedOrder(const std::vector<FastOpenGroup>& groups, bool enabledOnly);

// Pruefung eines Textfelds (Muster, Ordner, Basisordner) - erst die Makros,
// dann (nur Muster) die Syntax des expandierten Musters.
struct FastOpenTextCheck {
    std::wstring expanded;                     // Nach Makros (Ordner: auch Umgebungsvariablen).
    std::optional<macros::Problem> macro;      // Makrofehler (Position im Originaltext).
    std::optional<PathPatternProblem> syntax;  // Glob/Regex, Position im expandierten Text.
    bool Ok() const { return !macro && !syntax; }
};
FastOpenTextCheck CheckFastOpenPattern(FastOpenEntry::Kind kind, const std::wstring& pattern,
                                       const FILETIME& nowUtc);
FastOpenTextCheck CheckFastOpenFolder(const std::wstring& folder, const FILETIME& nowUtc);

// Ein Eintrag, der beim Aufloesen uebergangen wurde.
struct FastOpenSkipped {
    int entry = -1;  // -1 = der Basisordner (dann wird die ganze Gruppe uebergangen).
    enum class Field { Pattern, Folder, BaseFolder } field = Field::Pattern;
    FastOpenTextCheck check;  // Leeres Muster: check.Ok() und expanded leer.
};

struct FastOpenResolution {
    std::vector<OpenSpec> specs;  // In der Reihenfolge der Eintraege, neverReopen gesetzt.
    std::vector<FastOpenSkipped> skipped;
};

// Expandiert die Makros (Zeitpunkt `nowUtc`) und bildet die OpenSpecs.
// Relative Angaben beziehen sich auf den Basisordner, dieser (falls
// relativ oder leer) auf `startDirectory`. Glob-Eintraege ohne Wildcard
// sind Pfade (wie ClassifyArgument). Leere Muster werden uebergangen.
FastOpenResolution ResolveFastOpenGroup(const FastOpenGroup& group, const std::wstring& startDirectory,
                                        const FILETIME& nowUtc);

// Testpfad im Dialog: trifft Eintrag `entry` der Gruppe die Datei `path`
// (relativ zum Basisordner)? Ohne Dateisystem - versteckte Dateien und
// die Existenz der Datei bleiben unberuecksichtigt.
enum class FastOpenTestResult {
    Invalid,        // Eintrag oder Basisordner fehlerhaft bzw. leer.
    Match,
    NoMatch,
    OutsideFolder,  // Regex: nicht unter dem Ordner.
    InSubfolder,    // Regex: in einem Unterordner, "Unterordner einbeziehen" aus.
};
FastOpenTestResult TestFastOpenEntry(const FastOpenGroup& group, int entry, const std::wstring& path,
                                     const std::wstring& startDirectory, const FILETIME& nowUtc);

}  // namespace avtail
