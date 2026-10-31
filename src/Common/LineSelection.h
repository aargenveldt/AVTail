#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace avtail {

// Markierte Zeilen einer Textansicht ([12] GUI (in Phasen).md, Phase 7;
// docs/Decisions.md #31) - reine Logik ohne Fensterbezug, damit sie in
// AVTailSmokeTests geprueft werden kann.
//
// Eine Zeile ist ein halboffener Bereich [start, end) von Schluesseln: in
// der Hauptansicht Datei-Offsets (Zeilenanfang bis Anfang der Folgezeile),
// in der Trefferansicht die Offsets der Treffer (Treffer bis naechster
// Treffer). Ueber Offsets statt Pufferindizes bleibt die Markierung beim
// Rollen und beim Nachladen des Anzeigepuffers stabil. Ist das Ende einer
// Zeile nicht bekannt (letzte Zeile im Puffer), genuegt start + 1 - dann
// verschmilzt sie nur nicht mit einer angrenzenden Markierung; gefragt wird
// ohnehin immer nach dem Zeilenanfang (Contains()).
//
// Aufbau: feste Bereiche plus EIN laufender Bereich vom Anker zur aktuellen
// Zeile, den Shift-Klick/Shift+Cursor/Ziehen veraendern. Ctrl+Klick
// uebernimmt den laufenden Bereich in die festen und beginnt einen neuen.
// Ranges() liefert die Vereinigung - sortiert, verschmolzen.
class LineSelection {
public:
    struct Range {
        std::int64_t start = 0;
        std::int64_t end = 0;  // exklusiv.
        bool operator==(const Range& other) const { return start == other.start && end == other.end; }
    };

    bool Empty() const { return fixed_.empty() && (!anchor_ || anchorDeselected_); }
    void Clear();

    // Linksklick: nur noch diese Zeile.
    void Select(Range line);
    // Ctrl+Linksklick auf eine nicht markierte Zeile: zusaetzlich markieren.
    void Add(Range line);
    // Ctrl+Linksklick auf eine markierte Zeile: nur sie abwaehlen (ein
    // Bereich zerfaellt dabei ggf. in zwei). Sie bleibt die aktuelle Zeile.
    void Remove(Range line);
    // Shift-Klick/Shift+Cursor/Ziehen: der laufende Bereich reicht vom Anker
    // bis `line`. `keepOthers` (Ctrl gehalten): die uebrigen Markierungen
    // bleiben, sonst entfallen sie. Ohne Anker wie Select().
    void ExtendTo(Range line, bool keepOthers);
    // Bereich von `from` bis `to` (je inkl.) - "Goto Line" mit "Select
    // range": ersetzt die Markierung bzw. ergaenzt sie (`keepOthers`); die
    // aktuelle Zeile ist danach `to`.
    void SelectSpan(Range from, Range to, bool keepOthers);

    bool Contains(std::int64_t lineStart) const;
    // Sortiert, ueberschneidungsfrei, aneinandergrenzende verschmolzen.
    std::vector<Range> Ranges() const;

    // Die aktuelle Zeile ([12]: das zuletzt bewegte Ende) - leer, solange
    // nichts markiert wurde.
    std::optional<Range> Current() const { return current_; }

private:
    static void Merge(std::vector<Range>& ranges);
    static Range Span(Range a, Range b);
    void CommitRunning();

    std::vector<Range> fixed_;       // sortiert, verschmolzen.
    std::optional<Range> anchor_;    // Anfang des laufenden Bereichs.
    std::optional<Range> current_;   // Ende des laufenden Bereichs bzw. zuletzt angeklickte Zeile.
    // Nach Remove(): Anker und aktuelle Zeile sind die abgewaehlte Zeile,
    // ein laufender Bereich existiert (noch) nicht.
    bool anchorDeselected_ = false;
};

}  // namespace avtail
