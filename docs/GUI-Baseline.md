# AVTail – GUI-Baseline (Stand 2026-10-25, Commit `0cf50c4`)

Bestandsaufnahme des Hauptfensters **vor** der Arbeit an der ersten
benutzertauglichen GUI-Fassung. Dieses Dokument beschreibt nur, was der Code
heute tatsächlich tut; das *Warum* steht in `docs/Decisions.md` (Verweise
als `#NN`). Quellen: `src/AVTail/main.cpp`, `TextViewBase.*`,
`TextViewControl.*`, `FilterResultView.*`.

> **Historischer Stand.** Dieses Dokument wird nicht fortgeschrieben – es
> ist der Vergleichspunkt für die GUI-Phasen aus `requirements/[12] GUI (in
> Phasen).md`. Was Phase 1 geändert hat (Tabs, Menü, Titelzeile, Icon,
> About-Dialog), steht in `docs/Decisions.md` #24. Das Filter-Provisorium
> aus Abschnitt 6 (F5–F9, feste Beispiel-Filterliste) ist mit Phase 9
> entfallen (#33). Die feste Beispiel-Regelliste des Highlightings ist mit
> Phase 10 entfallen - die Regeln kommen aus der Registry (#34). Die
> Trefferansicht (Abschnitt 5) hat seit [16] einen Spaltenkopf mit den
> Spalten Zeile, Zeit und Regex-Gruppen vor dem Fundtext, und die Randspalte
> zeigt bei mehreren Ausdrücken die Nummer des Ausdrucks (#47).
>
> Seit [17] kann das Hauptfenster **zwei Ansichten** nebeneinander zeigen
> (#48): je Ansicht eine Reiterleiste und der Inhalt ihres aktiven Tabs,
> getrennt durch einen senkrechten, ziehbaren Trenner. Bei Reiterleiste
> oben/unten hat jede Ansicht ihre eigene Leiste über bzw. unter ihrem
> Inhalt; bei links/rechts gibt es eine gemeinsame senkrechte Leiste am
> Fensterrand, geteilt in zwei Hälften (oben die erste, unten die zweite
> Ansicht, dazwischen eine Lücke). Die Ansicht mit dem Fokus trägt einen
> farbigen Rahmen, der aktive Tab der anderen ist gedimmt; eine leere
> Ansicht zeigt einen Hinweistext. Mit nur einer Ansicht bleibt der Aufbau
> wie zuvor.
>
> Seit [18] (#49) hat das File-Menü "Save Filter Results..." (Ctrl+S, auch
> im Kontextmenü der Trefferansicht): der Speichern-Dialog von Windows mit
> Dateityp als Format (Text only, All columns TAB, JSON Lines), darunter
> einer Gruppe "Encoding" mit Auswahlfeld und der Checkbox "Append if file
> exists". Edit und die Kontextmenüs der Ansichten haben "Select All"
> (Ctrl+A).
>
> [18] Phase 2: Darunter "Start Spooling..." (Ctrl+Shift+S; während eines
> Spools "Stop Spooling (Dateiname)"), auch im Kontextmenü der
> Trefferansicht. Derselbe Speichern-Dialog mit dem Titel "Start Spooling
> Filter Results" und der zusätzlichen Checkbox "Write current results
> first". Ein laufender Spool zeigt sich rechts in der Kopfzeile der
> Filteransicht (vor dem Ein-/Ausklappen) als roter Punkt mit "Spool:
> Dateiname (Größe)" – Tooltip mit Pfad, Laufzeit und Grenzen – und als
> roter Punkt ganz rechts am Reiter, vertikal mittig neben der
> Aktivitätsanzeige (der Reiter wird dafür breiter). Ein von selbst
> gestoppter Spool bleibt im Kopf gedämpft mit hohlem Punkt als "Spool stopped: Grund" stehen, bis
> ein Klick ihn quittiert.

## 1. Start

- Aufruf ausschließlich über die Kommandozeile: `AVTail.exe <Dateipfad>`.
  Es wird nur das erste Argument ausgewertet.
- Ohne Argument erscheint eine MessageBox „Verwendung: AVTail.exe
  <Dateipfad>“, und das Programm endet.
- Lässt sich die Datei nicht öffnen, erscheint eine MessageBox „Datei konnte
  nicht geoeffnet werden: …“ (Fehler-Icon), und das Programm endet.
- Pro Prozess wird genau **eine** Datei angezeigt. Es gibt keinen
  Öffnen-Dialog und keine Möglichkeit, die Datei zur Laufzeit zu wechseln.

## 2. Fensteraufbau

Normales Top-Level-Fenster (`WS_OVERLAPPEDWINDOW`), Startgröße 1000×700 px,
Position per Windows-Vorgabe. Das Fenster hat **kein Menü, keine Toolbar,
keine Statuszeile und kein Icon**. Es ist Per-Monitor-V2-DPI-aware (#7, #9).
Bei einem DPI-Wechsel wird jedoch nur der Rahmen neu positioniert, die
Schrift wird nicht neu skaliert.

### Zustand A – direkt nach dem Start (kein Filter aktiv)

```
┌─ AVTail ────────────────────────────────────────────[_][□][X]┐
│┌────────────────────────────────────────────────────────┬─┐│
││2026-10-25 12:00:01 INFO  Service gestartet            │▲││
││2026-10-25 12:00:02 WARN  Platte fast voll ############│ ││  ← WARN-Zeile: ganze Zeile hellgelb
││2026-10-25 12:00:03 ERROR Verbindung verloren          │█││  ← „ERROR“: weiß auf rot, fett
││...                                                     │ ││
││<letzte Zeile der Datei – Ansicht folgt dem Dateiende>  │▼││
│├────────────────────────────────────────────────────────┼─┤│
││◄                    ████                              ►│ ││
│└────────────────────────────────────────────────────────┴─┘│
└────────────────────────────────────────────────────────────┘
```

Die gesamte Client-Fläche gehört der **Hauptansicht** (`TextViewControl`).

### Zustand B – nach dem ersten Filterstart (F5)

```
┌─ AVTail – Filter: CF laeuft 42% | T laeuft | 1234 Treffer ─[_][□][X]┐
│┌───────────────────────────────────────────────────────────────┬─┐│
││ Hauptansicht (TextViewControl) – wie Zustand A                 │▲││
││ ca. 60 % der Höhe                                              │▼││
│├───────────────────────────────────────────────────────────────┼─┤│
││◄                                                              ►│ ││
│└───────────────────────────────────────────────────────────────┴─┘│
│═══════════════════════ Trenner (6 px, ziehbar) ═══════════════════ │
│┌───────────────────────────────────────────────────────────────┬─┐│
││↑↑↑↑↑↑↑↑↑↑↑↑↑↑↑↑↑↑↑↑   (Marker: Treffer am Anfang verdrängt)    │▲││
││2026-10-25 12:00:03 ERROR Verbindung verloren                   │ ││
││2026-10-25 12:00:02 WARN  Platte fast voll                      │█││
││……………………………………………………………   (Marker: Lücke nach T-Pause)          │ ││
││↓↓↓↓↓↓↓↓↓↓↓↓↓↓↓↓↓↓↓↓   (Marker: Treffer am Ende fehlen)         │▼││
│├───────────────────────────────────────────────────────────────┼─┤│
││◄                                                              ►│ ││
│└───────────────────────────────────────────────────────────────┴─┘│
└──────────────────────────────────────────────────────────────────┘
```

- Die **Trefferansicht** (`FilterResultView`) bleibt bis zum ersten
  erfolgreichen Filterstart ausgeblendet. Danach bleibt sie für die gesamte
  Laufzeit sichtbar und kann nicht mehr geschlossen werden.
- Beim Einblenden steht der Trenner bei 3/5 der Client-Höhe. Mit der Maus
  lässt er sich verschieben (Cursor `IDC_SIZENS`). Jeder Bereich ist
  mindestens 60 px hoch. Ändert sich die Fenstergröße (auch Maximieren und
  Wiederherstellen), bleibt die Aufteilung relativ erhalten: maßgeblich ist
  der Anteil der Hauptansicht an der für beide Ansichten verfügbaren Höhe.
  Die Mindesthöhe begrenzt nur die Anzeige, der Anteil bleibt – nach
  Verkleinern und erneutem Vergrößern stimmt die Aufteilung wieder. Die
  Trennerposition wird nicht gespeichert.
- Der Trenner ist kein eigenes Control. Er ist ein Streifen des
  Hauptfenster-Hintergrunds (`COLOR_WINDOW`) und hat keinen sichtbaren Griff
  (#23).

## 3. Gemeinsame Eigenschaften beider Textansichten (`TextViewBase`, #21)

| Aspekt | Ist-Zustand |
|---|---|
| Rahmen | `WS_EX_CLIENTEDGE` (versenkter 3D-Rahmen) |
| Rollbalken | native vertikal + horizontal, immer vorhanden |
| Schrift | erste verfügbare aus *Cascadia Mono* → *Consolas* → *Courier New*, 10 pt, fest |
| Farben | Schwarz auf Weiß, fest (`kTextColor`/`kBackgroundColor`) |
| Zeilenumbruch | keiner (horizontales Scrollen) |
| Zeilenhöhe | variabel, wenn Highlighting die Schriftgröße ändert (gemeinsame Grundlinie, #18) |
| Highlighting | fest verdrahtete Beispielregeln (s. u.), in beiden Ansichten identisch |
| Auswahl/Kopieren | **nicht vorhanden**: kein Cursor, keine Markierung, keine Zwischenablage |
| Kontextmenü | **nicht vorhanden** |
| Zeilennummern / Gutter | **nicht vorhanden** |
| Fokus | Mausklick setzt den Fokus in die jeweilige Ansicht; das Hauptfenster gibt ihn an die Hauptansicht weiter |

### Tastatur und Maus (in der fokussierten Ansicht)

| Eingabe | Wirkung |
|---|---|
| ↑ / ↓ | eine Zeile scrollen |
| Bild↑ / Bild↓ | eine Seite scrollen (sichtbare Zeilen − 1) |
| Strg+Pos1 / Strg+Ende | Sprung an Anfang / Ende (Ende = wieder folgen) |
| Pos1 / Ende | horizontal an den linken / rechten Rand |
| ← / → | horizontal um eine Zeichenbreite |
| Mausrad | vertikal, Zeilenzahl laut Systemeinstellung |
| Rollbalken | Pfeile, Seite, Schieber ziehen |

**Folgen vs. manuell (#13, #15):** Die Ansicht folgt automatisch dem Ende.
Scrollen nach oben verlässt den Folge-Modus, das Erreichen des Endes nimmt
ihn wieder auf. Dieser Zustand wird **nirgends angezeigt**.

## 4. Hauptansicht (`TextViewControl`)

- Zeigt die verfolgte Datei an und navigiert dabei über Byte-Offsets in der
  Datei.
- Der vertikale Rollbalken bildet die **Dateigröße** ab, nicht die
  Zeilenzahl (skaliert, #15). Die Schieberposition entspricht deshalb dem
  Anteil der Datei in Bytes.
- Ereignisse wie Rotation, Truncate oder Löschen der Datei sowie
  Überlast-Zustände werden intern verarbeitet. Eine **sichtbare Anzeige**
  gibt es dafür nicht.
- Die Kodierung wird automatisch erkannt, Zeilenenden sind CR und LF. Eine
  Umschaltung zur Laufzeit gibt es in der GUI nicht.

## 5. Trefferansicht (`FilterResultView`, #20/#23)

- Zeigt die Trefferzeilen der Zeilen-Filterung, sortiert nach Datei-Offset.
  Es wird nur der Zeilentext angezeigt, **ohne** Offset, Zeilennummer oder
  Kennzeichnung des Filters.
- Der Rollbalken ist zeilengenau, weil die Trefferliste vollständig im
  Speicher liegt.
- Marker-Zeilen bestehen aus je 20 Zeichen in Grau:
  - `↑` – Treffer am Anfang verdrängt
  - `↓` – Treffer am Ende fehlen bzw. CF gestoppt
  - `…` – Lücke nach einer T-Pause
- Eine nicht mehr lesbare Zeile erscheint als „[Zeile nicht lesbar]“.
- Es gibt **keine** Verknüpfung zur Hauptansicht: Ein Klick auf einen
  Treffer springt nicht an die passende Stelle in der Hauptansicht.

## 6. Filtersteuerung (nur Entwickler-Provisorium)

Es gibt weder Menü noch Accelerator-Infrastruktur. Die Funktionstasten
werden deshalb direkt in der Nachrichtenschleife abgefangen. Sie wirken
global, unabhängig davon, welche Ansicht den Fokus hat.

| Taste | Wirkung |
|---|---|
| F5 | Filter starten: aktuelle Datei + Tail (CF+T) |
| Umschalt+F5 | nur aktuelle Datei (CF) |
| Strg+F5 | nur Tail (T) |
| F6 / Umschalt+F6 | CF pausieren ↔ fortsetzen / CF stoppen |
| F7 | T pausieren ↔ fortsetzen |
| F8 | Ergebnisliste leeren |
| F9 | Status und erste/letzte Treffer per `OutputDebugStringW` ausgeben |

Die Filterliste ist fest verdrahtet (`BuildExampleFilters()`):
- `error` – Klartext, ohne Groß-/Kleinschreibung, ganzes Wort
- `\bWARN(ING)?\b` – Regex, mit Groß-/Kleinschreibung

Es gibt keinen Dialog zum Eingeben oder Bearbeiten.

## 7. Statusanzeige

Den einzigen sichtbaren Status liefert die **Titelzeile**:
- ohne Filter: `AVTail`
- mit Filter:
  `AVTail – Filter: CF <Zustand> <n>% | T <Zustand> | <n> Treffer [| Anfang verdraengt] [| Ende unvollstaendig]`
  - Zustände: inaktiv, laeuft, pausiert, fertig, gestoppt, abgebrochen

Weder Dateiname noch Pfad erscheinen im Titel.

Die folgenden Informationen landen nur per `OutputDebugStringW` in der
Debug-Ausgabe:
- Ergebnisse der Smoke-Tests beim Start
- Status bei extrem langen Zeilen (`follow-line-length-capped`,
  `manual-navigation-stalled`, #17)
- Filter-Ereignisse

## 8. Highlighting (Beispielregeln, `BuildExampleHighlightRules()`)

Die Regeln sind fest verdrahtet und dienen nur als Demonstration. In der
Reihenfolge ihrer Priorität:
1. `BIG`: violett, fett, Schrift +3 Stufen (zeigt die variable Zeilenhöhe)
2. `ERROR` als ganzes Wort, ohne Groß-/Kleinschreibung: weiß auf rot, fett
3. G-Regel `WARN`: ganze Zeile mit hellgelbem Hintergrund
4. Zeitstempel am Zeilenanfang (Regex): dunkelblau, entfällt auf WARN-Zeilen
5. `#`: unterstrichen (HighlightAlways, wirkt also auch auf WARN-Zeilen)
6. invertiert `\d+`: alles außer Ziffernfolgen grau

Die Regeln lassen sich weder verwalten noch persistieren, und es gibt keine
Oberfläche dafür (siehe `docs/ToDo.md`).

## 9. Lücken gegenüber einer benutzertauglichen Fassung (Übersicht)

Aus dem Ist-Zustand abgeleitet. Diese Liste ist eine Ausgangsbasis für die
weitere Planung und noch keine Priorisierung:
- Datei öffnen bzw. wechseln (Dialog, Drag & Drop, zuletzt geöffnete
  Dateien), Dateiname im Titel
- Menü und/oder Toolbar, Tastenkürzel als Accelerator-Tabelle
- Statuszeile: Folge-/Manuell-Modus, Dateigröße, Kodierung, Filterstatus,
  Warnungen (Rotation, Löschung, lange Zeilen)
- Dialog zum Bearbeiten der Filter; Trefferansicht ein- und ausblendbar
- Dialog für die Highlighting-Regeln (Pool, global oder dateispezifisch)
- Navigation vom Treffer zur Hauptansicht
- Textauswahl und Kopieren, Suche
- Einstellungen: Schrift, Farben, Kodierung, Zeilenende, Puffergrößen
  (siehe `docs/ToDo.md`)
- Persistenz von Fensterposition, Splitter und Einstellungen
- Anwendungs-Icon
