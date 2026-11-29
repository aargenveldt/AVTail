# Textexport der Filteransicht ([18])

## Session Summary — AVTail (D:\dev\AVTail)

**Datum:** 29.11.2026. Eine Sitzung, zweimal durch eine Kontext-Zusammenfassung unterbrochen, dazwischen eine Pause.

**Ausgangspunkt:** Wunsch nach einem „Select All“ (Ctrl+A) für Markieren und Kopieren der Filteransicht. Hauptpunkt: den aktuellen Inhalt der Filteransicht in eine Textdatei speichern, mit Auswahl von
- Datei,
- Encoding (Standard UTF-8),
- Anhängen oder Überschreiben,
- nur Fundtext oder alle Spalten (TAB-getrennt).

Zur Diskussion standen außerdem Menüpunkte gegenüber Dialogsteuerung, ein echtes Datenformat (JSON) und ein Spool-Modus. Für den Spool wurden Sicherungen gegen endloses Wachstum gefordert, eine Regel für den Wechsel der Filterkriterien und eine Bedienung, die den Überblick nicht verliert.

### Vorgehen

- Rückfragen, mit dem Projektverantwortlichen so entschieden:
  - ein Menüpunkt mit angepasstem Speichern-Dialog statt mehrerer Menüpunkte;
  - JSON als JSON Lines;
  - der Spool als Phase 2 innerhalb von [18];
  - bei Kriterienwechsel und Rollover läuft der Spool weiter und schreibt eine Abschnittsmarke.
- Plan bestätigt. Danach entstand `requirements/[18] Textexport der Filteransicht.md`. Der Projektverantwortliche setzte darin den Mindestwert für freien Platz von 500 MiB auf 10 GiB.
- Branch `feature/18-filter-export`. Phase 1 wurde umgesetzt und geprüft, nach Freigabe committet, danach folgte Phase 2.
- Zwischen den Phasen kam auf Wunsch einer anderen Sitzung ein Rebase auf `master` statt eines Merges. Grund war der neue Commit `8d7291f` „Keep local traces out of the release builds“.
- Builds: x64 und x86-win7 (statisch, /MT), jeweils mit Smoke-Tests. Dazu ein Release-Build mit der neuen Prüfung auf lokale Spuren.
- GUI-Tests nur per PostMessage bzw. Fenstermeldungen an das Testfenster und den Dateidialog, ohne globale Tasten.

### Umgesetzt

1. **`6efaa25` – Phase 1: Select All und Export**
   - **Ctrl+A** („Edit → Select All“, auch in den Kontextmenüs der Ansichten):
     - Hauptansicht: ein Bereich von Offset 0 bis zur letzten Zeile.
     - Trefferansicht: vom ersten bis zum letzten Treffer.
     - Das kostet auch bei großen Dateien nichts. Die Hauptansicht springt dabei nicht mit.
     - Im Edit-Modus und in Eingabefeldern bleibt Ctrl+A wie bisher.
   - **Ctrl+S „File → Save Filter Results...“** (auch im Kontextmenü der Trefferansicht): `IFileSaveDialog` mit `IFileDialogCustomize`.
     - Der Dateityp bestimmt das Format: Text only, All columns TAB, JSON Lines.
     - Combobox Encoding: UTF-8, UTF-8 mit BOM, UTF-16 LE, ANSI; bei JSON Lines fest UTF-8.
     - Checkbox „Append if file exists“; ist sie gesetzt, entfällt die Überschreib-Rückfrage (`OnOverwrite`).
     - Passt der BOM einer bestehenden Datei nicht zum Encoding, warnt eine Rückfrage.
     - Die Wahl gilt nur für die Sitzung.
   - **Kern in Common** (`FilterExport.*`, `FilterCellFormat.*`):
     - Die ganze Ergebnisliste wird als Momentaufnahme geschrieben, iteriert nach Datei-Offset, damit Verdrängung und einsortierte CF-Treffer nichts verschieben.
     - Rollover, Neustart oder Clear brechen mit Hinweis ab.
     - Der Export läuft in einem Worker-Thread mit Fortschrittsdialog; `RunWithProgress` wurde aus `RunSearchWithProgress` verallgemeinert.
     - JSON-Escaping ist selbst geschrieben, die Zeit steht als ISO 8601 mit UTC-Abstand.
   - **`HitWindow`** liefert zusätzlich `generation`, `clearCount` und `evictedHitCount`.
