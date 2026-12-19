#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "EditableList.h"
#include "EncodingChoice.h"
#include "FilterInputModel.h"
#include "HighlightRuleList.h"
#include "Highlighting.h"
#include "SpecialChars.h"

namespace avtail {

// Konfigurationssaetze ([12] GUI (in Phasen).md, Phase 13; [A1];
// docs/Decisions.md #42) - das Modell ohne Fensterbezug, damit es in
// AVTailSmokeTests geprueft werden kann.

// Id des Standard-Konfigurationssatzes; alle anderen haben eine GUID.
inline constexpr const wchar_t* kDefaultConfigSetId = L"[default]";

// Art des Namensmusters - explizit gewaehlt, Standard Glob.
enum class PatternMode { Glob, Regex };

// Die optionalen Standardeinstellungen der Anzeige eines Konfigurationssatzes
// ([A1]) - nicht gesetzt = Standard des Programms. Sie gelten beim Oeffnen
// einer Datei, beim Wechsel des Konfigurationssatzes und beim Reset der
// Symbolleiste; der Zeilenabstand bleibt dabei (Rueckfrage zu Phase 13).
struct DisplayDefaults {
    std::optional<std::wstring> fontFace;
    std::optional<int> fontPointSize;
    std::optional<Decoration> decoration;
    std::optional<COLORREF> foreground;
    std::optional<COLORREF> background;
    std::optional<EncodingChoice> encoding;
    // [24] Phase 2: Sonderzeichen (Optionen ControlChars,
    // ControlCharReplacement, ShowUnicodeFormatChars, ShowTabArrows,
    // ShowLineEnds).
    std::optional<specialchars::Mode> controlChars;
    std::optional<std::wstring> controlCharReplacement;
    std::optional<bool> showUnicodeFormatChars;
    std::optional<bool> showTabArrows;
    std::optional<bool> showLineEnds;

    bool operator==(const DisplayDefaults& other) const {
        return fontFace == other.fontFace && fontPointSize == other.fontPointSize &&
               decoration == other.decoration && foreground == other.foreground &&
               background == other.background && encoding == other.encoding &&
               controlChars == other.controlChars && controlCharReplacement == other.controlCharReplacement &&
               showUnicodeFormatChars == other.showUnicodeFormatChars && showTabArrows == other.showTabArrows &&
               showLineEnds == other.showLineEnds;
    }
    bool operator!=(const DisplayDefaults& other) const { return !(*this == other); }
    bool Empty() const { return *this == DisplayDefaults{}; }
};

struct ConfigSet {
    std::wstring id;
    std::wstring name;
    std::wstring description;
    bool visible = true;  // "Show in selection lists".
    bool patternEnabled = false;
    PatternMode patternMode = PatternMode::Glob;
    std::wstring pattern;
    std::vector<HighlightRuleEntry> rules;
    std::vector<FilterGroup> favorites;
    DisplayDefaults display;

