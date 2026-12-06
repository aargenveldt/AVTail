#pragma once

#include <windows.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace avtail::macros {

// Makros in Pfaden, Glob-Mustern und regulaeren Ausdruecken ([13] "Fast
// Open", Makroexpansion): {x:NAME[:Param][:Format]}, expandiert bevor die
// Angabe weiter ausgewertet wird.
// - DATE: lokales Datum; Param = Offset in Tagen ("-1"); Format aus d, dd,
//   M, MM, MMM (JAN), MMMM (January), yy, yyyy, "." (Datumstrenner des
//   Betriebssystems), "\" (naechstes Zeichen woertlich), sonst woertlich.
//   Standard "yyyy-MM-dd".
// - TIMESTAMP (lokal), TIMESTAMPUTC: Param = TimeSpan
//   "[+|-][d.]HH:mm:ss[.fff]"; Format wie benutzerdefinierte .NET-Formate
//   (Invariant Culture, ":" und "/" woertlich). Standard "yyyyMMdd-HHmmss".
// Param wird nach der Grammatik des Makros gelesen (der TimeSpan enthaelt
// Doppelpunkte); Format ist der Rest bis zum ersten "}" ohne "\" davor.
// Makronamen und das Praefix "x" ohne Gross-/Kleinschreibung.

struct Problem {
    enum class Kind {
        Unclosed,       // "{x:DATE" ohne "}".
        UnknownMacro,   // detail = Name.
        InvalidParam,   // offset = Beginn des Param.
        InvalidFormat,  // offset = die beanstandete Stelle im Format.
    };
    Kind kind = Kind::Unclosed;
    std::size_t offset = 0;  // 0-basiert im ganzen Text.
    std::wstring detail;
};

// Wie der expandierte Wert in den umgebenden Text eingefuegt wird.
enum class Target {
    Plain,  // unveraendert (Pfade, Ordner).
    Glob,   // "[", "*", "?" woertlich (glob::EscapeLiteral).
    Regex,  // Metazeichen mit "\" (z.B. "." im Datum).
};

struct ExpandResult {
    std::wstring text;
    std::optional<Problem> problem;  // Gesetzt: `text` ist unbrauchbar.
};

// [20] Bezuege, deren Wert erst die Filterung kennt: {x:TRIGGER:param} bzw.
// {x:T:param} (Gruppe des Trigger-Ausdrucks einer Scoped group). Ohne
// Resolver sind sie unbekannte Makros. Param: Gruppennummer oder -name.
struct Reference {
    std::wstring value;
    bool raw = false;  // true: unmaskiert einfuegen (Platzhalter der Anzeige).
};
// `param` wie geschrieben, `macroText` das ganze Makro ("{x:T:id}") - z.B.
// um es unveraendert stehen zu lassen. nullopt: unbekannte Gruppe
// (Problem::Kind::InvalidParam, detail = param).
using ReferenceResolver =
    std::function<std::optional<Reference>(const std::wstring& param, const std::wstring& macroText)>;
bool IsReferenceMacroName(const std::wstring& name);

// Enthaelt `text` ein Makro ("{x:")?
bool ContainsMacro(const std::wstring& text);

ExpandResult Expand(const std::wstring& text, Target target, const FILETIME& nowUtc);
// Mit der aktuellen Zeit.
ExpandResult Expand(const std::wstring& text, Target target);
// Mit Bezuegen ([20]).
ExpandResult Expand(const std::wstring& text, Target target, const FILETIME& nowUtc, const ReferenceResolver& refs);

// Nur die Syntax (fuer die laufende Rueckmeldung im Dialog).
std::optional<Problem> Validate(const std::wstring& text);
std::optional<Problem> Validate(const std::wstring& text, const ReferenceResolver& refs);

// Regulaere Metazeichen mit "\" schuetzen.
std::wstring EscapeRegex(const std::wstring& text);

// Die verfuegbaren Makros fuer die Makrohilfe im Fast-Open-Dialog ([13]
// "Makrohilfe im Bearbeitungsdialog"): Name, einzufuegender Text und
// Beispiele (die Smoke-Tests pruefen, dass alle gueltig sind). Die
// Beschreibungen stehen als Ressourcen in AVTail.rc.
struct MacroInfo {
    const wchar_t* name;        // "DATE"
    const wchar_t* insertText;  // "{x:DATE}"
    std::vector<const wchar_t*> examples;
};
const std::vector<MacroInfo>& Catalog();

}  // namespace avtail::macros
