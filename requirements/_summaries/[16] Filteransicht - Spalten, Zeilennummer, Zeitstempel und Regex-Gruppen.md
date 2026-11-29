# Filteransicht: Spalten, Zeilennummer, Zeitstempel und Regex-Gruppen ([16])

## Session Summary — AVTail (D:\dev\AVTail)

**Datum:** 29.11.2026. Eine Sitzung, mehrfach durch Kontext-Zusammenfassungen unterbrochen.

**Ausgangspunkt:** „Guten Morgen, bitte erstelle einen Feature Branch und setze dort [16] um.“

### Vorgehen

- Branch `feature/16-filter-columns` von `master`, ein Commit je Stufe (nicht gepusht).
- Jede Stufe auf x64 und x86 gebaut, Smoke-Tests jeweils mit `ALL SMOKE TESTS PASSED`.
- Am Ende Doku (Decisions §47, ToDo, Tastenbelegung, GUI-Baseline), Messung des Zählpasses und Größenmessung.

### Umgesetzt (Commits auf `feature/16-filter-columns`)

1. **`554d453` – S1:** gepackter `FilterHit` (16 Byte: Offset 48, Länge 24, Ausdrucksindex 8, Zeilennummer 32, Zeitdelta 16 Bit), Zeitanker je Seite im Tail. Grenzen daraus: höchstens 127 Ausdrücke je Filter (der Import kürzt mit Warnung), `MaxLineMiB` höchstens 16.
2. **`67be796` – S2:**
   - Zeilennummern: absolut in CF, relativ zum Tail-Start S im Tail („+n“), bis die Basis bekannt ist.
   - Die Basis kommt von CF, sofort bei leerem Bereich vor S, oder vom neuen Zählpass im Hintergrund.
   - CF, Zählpass und `FileLineScanner` teilen überlange Zeilen gleich.
   - Fix: Im CR/LF-Modus wurde die letzte Zeile vor S nie ausgewertet, wenn sie mit einem einzelnen CR endete.
3. **`659aa82` – S3:** Gruppen des ersten Treffers (`CompiledMatcher`), Spaltenlayout und Extraktion (`FilterGroupExtractor`): gleiche Namen teilen sich eine Spalte, unbenannte heißen `Nr.Gruppe`, Bereich alle/Hauptausdruck, Höchstzahl.
4. **`045a4aa` – S4:**
   - Spaltenkopf `AVTailFilterColumnHeader`, Spalten Zeile, Zeit, Gruppen vor dem Fundtext;
   - Ziehen, Doppelklick optimal/minimal, „…“ und Tooltips;
   - Kopfmenü mit „Nur Fundtext“ (Ctrl+L);
   - Ausdrucksnummer im Gutter;
   - Hooks in `TextViewBase` für Präfix je Zeile, Gutterbreite und -marker.
5. **`745816a` – S5:** Kopieren mit Spalten als TSV, mit Hervorhebung als HTML-Tabelle; „Copy Text Only“ im Kontextmenü.
6. **`fa2b927` – S6:** zwölf Optionen auf der Seite Filter (auch im Export/Import).
7. **S7:** Benchmark-Schalter `--bench-line-count <Datei>` in `AVTailSmokeTests`, Messung, Doku, diese Zusammenfassung.

### Messung des Zählpasses (Release, 1 GiB, 12,62 Mio. Zeilen, im Dateicache)

| Build | Zählpass | CF-Filter |
|---|---|---|
| x64 | 4,3 s (238 MiB/s) | 12,0 s (85 MiB/s) |
| x86 | 5,4 s (189 MiB/s) | 15,0 s (68 MiB/s) |

Der Zählpass ist rund 2,8-mal so schnell wie CF und bleibt standardmäßig an (`FilterLineCountPass` = 1).

### Nachtrag nach der Durchsicht

- **„Immer .5“ bei 100 ms** (vom Projektverantwortlichen gemeldet): Die Zehntel der Zeitspalte folgten sofort der Option, der Ergebnisspeicher übernimmt den Zählschritt aber erst beim Filterstart. Nach einem Wechsel während eines Laufs rechnete er weiter in ganzen Sekunden ab dem Anker, alle Treffer zeigten das Zehntel des Ankers. Die Anzeige folgt jetzt dem Lauf. In der GUI geprüft: Nach einem Start mit 100 ms wechseln die Zehntel bei unregelmäßig angehängten Zeilen. Ein Schreiber mit festem Takt ergibt weiter gleiche Zehntel, weil die Erkennungszeit gemessen wird (§47).
- **Randfall `StopTail` + `EnableTail`** in §47 präzisiert: nur über die Engine-Schnittstelle erreichbar, nicht aus der GUI.

### Programmgröße (Release, gegen `efbcf2f`)

| Build | vorher | nachher |
|---|---|---|
| x64 | 2.873.856 B | 2.967.040 B (+3,2 %) |
| x86 | 2.606.080 B | 2.685.952 B (+3,1 %) |

### Stolpersteine

- **`WS_EX_CLIENTEDGE`** der Filteransicht verschob den Kopf gegen die Spalten; die Umrechnung läuft jetzt über `MapWindowPoints`.
- **Kaputte Bibliothek** (LNK1235): `AVTailCommon.lib` löschen und neu bauen.
- **GUI-Tests:**
  - Die Testkonfiguration muss AVTail selbst über `--config-file` anlegen; eine von Hand geschriebene Datei lädt nicht.
  - Das erste Edit-Feld ist das Suchfeld der Toolbar; das Filterfeld liegt im `AVTailFilterPanel`.
  - Test-Instanzen werden nur über ihre eigene PID beendet.
- **Heredocs in Bash** verlieren weiterhin Backslashes; Patches mit Escapes per Edit-Tool oder Skriptdatei.

### Geprüft

- **Smoke-Tests:** Packung und Anker, Zeilennummern (CF, Tail, Zählpass, Übereinstimmung mit `FileLineScanner`), Gruppenlayout und -extraktion, HTML-Tabelle – x64 und x86, Debug und Release.
- **GUI (x64, per PostMessage):**
  - Spalten mit den Gruppenspalten `level` und `1.2`, mitwachsende Zeitspalte;
  - absolute Tail-Nummern in CF+T;
  - Kopieren als TSV und Copy Text Only;
  - Ctrl+L über den Menübefehl;
  - Optionsseite und Export aller Schlüssel.

### Offen

- **Von Hand prüfen** (`docs/ToDo.md`, Offene Prüfungen): Ctrl+L mit echter Tastatur, Ziehen und Doppelklick der Trenner, Kopfmenü, Tooltips, Gutter-Nummern bei mehreren Ausdrücken, Ctrl+Shift+C in eine Tabellenkalkulation.
- **Bekannte Randfälle** (§47): `StopTail` und erneutes `EnableTail` bei laufendem CF liefern Treffer zwischen alter und neuer Nahtstelle doppelt (älter als [16], nur über die Engine-Schnittstelle, in der GUI nicht erreichbar); die Teilung überlanger Zeilen kann vom Chunk-Raster abhängen.
- **Review und Merge** nach `master` durch den Projektverantwortlichen.

### Befehle

- Build: `cmake --build --preset default` bzw. `--preset x86-win7`; Release: `release` bzw. `x86-win7-release`.
- Tests: `AVTailSmokeTests.exe` muss mit `ALL SMOKE TESTS PASSED` enden.
- Messung: `AVTailSmokeTests.exe --bench-line-count <Datei>` (drei Läufe Zählpass und CF).
