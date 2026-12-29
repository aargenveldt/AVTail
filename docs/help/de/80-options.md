# Optionen {#options}

**Tools › Options...** öffnet den Konfigurationsdialog. Links stehen die
Seiten; eine Option kann auf mehreren Seiten erscheinen, wo sie passt.

- **Suche** (<kbd>Ctrl+F</kbd>) filtert die Optionen aller Seiten nach Titel
  und Beschreibung.
- Jede Option hat einen Button **Info** (eine ausführliche Beschreibung in
  eigenem Fenster) und einen Button **Reset** (der Standardwert, zu sehen in
  seinem Tooltip).
- **Reset Page**, **Undo Page**, **Reset All** und **Undo All Changes**
  wirken auf viele Optionen auf einmal.
- **OK** übernimmt und speichert; **Apply** übernimmt ohne zu schließen;
  **Cancel** fragt nach, bevor Änderungen verworfen werden. <kbd>Enter</kbd>
  schließt den Dialog nie.

Die meisten Optionen wirken sofort. Manche gelten für neue Tabs oder den
nächsten Filterlauf - die Beschreibung jeder Option sagt, wann.

Nicht Teil der Optionen sind Highlighting-Regeln, Favoriten und
Darstellung eines Satzes ([Konfigurationssätze](#config-sets)) sowie die
[Fast-Open-Gruppen](#files.fast-open.dialog).

## General {#options.general}

Position der Reiterleiste, maximale Länge des Dateinamens auf einem Reiter,
Schließen eines Tabs mit der mittleren Maustaste, automatisches Ausblenden
einer leeren Ansicht, Rahmenfarbe der Ansicht mit dem Fokus, Anzahl der
zuletzt geöffneten Dateien und Pfadlänge in diesem Menü, automatisches Neuladen
einer geänderten Konfigurationsdatei (und der Hinweis dazu), Anfangsgröße der
Bearbeitungsdialoge.

Hilfe: die Schriftgröße von Hilfe und Cheat-Sheets, Cheat-Sheets immer im
Vordergrund und ob <kbd>Esc</kbd> sie schließt (siehe
[Hilfefenster](#help.window)).

## Opening Files {#options.opening}

"Follow Tail" im Öffnen-Dialog vorbelegt, Rückfrage vor dem Öffnen bereits
offener Dateien und die Anzahl Dateien, ab der ein Muster vor dem Öffnen
aller Treffer nachfragt (Standard 50).

## Display {#options.display}

Standards für alle Tabs, deren Konfigurationssatz sie nicht festlegt: Schrift
(Cascadia Mono, Consolas oder Courier New), Größe, zusätzlicher
Zeilenabstand, Text- und Hintergrundfarbe. Außerdem: Zeilenumbruch in der
Hauptansicht und in den Filterergebnissen für neue Tabs, Einzug umbrochener
Zeilen, Tabs (**Tabs**: bis zum nächsten Tabstopp, Standard, oder feste
Breite; **Tab width**: Abstand der Tabstopps bzw. feste Breite in
Leerzeichen, 0–24, Standard 4; 0 blendet Tabs aus – Tabstopps zählen ab
Anfang des Zeilentexts, auch über umbrochene Teilzeilen hinweg, so werden
tabgetrennte Spalten bündig), die Darstellung von
[Sonderzeichen](#views.special-chars) (Modus, Ersatzzeichen, unsichtbare
Unicode-Zeichen, Tab-Pfeile, Zeilenenden), Highlighting ganzer Zeilen bis zum
rechten Rand und die Ausrichtung gemischter Schriftgrößen (gemeinsame
Grundlinie oder zentriert).

## Follow Tail {#options.follow-tail}

Farben für "Following" und "Paused", die Hinweisleiste in der Hauptansicht,
die Pause-Markierung am Reiter und der Anfangsmodus von "Follow Filter
Tail".

## Toolbar {#options.toolbar}

Der Inhalt der Symbolleiste: zwei Listen, **Available** und **On the
toolbar**. Doppelklick oder **Add >** / **< Remove** verschieben Einträge,
**Move up** / **Move down** ordnen sie, und der Schalter in jedem Eintrag
(oder <kbd>Space</kbd>) zeigt den Button als Symbol, Text oder beides.
Trenner lassen sich beliebig oft einfügen.

Ebenfalls hier: ob die Buttons der Filteransicht Symbol, Text oder beides
zeigen - für jeden Button der Filter-Kopfzeile einzeln (Standard: Symbol und
Text, **Word Wrap** nur Symbol) und gemeinsam für die Buttons neben der
Filtereingabe. **Follow** zeigt seinen Modus (automatisch, immer, nie) mit
dem Symbol; bei "nur Text" nennt ihn der Tooltip.

## Filter {#options.filter}

- Größe des Verlaufs, Kontextzeilen, wenn die Hauptansicht einem Treffer
  folgt, Kopfzeile eines eingeklappten Filterbereichs behalten, Restart
  hervorheben bei pausiertem Filter mit geänderter Eingabe, <kbd>F4</kbd> als
  zweite Taste für <kbd>F8</kbd>.
- Maximalgröße der Trefferliste (Standard 8 MiB).
- [Spalten](#filter.columns): Line, Time, Regex-Gruppen, text only, nur den
  Zeilentext kopieren, Zeilen zählen für Filter Tail, welche Ausdrücke
  Gruppenspalten liefern, ihre Höchstzahl, Zeitformat und Auflösung,
  Anfangsbreiten der Spalten.
- [Scoped groups](#filter.scoped-groups): max. Zeilen je offener Gruppe
  (Standard 1000), max. offene Gruppen (20), Meldung bei zwangsweisem
  Schließen.
- [Spool](#filter.export): maximale Dateigröße, maximale Dauer, minimaler
  freier Plattenplatz.
- Worttrenner für "Whole word".

## Highlighting & Search {#options.highlighting}

Größe des Highlighting-Verlaufs, Größe des Such-Caches, Hintergrund weiterer
Vorkommen eines markierten Texts und des Treffers in einer gefundenen Zeile,
Highlighting ganzer Zeilen und Ausrichtung (wie unter
[Display](#options.display)).

**Worttrenner:** die Zeichen, die für "Whole word" und
<kbd>Ctrl+Left</kbd>/<kbd>Ctrl+Right</kbd> im Edit-Modus Wörter trennen,
dazu die Klassen Leerraum, Satzzeichen und Steuerzeichen (standardmäßig alle
an). Anfang und Ende einer Zeile gelten immer als Trenner.

## Encoding & Line Endings {#options.encoding}

Standardkodierung für neue Tabs (Auto oder eine feste Kodierung), der
Rückfallwert, wenn die Erkennung scheitert (ANSI oder UTF-8), die
ANSI-Codepage (0 = System) und die Zeilenenden (CR und LF, nur CR+LF, nur
LF).

## Copy {#options.copy}

Die Größe, ab der AVTail vor dem Kopieren nachfragt (Standard 100 MB), und
die Maximalgröße der HTML-Fassung von "Copy with Highlighting" (Standard
10 MB; darüber wird nur Text kopiert).

## Diagnostic Logging {#options.logging}

Schaltet das [Diagnose-Log](#troubleshooting.logging) ein und legt Level,
Datei, aufbewahrte Generationen, Maximalgröße, eine neue Datei bei jedem
Start, die Art des Hinweises, wenn die Datei nicht geöffnet werden kann, und
Absturzabbilder (Crash dumps) fest.

## Advanced {#options.advanced}

Drei Seiten für technische Werte, jede mit einem Warnhinweis: Die Standards
passen in fast allen Fällen.

- **Advanced: Buffers** - wie viel einer Datei beim Folgen, Scrollen oder
  Springen gelesen wird, die maximale Länge einer Zeile, wie viele Treffer
  die Trefferansicht auf einmal lädt.
- **Advanced: Timing & Activity** - Abfrageintervall, Erkennung gelöschter
  Dateien, Aktualisierung der Anzeigen, Anzeigedauer der Hinweise,
  Scroll-Geschwindigkeiten, die Zeit für zweimal und dreimal <kbd>Esc</kbd>,
  die Stufen der Aktivitätsanzeigen.
- **Advanced: Colors & Markers** - Farben und Größen der Leiste am linken
  Rand (Gutter), der Symbole für Treffer, Trigger und Terminator, der
  Hinweiszeilen der Trefferansicht und der Referenzsymbole sowie der
  Kürzel-Kästchen und Tab-Pfeile der [Sonderzeichen](#views.special-chars).

## Export und Import {#options.transfer}

**Tools › Export Configuration...** schreibt die Konfiguration in eine
TOML-Datei; **Tools › Import Configuration...** liest eine ein.

- Ein Baum mit Checkboxen wählt, was übertragen wird: Optionen,
  Konfigurationssätze (jeder Satz mit Highlighting, Favoriten, Darstellung),
  Fast-Open-Gruppen, Symbolleiste, Verlauf und so weiter.
- **Export with explanations** fügt die Beschreibung jeder Option als
  Kommentar hinzu.
- Beim Import lassen sich Konfigurationssätze und Fast-Open-Gruppen
  **zusammenführen** (nach Namen; vorhandene Einträge werden aktualisiert)
  oder **ersetzen**.
- `--export-config=<Datei>` und `--import-config=<Datei>` bewirken dasselbe
  von der Kommandozeile aus.

## Wo die Konfiguration gespeichert wird {#options.storage}

Standardmäßig hält AVTail seine Konfiguration in der Registry
(`HKEY_CURRENT_USER\Software\Aargenveldt\AVTail`).

- **Tools › Configuration from File...** verwendet stattdessen eine
  TOML-Datei, zum Beispiel um sie neben einer portablen Installation
  abzulegen oder sie weiterzugeben. "Remember this file" macht sie zum
  Standard. `--config-file=<Datei>` wählt eine Datei für einen Lauf.
- **Tools › Configuration from Registry** kehrt zur Registry zurück (mit dem
  Angebot, vorher zu exportieren).
- **Tools › Reload Configuration** liest die Konfiguration neu ein, zum
  Beispiel nachdem eine andere Instanz oder ein Editor sie geändert hat. Eine
  Konfigurationsdatei, die sich auf der Platte ändert, kann auch automatisch
  neu geladen werden (Option unter [General](#options.general)).
- **Tools › Clear Configuration from Registry...** löscht nach einer
  Rückfrage alle Registry-Einträge von AVTail (mit dem Angebot, vorher zu
  exportieren).
