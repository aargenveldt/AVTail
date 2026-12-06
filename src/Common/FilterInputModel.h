#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "FilterProgram.h"
#include "LineFilterEngine.h"
#include "Matcher.h"

namespace avtail {

// Eingabebereich der Filteransicht ([12] GUI (in Phasen).md, Phase 9;
// [A1]; docs/Decisions.md #33) - das Modell ohne Fensterbezug, damit es in
// AVTailSmokeTests geprueft werden kann.

// Ein Suchtext/-ausdruck samt der vom Benutzer gewaehlten Optionen ([A1]:
// "Zu einem einzelnen Filtertext/-ausdruck werden immer auch die [...]
// Optionen vermerkt").
struct FilterEntry {
    std::wstring text;
    SearchMode mode = SearchMode::Regex;  // [12]: Standardoption "Regex".
    bool caseInsensitive = false;
    bool wholeWord = false;  // nur bei SearchMode::PlainText wirksam.
    bool invert = false;
    std::wstring description;  // [A1]: optional, je Eintrag einer Gruppe.

    // Gleicher Text und gleiche (wirksame) Optionen - die Beschreibung zaehlt
    // nicht.
    bool SameAs(const FilterEntry& other) const;
    FilterExpression ToExpression() const;
};

// Eine Gruppe von Suchtexten/-ausdruecken ([A1]: jeder Favorit ist eine
// Liste; eine direkte Eingabe ergibt eine Gruppe mit einem Element).
struct FilterGroup {
    std::wstring id;  // GUID-Text; leer fuer Schnelleintraege.
    std::wstring name;
    std::wstring description;
    std::vector<FilterEntry> entries;
    // Phase 14: leer = im Satz definiert; sonst Referenz auf den Favoriten
    // `id` des Satzes `refSet` (Inhalt = Kopie des Originals, nur zur
    // Anzeige). Verlauf und Schnelleintraege sind nie Referenzen.
    std::wstring refSet;
    // [20] Typ und Einstellungen einer Scoped group (bei einer List of
    // expressions ohne Bedeutung).
    FilterGroupKind kind = FilterGroupKind::List;
    bool hasTerminator = false;  // das letzte Element ist der Terminator.
    std::uint32_t maxLines = 0;  // je offener Gruppe; 0 = Programmvorgabe.
    bool singleOpen = false;     // "Only one open group at a time".

    bool IsReference() const { return !refSet.empty(); }
    bool IsMulti() const { return entries.size() > 1; }
    bool IsScoped() const { return kind == FilterGroupKind::Scoped; }
    // Gleiche Eintraege in gleicher Reihenfolge und - bei einer Scoped group -
    // gleiche Einstellungen (Name/Beschreibung zaehlen nicht) - "exakt
    // gleicher Eintrag" fuer Verlauf und Favoriten ([20] "Anzeige").
    bool SameContent(const FilterGroup& other) const;
    // Typ und Einstellungen von `other` uebernehmen (nicht die Eintraege).
    void CopySettingsFrom(const FilterGroup& other);
    // Das Filterprogramm fuer die Engine; `defaultMaxLines`/`maxOpenGroups`
    // aus der Programmkonfiguration ([20] "Failsafes").
    FilterProgram ToProgram(std::uint32_t defaultMaxLines = kDefaultScopedMaxLines,
                            std::uint32_t maxOpenGroups = kDefaultScopedMaxOpenGroups) const;
    // Was die Liste in der Spalte "Suchtext" zeigt: der Ausdruck, bei einer
    // Gruppe mit mehreren Eintraegen "[x] " + der erste ([12]).
    std::wstring ListText() const;
    // Womit die Gruppe in der Eingabezeile steht: ihr Bezeichner, ohne einen
    // solchen der erste Ausdruck ([12] "Eingabeverhalten").
    std::wstring AddressText() const;
    std::vector<FilterExpression> ToExpressions() const;
};

// Die letzten n verwendeten Filterausdruecke - programmweit, ueber alle
// Konfigurationssaetze ([12] Rueckfrage 4). Zuletzt verwendet zuerst; ein
// erneut verwendeter Eintrag wandert an den Kopf statt doppelt zu stehen.
class FilterHistory {
public:
    explicit FilterHistory(std::size_t capacity = 50) : capacity_(capacity) {}

