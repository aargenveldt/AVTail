# GUI-Phasen 1 bis 14 – erste Benutzerfassung

## Session Summary — AVTail (D:\dev\AVTail)

**Zeitraum:** 25.10.–22.11.2026, mehrere Arbeitstage, zahlreiche Kontext-Zusammenfassungen.

**Ausgangspunkt:** die erste für Benutzer geeignete Fassung der GUI nach `requirements/[12] GUI (in Phasen).md`, Phase für Phase. Zum Auftakt wurde der damalige Stand des Hauptfensters als Baseline dokumentiert (`docs/GUI-Baseline.md`).

**Arbeitsweise je Phase (vom Projektverantwortlichen festgelegt):**

- Phase lesen, planen, Rückfragen jeweils mit Empfehlung stellen.
- Schrittweise umsetzen, ein Commit je Schritt.
- Automatisch testen, mit Screenshots.
- Die Antworten in [12] einarbeiten ("Ergänzungen und Festlegungen …").
- `docs/Decisions.md` (§24–§43), `docs/ToDo.md` (mit Kandidaten für Konfigurationsoptionen und offenen Prüfungen), `README.md` und `docs/Tastenbelegung.md` pflegen.
- Der Projektverantwortliche prüft von Hand, danach folgen Korrekturen.
- Der Abschnitt "Phase Z" wird stets ignoriert, bleibt aber erhalten. Am Ende ist er nach `requirements/[ZZ] - Umbauten.md` ausgelagert.

### Umgesetzt (120 Commits auf `master`, `40846b1` … `9dfb0d1`; Phasen 1–13 gepusht, Phase 14 – 10 Commits – noch nicht)

1. **Phase 1 – Hauptfenster (§24):**
   - Icon und Versionsressource.
   - `FileTab` je Datei, Reiter mit Aktivitätsanzeige und Filtersymbol, Titel mit Dateigröße.
   - File-Menü mit Öffnen-Dialog, Schließen-Befehlen und "Open Recent Files" (Registry).
   - About-Dialog.
   - Eine Datei lässt sich mehrfach öffnen ("Datei (1)", "Datei (2)").
2. **Phase 2 – Reiter (§25):** Tooltip mit Pfad; Kontextmenü mit Kopieren von Name/Ordner/Pfad, Ordner öffnen und Konsole (immer klassisch über conhost); Mittelklick schließt.
3. **Phase 3 – viele Tabs (§26):** Roll-Buttons der Reiterzeile, nur bei Überlauf.
4. **Phase 4 – Symbolleiste (§27):**
   - Fugue Icons (CC BY 3.0, Generator `tools/make_toolbar_icons.py`).
   - Je Tab einstellbar: Schrift, Größe, Zeilenabstand, Kodierung, Folgen.
   - Korrigiert: Zeilenhöhen bei großer Schrift; die letzte Zeile ohne Zeilenende wird angezeigt.
5. **Phase 5 – Reiterleiste (§28):** eigene Reiterleiste (`TabStrip`) mit Drag & Drop und vier Positionen.
6. **Phase 6 – Zeilenumbruch (§29):**
   - Linke Leiste mit Zeilenanfangs-Markern.
   - Umbruch am Fensterrand, getrennt für Haupt- und Trefferansicht schaltbar.
   - Exkurs (§30): Highlighting sehr langer Zeilen von quadratisch auf linear.
7. **Phase 7 – Markieren und Kopieren (§31):**
   - Zeilen markieren mit Maus und Tastatur.
   - Kopieren als Text und "Copy with Highlighting" (HTML-Format für Word, Outlook, Teams).
   - Goto Line mit relativen Sprüngen und Bereichsauswahl.
   - Beschleunigtes Autoscroll beim Ziehen; zweimal Esc hebt die Markierung auf.
8. **Phase 8 – Edit-Modus einer Zeile (§32):** Caret und Zeichenmarkierung; Pos1/Ende bleiben in der Zeile.
9. **Phase 9 – Filteransicht (§33):**
   - Kopf- und Eingabebereich, Invert, Regex-Prüfung.
   - Klappliste mit Verlauf und Favoriten (Registry).
   - Filter Tail und dreistufiges "Follow Filter Tail".
   - F9/Umschalt+F9/Strg+F9 als Tasten; Clear auf Strg+F8 (F5 bleibt für Aktualisieren reserviert).
   - Dazu [A1] als Anhang.
