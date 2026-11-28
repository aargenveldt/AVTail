# Export/Import und Konfigurationsdatei ([15]), Größe von toml++, Fix „Clear Registry“

## Session Summary — AVTail (D:\dev\AVTail)

**Datum:** 28.11.2026. Eine Sitzung, mehrfach durch Kontext-Zusammenfassungen unterbrochen.

**Ausgangspunkt:** „Schaue dir bitte Dokument [15] in requirements an. Phase 1 haben wir gemeinsam entwickelt … Schwerpunkt der Betrachtung ist Phase 2 – sie ist noch grob skizziert. Bitte Fragen stellen und bewerten.“

### Festlegungen des Projektverantwortlichen

**Phase 2 (in drei Fragerunden geklärt, im Anforderungsdokument ausformuliert, Commit `f27146a`):**

- **Was in die Datei kommt:** Verläufe, Recent-Liste und Dialogzustand liegen in einer eigenen State-Datei `<ExeName>.state.toml` neben der Konfiguration.
- **Merken der Wahl im Menü:** Checkbox „Remember this file“ im Öffnen-Dialog, Standard aus. Ist sie an, wird ein Zeiger in der Registry gespeichert. Bei einer impliziten Datei ist sie gesperrt.
- **Umschalten:** wirkt sofort. Eine vorhandene Datei wird geladen (vorher wird ein Export des alten Stands angeboten), eine neue Datei wird aus dem aktuellen Stand angelegt.
- **Mehrere Instanzen:** benannter Mutex je Datei, Lesen-Mischen-Schreiben je Bereich.
- **Reihenfolge der Speicherorte:** zunächst AppData vor dem EXE-Verzeichnis. Auf Rückfrage wurde auf das verbreitete Portable-Schema umgestellt: EXE-Verzeichnis vor AppData, mit Prüfung auf Beschreibbarkeit und Toast, wenn beide Dateien vorliegen. AppData-Pfad: `%APPDATA%\Aargenveldt\AVTail\`.
- **Tooltip am Menüpunkt:** gleiche Mimik wie im Fast-Open-Menü.
- **`--clear-configuration-from-registry`:** fragt nach, meldet das Ergebnis und beendet sich.
- **`--config-file` auf eine fehlende Datei:** Die Datei wird aus den Standardwerten angelegt.

**Umsetzung:**

- **TOML-Aufbau:** verschachtelt, Einträge als einzeilige Inline-Tabellen.
- **Kommandozeile:** `--export-config` exportiert ohne Rückfrage und beendet sich; `--import-config` öffnet nach dem Start den Importdialog.
- **Vorgehen:** alles am Stück, ein Commit je Stufe, jede Stufe auf x64 und x86 gebaut und getestet. Am Ende Doku und Größenmessung.

### Umgesetzt (Commits auf `master`, nicht gepusht)

1. **`35a7250` – S1:**
   - formatneutraler Baum `cfg::Node` mit Kommentaren und Positionen;
   - eigener TOML-Writer: Literal-Strings für reguläre Ausdrücke und Pfade, Erläuterungen aus dem Katalog des Konfigurationsdialogs;
   - Reader mit toml++ 3.4 (vcpkg, MIT).
2. **`02d1dba` – S2:** `ConfigExchange` in `AVTailCommon`:
   - Zuordnung und Prüfung (Warnungen statt Abbruch, Klemmen von Zahlen);
   - `formatVersion` mit Migration;
   - Ersetzen oder Zusammenführen mit Namenskonflikten (überschreiben, umbenennen, überspringen; „für alle weiteren“);
   - Neuvergabe kollidierender Ids samt Referenzen.
3. **`48f3668` – S3:**
   - Auswahl- und Importdialog, Menü Tools → Export/Import Configuration;
   - Kommandozeile `--export-config` und `--import-config`;
   - Zusammenfassung mit höchstens 30 Warnungen.
4. **`13000bc` – S4:** `ConfigStore`:
   - Alle Zugriffe laufen über den aktiven Speicher.
   - Der Registry-Code liegt im Namensraum `avtail::reg`, der Root-Schlüssel ist nur noch in `RegistryValues.h` definiert.
   - Keine Verhaltensänderung.
5. **`0d7c265` – S5:** Datei-Backend `ConfigFile`:
   - Mutex je Datei, Erkennen externer Änderungen über Zeitstempel und Größe, Lesen-Mischen-Schreiben;
   - atomares Schreiben mit `.bak`, Nur-Lesen-Betrieb mit Toast, State-Datei;
   - Auswahl beim Start, Fehlerdialog mit „Exit“ oder „Use the registry“;
   - Startpuffer des Logs, damit die Meldungen vor dem Log-Start nicht verloren gehen.
6. **`02cafb2` – S6:**
   - Tools → Configuration from File… / from Registry, mit Haken für die aktive Quelle und Tooltip;
   - Clear Configuration from Registry über Menü und Kommandozeile;
   - About zeigt die Konfigurations- und die State-Datei sowie die Version von toml++;
   - Hilfetext der Kommandozeile und `docs/Tastenbelegung.md` nachgezogen.
7. **`22bf148` – S7:**
   - `docs/Decisions.md` §46;
   - in `docs/ToDo.md` Kandidaten für spätere Optionen: Mutex-Wartezeit 10 s, Lesegrenze 64 MiB, Kommentarbreite 100, `.bak` der State-Datei;
   - Größenmessung.
8. **`42394e3` – Aufschlüsselung per Linker-Map** (auf Wunsch): toml++ machte samt den mitgezogenen Ryu-Tabellen von `std::to_chars` ca. 235 KB aus, rund 40 % des Zuwachses.
9. **`efbcf2f` – Einsparung bei toml++** (auf Wunsch ausprobiert und nachgemessen):
   - toml++ ist header-only mit `TOML_ENABLE_FORMATTERS=0` eingebunden; CMake nimmt nur den Include-Pfad, nicht das Target.
   - Gleitkomma- und Datum/Zeit-Werte formatiert der Reader selbst, mit neuen Smoke-Tests.
10. **`faab29e` – Fix „Clear Configuration from Registry“** (vom Projektverantwortlichen gemeldet): Die Meldung lautete „could not be deleted … (2)“. Ursache: `RegDeleteTreeW` mit Unterschlüssel löscht den Schlüssel bereits selbst, das zusätzliche `RegDeleteKeyW` fand ihn dann nicht mehr.

### Programmgröße (Release)

| Build | vor [15] (`085726e`) | nach S6 | nach `efbcf2f` |
|---|---|---|---|
| x64 | 2.465.280 B | 3.071.488 B (+24,6 %) | 2.873.856 B (+16,6 %) |
| x86 | 2.242.560 B | 2.798.592 B (+24,8 %) | 2.606.080 B (+16,2 %) |

Die Einsparung bei toml++ bringt rund 190 KiB. Die Ryu-Tabellen sind ganz weg, toml++ selbst ist noch ca. 74 KB groß.

### Stolpersteine

- **Heredocs in Bash** verlieren Backslashes und Escape-Folgen, auch in Python-Raw-Strings. Edits mit Backslashes deshalb per Edit-Tool oder über ein Python-Skript im Scratchpad. Die Dateien haben teils CRLF, teils LF; die Ersetzungsskripte übernehmen das Zeilenende der Datei.
- **GUI-Tests:**
  - `MainWindowHandle` kann das Toast-Fenster sein. Fenster werden deshalb über ihre Klasse gesucht (`AVTailMainWindow`, `AVTailOptionsDialog`, `AVTailToast`).
  - TaskDialog-Buttons reagieren auf `TDM_CLICK_BUTTON` (0x466), nicht auf `WM_COMMAND`.
  - Im Dateidialog: `WM_SETTEXT` auf das Edit mit der Id 1148, dann `IDOK`.
  - Datei- und Exportdialog tragen denselben Titel; nach einem Klick muss das Fenster neu gesucht werden.
- **Das vcpkg-Target von toml++** setzt `TOML_HEADER_ONLY=0` als Compile-Option. Für header-only darf es nicht gelinkt werden.
- **Der eigene Reader nutzte die Formatierer doch** (`operator<<` für Gleitkomma- und Datumswerte). Damit war die erste Annahme „wird nicht benutzt“ falsch; sie wurde in der Doku korrigiert.
- **Löschen der Registry** war zunächst bewusst nicht getestet, um die echte Konfiguration nicht zu verlieren. Nach der Freigabe wurde mit Sicherung (`reg export`) getestet und danach wiederhergestellt; der neue Export ist identisch mit der Sicherung.

### Geprüft

- **Builds und Smoke-Tests:** x64 und x86 bauen bei jedem Commit; die Smoke-Tests enden mit `ALL SMOKE TESTS PASSED`. Nach der toml++-Umstellung auch in Release.
- **GUI-Tests auf x64:**
  - `--config-file` legt die Datei an, die Registry bleibt unverändert (Export vorher und nachher verglichen).
  - Eine von außen ergänzte Fast-Open-Gruppe überlebt das Speichern der Optionen; die `.bak` entsteht.
  - Nur-Lesen-Betrieb.
  - Kaputte Datei mit beiden Wegen (Exit und Registry).
  - Reihenfolge EXE-Verzeichnis vor AppData, mit Toast.
  - Zeiger merken, beim Start verwenden und beim Umschalten entfernen.
  - Neue Datei aus dem aktuellen Stand.
  - About-Dialog.
  - Clear Registry über die Kommandozeile mit Abbruch und mit Löschen, außerdem über das Menü bei laufender Instanz (der Schlüssel bleibt auch nach dem Beenden weg).

### Offen

- **Zwei echte, gleichzeitig schreibende Instanzen:** nicht getestet, nur über eine externe Änderung simuliert.
- **Datum im Importdialog nach der toml++-Umstellung:** nur durch Smoke-Tests abgedeckt, nicht in der GUI geprüft.
- **Review von [15]** durch den Projektverantwortlichen steht aus.
- **`_temp_test/`** liegt weiter unversioniert im Projekt (nicht aus dieser Session).

### Befehle

- Build: `cmake --build --preset default` bzw. `--preset x86-win7`; Release: `release` bzw. `x86-win7-release`.
- Tests: `AVTailSmokeTests.exe` muss mit `ALL SMOKE TESTS PASSED` enden.
- Größe mit Map: eigener Build-Ordner mit `-DCMAKE_EXE_LINKER_FLAGS="/machine:x64 /MAP"`, Auswertung je Objekt über die Abstände der Symbole.