    bool IsDefault() const { return id == kDefaultConfigSetId; }
    // Alles gleich ausser der Id - Regeln und Favoriten samt Reihenfolge
    // (und ihrer Ids).
    bool SameContent(const ConfigSet& other) const;
};

// Der Standard-Konfigurationssatz ohne Regeln und Favoriten.
ConfigSet MakeDefaultConfigSet();

// Fehler eines Namensmusters fuer die laufende Syntaxpruefung.
struct PathPatternProblem {
    enum class Kind { InvalidCharacter, UnclosedClass, Regex };
    Kind kind = Kind::InvalidCharacter;
    wchar_t character = 0;      // InvalidCharacter.
    std::wstring regexMessage;  // Regex (PCRE2, mit Position).
    std::size_t offset = 0;     // 0-basiert.
};
// Leer = gueltig. Ein leeres Muster ist gueltig (es passt nur nie).
// Glob (src/Common/Glob.h): "<", ">", "\"", "|", Steuerzeichen und eine
// nicht geschlossene Zeichenklasse sind nicht erlaubt.
std::optional<PathPatternProblem> ValidatePathPattern(PatternMode mode, const std::wstring& pattern);

// Passt `pattern` auf `path` (Rueckfrage zu Phase 13)? Immer ohne Gross-/
// Kleinschreibung; "\" und "/" gelten als gleich.
// - Glob ohne Trennzeichen prueft den Dateinamen, mit Trennzeichen den
//   kompletten Pfad. "*" passt auf beliebig viele Zeichen ausser einem
//   Trennzeichen, "**" auch ueber Trennzeichen hinweg ("**\" auch auf kein
//   Verzeichnis), "?" auf genau ein Zeichen ausser einem Trennzeichen,
//   "[abc]"/"[a-z]"/"[!abc]" auf ein Zeichen der Klasse bzw. ausserhalb.
// - Regex sucht im kompletten Pfad (nicht verankert).
// Ein leeres oder ungueltiges Muster passt nie.
bool PathPatternMatches(PatternMode mode, const std::wstring& pattern, const std::wstring& path);

// Welcher Konfigurationssatz fuer eine neu geoeffnete Datei gilt: der erste
// in der Reihenfolge der Liste mit aktivem, passendem Muster; sonst
// [default]. Liefert den Index in `sets` (0, wenn [default] fehlt).
int ChooseConfigSet(const std::vector<ConfigSet>& sets, const std::wstring& path);

// Fuer Logmeldungen: 'glob "*.log"', 'regex "..." (disabled)', "default set".
std::wstring DescribeConfigSetPattern(const ConfigSet& set);

// Fuer Logmeldungen: Inhalt eines Satzes in einer Zeile (Name, Id, Muster,
// Zahl der Regeln/Favoriten/Referenzen, gesetzte Anzeige-Standards).
std::wstring DescribeConfigSet(const ConfigSet& set);

// Reihenfolge der Auswahllisten (Symbolleiste, Menue): [default] zuerst,
// dann die sichtbaren Saetze alphabetisch (ohne Gross-/Kleinschreibung) -
// ein ausgeblendeter Satz nur, wenn er `currentId` ist. Indizes in `sets`.
std::vector<int> ConfigSetSelectionOrder(const std::vector<ConfigSet>& sets, const std::wstring& currentId);

int FindConfigSet(const std::vector<ConfigSet>& sets, const std::wstring& id);

// Namen sind eindeutig, ohne Gross-/Kleinschreibung und ohne Leerzeichen am
// Rand verglichen. `exceptId`: der Satz, dessen Name geprueft wird.
bool ConfigSetNameTaken(const std::vector<ConfigSet>& sets, const std::wstring& name,
                        const std::wstring& exceptId);
// Erster freier Name `candidate(1)`, `candidate(2)`, ... (z.B. "X (Copy)",
// "X (Copy 2)" - die Texte kommen aus der STRINGTABLE).
std::wstring UniqueConfigSetName(const std::vector<ConfigSet>& sets,
                                 const std::function<std::wstring(int)>& candidate);

// Erzeugt eine neue GUID (im Programm NewFilterGroupId(), in den Tests ein
// Zaehler).
using NewIdFunction = std::function<std::wstring()>;

// Die GUID einer Regel bzw. eines Favoriten ist programmweit eindeutig
// (Phase 14: eine Referenz nennt Satz und Id). Bis Phase 13 uebernahm die
// Kopie eines Satzes die Ids - beim Laden erhaelt jeder weitere Eintrag mit
// einer schon vergebenen (oder leeren) Id eine neue. true = etwas geaendert.
bool DeduplicateEntryIds(std::vector<ConfigSet>& sets, const NewIdFunction& newId);
// Kopie eines Satzes (Rueckfrage zu Phase 14): die eigenen Eintraege werden
// echte Kopien mit neuer Id, Referenzen bleiben Referenzen.
void RenewEntryIds(ConfigSet& set, const NewIdFunction& newId);

// Die Liste im Dialog der Konfigurationssaetze. [default] steht immer an
// erster Stelle: er laesst sich weder loeschen noch verschieben, und kein
// Satz kann vor ihn geschoben werden. Markierungen werden nicht genutzt.
struct ConfigSetTraits {
    // Der Name wird im Dialog geprueft - auch ein (noch) leerer Name muss
    // sich per Apply() in die Liste uebernehmen lassen.
    static bool Valid(const ConfigSet& set) { return !set.id.empty(); }
    static bool Same(const ConfigSet& a, const ConfigSet& b) { return a.SameContent(b); }
};

class ConfigSetList : public EditableList<ConfigSet, ConfigSetTraits> {
public:
    bool CanDeleteSet() const { return Current() > 0; }
    bool CanMoveSetUp() const { return Current() > 1; }
    bool CanMoveSetDown() const { return Current() > 0 && Current() + 1 < static_cast<int>(Entries().size()); }
    // Neuer Satz am Ende.
    void AddAtEnd(ConfigSet set) {
        SetCurrent(-1);
        Add(std::move(set));
    }
};

}  // namespace avtail