10. **Phase 10 und 10A – Highlighting-Dialog (§34, §40):**
    - Nicht modal, mit wiederverwendbarem `SearchInput`.
    - Liste mit festem Kopf, Checkboxen und dreistufiger Kopf-Checkbox.
    - Apply, Tooltips, ein Umschalt-Button für match only / whole line.
    - Dazwischen §35–§39:
      - Hauptansicht folgt der Trefferzeile.
      - F6 wechselt zwischen den Ansichten, F3 springt in die Eingabezeile.
      - Sofortiges Neuzeichnen beim Ziehen des Trenners.
      - Ganzzeilen-Highlighting bis zum rechten Rand.
      - Dateien per Drag & Drop öffnen.
    - Vollständige Tastenreferenz `docs/Tastenbelegung.md`.
11. **Phase 11 – Favoriten-Dialog (§41):**
    - Gemeinsame Basis `CheckListView` und gemeinsames Listenmodell `EditableList` für Regeln und Favoriten.
    - Spaltenbreiten im Kopf ziehbar.
    - Tooltips in der Klappliste.
    - Strg+D erscheint auch im offenen Dialog.
12. **Phase 13 – Konfigurationssätze (§42):**
    - Modell mit Namensmuster (Glob/Regex); Registry unter `ConfigSets` mit Migration der alten Schlüssel.
    - Satz je Tab, auswählbar über Combobox und Menü.
    - Anzeige-Standards je Satz.
    - Modaler Dialog: Master-Detail mit den Seiten General/Highlighting/Favorites/Display, Vorschau und Reset von [default].
    - Einheitliche Farbauswahl `ColorChooser`.
    - Schnellerer Aufbau: Schriftlisten werden erst bei Bedarf gefüllt.
    - Tastatur-Hinweise wie bei DialogBox.
13. **Phase 14 – Referenzen zwischen Sätzen (§43):**
    - *Modell:* `refSet` an Regeln und Favoriten, Modell in `ConfigSetReferences` (smoke-getestet). In der Registry steht für eine Referenz nur `Id` und `RefSet`.
    - *Anzeige:*
      - Spalte "Ref": blauer Pfeil ↗ für eine Referenz, magenta Fächer für ein referenziertes Original, Zeilen getönt.
      - Klappfeld per Klick oder Alt+↓.
    - *Rückfragen:* mit eigenen Buttons über TaskDialog.
    - *Dialog "Add References":* Quellsatz wählen, Einträge abhaken.
    - *Arbeitskopie:* Highlighting- und Favoriten-Dialog halten eine Arbeitskopie aller Sätze; die Vorschau wirkt in allen betroffenen Tabs.
    - *Satz löschen bzw. Reset von [default]:* mit Warnung, danach Break References.
    - *Fehler aus Phase 13 behoben:*
      - Die Vorschau eines neuen Satzes landete auf [default].
      - Copy übernahm die Ids der Einträge; doppelte Ids werden beim Laden neu vergeben.

### Abgestimmte Entscheidungen (Auswahl; vollständig in [12] und `docs/Decisions.md`)

- **Phase 14, Symbole:** gemeinsame Spalte "Ref" mit Tooltip im Kopf. Ein referenziertes Original zeigt einen Punkt mit drei nach rechts auffächernden Pfeilen (dunkelmagenta), eine Referenz einen Pfeil ↗ (dunkelblau). Beide tragen ein ▾ und wirken als Button.
- **Phase 14, Update mit Break:** Die Änderung geht in die lokale Fassung.
- **Phase 14, Copy eines Satzes:** Lokale Einträge erhalten neue GUIDs, Referenzen bleiben Referenzen.
- **Phase 14, Änderungen anderer Sätze:** Sie gelten erst mit OK/Apply.
- **Phase 13:** Delete heißt bei [default] "Reset" und verwirft Regeln und Favoriten nach Sicherheitsabfrage. Die Kodierung gehört zu den Anzeige-Standards. Glob ohne Trennzeichen prüft nur den Dateinamen.
- **Phase 11/10A:** Cancel fragt beim Favoriten-Dialog schon ab einer Änderung nach, beim Highlighting-Dialog ab zwei. Nicht übernommene Eingaben werden vor OK, beim Satzwechsel und beim Seitenwechsel abgefragt.
- **Phase 9:** Standard ist "kein Tail". Der Verlauf der Filterausdrücke ist global, die Favoriten gehören (ab Phase 13) zum Satz.

