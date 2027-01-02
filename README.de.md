# AVTail

[English](README.md) | **Deutsch**

**AVTail** ("Aargenveldt's Visual Tail") ist ein ressourcenschonender Windows-Desktop-Viewer zum Verfolgen ("tailen") und Durchsuchen von Textdateien, insbesondere Logdateien. Er zeigt das Ende einer Datei live, blättert durch Dateien beliebiger Größe, ohne sie vollständig zu laden, hebt Zeilen und Wörter nach Regeln hervor und filtert passende Zeilen in eine eigene Trefferansicht.

- **Follow Tail** – neue Zeilen erscheinen, sobald sie geschrieben werden; Rollover, Kürzung und gelöschte Dateien werden erkannt.
- **Große Dateien** – gelesen wird nur der sichtbare Teil; der Rollbalken steht für die Dateigröße, ein Sprung in eine Datei von mehreren Gigabyte geht sofort.
- **Highlighting** – Regeln mit Farben, Schriften und Prioritäten, für ganze Zeilen oder einzelne Treffer (einfacher Text oder reguläre Ausdrücke mit PCRE2).
- **Filter** – die ganze Datei und/oder die später hinzukommenden Zeilen durchsuchen; Listen von Ausdrücken und *Scoped groups* (Trigger → Elemente → Terminator); Spalten für Zeilennummer, Zeit und Regex-Gruppen; Ergebnisse speichern oder fortlaufend in eine Datei spoolen.
- **Suche**, **Edit-Modus** (Teile einer Zeile markieren und kopieren), **Kopieren mit Highlighting** (HTML für Word, Outlook, Teams).
- **Konfigurationssätze** – Highlighting-Regeln, Filter-Favoriten und Darstellung, automatisch nach Dateinamen gewählt.
- **Fast Open** – eine benannte Gruppe von Dateien (Wildcards, Datumsmakros) mit einem Befehl öffnen.
- **Zwei Ansichten** nebeneinander, jede mit eigenen Tabs.
- **Eingebaute Hilfe** (<kbd>F1</kbd>, Kontexthilfe) und Cheat-Sheets.

AVTail ist eine einzelne EXE ohne Installation und ohne zu installierende Laufzeitumgebung. Es läuft ab Windows 7 SP1 (x86) und auf aktuellen Windows-Versionen (x64).

---

## Inhalt