    // Ein inhaltsgleicher Eintrag - bzw. bei einer benannten Gruppe einer
    // gleichen Namens ([20] Nachtrag) - wandert an den Kopf.
    void Use(const FilterGroup& group);
    // [20] Nachtrag "Bearbeiten ersetzt": `origin` (der Ausgangsstand des
    // Gruppendialogs) wird durch `group` ersetzt - an den Kopf.
    void Replace(const FilterGroup& origin, const FilterGroup& group);
    const std::vector<FilterGroup>& Entries() const { return entries_; }
    void SetEntries(std::vector<FilterGroup> entries);  // Laden; auf die Kapazitaet gekuerzt.
    std::size_t Capacity() const { return capacity_; }
    // Neue Kapazitaet ([14] Konfigurationsoption); kuerzt sofort.
    void SetCapacity(std::size_t capacity);

private:
    std::size_t capacity_;
    std::vector<FilterGroup> entries_;
};

// [20] Nachtrag: Namen von Filtergruppen. Gleich = ohne Leerraum am Rand und
// ohne Beachtung der Gross-/Kleinschreibung; ein leerer Name ist keinem gleich.
bool SameGroupName(const std::wstring& a, const std::wstring& b);
// Derselbe Eintrag wie `origin`: bei einem benannten Ausgangsstand der gleiche
// Name, sonst ein unbenannter, inhaltsgleicher Eintrag.
bool IsSameGroupAs(const FilterGroup& entry, const FilterGroup& origin);
// "Save as new": `name`, bzw. "name (2)", "name (3)" ..., so dass kein
// Favorit und kein Verlaufseintrag so heisst. Ein vorhandener Zaehler am
// Ende von `name` wird fortgesetzt. Leer bleibt leer.
std::wstring UniqueGroupName(const std::wstring& name, const std::vector<FilterGroup>& favorites,
                             const std::vector<FilterGroup>& history);

// Fuegt `group` den Favoriten hinzu, sofern dort kein inhaltsgleicher Eintrag
// steht ([12]: "nicht nochmals aufgenommen"). true = hinzugefuegt.
bool AddFavorite(std::vector<FilterGroup>& favorites, const FilterGroup& group);

// Autovervollstaendigung ([12] "Eingabeverhalten"): der erste Kandidat -
// Favoriten vor dem Verlauf -, dessen Bezeichner oder (erster) Ausdruck mit
// `typed` beginnt (Gross-/Kleinschreibung egal) und laenger ist. Ergebnis:
// der vollstaendige Text fuer die Eingabezeile und die Gruppe dazu.
struct Completion {
    std::wstring text;
    FilterGroup group;
    bool favorite = false;
};
std::optional<Completion> AutoComplete(const std::wstring& typed, const std::vector<FilterGroup>& favorites,
                                       const std::vector<FilterGroup>& history);

// Listenfilter ([12]: Treffer "an beliebigen Orten [...] von Bezeichner und
// Suchtext/-ausdruck", hervorgehoben): alle Fundstellen von `needle` in
// `haystack` (Gross-/Kleinschreibung egal) als [Anfang, Laenge).
std::vector<std::pair<std::size_t, std::size_t>> FindAllCaseless(const std::wstring& haystack,
                                                                 const std::wstring& needle);

// Zeilen der Ausklappliste der Eingabezeile ([12] Phase 9, "Liste der
// Suchtexte/-ausdruecke"): Kopfzeile der Favoriten, die Favoriten, eine
// Trennzeile, die zuletzt verwendeten. Ohne Favoriten entfallen Kopf- und
// Trennzeile; eingeklappt bleibt von den Favoriten nur die Kopfzeile (und die
// Trennzeile entfaellt). `filter` (Listenfilter, nur bei leerer Eingabezeile):
// nur Eintraege, deren Bezeichner oder Listentext ihn enthalten - mit den
// Fundstellen fuer die Hervorhebung.
struct FilterListRow {
    enum class Kind { FavoritesHeader, Favorite, Separator, Recent };
    Kind kind = Kind::Recent;
    std::size_t index = 0;  // in favorites bzw. history.
    std::vector<std::pair<std::size_t, std::size_t>> nameSpans;
    std::vector<std::pair<std::size_t, std::size_t>> textSpans;
};
std::vector<FilterListRow> BuildFilterListRows(const std::vector<FilterGroup>& favorites,
                                               const std::vector<FilterGroup>& history, bool favoritesCollapsed,
                                               const std::wstring& filter);

// Statuszeile im Kopfbereich der Filteransicht ([12] Phase 9, "Label zur
// Statusanzeige"). `paused`/`stopped`: der Lauf ist pausiert bzw. vom
// Benutzer gestoppt; `rolledOver`: die Datei rotierte bzw. wurde geloescht,
// seit der Lauf begann (die Ergebnisse wurden dabei verworfen). Leer, wenn
// keine Suchoperation aktiv ist und keine Ergebnisse vorliegen.
struct FilterStatusLine {
    FilterStatus status;
    bool paused = false;
    bool stopped = false;
    bool rolledOver = false;
};
std::wstring FilterStatusText(const FilterStatusLine& line);

// Rueckgaengig der Eingabezeile ([12]: "ueber alle Schritte bis zum Beginn
// der aktuellen Editiersitzung (aber max. 50 Schritte)" und 3x ESC stellt den
// Zustand zu Sitzungsbeginn wieder her - Inhalt und Optionen).
struct EditState {
    std::wstring text;
    std::size_t selectionStart = 0;
    std::size_t selectionEnd = 0;
    FilterEntry options;  // text bleibt leer - nur die Optionen.
    bool operator==(const EditState& other) const;
};

class EditUndoStack {
public:
    static constexpr std::size_t kMaxSteps = 50;

    // Beginn einer Editiersitzung.
    void Begin(const EditState& initial);
    // Vor jeder Aenderung den bisherigen Zustand ablegen (gleiche Zustaende
    // hintereinander nur einmal); aelteste Schritte fallen ueber kMaxSteps.
    void Push(const EditState& before);
    // Der zuletzt abgelegte Zustand, oder leer am Sitzungsbeginn.
    std::optional<EditState> Undo();
    const EditState& Initial() const { return initial_; }
    std::size_t Steps() const { return steps_.size(); }

private:
    EditState initial_;
    std::vector<EditState> steps_;
};

}  // namespace avtail
