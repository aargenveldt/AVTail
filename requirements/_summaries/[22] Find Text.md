# Find Text ([22])

## Session Summary — AVTail (D:\dev\AVTail)

**Datum:** 06.12.2026. Eine Sitzung mit einer Pause wegen des 5h-Limits, mehrmals durch eine Kontext-Zusammenfassung fortgesetzt.

**Ausgangspunkt:** `requirements/[22] Find Text.md` beschrieb die Suche in Haupt- und Filteransicht:
- Suchdialog mit Ctrl+F, Eingabe wie bei einem Filter mit genau einem Ausdruck.
- Vier Startpunkte: ab der aktuellen Zeile vorwärts/rückwärts, vom Dateianfang vorwärts, vom Dateiende rückwärts.
- Aktivitätsanzeige mit Spinner, Zeilennummer und Abbruch.
- F3/Shift+F3 zum Weitersuchen, Cache je Ansicht, Toast ohne weiteren Treffer.
- Neue Tasten für die Filteransicht (F8, Shift+F8, Ctrl+Shift+F9).
- Ein Abschnitt „Zur Diskussion“: Hervorhebung des markierten Texts an anderen Stellen der Anzeige.

### Vorgehen

1. **Branch** `feature/22-find-text`. Vorgabe des Projektverantwortlichen: nur [22] committen. Seine nicht committete [23]-Änderung in `docs/ToDo.md` und die neue Datei `requirements/[23] Hilfe und Cheat-Sheets.md` blieben außen vor (nur der eigene Teil von `docs/ToDo.md` per `git update-index --cacheinfo` gestaged).
2. **Abschnitt „Zur Diskussion“:** erst bewerten, bei geringem Aufwand gleich umsetzen und den Vermerk entfernen. Bewertung: günstig, umgesetzt.
3. **Unterbrechung** wegen des 5h-Limits an einem stabilen Punkt (WIP-Commit, später in `de57ed1` zusammengefasst).
4. **Entscheidungen während der Umsetzung**, vom Projektverantwortlichen bestätigt:
   - Auch Favoriten mit genau einem Ausdruck stehen in der Liste des Dialogs, nicht nur der Verlauf.
   - Eine Suche landet im gemeinsamen Filterverlauf.
   - Die Aktivitätsanzeige erscheint erst nach 200 ms.
   - Ein Treffer der Filteransicht führt die Hauptansicht mit.
   - Die Suchbefehle stehen auch in den Kontextmenüs.
5. **Abnahme:** „Festgelegtes Regelwerk ok. Funktion ok.“ Danach die Frage, ob auch die Fundstelle in der Trefferzeile hervorgehoben werden kann → Vorschlag, auf Wunsch umgesetzt (`cf5481a`).
6. **Merge** nach master (`cb00500`), nicht gepusht.

### Umgesetzt

1. **Suche** (`de57ed1`):
   - `src/Common/FindText.*`: `FindMatcher` (ein Ausdruck mit Optionen, Invert match, Wortgrenzen) und der Cache.
   - **Hauptansicht:** Die Suche läuft in einem Thread in der Datei selbst (`FileLineScanner`), nicht im geladenen Fenster. Vorwärts geht sie bis zur Dateigröße beim Start. Rückwärts sucht sie in Abschnitten von 4096 Zeilen. Ist die Zeilennummer unbekannt, zeigt die Aktivitätsanzeige eine relative Zahl (+x / -x).
   - **Filteransicht:** Die Suche läuft in den Treffern der Filterengine (in Stücken von 512 kopiert); Marker werden übersprungen.
   - **Cache:** je Ansicht eine Kette aufeinanderfolgender Treffer (Option `FindCacheSize`, Standard 100). Verworfen bei neuer Suche, ESC/Cancel, Neuladen, Rotation, Kürzen oder Löschen der Datei. Der Cache der Filteransicht wird auch bei einem neuen Filterlauf verworfen.
   - **Dialog** `FindDialog`: nutzt die Eingabezeile der Filteransicht (`SearchInput`) mit Optionen und Makros. Die Prüfung ist dieselbe wie beim Filter (`CheckFilterProgram`). Mnemonics: Alt+F/B/A/E für die Startpunkte, R/T/C/W/I für die Optionen, Alt+Down für die Liste.
   - **Aktivitätsanzeige** `FindActivity`: ein Kindfenster oben rechts über der durchsuchten Ansicht mit Spinner, Text alle 300 ms und „Cancel“. Es nimmt nie den Fokus; ESC bricht über das Hauptfenster ab. Die Ansichten haben dafür `WS_CLIPSIBLINGS`.
   - **Tasten:** Ctrl+F, F3 und Shift+F3. Die Filteransicht wechselt auf F8 (bisher F4), Shift+F8 (bisher F3) und Ctrl+Shift+F9 (bisher Ctrl+F8). F4 gibt es zusätzlich per Option `FilterViewKeyF4` (Standard aus).