1. [Download und Voraussetzungen](#download-und-voraussetzungen)
2. [AVTail starten](#avtail-starten)
3. [Bedienung](#bedienung)
4. [Konfiguration und Diagnose-Logging](#konfiguration-und-diagnose-logging)
5. [Lizenz](#lizenz)
6. [Änderungshistorie](#änderungshistorie)
7. [Für Entwickler](#für-entwickler)

---

## Download und Voraussetzungen

| Build | Läuft auf |
|---|---|
| `AVTail-x64.exe` | Windows 10 / 11, 64 Bit |
| `AVTail-x86.exe` | ab Windows 7 SP1 (32 und 64 Bit) |

Die EXE von der [Release-Seite](https://github.com/aargenveldt/AVTail/releases) herunterladen und starten – es gibt kein Setup. Die Einstellungen liegen in der Registry unter `HKEY_CURRENT_USER\Software\Aargenveldt\AVTail` oder, wenn gewünscht, in einer TOML-Datei neben der EXE (siehe [Konfiguration](#konfiguration-und-diagnose-logging)).

Die Releases sind nicht von einer Zertifizierungsstelle signiert, Windows SmartScreen zeigt daher "Unbekannter Herausgeber". Stattdessen liegen jedem Release `SHA256SUMS.txt` und eine SSH-Signatur `SHA256SUMS.txt.sig` bei, mit denen sich prüfen lässt, dass die Dateien unverändert sind:

```powershell
# im Ordner mit den heruntergeladenen Dateien; allowed_signers liegt in tools/release-signing/ dieses Repositorys
cmd /c "ssh-keygen -Y verify -f allowed_signers -I aargenveldt -n avtail-release -s SHA256SUMS.txt.sig < SHA256SUMS.txt"
Get-FileHash -Algorithm SHA256 AVTail-x64.exe   # mit der Zeile in SHA256SUMS.txt vergleichen
```

In einem Klon des Repositorys erledigt `.\tools\Verify-Release.ps1 -Path <Release-Ordner>` alle Prüfungen auf einmal (Signatur, jede Prüfsumme und, wo vorhanden, die Authenticode-Signatur der EXEs). Unter Linux/macOS: `ssh-keygen -Y verify …` wie oben und `sha256sum -c SHA256SUMS.txt`.

Die EXEs baut der GitHub-Workflow dieses Repositorys, der dazu eine Build-Attestation (Herkunftsnachweis) erstellt. Mit der [GitHub CLI](https://cli.github.com/) bestätigt `gh attestation verify AVTail-x64.exe -R aargenveldt/AVTail`, dass eine heruntergeladene EXE dort aus dem getaggten Quellstand gebaut wurde.

---

## AVTail starten

```bat
AVTail.exe [Optionen] [Dateien oder Muster ...]
```

- Jede Datei öffnet sich in einem eigenen Tab. Wildcards löst AVTail selbst auf: `*`, `?`, `[abc]`, `[!a]` und `**` über Ordner hinweg (`D:\logs\**\error*.log`).
- `2:C:\logs\*.log` öffnet die Dateien in der zweiten Ansicht.
- `--fast-open=<Gruppe>` öffnet die Dateien einer Fast-Open-Gruppe.
- `--log`, `--log-level=Dbg` schalten das Diagnose-Log für diesen Lauf ein.
- `--config-file=<Datei>` verwendet eine TOML-Konfigurationsdatei statt der Registry.
- Parameter dürfen auch mit `/` beginnen (`/log-level:Dbg`).

`AVTail --help` schreibt die vollständige Übersicht in die Konsole, `AVTail --help-panel` zeigt sie in einem Fenster. Ohne Argumente startet AVTail mit einem leeren Fenster; Dateien öffnet man dann über **File › Open...**, **File › Open Recent Files**, **File › Fast Open** oder per Drag & Drop aus dem Explorer.

---

## Bedienung

Die vollständige Benutzerdokumentation ist die eingebaute Hilfe: **Help › Contents** oder <kbd>F1</kbd> (Kontexthilfe zum Bereich mit dem Fokus; <kbd>Shift+F1</kbd> und ein Klick auf ein beliebiges Element zeigt dessen Thema). Derselbe Text liegt in diesem Repository als Markdown:

| Kapitel | Deutsch | English |
|---|---|---|
| Überblick, erste Schritte, Fensteraufbau | [10-overview](docs/help/de/10-overview.md) | [10-overview](docs/help/en/10-overview.md) |
| Dateien öffnen, Fast Open, Kommandozeile | [20-files](docs/help/de/20-files.md) | [20-files](docs/help/en/20-files.md) |
| Ansichten, Navigation, Follow Tail, Suche, Kopieren | [30-views](docs/help/de/30-views.md) | [30-views](docs/help/en/30-views.md) |
| Highlighting | [40-highlighting](docs/help/de/40-highlighting.md) | [40-highlighting](docs/help/en/40-highlighting.md) |
| Filter und Suche, Gruppen, Scoped groups | [50-filter](docs/help/de/50-filter.md) | [50-filter](docs/help/en/50-filter.md) |
| Favoriten | [60-favorites](docs/help/de/60-favorites.md) | [60-favorites](docs/help/en/60-favorites.md) |
| Konfigurationssätze | [70-config-sets](docs/help/de/70-config-sets.md) | [70-config-sets](docs/help/en/70-config-sets.md) |
| Optionen, Export/Import, Speicherort der Konfiguration | [80-options](docs/help/de/80-options.md) | [80-options](docs/help/en/80-options.md) |
| Die Hilfe verwenden | [85-help](docs/help/de/85-help.md) | [85-help](docs/help/en/85-help.md) |
| Fehlerbehebung, Dialoge, Über AVTail | [90-troubleshooting](docs/help/de/90-troubleshooting.md) | [90-troubleshooting](docs/help/en/90-troubleshooting.md) |

Cheat-Sheets (in AVTail: **Help › Cheat Sheets**):

| Cheat-Sheet | Deutsch | English |
|---|---|---|
| Kommandozeile | [10-command-line](docs/help/de/cheatsheets/10-command-line.md) | [10-command-line](docs/help/en/cheatsheets/10-command-line.md) |
| Tastatur und Maus | [20-keyboard](docs/help/de/cheatsheets/20-keyboard.md) | [20-keyboard](docs/help/en/cheatsheets/20-keyboard.md) |
| Reguläre Ausdrücke | [30-regex](docs/help/de/cheatsheets/30-regex.md) | [30-regex](docs/help/en/cheatsheets/30-regex.md) |
| Globbing | [40-globbing](docs/help/de/cheatsheets/40-globbing.md) | [40-globbing](docs/help/en/cheatsheets/40-globbing.md) |
| Symbole des Filterbereichs | [50-filter-symbols](docs/help/de/cheatsheets/50-filter-symbols.md) | [50-filter-symbols](docs/help/en/cheatsheets/50-filter-symbols.md) |
| Scoped groups | [60-scoped-groups](docs/help/de/cheatsheets/60-scoped-groups.md) | [60-scoped-groups](docs/help/en/cheatsheets/60-scoped-groups.md) |

> **Hinweis:** Die Dateien sind für das Hilfefenster von AVTail geschrieben. Auf GitHub und in anderen Markdown-Viewern ist der Text gut lesbar, einiges funktioniert aber nur in AVTail: Links zwischen den Themen (`#thema.id`), die in Überschriften sichtbaren Themen-IDs (`{#…}`), die von AVTail gezeichneten Symbole (`avtail:…`) und die generierte Tabelle im Cheat-Sheet Kommandozeile. Die deutsche Fassung ist noch nicht in AVTail eingebaut; das Programm zeigt die englische Hilfe. Menü-, Button- und Tastennamen sind in beiden Fassungen englisch, so wie sie auf dem Bildschirm erscheinen.

### Schnelleinstieg

1. Datei öffnen: **File › Open...** (<kbd>Ctrl+O</kbd>), auf das Fenster ziehen oder auf der Kommandozeile übergeben. Mit **Follow Tail** bleibt die Ansicht am Ende der Datei und zeigt neue Zeilen.
2. Nach oben scrollen oder eine Zeile anklicken, um älteren Inhalt anzusehen – das Folgen pausiert (bernsteinfarbene Markierung am Reiter). <kbd>Ctrl+End</kbd> nimmt es wieder auf.
3. Filtern: <kbd>Shift+F8</kbd> setzt den Cursor in die Filtereingabe; Text oder regulären Ausdruck eingeben (<kbd>Alt+R</kbd> / <kbd>Alt+T</kbd> wechseln zwischen Regex und Text) und <kbd>Enter</kbd> drücken. Die Treffer erscheinen in der Trefferansicht darunter; <kbd>F7</kbd> filtert zusätzlich die später hinzukommenden Zeilen.
4. Hervorheben: <kbd>Ctrl+H</kbd> öffnet die Highlighting-Regeln, z.B. roter Hintergrund für Zeilen mit `ERROR`.
5. Ein einzelnes Vorkommen suchen: <kbd>Ctrl+F</kbd>, dann <kbd>F3</kbd> / <kbd>Shift+F3</kbd>.
6. Einstellungen: **Tools › Options...**; Highlighting-Regeln, Favoriten und Darstellung je Dateiart: **View › Configuration Sets...** (<kbd>Ctrl+Shift+K</kbd>).

### Die wichtigsten Tasten

| Taste | Funktion |
|---|---|
| <kbd>Ctrl+O</kbd>, <kbd>Ctrl+W</kbd> | Datei öffnen, Tab schließen |
| <kbd>Ctrl+Tab</kbd> / <kbd>Ctrl+Shift+Tab</kbd> | nächster / vorheriger Tab |
| <kbd>Ctrl+T</kbd> | Follow Tail an / aus |
| <kbd>Ctrl+Home</kbd> / <kbd>Ctrl+End</kbd> | Anfang / Ende der Datei (Ende nimmt das Folgen wieder auf) |
| <kbd>Alt+Z</kbd> | Zeilenumbruch |
| <kbd>Ctrl+C</kbd> / <kbd>Ctrl+Shift+C</kbd> | markierte Zeilen kopieren / mit Highlighting als HTML |
| <kbd>F2</kbd>, Doppelklick | Edit-Modus: Teile einer Zeile markieren und kopieren |
| <kbd>Ctrl+F</kbd>, <kbd>F3</kbd>, <kbd>Ctrl+G</kbd> | suchen, weitersuchen, Goto Line |
| <kbd>F8</kbd> / <kbd>Shift+F8</kbd> | Filterbereich ein-/ausblenden, Filtereingabe |
| <kbd>F9</kbd>, <kbd>Ctrl+F9</kbd>, <kbd>Shift+F9</kbd> | Filter starten, pausieren/fortsetzen, stoppen |
| <kbd>F7</kbd> | Filter Tail (auch neue Zeilen filtern) |
| <kbd>F6</kbd> | zwischen Haupt- und Trefferansicht wechseln |
| <kbd>Ctrl+E</kbd>, <kbd>Ctrl+D</kbd> | Filtereingabe als Gruppe bearbeiten, zu den Favoriten hinzufügen |
| <kbd>Ctrl+H</kbd>, <kbd>Ctrl+Shift+D</kbd>, <kbd>Ctrl+Shift+K</kbd> | Highlighting-Regeln, Favoriten, Konfigurationssätze |
| <kbd>F1</kbd> / <kbd>Shift+F1</kbd> | Kontexthilfe / Hilfemodus |

Alle Tasten: [Cheat-Sheet Tastatur](docs/help/de/cheatsheets/20-keyboard.md), für Entwickler zusätzlich [`docs/Tastenbelegung.md`](docs/Tastenbelegung.md).

---

## Konfiguration und Diagnose-Logging

- **Optionen:** **Tools › Options...** – durchsuchbar, mit Beschreibung und Reset für jede Option.
- **Speicherort:** standardmäßig die Registry (`HKCU\Software\Aargenveldt\AVTail`); **Tools › Configuration from File...** oder `--config-file=<Datei>` verwendet stattdessen eine TOML-Datei (z.B. für eine portable Einrichtung). **Tools › Export / Import Configuration...** überträgt die Konfiguration ganz oder teilweise.
- **Diagnose-Log:** Bei schwer nachstellbaren Problemen AVTail mit `--log-level=Dbg` starten (oder in den Optionen auf der Seite Diagnostic Logging einschalten) und das Problem nachstellen. Standarddatei: `%LOCALAPPDATA%\Aargenveldt\AVTail\AVTail.log`. Das Log enthält nie den Inhalt der angezeigten Dateien; ein nach einem Absturz geschriebenes Absturzabbild kann jedoch Bruchstücke davon enthalten – vor der Weitergabe bedenken.

Details: [Optionen](docs/help/de/80-options.md), [Fehlerbehebung](docs/help/de/90-troubleshooting.md).

---

## Lizenz

AVTail ist freie Software unter der [MIT-Lizenz](LICENSE): Jeder darf es verwenden, kopieren, ändern und weitergeben – auch in Forks und veränderten Fassungen –, solange der Copyright-Vermerk und der Lizenztext erhalten bleiben. Der Copyright-Vermerk nennt den Autor und verweist auf dieses Repository:

```
Copyright (c) 2026-2027 aargenveldt (https://github.com/aargenveldt/AVTail)
```

AVTail enthält Fremdkomponenten unter ihren eigenen Lizenzen: [PCRE2](https://github.com/PCRE2Project/pcre2) (reguläre Ausdrücke, BSD-3-Clause mit PCRE2-Ausnahme), [toml++](https://github.com/marzer/tomlplusplus) (Konfigurationsdateien, MIT) und Symbole der Symbolleiste aus den [Fugue Icons](https://p.yusukekamiyamane.com/) von Yusuke Kamiyamane (CC BY 3.0). Die Lizenz von AVTail und die Lizenztexte der Fremdkomponenten sind in die EXE eingebettet (**Help › Licenses...**, Button Licenses... im About-Dialog); jedes Release enthält `LICENSE` und `THIRD-PARTY-NOTICES.txt`.

---

## Änderungshistorie

Neueste zuerst. Versionen mit Link wurden als [Release](https://github.com/aargenveldt/AVTail/releases) veröffentlicht; die übrigen sind im jeweils nächsten Release enthalten.

### 1.9.1 – 2027-01-02
- Bibliothek aktualisiert: **toml++ 3.5.3** (bisher 3.5.2), vcpkg-Baseline `358e9ec`. PCRE2 bleibt bei 10.50.
- Der About-Dialog nennt die Jahre 2026-2027.

### 1.9.0 – 2026-12-29
- **Symbolleiste:** **Word Wrap** und **Special Characters** (¶) werden jetzt standardmäßig angezeigt, als Symbole links von den Buttons für die Schriftgröße. Eine selbst eingerichtete Symbolleiste bleibt, wie sie ist.
- Besser lesbare Symbole: ein kräftigeres, zentriertes ¶ sowie Plus und Minus statt der kleinen Dreiecke bei der Schriftgröße.
- **Filter-Kopfzeile:** Ob ein Button Symbol, Text oder beides zeigt, lässt sich jetzt für jeden Button einzeln wählen. Die bisherige gemeinsame Einstellung wird übernommen.
- Neuer Button **Word Wrap** in der Filter-Kopfzeile für den Zeilenumbruch der Trefferansicht.
- Trefferansicht: etwas Abstand über der ersten Zeile.
- Fehlerbehebung: Bei "Text only" zeigten **Filter Tail** und **Follow** trotzdem ein Symbol.

### 1.8.4 – 2026-12-29
- Bibliothek aktualisiert: **toml++ 3.5.2** (bisher 3.5.1), vcpkg-Baseline `2d936b0`. PCRE2 bleibt bei 10.50.

### 1.8.3 – 2026-12-19
- Fehlerbehebung: **AVTail-x86.exe** startete unter Windows 7 nicht. Die statische C++-Laufzeit des MSVC-Toolsets (seit Visual Studio 2026) importiert `GetSystemTimePreciseAsFileTime`, das es erst ab Windows 8 gibt. Der x86-Build ermittelt die Funktion jetzt zur Laufzeit und nimmt unter Windows 7 ersatzweise `GetSystemTimeAsFileTime`. Betroffen waren alle x86-Builds seit 1.0.0.
- Der x86-Build bricht jetzt ab, wenn `AVTail.exe` eine bekannte Funktion ab Windows 8 importiert oder im Header eine neuere Windows-Version als 7 verlangt.

### 1.8.2 – 2026-12-19
- Bibliotheken aktualisiert: **PCRE2 10.50** (bisher 10.47) und **toml++ 3.5.1** (bisher 3.4.0), vcpkg-Baseline `27c5bb0`.
- Die Drittanbieter-Lizenzen enthalten jetzt auch die Lizenz von sljit, dem JIT-Compiler von PCRE2.

### 1.8.1 – 2026-12-19
- Der About-Dialog zeigt einen Abschnitt **Build information**: die Versionen des MSVC-Toolsets (Compiler und statische C/C++-Laufzeit), von PCRE2 und toml++ sowie die vcpkg-Baseline. Die Release-Notes nennen dieselben Angaben.
- Ein monatlicher GitHub-Workflow meldet neue Versionen von PCRE2 und toml++ in einem Issue.

### 1.8.0 – 2026-12-19
- **Echte Tabstopps:** Ein Tab reicht jetzt bis zum nächsten Tabstopp, tabgetrennte Spalten werden so bündig. Neue Option **Tabs** (Tabstopps als Standard oder feste Breite wie bisher); **Tab width** ist der Abstand der Stopps.

### 1.7.0 – 2026-12-19
- Die **Spalten der Filteransicht** (Regex-Gruppen, Zeit) zeigen Steuerzeichen wie der Text.

### 1.6.0 – 2026-12-19
- **Zeilenende-Marker** auch in der Filteransicht.
- Behoben: Eine leere Trefferzeile erschien als "[Zeile nicht lesbar]".

### 1.5.0 – 2026-12-19
- **Zeilenende-Marker:** zeigt auf Wunsch hinter jeder Zeile, wie sie in der Datei endete (CR LF, LF oder CR); die Marker werden nicht markiert oder kopiert.

### 1.4.0 – 2026-12-19
- Die Darstellung von **Sonderzeichen** lässt sich je Konfigurationssatz festlegen (Seite Display).

### 1.3.0 – 2026-12-19
- **Steuerzeichen sichtbar:** Steuerzeichen (ESC, STX, NUL …) und unsichtbare Unicode-Zeichen (Bidi-Steuerzeichen, Zero-Width-Zeichen, BOM …) erscheinen als kleine Kürzel-Kästchen oder als Ersatzzeichen; der Text selbst bleibt unverändert. Wahlweise orange Pfeile für Tabs. **View › Special Characters** je Tab, optionaler Symbolleisten-Knopf.

### 1.2.0 – 2026-12-19
- Behoben: Tab-Zeichen hatten keine Breite; sie sind jetzt so breit wie **Tab width** Leerzeichen (neue Option, Standard 4).

### [1.1.1](https://github.com/aargenveldt/AVTail/releases/tag/v1.1.1) – 2026-12-14
- Der Info-Dialog zeigt die Architektur des Builds (x64, x86, ARM64).

### 1.1.0 – 2026-12-14
- Filteransicht: **Copy Cell** im Kontextmenü kopiert eine einzelne Zelle der Spalten Zeilennummer, Zeit oder Gruppe.

### 1.0.2 – 2026-12-14
- Behoben: Follow Tail endete bei schnell wachsenden Logs von selbst; das Kürzen des Follow-Puffers lässt das Fenster nicht mehr einfrieren.

### 1.0.1 – 2026-12-14
- Behoben: Ein kleines "p" ließ sich in keinem Eingabefeld tippen.

### 1.0.0 – 2026-12-12
- Erste vollständige Version (V1).

---

## Für Entwickler

Die Entwicklungsdokumente (Anforderungen, Entscheidungen, ToDos) sind auf **Deutsch** verfasst.

### Dokumente und ihre Rollen

| Dokument | Rolle | Verbindlichkeit |
|---|---|---|
| `README.md`, `README.de.md` | Einstieg für Anwender und Entwickler | gepflegt |
| [`LICENSE`](LICENSE) | Lizenz von AVTail (MIT); in die EXE eingebettet und jedem Release beigelegt | fest |
| [`docs/help/<Sprache>/`](docs/help/de/) | Benutzerhilfe und Cheat-Sheets (Markdown-Teilmenge, [23]); `en` wird beim Build zusammengefügt und in die EXE eingebettet, `de` ist noch nicht eingebaut | **wird mit jeder Funktion gepflegt** – ein neuer Befehl, Dialog oder Toolbar-Eintrag braucht ein Hilfethema und seine Zuordnung in `src/AVTail/HelpContextTable.h`; der Smoke-Test `[HelpContent]` prüft das (für `en`) |
| [`requirements/[00] Prämissen.md`](requirements/) | Globale Vorgaben: einzelne EXE, Zielplattformen, Ressourcenverbrauch, Umgang mit überwachten Dateien, Konfigurierbarkeit | **verbindlich**, wird von allen anderen Anforderungsdokumenten vorausgesetzt |
| `requirements/[01]` … `[23]`, `[A1]` | Anforderungsdokumente je Bestandteil bzw. Feature (siehe unten) | **verbindlich** für das *Was* |
| [`docs/Decisions.md`](docs/Decisions.md) | Architektur- und Technologieentscheidungen mit Begründung, verworfene Alternativen, Stolpersteine, Umsetzungsstand und "Noch offen"; nummerierte Abschnitte, bei einer Revidierung aktualisiert, nicht nur ergänzt | **verbindlich** für das *Wie/Warum* |
| [`docs/Tastenbelegung.md`](docs/Tastenbelegung.md) | Vollständige Übersicht aller Tasten, Shortcuts und Mausaktionen | **wird kontinuierlich aktuell gehalten** – jede Änderung an einer Taste/Mausaktion ergänzt es im selben Commit |
| [`docs/ToDo.md`](docs/ToDo.md) | Zurückgestellte Arbeiten und die vollständige Liste der Konfigurationskandidaten | gepflegt |
| `docs/GUI-Baseline.md`, `docs/Konfigurationsgruppen.md` | Bestandsaufnahme des Hauptfensters vor den GUI-Phasen; Gruppen des Konfigurationsdialogs ([14]) | historisch / Referenz |
| [`requirements/_summaries/`](requirements/_summaries/) | Zusammenfassungen früherer Arbeitssitzungen, jeweils zum Sitzungsende eingefroren | **historisch**, nicht verbindlich |
| Quelltext-Kommentare | Das *Was* einer Klasse/Methode und lokale Begründungen; verweisen auf die Abschnitte in `docs/Decisions.md` | gepflegt |

Die Anforderungsdokumente:

| Datei | Inhalt |
|---|---|
| `[00] Prämissen` | Globale Rahmenbedingungen (siehe oben) |
| `[01] AVTail - Beschreibung` | Funktionale Gesamtbeschreibung (Zielbild) |
| `[02] Datei-Zugriff und Änderungsüberwachung` | Gleitendes Dateifenster, Erkennung von Wachstum/Kürzung/Rotation, Hintergrund-Polling |
| `[03] Text-Dekodierung` | Kodierungserkennung, Zeilenende-Modi, Rohbytes zu Textzeilen |
| `[04] FileView-Managementebene` | Schicht zwischen Dateiüberwachung/Dekodierung und Anzeige, Ereignismodell |
| `[05] Textanzeige-Steuerelement` | Das eigene Anzeige-Control (Rendering, Bedienung, Automatik-/Manuell-Modus) |
| `[06] Manuelle Navigation und dateigrößenorientierter Rollbalken` | Navigationspuffer, Rollbalken bezogen auf die Dateigröße |
| `[07] Robustheit bei Extremfällen und Ressourcengrenzen` | Extrem lange Zeilen, harte Speichergrenzen, Statuswerte |
| `[08] Diagnose-Logging` | Diagnose-Logdatei |
| `[09] Testdatengenerator` | Kommandozeilenwerkzeug `TestDataGenerator` für Testdateien |
| `[10] AVTail - Text Highlighting` | Highlighting-Regelwerk, Prioritäten, Stil-Layering |
| `[11] AVTail - Zeilen Filterung` | Filtermodi (Current File / Tail / beides), Ergebnisliste, Trefferansicht |
| `[12] GUI (in Phasen)` | Die Oberfläche, in Phasen aufgebaut (Tabs, Menüs, Symbolleiste, Dialoge) |
| `[13] Fast Open, Wildcard und Logging Argumente` | Fast-Open-Gruppen, Wildcards, Makros, Logging-Parameter |
| `[14] Konfigurationsmöglichkeiten und Konfigurationsdialog` | Konfigurationsdialog und konfigurierbare Werte |
| `[15] Export und Import von Konfigurationen` | TOML-Export/-Import, Konfigurationsdatei |
| `[16] Filteransicht - Spalten, …` | Spalten der Trefferansicht: Zeilennummer, Zeit, Regex-Gruppen |
| `[17] Zweite Ansicht` | Zweite Ansicht nebeneinander |
| `[18] Textexport der Filteransicht` | Filterergebnisse speichern und spoolen |
| `[19] Intermezzo` | Kleinere Punkte (z.B. `--help`, `--help-panel`) |
| `[20] Filtergruppen` | Listen von Ausdrücken und Scoped groups, Dialog zum Bearbeiten von Gruppen |
| `[21] Optimierung Filterengine` | Messungen und Optimierung der Filter-Engine |
| `[22] Find Text` | Suchen in Haupt- und Trefferansicht |
| `[23] Hilfe und Cheat-Sheets` | Hilfefenster, Kontexthilfe, Cheat-Sheets |
| `[A1] Konfigurationen für angezeigte Dateien` | Konfigurationssätze für angezeigte Dateien |

### Verzeichnisstruktur

```
AVTail/
├─ CMakeLists.txt          Wurzel-Build (C++20, statische CRT, Ausgabe nach build/<preset>/bin, Version)
├─ LICENSE                Lizenz von AVTail (MIT)
├─ CMakePresets.json       Konfigurations-/Build-Presets (siehe unten)
├─ vcpkg.json              Abhängigkeiten (pcre2, tomlplusplus) im vcpkg-Manifest-Modus, inkl. builtin-baseline
├─ docs/                   Decisions.md, Tastenbelegung.md, ToDo.md, help/<Sprache>/ (Benutzerhilfe, [23])
├─ requirements/           Anforderungsdokumente, _summaries/ (Sitzungsprotokolle)
├─ cmake/                  Build-Skripte: Prüfung der Release-EXE auf lokale Spuren, Zusammenfügen der
│                          Hilfe, THIRD-PARTY-NOTICES.txt
├─ third_party/            licenses/ (Lizenztexte der Komponenten), fugue-icons/ (Quellen der Symbole)
├─ tools/                  Sign-Release.ps1, Verify-Release.ps1, release-signing/ (öffentliche Schlüssel),
│                          make_icon.py, make_toolbar_icons.py
└─ src/
   ├─ Common/              Gemeinsame, HWND-unabhängige Logik: Dateifenster, Dateiüberwachung, Dekodierung,
   │                       Management-Ebene, Highlighting, Filter-Engine, Hilfedokument, Smoke-Tests
   ├─ AVTail/              Die Windows-Anwendung: Hauptfenster, Anzeige-Controls, Dialoge,
   │                       resources/ (Manifest, .rc, Icons, Versionsvorlage)
   ├─ AVTailSmokeTests/    Konsolen-Testläufer für die Smoke-Tests
   └─ TestDataGenerator/   Eigenständiges Werkzeug zum Erzeugen von Testdateien
```

Nicht versioniert (siehe `.gitignore`): `build/`, `out/`, `.vs/`, `vcpkg_installed/`, `dist/`, `CMakeUserPresets.json`.

### Entwicklungsumgebung einrichten

Benötigt wird **Visual Studio 2022 (ab 17.6) oder Visual Studio 2026** (Community genügt). CMake, Ninja und vcpkg bringt Visual Studio selbst mit; ein separater Download ist nicht nötig.

1. **Workload "Desktopentwicklung mit C++"** im Visual Studio Installer auswählen.
2. In den Einzelkomponenten dieses Workloads sicherstellen, dass ausgewählt sind:
   - **MSVC-Buildtools für x64/x86** (aktuelle Version) – enthält beide Zielarchitekturen.
   - **Windows SDK** (Windows 11 SDK, aktuelle Version).
   - **C++-CMake-Tools für Windows** – liefert CMake (≥ 3.23 erforderlich) und Ninja.
   - **vcpkg-Paket-Manager** – die mit Visual Studio gebündelte vcpkg-Instanz.
3. **Git für Windows** – zum Auschecken; außerdem lädt vcpkg beim ersten Konfigurieren seine Paketdefinitionen per Git.
4. **Internetzugang beim ersten Konfigurieren:** vcpkg lädt und baut die Abhängigkeiten einmalig; danach liegen sie im vcpkg-Binärcache (`%LOCALAPPDATA%\vcpkg\archives`), und weitere Konfigurationsläufe – auch in neuen Klonen – dauern nur Sekunden.

Python wird für den Build **nicht** benötigt (nur zum Neuerzeugen der Icons, siehe [Werkzeuge](#werkzeuge)).

**Woher kennen die Presets vcpkg?** `CMakePresets.json` setzt die Toolchain auf `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`. `VCPKG_ROOT` muss daher beim Konfigurieren gesetzt sein:

- **In Visual Studio** ist sie automatisch gesetzt.
- **Auf der Konsole** setzt sie die "Developer Command Prompt"/"Developer PowerShell" bzw. `VsDevCmd.bat` (zeigt dann auf `<VS-Installationsverzeichnis>\VC\vcpkg`). In einer normalen Eingabeaufforderung ist sie **nicht** gesetzt.
- Wer eine eigene, separat installierte vcpkg-Instanz verwenden möchte, setzt `VCPKG_ROOT` dauerhaft auf deren Verzeichnis (siehe `docs/Decisions.md` §4 zu den Gründen für die gebündelte Instanz).

### Nach dem Auschecken

```bash
git clone https://github.com/aargenveldt/AVTail.git
```

Danach ist **kein weiterer manueller Schritt** nötig:

- Es gibt keine eingecheckten Build-Verzeichnisse, Projektmappen (`.sln`/`.vcxproj`) oder Abhängigkeiten – alles entsteht beim ersten Konfigurieren unter `build/<preset>/`.
- vcpkg installiert die Abhängigkeiten im Manifest-Modus automatisch während `cmake --preset …` bzw. beim Öffnen in Visual Studio.
- Die `builtin-baseline` in `vcpkg.json` legt die Versionen der Abhängigkeiten fest. Sie stammt aus der mit Visual Studio gebündelten vcpkg-Instanz (Feld `embeddedsha` in `VC\vcpkg\vcpkg-bundle.json`, da diese Instanz kein Git-Repository ist – siehe `docs/Decisions.md` §4). Nur wenn die Baseline bewusst aktualisiert werden soll, ist sie dort neu auszulesen.

Optional: Persönliche Zusatz-Presets gehören in eine eigene `CMakeUserPresets.json` – diese Datei ist von Git ausgenommen.

### Build auf der Konsole

| Configure-/Build-Preset | Architektur | Konfiguration | Windows-Mindestversion | Build-Verzeichnis |
|---|---|---|---|---|
| `default` | x64 | Debug | aktuelle Baseline (`0x0A00`) | `build/default` |
| `release` | x64 | Release | aktuelle Baseline | `build/release` |
| `x86-win7` | x86 | Debug | Windows 7 (`0x0601`) | `build/x86-win7` |
| `x86-win7-release` | x86 | Release | Windows 7 | `build/x86-win7-release` |

Alle Presets verwenden den Generator **Ninja** und statisch gelinkte Bibliotheken (vcpkg-Triplets `x64-windows-static` bzw. `x86-windows-static`). Alle Programme landen in `build/<preset>/bin/`: `AVTail.exe`, `AVTailSmokeTests.exe`, `TestDataGenerator.exe`.

Die Presets verwenden `"strategy": "external"` für die Architektur – **die Compiler-Umgebung der passenden Zielarchitektur muss deshalb vorher geladen sein**, am einfachsten über `VsDevCmd.bat` (oder für x64 die "x64 Native Tools Command Prompt"):

```bat
rem x64-Build (Debug); für Visual Studio 2022 "18" durch "2022" ersetzen
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
cd /d <Pfad zu AVTail>
cmake --preset default
cmake --build --preset default
ctest --test-dir build\default --output-on-failure
```

Für das **Windows-7-Ziel (x86)** in einer **neuen** Konsole die x86-Umgebung laden (eine Konsole kann nicht zwischen x64- und x86-Umgebung wechseln):

```bat
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x86 -host_arch=x64
cd /d <Pfad zu AVTail>
cmake --preset x86-win7
cmake --build --preset x86-win7
ctest --test-dir build\x86-win7 --output-on-failure
```

Release-Builds analog mit `release` bzw. `x86-win7-release`.

- `cmake --preset …` (Konfigurieren) ist nur beim ersten Mal und nach Änderungen an `CMakePresets.json` nötig; Änderungen an `CMakeLists.txt` oder an Quelldateien erkennt `cmake --build` selbst.
- Einzelnes Ziel bauen: `cmake --build --preset default --target AVTail` (bzw. `AVTailSmokeTests`, `TestDataGenerator`).
- Kompletter Neuaufbau: `build/<preset>` löschen und neu konfigurieren.

**Release-Builds prüfen auf lokale Spuren:** Nach dem Linken lässt `cmake/CheckNoLocalTraces.cmake` den Build fehlschlagen, wenn `AVTail.exe` das Quell- oder Build-Verzeichnis, das Benutzerprofil oder `\Users\<Benutzername>\` enthält. Zusätzliche private Begriffe stehen nur auf dem Build-Rechner in der Umgebungsvariablen `AVTAIL_PRIVATE_TRACES` (durch `;` getrennt, Groß-/Kleinschreibung egal), nie im Repo. Die EXE enthält nur den Dateinamen der PDB (`/PDBALTPATH:%_PDB%`), und Release-Builds verzichten auf Zeitstempel (`/Brepro`).

### Build in Visual Studio

AVTail ist ein reines CMake-Projekt – es gibt keine `.sln`. Visual Studio öffnet es über seine native CMake-Unterstützung (`docs/Decisions.md` §3):

1. **Datei → Öffnen → Ordner…** und das Projektverzeichnis (mit `CMakeLists.txt`) wählen.
2. Visual Studio erkennt `CMakePresets.json` und konfiguriert automatisch; vcpkg installiert dabei die Abhängigkeiten (Fortschritt im Ausgabefenster unter "CMake"). Beim allerersten Mal dauert das einige Minuten.
3. In der Symbolleiste das **Konfigurationspreset** auswählen: "x64 (Debug)", "x64 (Release)", "x86 (Windows 7 target, Debug)" oder "x86 (Windows 7 target, Release)". Die passende Compiler-Umgebung lädt Visual Studio dabei selbst.
4. **Erstellen → Alle erstellen** (Strg+Umschalt+B).
5. Als **Startelement** `AVTail.exe` wählen. Im Projektmappen-Explorer zeigt die Ansicht "CMake-Ziele" die Ziele wie Projekte einer Projektmappe (AVTail, AVTailCommon, AVTailSmokeTests, TestDataGenerator).
6. **Startargumente (optional):** Über **Debuggen → Debug- und Starteinstellungen für AVTail** legt Visual Studio `.vs/launch.vs.json` an (lokal, nicht versioniert); dort beim Eintrag für `AVTail.exe` ergänzen:

   ```json
   "args": [ "D:\\Pfad\\zur\\datei.log" ]
   ```

7. Starten mit F5 (Debugger) bzw. Strg+F5. Diagnose-Ausgaben gibt es nur im Diagnose-Log (z.B. Startargument `--log-level=Vbs`); `OutputDebugStringW` wird nicht verwendet.

Die Smoke-Tests lassen sich in Visual Studio über den **Test-Explorer** (CTest-Integration) oder durch Starten von `AVTailSmokeTests.exe` als Startelement ausführen.

### Tests

`AVTailSmokeTests.exe` führt alle Smoke-Tests der gemeinsamen Logikschicht aus – Dateifenster (inkl. Offsets > 4 GiB), Dateiüberwachung, Dekodierung, Management-Ebene, Truncate-/Rewrite-Rennen, manuelle Navigation, Highlighting, Filter-Engine und Ergebnisliste, Filtergruppen und Scoped groups, Suche, Logging, Kommandozeile, Glob, Makros, Konfiguration (Registry, TOML, Export/Import), Hilfeinhalte und Abdeckung der Kontexthilfe u.a. Er meldet je Prüfung `PASS`/`FAIL`, am Ende `ALL SMOKE TESTS PASSED` bzw. `SMOKE TESTS FAILED` mit entsprechendem Exit-Code:

```bat
build\default\bin\AVTailSmokeTests.exe
```

`ctest --test-dir build\<preset>` ruft denselben Testläufer auf (ein CTest-Eintrag), zeigt aber nur das Gesamtergebnis; für die Einzelmeldungen `--output-on-failure` oder den Testläufer direkt verwenden. `AVTail.exe` führt die Smoke-Tests nicht beim Start aus (`docs/Decisions.md` §24). Die Anzeige-Controls selbst (`src/AVTail`) haben keine automatisierten Tests – sie werden in der laufenden Anwendung geprüft (siehe Verifikationsabschnitte in `docs/Decisions.md`).

### Versionierung

Die Version hat die Form **Major.Minor.Patch** und wird nur in `project(AVTail VERSION …)` der Wurzel-`CMakeLists.txt` festgelegt. Von dort fließt sie zusammen mit dem Git-Stand in die generierte `AVTailVersion.h`, die VERSIONINFO-Ressource und den About-Dialog: Die Build-Nummer ist die Anzahl der Commits, die Produktversion zeigt den kurzen Commit-Hash und ein angehängtes `+` bei nicht committeten Änderungen (z.B. `1.0.0.2c3dcb+`).

| Stelle | Wird erhöht, wenn |
|---|---|
| **Major** | manuell vorgegeben |
| **Minor** | ein Feature hinzukommt oder die Überarbeitung eines vorhandenen Features zu einer Verhaltensänderung führt |
| **Patch** | ein Bugfix, eine Optimierung oder eine sonstige Codeänderung, die kein neues Feature beinhaltet und das Verhalten eines vorhandenen Features nicht grundlegend ändert |

Version 1.0.0 ist die erste vollständige Version (V1). Jede Änderung der Versionsnummer bekommt einen kurzen Eintrag in der [Änderungshistorie](#änderungshistorie).

### Werkzeuge

- `TestDataGenerator.exe` erzeugt Testdateien (siehe `requirements/[09] Testdatengenerator.md` bzw. `TestDataGenerator.exe --help`).
- `python tools/make_icon.py` erzeugt das Anwendungs-Icon `src/AVTail/resources/AVTail.ico` neu (reines Python ohne Zusatzpakete).
- `python tools/make_toolbar_icons.py` erzeugt `src/AVTail/resources/toolbar/*.ico` aus den Fugue Icons in `third_party/fugue-icons/`.
- `THIRD-PARTY-NOTICES.txt` erzeugt der Build (`cmake/GenerateThirdPartyNotices.cmake`) aus `third_party/licenses/` und `third_party/fugue-icons/LICENSE-ICONS.md`. Die Texte in `third_party/licenses/` stammen aus den Quellarchiven der eingesetzten Versionen (PCRE2 10.47, toml++) – bei einem Update der vcpkg-Baseline mit aktualisieren.
- `.github/workflows/release.yml` baut beide Release-EXEs auf GitHub, sobald ein Tag `vX.Y.Z` gepusht wird, führt die Smoke-Tests aus, erstellt eine Build-Attestation und legt einen Release-Entwurf an. Seine Beschreibung beginnt mit den Einträgen der [Änderungshistorie](#änderungshistorie) seit dem vorigen veröffentlichten Release (`tools/Get-ReleaseNotes.ps1`, aus der englischen README); fehlt der Eintrag der getaggten Version, bricht das Release ab. Am Ende stehen die Build-Informationen (MSVC-Toolset, PCRE2, toml++, vcpkg-Baseline; aus `AVTailSmokeTests --build-info`, dieselben Werte wie im About-Dialog). `tools/Publish-GitHubRelease.ps1` prüft den Entwurf danach, signiert `SHA256SUMS.txt` lokal und veröffentlicht ihn. Eine heruntergeladene EXE prüft man mit `gh attestation verify AVTail-x64.exe -R aargenveldt/AVTail`.
- `.github/workflows/deps-check.yml` läuft monatlich (und manuell) und vergleicht die Bibliotheksversionen, die `builtin-baseline` in `vcpkg.json` festlegt, mit dem aktuellen vcpkg-Katalog. Gibt es neuere, legt er ein Issue mit dem Label `dependencies` an (oder aktualisiert das offene). Er ändert nichts im Repository; die Baseline aktualisiert man selbst mit `vcpkg x-update-baseline` oder mit dem Claude-Code-Skill `/update-deps` (`.claude/skills/update-deps/`): Er prüft auf Breaking Changes, aktualisiert, baut, testet, taggt und pusht.
- `tools/Sign-Release.ps1` (Alternative für lokale Builds) sammelt beide Release-EXEs, `LICENSE` und `THIRD-PARTY-NOTICES.txt` in `dist\AVTail-<Version>\`, schreibt und signiert `SHA256SUMS.txt`; `tools/Verify-Release.ps1` prüft einen Release-Ordner (siehe [Download und Voraussetzungen](#download-und-voraussetzungen)).

### Fehlerbehebung beim Build

| Symptom | Ursache / Abhilfe |
|---|---|
| `cmake --preset` meldet `Could not find toolchain file: "/scripts/buildsystems/vcpkg.cmake"` | `VCPKG_ROOT` ist nicht gesetzt – Konsole über `VsDevCmd.bat`/Developer Command Prompt öffnen oder `VCPKG_ROOT` dauerhaft setzen. |
| `cmake` oder `ninja` wird nicht gefunden | Developer-Umgebung nicht geladen, oder die Komponente "C++-CMake-Tools für Windows" fehlt. |
| `VsDevCmd.bat` meldet `Der Befehl "vswhere.exe" ist entweder falsch geschrieben …` | Harmlos, wenn danach die Umgebung steht (`cmake --version` funktioniert, `VCPKG_ROOT` ist gesetzt) – tritt auf, wenn der Visual-Studio-Installer-Ordner nicht im `PATH` liegt. |
| Compiler/Linker für die falsche Architektur, Linkfehler mit `x86`/`x64`-Mischung | Konsole mit falscher `-arch` geöffnet – für `x86-win7*` eine Konsole mit `-arch=x86`, für `default`/`release` mit `-arch=x64` verwenden. |
| vcpkg bricht mit fehlendem/ungültigem Baseline-Commit ab | Keine Internet-/Git-Verbindung beim ersten Konfigurieren, oder die `builtin-baseline` passt nicht zur vcpkg-Instanz – siehe `docs/Decisions.md` §4. |
| `LNK1168: "bin\AVTail.exe" kann nicht zum Schreiben geöffnet werden` | AVTail läuft noch (z.B. eine Testinstanz) – beenden und erneut bauen. |
| Sonderzeichen erscheinen in der Anzeige als `â` o.ä. | Nicht-ASCII-Zeichen direkt im Quelltext: MSVC liest Quelldateien ohne BOM als Windows-1252. Im Code Unicode-Zeichen als Zahlenwert schreiben (z.B. `static_cast<wchar_t>(0x2191)`), siehe `docs/Decisions.md` §23. |