2. **`4a21df4` – Phase 2: Spool**
   - **Ctrl+Shift+S „File → Start Spooling...“** bzw. „Stop Spooling (Name)“, auch im Kontextmenü.
     - Derselbe Dialog wie beim Export: Append ist vorausgewählt, dazu die Checkbox „Write current results first“.
   - **Erster Ansatz verworfen:** Zuerst war ein Spool geplant, der wie der Export aus der Liste nachliest. Das scheitert am Rollover: Die Offsets zeigen dann auf eine andere Datei, und noch nicht geschriebene Treffer wären verloren.
   - **Stattdessen der `FilterHitSink`** in `LineFilterEngine`:
     - Er bekommt neue T-Treffer samt dekodiertem Text sowie Start und Rollover, unter dem Lock der Engine und in Listenreihenfolge.
     - `FilterSpool` (Common) puffert die Einträge in einer Warteschlange; ein eigener Thread schreibt sie mit dem Writer aus Phase 1.
     - Kommt der Thread nicht mit (mehr als 100000 Einträge wartend), werden Treffer verworfen und als Lücke vermerkt.
   - **Nur neu eintreffende Treffer:** Ein Kriterienwechsel sucht die vorhandene Datei für den Spool nicht erneut ab.
     - „Write current results first“ schreibt einmal die Momentaufnahme.
     - Danach werden Treffer übersprungen, die schon darin standen (Offset ≤ letzter Eintrag der Momentaufnahme).
   - **Abschnittsmarken** gibt es für:
     - Start, Kriterienwechsel, Rollover bzw. Kürzen, Encoding-Wechsel, verlorene Treffer und Ende mit Grund.
     - In Text und Spalten als Zeile `--- AVTail <Zeit>: ... ---`, in JSON Lines als `{"type":"section",...}`.
     - Das Spalten-Format schreibt nach einem Kriterienwechsel eine neue Kopfzeile.
   - **Sicherungen als Optionen** auf der Seite „Filter“:
     - `SpoolMaxFileMiB` (100),
     - `SpoolMaxHours` (24, 0 = aus),
     - `SpoolMinFreeDiskMiB` (10240, 0 = aus; bei zu wenig Platz kein Start).
     - Ein Schreibfehler stoppt den Spool.
     - Abgelehnt werden ein Spool in die eigene Datei des Tabs und zwei Spools in dieselbe Datei.
   - **Sichtbarkeit:**
     - roter Punkt mit „Spool: Name (Größe)“ rechts im Kopf der Filteransicht, mit Tooltip;
     - roter Punkt am Reiter;
     - Hinweis beim selbständigen Stopp; „Spool stopped: Grund“ bleibt, bis ein Klick quittiert;
     - Eintrag in „Write Diagnostic State to Log“.
   - **Nachbesserung nach der Prüfung von Hand** (in denselben Commit aufgenommen): Der Punkt am Reiter saß zuerst oben über der Ecke und wurde dort von der Akzentleiste des aktiven Reiters fast verdeckt. Jetzt sitzt er rechtsbündig und vertikal mittig; der Reiter wird dafür breiter, solange der Spool läuft.
3. **`b0e2497` – Merge** von `feature/18-filter-export` nach `master` (`--no-ff`).
4. **`6ef7265`** – In `docs/ToDo.md` die offenen Prüfungen von Hand als erledigt markiert, bis auf hohe DPI.

### Stolpersteine