2. **Hervorhebung des markierten Texts** (`de57ed1`): Im Edit-Modus erhalten alle anderen Stellen mit genau dem markierten Text einen eigenen Hintergrund (Option `SelectionMatchBackground`, Standard `#E2F5A3`).
   - Umgesetzt als Überlagerung beim Zeichnen (`TextViewBase::SelectionMatchSegments`); `DrawStyledRow` nimmt dafür die Segmente als Parameter.
   - Regeln: Es gilt nur bei genau einem markierten Bereich und nicht bei reinem Leerraum. Groß-/Kleinschreibung zählt, Fundstellen überlappen nicht. Es wirkt nur in der Ansicht mit dem Edit-Modus.
3. **Fundstellen in der Trefferzeile** (`cf5481a`): In der gefundenen Zeile sind alle Fundstellen hinterlegt (Option `FindMatchBackground`, Standard helles Orange `#FFC87A`, normale Textfarbe).
   - `TextViewBase::SetFindMark` und `ClearFindMark`: Die Ansicht wendet beim Zeichnen den Suchausdruck noch einmal auf die eine Zeile an (`FindMatcher::Spans`). Die Suche selbst liefert keine Positionen.
   - Bei einem Treffer der Filteransicht erscheint die Hervorhebung auch in der mitgeführten Zeile der Hauptansicht. Bei Invert match wird nichts hervorgehoben.
   - Sie endet, sobald eine andere Zeile die aktuelle wird oder der Edit-Modus beginnt, sowie bei neuer Suche, Abbruch und Neuladen. F3/Shift+F3 setzen sie auf den nächsten Treffer.
4. **Doku:** `docs/Tastenbelegung.md` (mit Vermerk „bis 2026-12“ für die alten Tasten der Filteransicht), `README.md`, `docs/Decisions.md` #52, Umsetzungshinweise in [22], Abschnitt „Find Text“ in `docs/ToDo.md`.

### Stolpersteine

- **Escapes:** Python-Heredocs schrieben einen echten Tabulator in `L" \t"` und verloren einen Backslash in `L"\\d+"`. Korrigiert per Byte-Ersetzung (`chr(92)`).
- **Gemischte Zeilenenden:** Der angehängte Abschnitt #52 in `docs/Decisions.md` hatte LF, der Rest CRLF; das Edit-Werkzeug fand den Text deshalb nicht. Die Datei wurde ganz auf CRLF gebracht.
- **PowerShell:** `(LP 150 $y)` als Argument eines Methodenaufrufs schlug fehl; der lParam wurde direkt berechnet.
- **Uneinheitliches Löschen der Fundstellen-Hervorhebung:** Die erste Fassung löschte die Hervorhebung der Filteransicht auch bei einem Klick, der die aktuelle Zeile nicht änderte; die Hauptansicht behielt ihre. Jetzt endet sie nur bei einem echten Zeilenwechsel.

### Geprüft

- **Smoke-Tests** (`FindText`: Matcher, Cache, Fundstellen einer Zeile inkl. Invert und Regex): `ALL SMOKE TESTS PASSED`, auch nach dem Merge auf master.
- **GUI-Tests per PostMessage** (keine globalen Tastendrücke), Testdatei mit 300.000 Zeilen:
  - Hauptansicht: vorwärts, rückwärts, Cache, ESC und Abbruch.
  - Filteransicht: Treffer, F3/Shift+F3, rückwärts vom Ende.
  - Dialog-Mnemonics.
  - Hervorhebung des markierten Texts und ihr Ende nach ESC.
  - Fundstellen in beiden Ansichten und ihr Ende bei einem Klick auf eine andere Zeile.
- **Von Hand:** Der Projektverantwortliche hat Regelwerk und Funktion abgenommen.

### Offen / Folgearbeiten

- **Push** von master steht aus.
- **Feature-Branch** `feature/22-find-text` besteht noch.
- Konfigurations-Kandidaten aus der Umsetzung stehen in `docs/ToDo.md` unter „Find Text ([22], umgesetzt)“.
