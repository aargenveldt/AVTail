# Filter und Suche {#filter}

Der Filter sammelt die Zeilen einer Datei, die auf einen Suchtext oder einen
regulären Ausdruck passen, in einer eigenen Ergebnisliste, der
**Trefferansicht**. Er kann die ganze Datei durchsuchen, neuen Zeilen folgen
oder beides. Jeder Tab hat seinen eigenen Filter.

Eine Filtereingabe kann ein einzelner Ausdruck sein oder eine **Gruppe**:

- eine [Liste von Ausdrücken](#filter.groups) - eine Zeile ist ein Treffer,
  wenn einer der Ausdrücke passt;
- eine [Scoped group](#filter.scoped-groups) - ein Trigger öffnet eine
  Gruppe von Zeilen, weitere Ausdrücke wählen Zeilen darin aus, ein
  Terminator schließt sie.

Um ein einzelnes Vorkommen zu suchen, statt alle Treffer zu sammeln,
verwende [Find](#views.find) (<kbd>Ctrl+F</kbd>).

## Filterbereich {#filter.panel}

Der Filterbereich liegt unterhalb der Hauptansicht. <kbd>F8</kbd> (oder der
Button **Filter** der Symbolleiste) blendet ihn ein und aus;
<kbd>Shift+F8</kbd> setzt den Cursor in die Eingabezeile. Durch Ziehen des
Trenners änderst du die Höhe.

**Kopfzeile:**

| Element | Funktion |
|---|---|
| ![state](avtail:indicator/cf-tail) Zustandssymbol | grün: läuft mit Filter Tail, magenta: ganze Datei ohne Tail, grau: pausiert oder untätig |
| ![activity](avtail:meter/low) Aktivitätsanzeige | Treffer pro Sekunde während der letzten 3 Sekunden |
| ![start](avtail:button/start) Start / ![restart](avtail:button/restart) Restart | mit der aktuellen Eingabe filtern (<kbd>F9</kbd>, <kbd>Enter</kbd> in der Eingabezeile) |
| ![pause](avtail:button/pause) Pause / Resume | pausieren oder fortsetzen (<kbd>Ctrl+F9</kbd>) |
| ![stop](avtail:button/stop) Stop | Filter beenden, Ergebnisse behalten (<kbd>Shift+F9</kbd>) |
| ![clear](avtail:button/clear) Clear | Ergebnisse verwerfen; ein laufender Filter läuft weiter (<kbd>Ctrl+Shift+F9</kbd>) |
| Filter Tail | auch die später angehängten Zeilen filtern (<kbd>F7</kbd>) |
| Follow | Follow Filter Tail: automatisch, immer, nie (<kbd>Shift+F7</kbd>) |
| ![wrap](avtail:button/word-wrap) Word Wrap | Zeilenumbruch in der Trefferansicht (auch **View › Word Wrap in Filter Results**) |
| ![collapse](avtail:button/collapse) | Trefferansicht ein- oder ausklappen (<kbd>F8</kbd>) |

Die Kopfzeile zeigt außerdem den Zustand eines laufenden Spools und den
Fehlertext eines ungültigen Ausdrucks. Alle Symbole erklärt das
[Cheat-Sheet Symbole des Filterbereichs](#cheat.filter-symbols).

Ob ein Button der Kopfzeile Symbol, Text oder beides zeigt, wird für jeden
Button einzeln auf der Seite [Toolbar](#options.toolbar) eingestellt.

## Filtereingabe {#filter.input}

Die Eingabezeile nimmt den Suchtext oder Ausdruck auf. Die Buttons daneben
setzen seine Optionen:

| Button | Option | Taste |
|---|---|---|
| ![regex](avtail:input/regex) | Regex: die Eingabe ist ein regulärer Ausdruck (PCRE2) | <kbd>Alt+R</kbd> |
| ![text](avtail:input/text) | Textsearch: die Eingabe ist einfacher Text | <kbd>Alt+T</kbd> |
| ![case](avtail:input/ignore-case) | Ignore Case | <kbd>Alt+C</kbd> |
| ![word](avtail:input/whole-word) | Whole word (nur Textsuche) | <kbd>Alt+W</kbd> |
| ![invert](avtail:input/invert) | Invert match: Zeilen, die **nicht** passen | <kbd>Alt+I</kbd> |
| ![list](avtail:input/list) | Liste der Favoriten und des Verlaufs | <kbd>Alt+Down</kbd> |
| ![edit](avtail:input/edit-group) | die Eingabe als Gruppe bearbeiten | <kbd>Ctrl+E</kbd> |

- Ein ungültiger regulärer Ausdruck lässt die Eingabe blinken und zeigt den
  Fehler in der Kopfzeile.
- **Die Liste** zeigt die Favoriten (einen Abschnitt, den
  <kbd>Ctrl+Space</kbd> einklappt) und den Verlauf der Filtereingaben.
  Gruppen sind mit ![group](avtail:input/group-list) (Liste von Ausdrücken)
  oder ![scoped](avtail:input/group-scoped) (Scoped group) markiert.
- Ist eine Gruppe gewählt, zeigt die Eingabezeile ihren Namen und ist
  schreibgeschützt; <kbd>Esc</kbd> verlässt die Gruppe, <kbd>Ctrl+E</kbd>
  bearbeitet sie.
- <kbd>Ctrl+D</kbd> fügt die aktuelle Eingabe den [Favoriten](#favorites)
  hinzu.
- Dreimal schnell <kbd>Esc</kbd> stellt die Eingabe so wieder her, wie sie
  zu Beginn der Bearbeitung war.
- Makros wie `{x:DATE}` werden einmal beim Start des Filters aufgelöst
  (siehe [Makros](#files.fast-open.macros)).

Die **Wortgrenzen** für "Whole word" lassen sich auf der Seite
[Highlighting & Search](#options.highlighting) einstellen.

## Filtermodi {#filter.modes}

| Modus | Start | Durchsucht |
|---|---|---|
| Current File (CF) | Start mit Filter Tail aus | die Datei vom Anfang bis zum aktuellen Ende |
| Tail | Filter Tail während eines Laufs einschalten, oder Resume eines Tail-Filters | nur die ab jetzt angehängten Zeilen |
| Current File + Tail | Start mit Filter Tail an | die ganze Datei, danach weiter mit neuen Zeilen |

- Das Dateiende ist ein bewegliches Ziel: Zeilen, die während der Suche
  geschrieben werden, sind eingeschlossen.
- Ein **Rollover** der Datei startet den Tail-Filter am Anfang der neuen
  Datei neu.
- **Follow Filter Tail** steuert die Trefferansicht: *automatisch* folgt den
  neuesten Treffern, wenn du am Ende der Liste stehst, *immer* springt zu
  neuen Treffern, *nie* lässt die Liste, wo sie ist. Der Standard für neue
  Tabs ist eine Option auf der Seite [Follow Tail](#options.follow-tail).
- Wird die Eingabe geändert, während der Filter pausiert, verwendet Resume
  weiterhin die alte Eingabe; Restart verwendet die neue.

## Trefferansicht {#filter.results}

Die Trefferansicht listet die passenden Zeilen in Dateireihenfolge. Sie
verhält sich wie die [Hauptansicht](#views.navigation): markieren, kopieren,
suchen (<kbd>Ctrl+F</kbd>), Edit-Modus. Ein markierter Treffer zeigt
dieselbe Zeile in der Hauptansicht.

Die **Leiste** links markiert jeden Treffer mit einem Symbol für den
Ausdruck, der gepasst hat:

| Symbol | Bedeutung |
|---|---|
| ![hit](avtail:gutter/hit) | Treffer eines einzelnen Ausdrucks |
| ![number](avtail:gutter/number) | Treffer von Element n einer Liste von Ausdrücken (oder eines allgemeinen Elements einer Scoped group) |
| ![trigger](avtail:gutter/trigger) | Trigger einer Scoped group |
| ![terminator](avtail:gutter/terminator) | Terminator einer Scoped group |

Zeigt die Maus auf ein Symbol, erscheint der Ausdruck. Graue Hinweiszeilen
stehen für fehlende Teile: **↑** die ältesten Treffer wurden verworfen (die
Liste hat ihre Maximalgröße erreicht), **↓** am Ende können Treffer fehlen
(z.B. nach Stop), **…** eine Lücke in den Ergebnissen.

Die Maximalgröße der Trefferliste (Standard 8 MiB) ist eine Option auf der
Seite [Filter](#options.filter). Bei einem Tail-Filter werden die ältesten
Treffer verworfen; ein Current-File-Filter hält an, wenn die Liste voll ist.

## Spalten {#filter.columns}

Die Trefferansicht kann vor dem Zeilentext Spalten zeigen:

- **Line** - die Zeilennummer in der Datei (beim Filtern gezählt; bei einem
  reinen Tail-Filter nur, wenn "Count the lines for Filter Tail" an ist),
- **Time** - wann der Treffer gefunden wurde,
- **Groups** - die Werte der Gruppen (Capture groups) des regulären
  Ausdrucks, eine Spalte je Gruppe (benannte Gruppen zeigen ihren Namen).
  Steuerzeichen in einem Wert erscheinen wie im Text
  ([Sonderzeichen](#views.special-chars)).

Ein Rechtsklick auf den Spaltenkopf schaltet Spalten an und aus, passt sie
an oder minimiert sie; <kbd>Ctrl+L</kbd> schaltet **text only** um (blendet
alle Spalten aus). Durch Ziehen eines Trenners änderst du eine Breite, ein
Doppelklick darauf passt sie an. Die Standards sind Optionen auf der Seite
[Filter](#options.filter).

## Ergebnisse speichern und spoolen {#filter.export}

- **File › Save Filter Results...** (<kbd>Ctrl+S</kbd>) schreibt die
  Trefferansicht in eine Datei. Der Dialog wählt das Format (*Text only*,
  *All columns, TAB separated*, *JSON Lines*), die Kodierung und "Append if
  the file exists".
- **File › Start Spooling...** (<kbd>Ctrl+Shift+S</kbd>) schreibt neue
  Treffer fortlaufend in eine Datei, optional nach den aktuellen Ergebnissen
  ("Write current results first"). Der Reiter zeigt einen roten Punkt
  ![spool](avtail:indicator/spool) und die Kopfzeile den Zustand des Spools;
  derselbe Befehl beendet ihn.
- Ein Spool endet an seinen Grenzen: maximale Dateigröße, maximale Dauer,
  minimaler freier Plattenplatz (Seite [Filter](#options.filter)), bei einem
  Schreibfehler oder wenn der Tab geschlossen wird. Ein Hinweis nennt den
  Grund.
- Beide Befehle stehen auch im Kontextmenü der Trefferansicht.

## Suchgruppen {#filter.groups}

Eine **Liste von Ausdrücken** fasst mehrere Suchtexte oder Ausdrücke
zusammen. Eine Zeile ist ein Treffer, wenn einer davon passt; sie werden in
der Reihenfolge der Liste versucht, der erste Treffer zählt. Die Leiste zeigt
die Nummer des passenden Elements.

Jedes Element hat eigene Optionen (Regex/Text, Ignore Case, Whole word,
Invert match) und eine optionale Beschreibung. Die Gruppe kann einen Namen
und eine Beschreibung haben und als [Favorit](#favorites) gespeichert
werden.

Beispiel - alle Probleme eines Dienstes:

```
1  Regex     \b(ERROR|FATAL)\b
2  Text      Connection refused       Ignore Case
3  Regex     took \d{4,} ms
```

Gruppen werden im [Dialog zum Bearbeiten von Gruppen](#filter.groups.dialog)
angelegt und geändert.

### Dialog zum Bearbeiten von Gruppen {#filter.groups.dialog}

<kbd>Ctrl+E</kbd> oder der Stift-Button neben der Filtereingabe öffnen den
Dialog für die aktuelle Eingabe; **Edit group...** im Favoriten-Dialog
öffnet ihn für einen Favoriten.

- **Type:** List of expressions oder Scoped group (<kbd>Alt+L</kbd> /
  <kbd>Alt+G</kbd>); **New** (<kbd>Ctrl+N</kbd>) beginnt eine leere Gruppe.
- **Name** und **Description** der Gruppe.
- **Elementliste:** Rollensymbol, Optionen, Ausdruck, Beschreibung. Ein
  gewähltes Element wird in der Eingabezeile darunter bearbeitet.
- **Add**, **Update**, **Delete**, **Clear**, **Move up**, **Move down**;
  <kbd>Enter</kbd> in der Eingabezeile aktualisiert das aktuelle Element oder
  fügt ein neues dahinter ein.
- **Makrohilfe:** ein Makro wählen, **Insert** setzt es an die
  Cursorposition; der Button **i** erklärt es. Für Scoped groups gehören die
  Trigger-Werte `{x:TRIGGER:...}` dazu.
- **Scoped group:** "Last element is the terminator" (<kbd>Alt+K</kbd>, oder
  Klick auf das Rollensymbol des letzten Elements), **Max. lines per open
  group**, **Only one open group at a time**.
- **Save as favorite** / **Update favorite**, **Save as new**, **OK**,
  **Cancel**.

OK prüft die Gruppe; ist ein Element ungültig, bleibt der Dialog offen und
die Statuszeile nennt das Problem. Aus dem Filterbereich geöffnet ist der
Dialog nicht modal und gehört zu seinem Tab: Das Hauptfenster bleibt
benutzbar, und OK startet den Filter mit der Gruppe.

## Scoped groups {#filter.scoped-groups}

Manche Treffer lassen sich nur zusammen mit anderen Zeilen erkennen - zum
Beispiel alle Zeilen einer Anfrage, die an einer ID in ihrer ersten Zeile zu
erkennen ist. Eine **Scoped group** leistet das:

- der **Trigger** (erstes Element) öffnet eine Gruppe,
- die **allgemeinen Elemente** wählen Zeilen aus, solange die Gruppe offen
  ist,
- der optionale **Terminator** (letztes Element) schließt sie.

```
Trigger      Request (?<id>\d+) started
Element 1    \[{x:T:id}\] .*(WARN|ERROR)
Terminator   Request {x:T:id} finished
```

Eine Gruppe wird nur gemeldet, wenn sie **bestätigt** ist: Mindestens ein
allgemeines Element hat gepasst. Dann sind ihre Trigger-Zeile, alle
Element-Treffer und die Terminator-Zeile Treffer. Unbestätigte Gruppen
hinterlassen keine Spur. Deshalb werden Treffer einer offenen, noch nicht
entschiedenen Gruppe zurückgehalten, bis sie entschieden ist.

- Werte, die ein Trigger mit regulärem Ausdruck erfasst, werden in den
  anderen Elementen mit `{x:TRIGGER:n}` oder `{x:TRIGGER:name}` (kurz
  `{x:T:...}`) verwendet. Sie werden wörtlich eingesetzt (in regulären
  Ausdrücken maskiert).
- Mehrere Gruppen können gleichzeitig offen sein (jede mit eigenen
  Trigger-Werten), außer wenn **Only one open group at a time** gesetzt ist.
- **Sicherungen:** Eine Gruppe wird nach "Max. lines per open group" Zeilen
  zwangsweise geschlossen (Standard 1000); bei mehr als "max. open groups"
  (Standard 20) wird die älteste geschlossen. Zwangsweises Schließen wird in
  einem Hinweis gemeldet.
- "Invert match" ist für Trigger und Terminator nicht erlaubt.
- Im Modus Current File + Tail beginnt der Tail-Teil erst, nachdem die ganze
  Datei gefiltert wurde, damit die Gruppen jede Zeile in der richtigen
  Reihenfolge sehen.

Das [Cheat-Sheet Scoped groups](#cheat.scoped-groups) zeigt die Auswertung
je Zeile, die Vorrangregeln und die Symbole der Leiste.