### Stolpersteine / Lehren

- **Globale Eingaben im Test:** Testaktionen mit `keybd_event`/`SendInput` landeten im Vordergrundfenster. Dort löste Esc in der Claude-Desktop-App den Dialog "Zurückspulen" aus, und die Session stand.
  - Seitdem gehen Tasten nur per `PostMessage` an das Zielfenster (`Send-Key`; `Press-Key` wirft absichtlich).
  - MessageBoxen werden per `BM_CLICK`/`WM_CLOSE` bedient, TaskDialogs per `TDM_CLICK_BUTTON`.
  - Echte Mausbewegung nur für Hover (`SetCursorPos`), mit Prüfung des Fensters unter dem Zeiger.
  - Als Regel im Memory abgelegt.
- **Registry in GUI-Tests:** Jeder Test sichert `HKCU\Software\Aargenveldt\AVTail` vorher und stellt sie danach wieder her. Nach einem abgebrochenen Test wird ausdrücklich wiederhergestellt.
- **Laufende Instanz:** Eine laufende `AVTail.exe` sperrt den Linker (LNK1168). Eine fremde Instanz wird nicht beendet; der Projektverantwortliche wird gefragt.
- **Kaputter Build-Cache:** Am Ende zeigte der CMake-Cache von `build\default` (x64) auf den x86-Compiler der Build Tools; pcre2 war deshalb "inkompatibel". Gelöst durch Löschen von `CMakeCache.txt` und `CMakeFiles` und Neukonfigurieren in der x64-Umgebung. Die statische CRT blieb (`/MT`, Triplets `*-windows-static`; nie die dynamische CRT).
- **Zeilenenden und Escaping:**
  - Das Repo hat LF; einige Dateien sind CRLF (`resource.h`, `AVTail.rc`, `docs/*.md`, [12]). Bearbeitungsskripte müssen das Zeilenende der Datei erhalten.
  - Backslashes in Bash-Heredocs mit Python wurden falsch verarbeitet: `\b` wurde zum Steuerzeichen, ein Pfad ging kaputt. Abhilfe: Skripte als Datei schreiben und die Diffs auf Steuerzeichen prüfen.
- **Vergleich mit Referenzen:** `SameFavorite` unterscheidet seit Phase 14 Referenz und lokalen Eintrag. Wo nur der Inhalt zählt (nicht übernommene Eingaben), muss `refSet` vor dem Vergleich geleert werden – sonst fragte OK jedes Mal nach.
- **Leistung des Konfigurationsdialogs:** Jedes `CB_ADDSTRING` zeichnet die Liste neu. Füllen mit `WM_SETREDRAW FALSE` und verzögerte Schriftlisten halbierten die Öffnungszeit.

### Build/Test-Hinweise

- Build über die Developer-Umgebung (`VsDevCmd.bat -arch=x86|x64`), dann `cmake --build --preset x86-win7` bzw. `default`. Danach `build\<preset>\bin\AVTailSmokeTests.exe`.
- GUI-Tests als PowerShell-Skripte im Scratchpad (`avtest.ps1`, `t5_lib.ps1`, `t17_lib.ps1`, `t1…t19.ps1`). Sie sind nicht dauerhaft: Das Scratchpad kann geleert werden.
- Phase 14 ist auf x86-win7 und x64 verifiziert:
  - Klappfeld, Break, Update mit Overwrite und Break.
  - Add References.
  - Reset mit Warnung, Delete with References mit Cancel und OK.
  - Registry-Stand nach OK und nach Cancel.
  - Kontextmenü und leere Eingabe nach dem Satzwechsel.

### Offen (in `docs/ToDo.md`)

- **Darstellung bei hoher DPI:** alle Phasen, nun auch die Glyphen der Spalte "Ref". Vom Projektverantwortlichen auf später verschoben.
- **Zeilenumbruch im Dauerbetrieb** (Phase 6): noch von Hand zu prüfen.
- **Konfigurationsschicht** für die gesammelten Kandidaten, z. B. Tönungs- und Glyphfarben, Größe des Klappfelds, Mittelklick-Schließen abwählbar, Dialoggrößen.
- **Phase 12:** in [12] nicht vergeben.
- **Gruppen-Dialog der Filteransicht** (Strg+E): folgt in einer späteren Phase.
- **Push:** Die Commits der Phase 14 sind noch nicht gepusht.