- **Heredocs in Bash** verlieren Backslashes (z.B. `\t` in RC-Strings). Patches deshalb als Python-Skript im Scratchpad bzw. per Edit-Tool. Die Skripte erkennen die Zeilenenden je Datei (CRLF/LF).
- **Dateidialog im GUI-Test:**
  - Managed UI Automation lieferte nur Panes ohne Patterns.
  - Ein Wechsel von Dateityp oder Encoding ließ sich ohne globale Tasten nicht auslösen (`CB_SETCURSEL`, gesendete `CBN_*`).
  - Geprüft wurde deshalb nur die Vorauswahl; die Formate decken die Smoke-Tests ab, der Rest blieb für die Prüfung von Hand.
  - Die Überschreib-Rückfrage wurde per `TDM_CLICK_BUTTON` beantwortet.
- **Ohne gemerkten Ordner** zeigte der Dialog das Arbeitsverzeichnis des Prozesses. Abhilfe: `SetDefaultFolder` mit dem Ordner der überwachten Datei.
- **`--config-file=` mit Gleichheitszeichen**, und die Datei muss AVTail selbst anlegen; eine leere, vorab angelegte Datei lädt nicht.
- **Namenskollision:** `SamePath` gibt es schon in `RecentFileList.h`. Der neue Vergleich über volle Pfade heißt deshalb `SameFullPath`.
- **Typ aus einer vorwärts deklarierten Klasse:** `FilterPanel::HeaderState` ist in `FileTab.h` nicht verfügbar. Die Kopfanzeige des Spools füllt deshalb eine freie Funktion in `FileTab.cpp`.
- **Linker:**
  - LNK1235 (beschädigte COFF-Symboltabelle in `AVTailCommon.lib`) trat zweimal auf; ein erneuter Build behob es jeweils.
  - LNK1168 trat einmal auf, weil die x64-Exe noch lief; nach dem Beenden ging der Link durch.

### Geprüft

- **Smoke-Tests:** x64 und x86-win7, alle grün.
  - `RunFilterExportSmokeTest` mit 22 Prüfungen: Escaping, Formate, Kodierungen und BOM, Anhängen, Writer, Export einer CF-Liste, Abbrechen.
  - `RunFilterSpoolSmokeTest` mit 11 Prüfungen: Marken, Ablauf ohne Engine, Spalten-Kopfzeilen, Größengrenze, zu wenig Platz, echte Engine mit Momentaufnahme, neuen T-Treffern und Kürzen der Datei.
- **Release-Build:** Die Prüfung auf lokale Spuren meldet die Exe als sauber.
- **GUI per PostMessage:**
  - Phase 1: Select All mit Copy (1000 Treffer), Export als Text, Anhängen, Überschreiben mit Rückfrage.
  - Phase 2: Start mit „Write current results first“, Menütext, neue Treffer, Kürzen der Datei, Kriterienwechsel, Stopp, keine doppelten Treffer, Ablehnung der eigenen Datei.
  - Ein Bild des Reiters per `PrintWindow` zeigt die neue Lage des Punkts.
- **Von Hand** (Projektverantwortlicher): alle Prüfpunkte beider Phasen in Ordnung.

### Offen

- **Darstellung bei hoher DPI** (`docs/ToDo.md`, Offene Prüfungen) – unverändert zurückgestellt.
- **Kandidaten in `docs/ToDo.md`:**
  - die Dialog-Wahl dauerhaft merken;
  - Kopfzeile als Option;
  - Warteschlange und Prüftakt des Spools;
  - Vorschläge für den Dateinamen.
- **Push** von `master` (23 Commits vor `origin/master`); der Branch `feature/18-filter-export` besteht noch.

### Befehle

- Build: `cmake --build --preset default` bzw. `--preset x86-win7`; Release mit Spuren-Prüfung: `--preset release`.
- Tests: `AVTailSmokeTests.exe` muss mit `ALL SMOKE TESTS PASSED` enden.
- GUI-Test: `AVTail.exe --config-file=<Testpfad> <Logdatei>`; Kommandos als `WM_COMMAND`:
  - `ID_EDIT_SELECT_ALL` 40087,
  - `ID_FILE_SAVE_FILTER_RESULTS` 40088,
  - `ID_FILE_SPOOL` 40089.
