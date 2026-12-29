# Ansichten und Navigation {#views}

Die Hauptansicht zeigt die Datei, die Trefferansicht des Filterbereichs die
Filterergebnisse. Beide verhalten sich gleich: Dieselben Tasten bewegen,
markieren und kopieren.

## Hauptansicht {#views.main}

Die Hauptansicht zeigt den Inhalt der Datei in Schrift und Farben des
Konfigurationssatzes, mit den angewendeten
[Highlighting-Regeln](#highlighting). Eine schmale Leiste am linken Rand
markiert den Anfang jeder Zeile (nützlich bei Zeilenumbruch) und die Zeilen,
die Filtertreffer sind.

- Der senkrechte Rollbalken steht für die Dateigröße, nicht für die
  Zeilenzahl; durch Ziehen springst du an jede Stelle einer großen Datei.
- **Word wrap** (<kbd>Alt+Z</kbd>) bricht lange Zeilen um; Folgezeilen
  werden eingerückt. Der Button **Word Wrap** der Symbolleiste tut dasselbe;
  die Trefferansicht hat einen eigenen Schalter (**View › Word Wrap in Filter
  Results** oder derselbe Button in der
  [Filter-Kopfzeile](#filter.panel)).
- Gelesen wird nur der Bereich um den sichtbaren Teil. Ein Sprung in die
  Mitte einer Datei von mehreren Gigabyte dauert nicht spürbar.

## Navigation und Markierung {#views.navigation}

| Taste | Funktion |
|---|---|
| <kbd>Up</kbd> / <kbd>Down</kbd> | aktuelle Zeile bewegen (die einzige markierte Zeile) |
| <kbd>Page Up</kbd> / <kbd>Page Down</kbd> | aktuelle Zeile um eine Seite bewegen |
| <kbd>Shift</kbd> + obige Tasten | Markierung vom Anker aus erweitern |
| <kbd>Ctrl+Shift</kbd> + obige Tasten | erweitern und andere markierte Bereiche behalten |
| <kbd>Ctrl+Up</kbd> / <kbd>Ctrl+Down</kbd>, <kbd>Ctrl+Page Up/Down</kbd> | nur scrollen |
| <kbd>Ctrl+Home</kbd> / <kbd>Ctrl+End</kbd> | Anfang / Ende der Datei; <kbd>Ctrl+End</kbd> nimmt das Folgen wieder auf |
| <kbd>Home</kbd> / <kbd>End</kbd>, <kbd>Left</kbd> / <kbd>Right</kbd> | horizontal scrollen |
| <kbd>F6</kbd> | zwischen Haupt- und Trefferansicht wechseln |
| zweimal <kbd>Esc</kbd> | Markierung verwerfen |
| <kbd>Shift+F10</kbd>, Kontextmenütaste | Kontextmenü |

Mit der Maus: Ein Klick markiert eine Zeile, <kbd>Shift</kbd>+Klick einen
Bereich, <kbd>Ctrl</kbd>+Klick fügt eine Zeile hinzu oder nimmt sie heraus,
Ziehen markiert und rollt am Rand. Ein Doppelklick startet den
[Edit-Modus](#views.edit-mode).

Eine in der Trefferansicht markierte Zeile wird auch in der Hauptansicht
markiert und in den sichtbaren Bereich geholt (mit einigen Zeilen Kontext
darüber).

## Follow Tail {#views.follow-tail}

Mit **Follow Tail** bleibt die Hauptansicht am Ende der Datei und zeigt neue
Zeilen, sobald sie ankommen.

- <kbd>Ctrl+T</kbd>, **View › Follow Tail** oder der Button
  **Following/Paused** der Symbolleiste schalten es an und aus.
- Nach oben scrollen, eine Zeile markieren oder den Edit-Modus starten
  **pausiert** das Folgen. Unten in der Hauptansicht erscheint eine
  Hinweisleiste "Follow Tail paused", und der Reiter bekommt eine
  bernsteinfarbene Markierung.
- Ein Klick auf die Hinweisleiste oder <kbd>Ctrl+End</kbd> nimmt das Folgen
  wieder auf.

Farben und Hinweisleiste lassen sich auf der Seite
[Follow Tail](#options.follow-tail) ändern. Die Trefferansicht hat ein
eigenes **Follow Filter Tail**, siehe [Filtermodi](#filter.modes).

## Goto Line {#views.goto}

**Edit › Goto Line...** (<kbd>Ctrl+G</kbd>) bewegt die aktuelle Zeile in der
Zielansicht (der Ansicht mit dem Fokus) um eine Anzahl Zeilen.

- Gib eine relative Zahl wie `100` oder `-20` ein. Der letzte Wert ist
  vorbelegt, so springt <kbd>Enter</kbd> erneut um denselben Betrag.
- **Select range** (oder <kbd>Ctrl+Enter</kbd>) erweitert die Markierung,
  statt sie zu verschieben.
- In einer großen Datei kann der Sprung einen Moment dauern (Wartecursor);
  <kbd>Esc</kbd> bricht ihn ab.

## Edit-Modus {#views.edit-mode}

Der Edit-Modus setzt eine Einfügemarke in eine Zeile, damit du Teile davon
markieren und kopieren kannst. Die Zeile selbst wird nie verändert.

- Start mit <kbd>F2</kbd> oder Doppelklick; <kbd>Esc</kbd> beendet ihn.
- <kbd>Left</kbd>/<kbd>Right</kbd> bewegen um ein Zeichen,
  <kbd>Ctrl+Left</kbd>/<kbd>Ctrl+Right</kbd> um ein Wort, <kbd>Home</kbd>/
  <kbd>End</kbd> an Anfang oder Ende. <kbd>Shift</kbd> markiert.
- Ein Doppelklick markiert ein Wort, ein Dreifachklick eine Folge von
  Zeichen ohne Leerzeichen (einen Pfad oder eine URL). Mit <kbd>Ctrl</kbd>
  wird das Wort als weiterer Bereich hinzugefügt.
- Ist genau ein Bereich markiert, bekommen alle anderen Vorkommen desselben
  Texts in der Ansicht einen hellen grüngelben Hintergrund.
- <kbd>Ctrl+C</kbd> kopiert die markierten Zeichen.

## Find {#views.find}

**Edit › Find...** (<kbd>Ctrl+F</kbd>) durchsucht die Hauptansicht oder die
Trefferansicht (der Titel des Dialogs nennt sie) nach einem Text oder
regulären Ausdruck.

- Die Eingabe funktioniert wie die [Filtereingabe](#filter.input)
  (Regex/Textsearch, Ignore Case, Whole word, Invert match, Verlauf), nimmt
  aber einen einzelnen Ausdruck.
- **Forward / Backward** suchen ab der aktuellen Zeile; **From the start /
  From the end** durchsuchen die ganze Datei.
- Während einer Suche zeigt eine Aktivitätsanzeige oben rechts in der
  Ansicht den Fortschritt und einen Button **Cancel** (<kbd>Esc</kbd>).
- <kbd>F3</kbd> / <kbd>Shift+F3</kbd> setzen die letzte Suche fort. Schon
  gefundene Treffer kommen aus einem Cache, daher geht das Vor und Zurück
  schnell.
- Die gefundene Zeile wird zur aktuellen Zeile; die Treffer darin bekommen
  einen orangefarbenen Hintergrund.

## Kopieren {#views.copy}

| Befehl | Ergebnis |
|---|---|
| **Edit › Copy** (<kbd>Ctrl+C</kbd>) | die markierten Zeilen als Text |
| **Copy with Highlighting** (<kbd>Ctrl+Shift+C</kbd>) | Text plus eine HTML-Fassung mit Farben und Schriften des Highlightings (zum Einfügen in Word oder eine E-Mail) |
| **Select All** (<kbd>Ctrl+A</kbd>) | alle Zeilen der Zielansicht (in der Trefferansicht: alle Treffer) |
| **Copy Full Path** | der vollständige Pfad der Datei |

In der Trefferansicht mit Spalten stellt das Kopieren die sichtbaren Spalten
vor den Zeilentext, getrennt durch Tabulatoren; **Copy Text Only** kopiert
nur die Zeilen. Ein Rechtsklick auf eine Zelle (Zeilennummer, Zeit oder
eine Gruppe) bietet **Copy Cell** an: es kopiert nur den Inhalt dieser
Zelle, unabhängig von der Markierung. Bei sehr großen Markierungen fragt AVTail vor dem Kopieren
nach (siehe [Copy](#options.copy)).

## Darstellung {#views.display}

Schrift, Größe, Zeilenabstand, Farben und Kodierung werden je Tab
eingestellt:

- **View › Font**: Larger / Smaller (<kbd>Ctrl+Plus</kbd> /
  <kbd>Ctrl+Minus</kbd>), Font Size, Font..., Line Spacing Larger / Smaller.
- Der Dialog **Font...** wählt Schrift und Größe sowie die Auszeichnungen
  (unterstrichen, durchgestrichen, doppelt durchgestrichen, gesperrt).
- **View › Reset Display** kehrt zu den Standards des Konfigurationssatzes
  zurück.
- Dieselben Befehle stehen in der Symbolleiste.

Die Standards kommen aus dem Konfigurationssatz (Seite Display des
[Dialogs der Konfigurationssätze](#config-sets.dialog)) und, wo der Satz sie
nicht festlegt, von der Seite [Display](#options.display) der Optionen.

## Sonderzeichen {#views.special-chars}

Logs enthalten mitunter Steuerzeichen, z.B. wenn Protokolldaten
mitgeschrieben werden. AVTail zeigt sie definiert an, statt es der Schrift zu
überlassen:

- **Abbreviations** (Standard): der übliche Kurzname in einem kleinen
  Kästchen mit abgerundeten Ecken, z.B. `ESC`, `STX`, `NUL`, `CR` oder `DEL`.
  Das Kästchen hat die Textfarbe des umgebenden Texts und das Kürzel dessen
  Hintergrundfarbe – so bleibt es auch in hervorgehobenem und markiertem Text
  lesbar.
- **Replacement Character**: ein festes Zeichen, Standard `¿`.
- **Off**: so, wie die Schrift sie zeichnet.

Erfasst werden die Steuerzeichen C0, DEL und C1 und, sofern nicht
abgeschaltet, unsichtbare Unicode-Zeichen: Bidi-Steuerzeichen (`LRM`, `RLO`,
…), Zero-Width-Zeichen (`ZWSP`, `ZWJ`, …), ein BOM mitten im Text (`BOM`),
weiche Trennzeichen (`SHY`) und Tag-Zeichen (`TAG A`). Als Kästchen
gezeichnet ordnen Bidi-Steuerzeichen die Zeile nicht mehr um: sie erscheint
in der Reihenfolge, in der sie in der Datei steht.

Ein Tab ist so breit wie die eingestellte Zahl Leerzeichen; **Tab Arrows**
zeichnet einen Pfeil darüber.

**Line Ends** zeigt hinter jeder Zeile, wie sie in der Datei endete: `CR`
`LF`, `LF` oder `CR`, immer als Kästchen. Eine Zeile ohne Ende (die letzte,
solange sie noch geschrieben wird) hat keinen Marker. Die Marker erscheinen
in der Haupt- und in der Filteransicht; sie lassen sich weder markieren noch
kopieren.

Nur die Anzeige ändert sich: Markieren, Kopieren, Suchen, Filtern und die
Highlighting-Regeln sehen weiterhin die Originalzeichen (eine Regel wie
`\x1B\[[0-9;]*m` trifft weiter, und ihr Format gilt auch für das Kästchen).

**View › Special Characters** schaltet Modus, Unicode-Formatzeichen,
Tab-Pfeile und Zeilenenden für den aktiven Tab um (Haupt- und Filteransicht gemeinsam);
**Reset to Configuration** und **View › Reset Display** kehren zu den Werten
von Konfigurationssatz und Optionen zurück. Der Symbolleisten-Knopf
**Special Characters** (¶) schaltet zwischen Abbreviations und Off um.
