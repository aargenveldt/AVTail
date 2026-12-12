# Dateien öffnen {#files}

AVTail öffnet Textdateien beliebiger Größe: Gelesen wird nur der Teil, den
du gerade ansiehst. Eine Datei kann geöffnet werden, während ein anderes
Programm noch in sie schreibt.

## Eine Datei öffnen {#files.open}

- **File › Open...** (<kbd>Ctrl+O</kbd>) zeigt den Öffnen-Dialog. "Follow
  Tail" entscheidet dort, ob der neue Tab am Ende der Datei beginnt und ihr
  folgt (vorbelegt; siehe [Opening Files](#options.opening)).
- **Drag & Drop:** Dateien aus dem Explorer auf eine beliebige Stelle des
  Fensters ziehen. Jede Datei öffnet sich in ihrem eigenen Tab mit Follow
  Tail. Bei zwei Ansichten öffnet sie sich in der Ansicht unter dem
  Mauszeiger.
- **File › Open Recent Files** listet die zuletzt geöffneten Dateien; die
  Ziffern 0-9 wählen einen Eintrag direkt.
- **Kommandozeile:** siehe [Kommandozeile](#files.command-line).

Pfade dürfen Wildcards enthalten (`*`, `?`, `[...]`, `**`); jede passende
Datei öffnet sich in ihrem eigenen Tab, sortiert nach Namen. Siehe das
[Cheat-Sheet Globbing](#cheat.globbing). Passt ein Muster auf mehr als 50
Dateien, fragt AVTail vorher nach (die Grenze ist eine Option). Bei der Suche
in großen Ordnerbäumen erscheint ein Fortschrittsfenster, in dem sich die
Suche abbrechen lässt.

Ist eine Datei schon offen, öffnet AVTail sie standardmäßig nur einmal. Die
Option "Ask before opening files that are already open" bietet stattdessen
an, sie erneut zu öffnen.

## Überwachung und Rollover {#files.monitoring}

AVTail prüft offene Dateien etwa zehnmal pro Sekunde auf Änderungen.

- **Neue Zeilen** erscheinen am Ende. Mit Follow Tail wandert die Ansicht
  mit.
- **Rollover:** Wird eine Logdatei umbenannt und eine neue angelegt, oder
  wird die Datei geleert und neu geschrieben, bemerkt AVTail das und beginnt
  am Anfang des neuen Inhalts.
- **Kürzung:** Eine Datei, die kürzer wird, wird wieder von vorn angezeigt.
- **Gelöschte Datei:** Der Tab bleibt offen und zeigt den letzten bekannten
  Inhalt; erscheint die Datei wieder, macht AVTail mit ihr weiter.
- Sehr lange Zeilen werden für die Anzeige bei einer Maximallänge geteilt
  (Option `MaxLineMiB` auf der Seite [Advanced](#options.advanced)).

## Kodierung und Zeilenenden {#files.encoding}

Die Kodierung wird beim Öffnen einer Datei automatisch erkannt: über
Byte-Order-Marks (UTF-8, UTF-16 LE/BE), sonst durch Prüfen des Inhalts
(UTF-8 oder die ANSI-Codepage als Rückfallwert).

- Das Feld **Encoding** in der Symbolleiste und **View › Encoding** ändern
  die Kodierung des aktiven Tabs. "Auto" kehrt zur Erkennung zurück.
- **View › Encoding › Code Page...** setzt eine beliebige Windows-Codepage
  über ihre Nummer (zum Beispiel 1252 oder 850). Eine in das Feld der
  Symbolleiste eingetippte Zahl bewirkt dasselbe.
- Standards für neue Tabs (Kodierung, Rückfallwert, ANSI-Codepage,
  Zeilenenden) werden auf der Seite
  [Encoding & Line Endings](#options.encoding) eingestellt; ein
  Konfigurationssatz kann eine eigene Kodierung festlegen.

Zeilenenden: Standardmäßig beenden sowohl CR+LF als auch ein einzelnes LF
(und CR) eine Zeile.

## Fast Open {#files.fast-open}

Eine **Fast-Open-Gruppe** ist eine benannte Liste von Dateien und Mustern,
die mit einem Befehl gemeinsam geöffnet werden - zum Beispiel "alle Logs von
heute von Dienst X".

- **File › Fast Open › Gruppe** öffnet alle Dateien der Gruppe. Das
  Untermenü gibt es nur, solange mindestens eine Gruppe aktiv ist; seine
  Tooltips zeigen Name und Beschreibung.
- `--fast-open=<Name>` auf der Kommandozeile bewirkt dasselbe; die Angabe
  darf mehrfach vorkommen.
- Bereits offene Dateien werden nicht erneut geöffnet.
- Fehlende Dateien und Muster ohne Treffer werden gemeinsam in einem Hinweis
  gemeldet.

Ein Eintrag einer Gruppe ist

- ein **Pfad** zu einer Datei (absolut oder relativ zum Basisordner der
  Gruppe),
- ein **Glob-Muster** wie `D:\logs\{x:DATE}\*.log` oder
- ein **regulärer Ausdruck**, der auf die Dateinamen in einem Ordner
  angewendet wird (optional mit Unterordnern).

Pfade, Muster und Ordner dürfen [Makros](#files.fast-open.macros) wie das
aktuelle Datum und Umgebungsvariablen wie `%TEMP%` enthalten.

### Dialog Fast Open Groups {#files.fast-open.dialog}

**File › Fast Open Groups...** verwaltet die Gruppen. Änderungen wirken
direkt auf die gewählte Gruppe bzw. den gewählten Eintrag; OK speichert sie,
Cancel verwirft alles.

- **Gruppen:** New, Copy, Delete, Clear. Jede Gruppe hat einen eindeutigen
  **Name**, eine optionale **Description**, **Enabled** (deaktivierte Gruppen
  fehlen im Menü, bleiben aber erhalten) und einen optionalen **Base
  folder** für relative Einträge (leer = der aktuelle Ordner beim
  Programmstart).
- **Einträge:** Add, Remove, Move up, Move down - die Reihenfolge der
  Einträge ist die Reihenfolge der Tabs.
- **Glob / Regex:** die Art des Eintrags. Für einen regulären Ausdruck den
  zu durchsuchenden **Folder** angeben und ob **Include subfolders** gilt;
  der Ausdruck wird (nicht verankert) auf den Pfad relativ zum Ordner
  angewendet.
- **Test path** prüft einen Pfad gegen den Eintrag.
- **Preview...** zeigt das aufgelöste Muster und die Dateien, die es jetzt
  findet.
- **Insert macro:** ein Makro wählen; **Insert** fügt es an der
  Cursorposition des zuletzt benutzten Felds ein (Pattern, Folder, Base
  folder). Der Button **i** zeigt Parameter, Formatelemente und
  Live-Beispiele.

### Makros {#files.fast-open.macros}

Makros werden als `{x:NAME[:Param][:Format]}` geschrieben. Bei den Namen
spielt Groß-/Kleinschreibung keine Rolle.

| Makro | Wert | Param | Standardformat |
|---|---|---|---|
| `{x:DATE}` | aktuelles Datum | Versatz in Tagen, z.B. `-1` = gestern | `yyyy-MM-dd` |
| `{x:TIMESTAMP}` | lokales Datum und Uhrzeit | Versatz als Zeitspanne `[+-][d.]HH:mm:ss[.fff]` | `yyyyMMdd-HHmmss` |
| `{x:TIMESTAMPUTC}` | Datum und Uhrzeit in UTC | wie TIMESTAMP | `yyyyMMdd-HHmmss` |

Formatelemente für DATE: `d`, `dd` (Tag), `M`, `MM` (Monat), `MMM` (JAN,
FEB, ...), `MMMM` (January, ...), `yy`, `yyyy` (Jahr), `.` (Datumstrenner
des Systems); `\` übernimmt das nächste Zeichen wörtlich. TIMESTAMP
akzeptiert die benutzerdefinierten .NET-Formate für Datum und Uhrzeit (`HH`,
`mm`, `ss`, `fff`, `tt` ...), mit englischen Namen.

Beispiele:

| Eingabe | Ergebnis (am 6. Dezember 2026) |
|---|---|
| `{x:DATE}` | `2026-12-06` |
| `{x:DATE:-1:yyyyMMdd}` | `20261205` |
| `{x:DATE::MMM}` | `DEC` |
| `app-{x:DATE}*.log` | `app-2026-12-06*.log` |

In einem regulären Ausdruck wird der eingesetzte Wert maskiert; in einem
Glob-Muster wird ein `[` aus dem Wert als `[[]` geschrieben. Dieselben Makros
lassen sich in [Filterausdrücken](#filter.input) verwenden (einmal beim Start
des Filters aufgelöst).

## Kommandozeile {#files.command-line}

```
AVTail.exe [Optionen] [Dateien oder Muster ...]
```

- Jede Datei öffnet sich in ihrem eigenen Tab; Wildcards löst AVTail selbst
  auf.
- `2:C:\logs\*.log` öffnet die Dateien in der zweiten Ansicht.
- Parameter funktionieren auch mit `/` statt `--`, Werte folgen dann nach
  einem Doppelpunkt (`/log-level:Dbg`).
- `--help` schreibt die Übersicht in die Konsole, `--help-panel` zeigt sie in
  einem Fenster.

Alle Parameter stehen im [Cheat-Sheet Kommandozeile](#cheat.command-line).

## Tabs schließen {#files.close}

- **File › Close** (<kbd>Ctrl+W</kbd>), die mittlere Maustaste auf einem
  Reiter oder der Button Close der Symbolleiste schließen den aktiven Tab.
- **Close other**, **Close right**, **Close left** und **Close all**
  schließen mehrere Tabs der Ansicht mit dem Fokus (auch im Kontextmenü des
  Reiters).
- Das Schließen eines Tabs beendet seinen Filter und ein laufendes Spoolen.
