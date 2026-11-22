#pragma once

#include <windows.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace avtail::glob {

// Die eine Glob-Implementierung des Programms ([13] "Wildcards beim Oeffnen
// von Dateien"; Namensmuster der Konfigurationssaetze, [12] Phase 13):
// - "*" beliebig viele Zeichen ausser einem Pfadtrennzeichen, "?" genau
//   eines; "**" auch ueber Trennzeichen hinweg ("**\" auch auf kein
//   Verzeichnis).
// - "[abc]", "[a-z]" ein Zeichen der Klasse, "[!abc]" eines ausserhalb (nie
//   ein Trennzeichen). Ein "]" direkt nach "[" bzw. "[!" gehoert zur
//   Klasse; ein woertliches "[" schreibt man "[[]".
// - "\" und "/" sind gleichwertig, Gross-/Kleinschreibung zaehlt nicht.

struct Problem {
    enum class Kind { InvalidCharacter, UnclosedClass };
    Kind kind = Kind::InvalidCharacter;
    wchar_t character = 0;   // InvalidCharacter.
    std::size_t offset = 0;  // 0-basiert; bei UnclosedClass das "[".
};
// Leer = gueltig. Nicht erlaubt: "<", ">", "\"", "|", Steuerzeichen und eine
// nicht geschlossene Klasse.
std::optional<Problem> Validate(const std::wstring& pattern);

// Enthaelt `text` "*", "?" oder "["?
bool HasWildcard(const std::wstring& text);

// Passt `pattern` auf den ganzen `text`? Ungueltig = nie.
bool Match(const std::wstring& pattern, const std::wstring& text);

// "[", "*" und "?" aus fremdem Text (z.B. einer Makro-Expansion) woertlich
// nehmen.
std::wstring EscapeLiteral(const std::wstring& text);

// --- Expansion im Dateisystem ------------------------------------------------

// Absolut machen: relativ zu `baseDirectory` (leer = aktuelles Verzeichnis),
// "." und ".." aufgeloest, "/" zu "\"; Wildcards bleiben stehen.
std::wstring MakeAbsolute(const std::wstring& path, const std::wstring& baseDirectory);

struct ExpandOptions {
    // Bezug relativer Muster (leer = aktuelles Verzeichnis).
    std::wstring baseDirectory;
    // true = abbrechen (wird je Verzeichnis gefragt).
    std::function<bool()> cancelled;
    // Je durchsuchtem Verzeichnis: Anzahl Verzeichnisse, Anzahl Treffer.
    std::function<void(std::size_t directories, std::size_t files)> progress;
    // Ein Verzeichnis liess sich nicht lesen (z.B. keine Rechte).
    std::function<void(const std::wstring& directory, DWORD error)> unreadable;
};

struct ExpandResult {
    std::vector<std::wstring> files;  // Volle Pfade, natuerlich sortiert, ohne Dubletten.
    bool cancelled = false;
};

// Sucht die Dateien zu `pattern` (nur Dateien, keine Verzeichnisse).
// Versteckte und Systemdateien sowie Namen mit "." am Anfang - auch Ordner
// auf dem Weg - nur, wenn der zugehoerige Musterbestandteil woertlich ist
// oder selbst mit "." beginnt. "**" folgt keinen Verknuepfungen/Junctions.
// Lange Pfade (> MAX_PATH) werden unterstuetzt.
ExpandResult Expand(const std::wstring& pattern, const ExpandOptions& options = {});

// Ohne Gross-/Kleinschreibung, Zahlen natuerlich ("app2" vor "app10").
bool NaturalLess(const std::wstring& a, const std::wstring& b);
void SortNatural(std::vector<std::wstring>& paths);

}  // namespace avtail::glob
