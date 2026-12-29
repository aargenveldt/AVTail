## Symbole des Filterbereichs {#cheat.filter-symbols}

### Filterzustand (Reiter und Filter-Kopfzeile) {#cheat.filter-symbols.state}

| Symbol | Bedeutung |
|---|---|
| ![tail](avtail:indicator/tail) | Filter läuft, Filter Tail an (neue Zeilen werden gefiltert) |
| ![cf-tail](avtail:indicator/cf-tail) | die ganze Datei wird durchsucht, danach geht es mit Filter Tail weiter |
| ![cf](avtail:indicator/cf) | ganze Datei ohne Filter Tail (magenta) |
| ![paused](avtail:indicator/paused) | Filter pausiert |
| ![none](avtail:indicator/none) | kein Filter aktiv |
| ![spool](avtail:indicator/spool) | die Ergebnisse werden in eine Datei gespoolt (roter Punkt am Reiter) |

### Aktivitätsanzeige {#cheat.filter-symbols.activity}

| Symbol | Bedeutung |
|---|---|
| ![idle](avtail:meter/idle) | eine Weile keine Treffer (bzw. am Reiter keine neuen Zeilen) - grau nach 10 s |
| ![low](avtail:meter/low) | einige Treffer pro Sekunde während der letzten 3 s |
| ![full](avtail:meter/full) | 100 oder mehr Treffer pro Sekunde |

Am Reiter zählt die Anzeige neue Zeilen der Datei, in der Filter-Kopfzeile
Treffer. Die Stufen sind Optionen auf der Seite [Advanced](#options.advanced).

### Buttons der Kopfzeile {#cheat.filter-symbols.buttons}

| Button | Funktion | Taste |
|---|---|---|
| ![start](avtail:button/start) | Start | <kbd>F9</kbd> |
| ![restart](avtail:button/restart) | Restart (Eingabe oder Konfiguration geändert) | <kbd>F9</kbd> |
| ![pause](avtail:button/pause) | Pause / Resume | <kbd>Ctrl+F9</kbd> |
| ![stop](avtail:button/stop) | Stop | <kbd>Shift+F9</kbd> |
| ![clear](avtail:button/clear) | Ergebnisse leeren | <kbd>Ctrl+Shift+F9</kbd> |
| ![auto](avtail:button/follow-auto) | Follow Filter Tail: automatisch | <kbd>Shift+F7</kbd> |
| ![always](avtail:button/follow-always) | Follow Filter Tail: immer | <kbd>Shift+F7</kbd> |
| ![never](avtail:button/follow-never) | Follow Filter Tail: nie | <kbd>Shift+F7</kbd> |
| ![favorites](avtail:button/favorites) | Favoriten-Dialog | <kbd>Ctrl+Shift+D</kbd> |
| ![add](avtail:button/add) | die Eingabe zu den Favoriten hinzufügen | <kbd>Ctrl+D</kbd> |
| ![collapse](avtail:button/collapse) ![expand](avtail:button/expand) | Trefferansicht ein- / ausklappen | <kbd>F8</kbd> |
| ![wrap](avtail:button/word-wrap) | Zeilenumbruch in der Trefferansicht | |

### Eingabezeile {#cheat.filter-symbols.input}

| Symbol | Bedeutung | Taste |
|---|---|---|
| ![regex](avtail:input/regex) | regulärer Ausdruck | <kbd>Alt+R</kbd> |
| ![text](avtail:input/text) | einfacher Text | <kbd>Alt+T</kbd> |
| ![case](avtail:input/ignore-case) | Ignore Case | <kbd>Alt+C</kbd> |
| ![word](avtail:input/whole-word) | Whole word (nur Text) | <kbd>Alt+W</kbd> |
| ![invert](avtail:input/invert) | Invert match | <kbd>Alt+I</kbd> |
| ![list](avtail:input/list) | Liste der Favoriten und des Verlaufs | <kbd>Alt+Down</kbd> |
| ![edit](avtail:input/edit-group) | Gruppe bearbeiten | <kbd>Ctrl+E</kbd> |
| ![group](avtail:input/group-list) | Eintrag ist eine Liste von Ausdrücken | |
| ![scoped](avtail:input/group-scoped) | Eintrag ist eine Scoped group | |
| ![favorite](avtail:input/favorite) | Eintrag der Liste ist ein Favorit | |

Ein ungültiger Ausdruck lässt die Eingabe blinken; die Kopfzeile zeigt den
Fehler.

### Leiste der Trefferansicht {#cheat.filter-symbols.gutter}

| Symbol | Bedeutung |
|---|---|
| ![hit](avtail:gutter/hit) | Treffer eines einzelnen Ausdrucks (oder des einzigen allgemeinen Elements einer Scoped group) |
| ![number](avtail:gutter/number) | Treffer von Element n einer Liste von Ausdrücken / allgemeines Element n einer Scoped group |
| ![trigger](avtail:gutter/trigger) | Trigger einer Scoped group |
| ![terminator](avtail:gutter/terminator) | Terminator einer Scoped group |
| ![line start](avtail:gutter/line-start) | Anfang einer Zeile (Hauptansicht; Folgezeilen umbrochener Zeilen haben keins) |

Zeigt die Maus auf ein Symbol, erscheinen Rolle und Ausdruck.

### Hinweiszeilen in der Trefferansicht {#cheat.filter-symbols.notices}

| Zeile | Bedeutung |
|---|---|
| `↑ ↑ ↑` | die ältesten Treffer wurden verworfen - die Trefferliste hat ihre Maximalgröße erreicht |
| `↓ ↓ ↓` | am Ende können Treffer fehlen, z.B. nach Stop |
| `…` | eine Lücke in den Ergebnissen |
