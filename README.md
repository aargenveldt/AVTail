# AVTail

**AVTail** ("Aargenveldt's Visual Tail") ist ein ressourcenschonender Windows-Desktop-Viewer zum Verfolgen ("tailen") und Durchsuchen von Textdateien, insbesondere Log-Dateien – mit Automatik-/Manuell-Modus, Text-Highlighting über Suchtexte und reguläre Ausdrücke sowie einer Zeilen-Filterung mit eigener Trefferansicht.

Technische Eckdaten: C++20 mit rohem Win32-API (kein GUI-Framework), PCRE2 (16 Bit/UTF-16) für reguläre Ausdrücke, CMake + vcpkg, statisch gelinkt – das Ergebnis ist eine einzelne EXE ohne zu installierende Laufzeitumgebung. Zielplattformen: x64 (aktuelle Windows-Baseline) und x86 mit Windows 7 SP1 als Mindest-Zielsystem.

---

## Inhalt

1. [Dokumente und ihre Rollen](#dokumente-und-ihre-rollen)
2. [Verzeichnisstruktur](#verzeichnisstruktur)
3. [Entwicklungsumgebung einrichten](#entwicklungsumgebung-einrichten)
4. [Nach dem Auschecken](#nach-dem-auschecken)
5. [Build auf der Konsole](#build-auf-der-konsole)
6. [Build in Visual Studio](#build-in-visual-studio)
7. [Tests](#tests)
8. [Anwendung starten](#anwendung-starten)
9. [Release signieren](#release-signieren)
10. [Fehlerbehebung](#fehlerbehebung)

---

## Dokumente und ihre Rollen

| Dokument | Rolle | Verbindlichkeit |
|---|---|---|
| `README.md` (dieses Dokument) | Einstieg: Überblick über die Dokumente, Einrichten der Entwicklungsumgebung, Build | gepflegt |
| `requirements/[00] Prämissen.md` | Globale Vorgaben für alle Komponenten: Auslieferung als einzelne EXE, Zielplattformen, Ressourcenverbrauch, Umgang mit überwachten Dateien, Phaseneinteilung v1/v2, Konfigurierbarkeit | **verbindlich**, wird von allen anderen Anforderungsdokumenten vorausgesetzt |
| `requirements/[01]` … `[11]` | Anforderungsdokumente je Projektbestandteil (siehe Tabelle unten) | **verbindlich** für das *Was* |
| `docs/Decisions.md` | Architektur- und Technologieentscheidungen mit Begründung (*Warum* und *warum so und nicht anders*), verworfene Alternativen, Stolpersteine, Umsetzungsstand und "Noch offen" je Thema. Nummerierte Abschnitte, wird bei einer Revidierung aktualisiert, nicht nur ergänzt | **verbindlich** für das *Wie/Warum* |
| `docs/Tastenbelegung.md` | Durchgängige Übersicht aller Tasten, Hotkeys, Shortcuts und Mausaktionen der Oberfläche | **wird kontinuierlich aktuell gehalten** – jede Änderung an einer Taste/Mausaktion ergänzt es im selben Commit |
| `docs/ToDo.md` | Zurückgestellte Arbeiten und die vollständige Liste der Konfigurationskandidaten (mit Fundstelle; die mit [14] umgesetzten sind markiert) | gepflegt |
| `docs/help/<Sprache>/` | Benutzerhilfe und Cheat-Sheets (Englisch, Markdown-Teilmenge, [23]); beim Build zusammengefügt und in die EXE eingebettet (Help → Contents, F1) | **wird mit jeder Funktion gepflegt** – ein neuer Befehl, Dialog oder Toolbar-Eintrag braucht ein Hilfethema und seine Zuordnung in `src/AVTail/HelpContextTable.h`; der Smoke-Test `[HelpContent]` prüft das |
| `requirements/_summaries/` | Zusammenfassungen früherer Arbeitssitzungen, jeweils zum Sitzungsende eingefroren | **historisch**, nicht verbindlich (siehe `requirements/_summaries/README.md`) |
| Quelltext-Kommentare | Das *Was* einer Klasse/Methode und lokale Begründungen; verweisen auf die Abschnitte in `docs/Decisions.md` | gepflegt |

Die Anforderungsdokumente im Einzelnen:

| Datei | Inhalt |
|---|---|
| `[00] Prämissen.md` | Globale Rahmenbedingungen (siehe oben) |
| `[01] AVTail - Beschreibung.md` | Funktionale Gesamtbeschreibung des Projekts (Zielbild) |
| `[02] Datei-Zugriff und Änderungsüberwachung.md` | Gleitendes Dateifenster, Erkennung von Wachstum/Kürzung/Rotation, Hintergrund-Polling |
| `[03] Text-Dekodierung.md` | Kodierungserkennung, Zeilenende-Modi, Rohbytes zu Textzeilen |
| `[04] FileView-Managementebene.md` | Schnittstelle zwischen Dateiüberwachung/Dekodierung und Anzeige, Ereignismodell |
| `[05] Textanzeige-Steuerelement.md` | Das eigene Anzeige-Control (Rendering, Bedienung, Automatik-/Manuell-Modus) |
| `[06] Manuelle Navigation und dateigrößenorientierter Rollbalken.md` | Eigener Navigationspuffer, Rollbalken bezogen auf die Dateigröße |
| `[07] Robustheit bei Extremfällen und Ressourcengrenzen.md` | Extrem lange Zeilen, harte Speichergrenzen, Statuswerte |
| `[08] Diagnose-Logging.md` | Diagnose-Logdatei |
| `[09] Testdatengenerator.md` | Kommandozeilenwerkzeug `TestDataGenerator` zum Erzeugen von Testdateien |
| `[10] AVTail - Text Highlighting.md` | Highlighting-Regelwerk, Prioritäten, Stil-Layering, Darstellungsoptionen |
| `[11] AVTail - Zeilen Filterung.md` | Filtermodi (Current File / Tail / beides), Ergebnisliste, Steuerung, Trefferansicht |

---

## Verzeichnisstruktur

```
AVTail/
├─ CMakeLists.txt          Wurzel-Build (C++20, statische CRT, Ausgabe nach build/<preset>/bin)
├─ CMakePresets.json       Konfigurations-/Build-Presets (siehe unten)
├─ vcpkg.json              Abhängigkeiten (pcre2) im vcpkg-Manifest-Modus, inkl. builtin-baseline
├─ docs/                   Decisions.md, ToDo.md, help/ (Benutzerhilfe, [23])
├─ requirements/           Anforderungsdokumente, _summaries/ (Sitzungsprotokolle)
├─ cmake/                  CMake-Skripte (Prüfung der Release-EXE auf lokale Spuren, Zusammenfügen der Hilfe)
├─ tools/                  Sign-Release.ps1, Verify-Release.ps1, release-signing/ (öffentliche Schlüssel)
└─ src/
   ├─ Common/              Gemeinsame, HWND-unabhängige Logik: Dateifenster, Dateiüberwachung,
   │                       Dekodierung, Management-Ebene, Highlighting, Filter-Engine, Smoke-Tests
   ├─ AVTail/              Die Windows-Anwendung: main.cpp, Anzeige-Controls,
   │                       resources/ (Manifest, .rc)
   ├─ AVTailSmokeTests/    Konsolen-Testläufer für die Smoke-Tests aus src/Common
   └─ TestDataGenerator/   Eigenständiges Werkzeug zum Erzeugen von Testdateien
```

Nicht versioniert (siehe `.gitignore`): `build/`, `out/`, `.vs/`, `vcpkg_installed/`, `dist/`, `CMakeUserPresets.json`.

---

## Entwicklungsumgebung einrichten

Benötigt wird **Visual Studio 2022 (ab 17.6) oder Visual Studio 2026** (Community genügt) mit folgendem Umfang. Alles Weitere – CMake, Ninja und vcpkg – bringt Visual Studio selbst mit; ein separater Download ist nicht nötig.

1. **Workload "Desktopentwicklung mit C++"** im Visual Studio Installer auswählen.
2. In den Einzelkomponenten dieses Workloads sicherstellen, dass ausgewählt sind:
   - **MSVC-Buildtools für x64/x86** (aktuelle Version) – enthält beide Zielarchitekturen.
   - **Windows SDK** (Windows 11 SDK, aktuelle Version).
   - **C++-CMake-Tools für Windows** – liefert CMake (≥ 3.23 erforderlich) und Ninja.
   - **vcpkg-Paket-Manager** – die mit Visual Studio gebündelte vcpkg-Instanz.
3. **Git für Windows** – zum Auschecken; außerdem lädt vcpkg beim ersten Konfigurieren seine Paketdefinitionen per Git (Komponente "Git für Windows" im Installer oder separat installiert).
4. **Internetzugang beim ersten Konfigurieren:** vcpkg lädt die PCRE2-Quellen und baut sie einmalig; danach liegt das Ergebnis im vcpkg-Binärcache (`%LOCALAPPDATA%\vcpkg\archives`) und weitere Konfigurationsläufe – auch in neuen Klonen – dauern nur Sekunden.

Python wird für den Build **nicht** benötigt.

**Woher kennen die Presets vcpkg?** `CMakePresets.json` setzt die CMake-Toolchain auf `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`. Die Umgebungsvariable `VCPKG_ROOT` muss daher beim Konfigurieren gesetzt sein:

- **In Visual Studio** ist sie automatisch gesetzt.
- **Auf der Konsole** setzt sie die "Developer Command Prompt"/"Developer PowerShell" bzw. `VsDevCmd.bat` (zeigt dann auf `<VS-Installationsverzeichnis>\VC\vcpkg`). In einer normalen Eingabeaufforderung ist sie **nicht** gesetzt.
- Wer eine eigene, separat installierte vcpkg-Instanz verwenden möchte, setzt `VCPKG_ROOT` dauerhaft auf deren Verzeichnis; das funktioniert ebenso (siehe `docs/Decisions.md` §4 zu den Gründen für die gebündelte Instanz).

---

## Nach dem Auschecken

```bash
git clone https://github.com/aargenveldt/AVTail.git
```

Danach ist **kein weiterer manueller Schritt** nötig:

- Es gibt keine eingecheckten Build-Verzeichnisse, Projektmappen (`.sln`/`.vcxproj`) oder Abhängigkeiten – alles entsteht beim ersten Konfigurieren unter `build/<preset>/`.
- vcpkg installiert PCRE2 im Manifest-Modus automatisch während `cmake --preset …` bzw. beim Öffnen in Visual Studio (nach `build/<preset>/vcpkg_installed`).
- Die `builtin-baseline` in `vcpkg.json` legt die PCRE2-Version reproduzierbar fest. Sie stammt aus der mit Visual Studio gebündelten vcpkg-Instanz (Feld `embeddedsha` in `VC\vcpkg\vcpkg-bundle.json`, da diese Instanz kein Git-Repository ist – siehe `docs/Decisions.md` §4). Nur wenn die Baseline bewusst aktualisiert werden soll, ist sie dort neu auszulesen.

Optional: Persönliche Zusatz-Presets (z.B. abweichende Build-Verzeichnisse) gehören in eine eigene `CMakeUserPresets.json` – diese Datei ist von Git ausgenommen.

---

## Build auf der Konsole

### Presets

| Configure-/Build-Preset | Architektur | Konfiguration | Windows-Mindestversion | Build-Verzeichnis |
|---|---|---|---|---|
| `default` | x64 | Debug | aktuelle Baseline (`0x0A00`) | `build/default` |
| `release` | x64 | Release | aktuelle Baseline | `build/release` |
| `x86-win7` | x86 | Debug | Windows 7 (`0x0601`) | `build/x86-win7` |
| `x86-win7-release` | x86 | Release | Windows 7 | `build/x86-win7-release` |

Alle Presets verwenden den Generator **Ninja** und statisch gelinkte Bibliotheken (vcpkg-Triplets `x64-windows-static` bzw. `x86-windows-static`). Alle Programme landen in `build/<preset>/bin/`: `AVTail.exe`, `AVTailSmokeTests.exe`, `TestDataGenerator.exe`.

### Ablauf

Die Presets verwenden `"strategy": "external"` für die Architektur – **die Compiler-Umgebung der passenden Zielarchitektur muss deshalb vorher geladen sein**. Am einfachsten über `VsDevCmd.bat` (oder für x64 direkt die "x64 Native Tools Command Prompt"):

```bat
rem x64-Build (Debug); für Visual Studio 2022 "18" durch "2022" ersetzen
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
cd /d D:\dev\AVTail
cmake --preset default
cmake --build --preset default
ctest --test-dir build\default --output-on-failure
```

Für das **Windows-7-Ziel (x86)** in einer **neuen** Konsole die x86-Umgebung laden (eine Konsole kann nicht zwischen x64- und x86-Umgebung wechseln):

```bat
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x86 -host_arch=x64
cd /d D:\dev\AVTail
cmake --preset x86-win7
cmake --build --preset x86-win7
ctest --test-dir build\x86-win7 --output-on-failure
```

Release-Builds analog mit `release` bzw. `x86-win7-release`.

- `cmake --preset …` (Konfigurieren) ist nur beim ersten Mal und nach Änderungen an `CMakePresets.json` nötig; Änderungen an `CMakeLists.txt` oder an Quelldateien erkennt `cmake --build` selbst.
- Einzelnes Ziel bauen: `cmake --build --preset default --target AVTail` (bzw. `AVTailSmokeTests`, `TestDataGenerator`).
- Kompletter Neuaufbau: `build/<preset>` löschen und neu konfigurieren.

Dieser Ablauf ist für alle Presets an einem frischen Klon verifiziert (Visual Studio 2026, CMake 4.3, MSVC 19.51).

---

## Build in Visual Studio

AVTail ist ein reines CMake-Projekt – es gibt keine `.sln`. Visual Studio öffnet es über seine native CMake-Unterstützung (`docs/Decisions.md` §3):

1. **Datei → Öffnen → Ordner…** und das Projektverzeichnis (`AVTail`, mit `CMakeLists.txt`) wählen.
2. Visual Studio erkennt `CMakePresets.json` und konfiguriert automatisch; vcpkg installiert dabei PCRE2 (Fortschritt im Ausgabefenster unter "CMake"). Beim allerersten Mal dauert das einige Minuten.
3. In der Symbolleiste das **Konfigurationspreset** auswählen: "x64 (Debug)", "x64 (Release)", "x86 (Windows 7 target, Debug)" oder "x86 (Windows 7 target, Release)". Die passende Compiler-Umgebung lädt Visual Studio dabei selbst.
4. **Erstellen → Alle erstellen** (Strg+Umschalt+B).
5. Als **Startelement** in der Symbolleiste `AVTail.exe` wählen. Die Projektstruktur erscheint im Projektmappen-Explorer über die Ansicht "CMake-Ziele" wie eine Projektmappe mit mehreren Projekten (AVTail, AVTailCommon, AVTailSmokeTests, TestDataGenerator).
6. **Startargument festlegen (optional):** Dateien lassen sich über **File → Open…** öffnen; zum Testen kann es bequemer sein, einen oder mehrere Pfade als Kommandozeilenargumente mitzugeben (je ein Tab). Dazu im Menü **Debuggen → Debug- und Starteinstellungen für AVTail** wählen; Visual Studio legt `.vs/launch.vs.json` an (lokal, nicht versioniert). Dort beim Eintrag für `AVTail.exe` ergänzen:

   ```json
   "args": [ "D:\\Pfad\\zur\\datei.log" ]
   ```

7. Starten mit F5 (Debugger) bzw. Strg+F5. Diagnose-Ausgaben gibt es nur im Diagnose-Log (z.B. Startargument `--log-level=Vbs`, siehe [Kommandozeile](#kommandozeile)); `OutputDebugStringW` wird nicht verwendet. Die Smoke-Tests laufen nicht beim Start von AVTail, sondern nur über `AVTailSmokeTests.exe` (siehe [Tests](#tests)).

Die Smoke-Tests lassen sich in Visual Studio über den **Test-Explorer** (CTest-Integration) oder durch Starten von `AVTailSmokeTests.exe` als Startelement ausführen.

---

## Tests

`AVTailSmokeTests.exe` führt alle Smoke-Tests der gemeinsamen Logikschicht aus (Dateifenster inkl. Offsets > 4 GiB, Dateiüberwachung, Dekodierung, Management-Ebene, Truncate-/Rewrite-Rennen, manuelle Navigation, Highlighting, Filter-Ergebnisliste, Filter-Engine, Filter-Zeilenleser, Logging, GUI-Hilfsfunktionen wie Größenformat/Pfadkürzung, Recent-Liste, Aktivitätsanzeige, Eingabe der Filteransicht und Bearbeitungsmodelle der Highlighting-Regeln und Konfigurationssätze samt Namensmuster, Kommandozeile, Log-Konfiguration und gemeinsame Logdatei mehrerer Instanzen, Glob, Makros, Fast-Open-Gruppen) und meldet je Prüfung `PASS`/`FAIL`, am Ende `ALL SMOKE TESTS PASSED` bzw. `SMOKE TESTS FAILED` mit entsprechendem Exit-Code:

```bat
build\default\bin\AVTailSmokeTests.exe
```

Das ist der einzige Ort, an dem die Smoke-Tests laufen – `AVTail.exe` führt sie (seit GUI-Phase 1) nicht mehr beim Start aus, weil sie das Erscheinen des Hauptfensters um rund 3 s verzögert haben (`docs/Decisions.md` §24).

`ctest --test-dir build\<preset>` ruft denselben Testläufer auf (ein CTest-Eintrag), zeigt aber nur das Gesamtergebnis; für die Einzelmeldungen `--output-on-failure` oder den Testläufer direkt verwenden. Die Anzeige-Controls selbst (`src/AVTail`) haben keine automatisierten Tests – sie werden in der laufenden Anwendung geprüft (siehe Verifikationsabschnitte in `docs/Decisions.md`).

---

## Anwendung starten

```bat
build\default\bin\AVTail.exe [Optionen] [Dateien oder Muster ...]
```

### Kommandozeile

Parameter beginnen mit `--` oder `/` (Wert dann mit `=` bzw. `:`, z.B. `--log-level=Dbg` oder `/log-level:Dbg`); alles andere wird geöffnet. `AVTail --help` (oder `/?`) schreibt die Übersicht nach StdOut (umgeleitet als UTF-8; ohne Konsole, z.B. aus dem Explorer, erscheint das Fenster), `AVTail --help-panel` zeigt sie in einem Fenster zum Markieren und Kopieren. Da AVTail ein GUI-Programm ist, wartet die Konsole nicht: Die Hilfe erscheint hinter dem Prompt (danach Enter); mit `AVTail --help | more` wartet sie.

| Parameter | Wirkung |
|---|---|
| `datei …` | Jede Datei in einem eigenen Tab. Wildcards `*`, `?`, `[abc]`/`[a-z]`/`[!a]` und `**` (über Ordner hinweg) werden aufgelöst; ein wörtliches `[` schreibt man `[[]` |
| `--no-glob` | Argumente unverändert öffnen, ohne Wildcards aufzulösen |
| `--fast-open=<Gruppe>` | Dateien einer Fast-Open-Gruppe öffnen (wiederholbar; Name ohne Groß-/Kleinschreibung) |
| `--` | Alle folgenden Argumente sind Dateinamen |
| `--log` | Diagnose-Logging einschalten (Level Inf, Standarddatei) |
| `--log-level=<Level>` | `Err`, `Wrn`, `Inf`, `Dbg`, `Trc` oder `Vbs` (auch `Error` … `Verbose`) |
| `--log-file=<Pfad>` | Standard: `%LOCALAPPDATA%\Aargenveldt\AVTail\AVTail.log` |
| `--log-maxsize=<Größe>` | z.B. `10MB`, `1.5MB`, `500KB`; Standard 10MB |
| `--log-generations=<n>` | Aufbewahrte rotierte Dateien, 0..100 (0 = Datei neu beginnen); Standard 3 |
| `--log-overwrite` | Mit leerer Logdatei beginnen (nur, wenn keine andere Instanz hineinschreibt) |
| `--no-log` | Kein Logging für diesen Lauf, auch wenn es in der Registry eingeschaltet ist |

Muster ohne Treffer und nicht gefundene Dateien meldet ein Toast unten rechts im Fenster; bei vielen Treffern (ab 50) fragt AVTail vorher nach. Jede `--log-…`-Angabe schaltet das Logging ein. Alle Instanzen schreiben in dieselbe Datei (jede Zeile mit Prozess-Id). Werte der Kommandozeile haben Vorrang vor der Registry; ungültige Angaben meldet ein Hinweis, die übrigen Argumente werden trotzdem verarbeitet. Details: `docs/Decisions.md` §10 und §44.

Die Meldungen sind englisch und nach Level gestaffelt (Fehler/Warnungen; INF je Benutzeraktion mit den wirksamen Werten; DBG die Entscheidungsgrundlagen; VBS Massendaten); Inhalte der angezeigten Dateien stehen nie im Log. Für eine Fehlermeldung am besten mit `--log-level=Dbg` starten und den Fehler nachstellen. **Help → Write Diagnostic State to Log** schreibt zusätzlich den aktuellen Zustand aller Tabs ins Log. Stürzt AVTail bei aktivem Logging ab, steht eine ERR-Zeile im Log und daneben ein Minidump `AVTail-<PID>-<Zeit>.dmp` (Stacks können Bruchstücke der angezeigten Dateien enthalten – vor der Weitergabe bedenken).

Logging dauerhaft einschalten (`.reg`-Datei, alle Werte optional):

```reg
Windows Registry Editor Version 5.00

[HKEY_CURRENT_USER\Software\Aargenveldt\AVTail\Logging]
"Enabled"=dword:00000001
"Level"="Dbg"
"File"="D:\\Logs\\AVTail.log"
"MaxSize"="20MB"
"Generations"=dword:00000005
"Overwrite"=dword:00000000
"OpenErrorNotice"="Dialog"
```

`OpenErrorNotice` legt fest, wie AVTail meldet, dass die Logdatei nicht geöffnet werden kann: `Dialog` (Standard) oder `Toast`.

### Fast Open

Eine **Fast-Open-Gruppe** öffnet mehrere Dateien auf einmal: über **File → Fast Open → <Gruppe>** (nur aktive Gruppen; Tooltip mit der Beschreibung) oder `--fast-open=<Gruppe>`. Schon offene Dateien werden nicht erneut geöffnet. Gruppen pflegt man im Dialog **File → Fast Open Groups...**:

- Links die Liste der Gruppen mit New, Copy, Delete und Clear.
- Rechts Name, Beschreibung, aktiv und Basisordner.
- Unten die Einträge der Gruppe:
  - Glob-Muster, relativ zum Basisordner oder absolut.
  - Regulärer Ausdruck auf den Dateinamen, mit Ordner und optional mit Unterordnern.
- Ein Testpfad zeigt, ob ein Eintrag auf eine Datei passt. **Preview** listet die Dateien, die jetzt geöffnet würden.

Pfade und Muster dürfen Umgebungsvariablen (`%TEMP%`) und Makros für Datum und Uhrzeit enthalten, etwa `{x:DATE}` (heute, `yyyy-MM-dd`), `{x:DATE:-1:yyyyMMdd}` (gestern), `{x:TIMESTAMP:-01:00:00:yyyyMMdd-HH}` (vor einer Stunde) oder `{x:TIMESTAMPUTC::HH}` (Format wie bei .NET). Im Dialog fügt „Insert macro“ ein Makro an der Cursorposition ein; der Info-Button (i) zeigt Parameter, Formatelemente und Beispiele mit ihrem aktuellen Wert. Ein relativer Basisordner bezieht sich auf das Startverzeichnis von AVTail. Gespeichert wird unter `HKCU\Software\Aargenveldt\AVTail\FastOpen` (Details: `docs/Decisions.md` §44, Tasten: `docs/Tastenbelegung.md`).

### Bedienung

Die vollständige Tastenbelegung steht in [`docs/Tastenbelegung.md`](docs/Tastenbelegung.md); die Tabelle unten zeigt nur das Wichtigste.

Jeder Pfad auf der Kommandozeile wird in einem eigenen Tab im Tail-Modus geöffnet; ohne Argument startet ein leeres Fenster. Weitere Dateien über **File → Open…** (Mehrfachauswahl, Option "Follow Tail"), **File → Open Recent Files** oder per Drag & Drop aus dem Explorer auf das Hauptfenster (wie aus dem Öffnen-Dialog, Follow Tail an); die Recent-Liste liegt unter `HKCU\Software\Aargenveldt\AVTail\RecentFiles`. Der Reiter zeigt rechts ein Filtersymbol und eine Aktivitätsanzeige (Details: `docs/Decisions.md` §24).

| Eingabe | Wirkung |
|---|---|
| Strg+O | Datei öffnen |
| Strg+W / Strg+F4, Mittelklick auf Reiter | Tab schließen (weitere Close-Varianten im File-Menü) |
| Maus über einem Reiter | Vollständiger Pfad als Tooltip |
| Dateien aus dem Explorer auf das Fenster ziehen | Öffnen wie über File → Open… (jede in einem eigenen Tab; Ordner werden übergangen; `docs/Decisions.md` §39) |
| Symbolleiste | Standard: Open, Close, Follow Tail (grün "Following" / bernstein "Paused", Strg+T), Filter (Trefferansicht ein/aus), Word Wrap (Umbruch der Hauptansicht an/aus), Highlighting, Konfigurationssatz, Kodierung (auch Codepage-Nummer), Schrift ±, Zeilenabstand ±, Reset (Standards des Konfigurationssatzes); rechts Pfad und Größe der Datei – alles bezogen auf den aktiven Tab. Inhalt und Reihenfolge (auch Schrift- und Größenauswahl) unter Tools → Options, Seite Toolbar (`docs/Decisions.md` §27, §45) |
| ◀ / ● / ▶ am Ende der Reiterleiste (▲ / ● / ▼ bei Position links/rechts; nur bei vielen Tabs) | Reiter zurück rollen / aktiven Tab mittig zeigen / vorwärts rollen (`docs/Decisions.md` §26, §28) |
| Reiter mit der Maus ziehen | Tab-Reihenfolge ändern; Einfügemarke zeigt das Ziel, Escape bricht ab (`docs/Decisions.md` §28) |
| Alt+Z, View → Word Wrap / Word Wrap in Filter Results | Zeilenumbruch am rechten Rand für Haupt- bzw. Trefferansicht des aktiven Tabs ein/aus; Folgezeilen eingerückt. Die Leiste links markiert jeden Zeilenanfang (`docs/Decisions.md` §29) |
| View → Tab Position | Reiterleiste oben, unten, links oder rechts; gespeichert unter `HKCU\Software\Aargenveldt\AVTail\Settings` (`docs/Decisions.md` §28) |
| Rechtsklick auf einen Reiter | Kontextmenü für diesen Tab: Close-Varianten, Dateiname/Ordner/Pfad in die Zwischenablage, Explorer, Konsole, Windows Terminal (`docs/Decisions.md` §25) |
| Klick, Umschalt+Klick, Strg+Klick, Ziehen; Umschalt+Pfeil/Bild | Zeilen markieren – in Haupt- und Trefferansicht; Strg+Klick fügt hinzu bzw. wählt ab, Ziehen über den Rand rollt (`docs/Decisions.md` §31) |
| 2× Esc | Markierung der Ansicht verwerfen |
| Doppelklick (auch langsam: zweiter Klick auf die markierte Zeile), F2 | Edit-Modus für eine Zeile: Caret, Pfeile (Strg wortweise), Pos1/Ende (bei Umbruch der dargestellten Zeile; Strg+Pos1/Ende der ganzen Zeile), Umschalt markiert Zeichen, Strg+A die Zeile, Strg+Ziehen weitere Bereiche; Copy kopiert die markierten Zeichen; Esc beendet ihn (`docs/Decisions.md` §32) |
| Strg+C / Strg+Einfg, Edit → Copy | Markierte Zeilen als Text in die Zwischenablage (Dateireihenfolge, aktuelle Kodierung) |
| Strg+H, View → Highlighting Rules..., Symbolleiste "Highlighting" | Dialog für die Highlighting-Regeln (siehe unten) |
| Strg+Umschalt+K, View → Configuration Sets..., letzter Eintrag der Satz-Auswahl | Dialog der Konfigurationssätze (siehe unten) |
| Satz-Auswahl der Symbolleiste, View → Configuration Set | Konfigurationssatz des aktiven Tabs wechseln |
| Strg+Umschalt+C, Edit → Copy with Highlighting | Zusätzlich als HTML mit dem Highlighting – für Word, Outlook, Teams, Browser |
| Strg+G, Edit → Goto Line | Relativ zur aktuellen Zeile springen (±N Zeilen); "Select range" markiert den Bereich, Strg+Enter erweitert die Auswahl |
| Strg+F, Edit → Find | Text oder regulären Ausdruck in der Haupt- bzw. Trefferansicht suchen – ab der aktuellen Zeile vorwärts/rückwärts oder vom Anfang/Ende; Esc bricht eine laufende Suche ab (`docs/Decisions.md` §52) |
| F3 / Umschalt+F3 | Weitersuchen / Rückwärtssuchen |
| F1 / Umschalt+F1, Help → Contents / Context Help | Hilfe zum Bereich mit dem Fokus (bei offenem Menü: zum markierten Befehl) / Hilfemodus: nächster Klick zeigt das Thema des Elements; Help → Cheat Sheets öffnet Spickzettel (Kommandozeile, Tasten, Regex, Globbing, Filtersymbole, Scoped Groups) in eigenen Fenstern (`docs/Decisions.md` §53) |
| Strg+Tab / Strg+Umschalt+Tab | Nächster / vorheriger Tab |
| Pfeil↑/↓, Bild↑/↓ | Aktuelle Zeile bewegen (einzige markierte); in der Trefferansicht führt sie die Hauptansicht mit (`docs/Decisions.md` §35) |
| Strg+Pfeil↑/↓, Strg+Bild↑/↓, Mausrad, Rollbalken | Scrollen; nach oben verlässt den Automatik-Modus (Folgen), Erreichen des Endes nimmt ihn wieder auf |
| Strg+Pos1 / Strg+Ende | Dateianfang / Dateiende (Folgen) |
| Pos1 / Ende, ←/→ | Horizontal scrollen |
| F8, Symbolleiste "Filter" | Filteransicht ein-/ausklappen (eingeklappt bleibt ihre Kopfzeile unten sichtbar); F4 zusätzlich per Option |
| Umschalt+F8 | Eingabezeile der Filteransicht aktivieren (klappt sie bei Bedarf aus) |
| F6 | Zwischen Haupt- und Trefferansicht wechseln (`docs/Decisions.md` §36) |
| F9 / Enter in der Eingabezeile | Filterung starten bzw. neu starten – über die ganze Datei, mit gedrücktem "Filter Tail" zusätzlich das Tail |
| Strg+F9 / Umschalt+F9 | Pausieren bzw. fortsetzen / stoppen |
| F7 | "Filter Tail" umschalten |
| Umschalt+F7, Button "Follow" | "Follow Filter Tail" durchschalten: Automatik ("A", Standard, folgt ab Erreichen des Endes) / immer (gedrückt, springt ans Ende und folgt) / nie (Querstrich) |
| Strg+Umschalt+F9 | Ergebnisliste leeren (Clear) |
| Alt+R / Alt+T / Alt+C / Alt+W / Alt+I | Regex / Textsuche / Ignore Case / Whole word / Invert match – auch während der Eingabe |
| Alt+↓ | Liste der Favoriten und zuletzt verwendeten Ausdrücke ein-/ausklappen (Strg+Leertaste: Favoritenbereich ein/aus); bei leerer Eingabe filtert Tippen die Liste |
| Strg+D | Aktuellen Suchtext/-ausdruck den Favoriten hinzufügen |
| Strg+Z, 3× Esc, Strg+A | In der Eingabezeile: rückgängig / Stand vom Beginn der Eingabe / alles markieren |

F5 ist für eine spätere manuelle Aktualisierung der Ansicht reserviert. Der Gruppen-Dialog (Stift, Strg+E) folgt in einer späteren Phase. In der ausgeklappten Liste zeigt ein Tooltip den vollständigen Ausdruck, bei Favoriten mit Name/Beschreibung darüber "Name: Beschreibung". Verlauf (die letzten 50 Ausdrücke, global) und Favoriten liegen unter `HKCU\Software\Aargenveldt\AVTail\FilterHistory` bzw. je Konfigurationssatz unter `…\ConfigSets\<Id>\FilterFavorites` (Details: `docs/Decisions.md` §33, §42).

Highlighting-Regeln werden im Dialog **Highlighting Rules** bearbeitet (Symbolleiste "Highlighting", View → Highlighting Rules..., Strg+H): oben die Liste der Regeln mit festem Kopf (Spalten Options, Searchtext/-expression, Demo; Symbole für die Optionen, Ausdruck, Demotext im Stil der Regel – die Reihenfolge ist die Priorität), darunter Add / Update / Delete / Clear / Move up / Move down (Delete und Move wirken auf die per Checkbox markierten Regeln, ohne Markierung auf die gewählte) und der Bearbeitungsbereich (Vorder-/Hintergrundfarbe mit Farbdialog, Suchtext/-ausdruck mit Verlauf wie in der Filteransicht, match only / whole line (ein Umschalt-Button), Always, Bold, Italic, Schrift, Größe – auch eingetippt: 4–99 Punkt oder ±10/20/30 % –, Schriftoptionen). Tooltips zeigen den Zustand der Symbole, den vollen Ausdruck und die aktuelle Farbe. Jede Änderung der Liste wirkt sofort in allen Tabs; OK speichert, Apply speichert und lässt den Dialog offen, Cancel verwirft (ab zwei geänderten Regeln mit Rückfrage). Die Regeln gehören zum Konfigurationssatz des aktiven Tabs und liegen unter `HKCU\Software\Aargenveldt\AVTail\ConfigSets\<Id>\HighlightRules` (Details: `docs/Decisions.md` §34, §42). Ohne gespeicherte Regeln gibt es kein Highlighting.

| Taste im Highlighting-Dialog | Funktion |
|---|---|
| Enter in der Eingabezeile | Update der gewählten Regel (ohne Auswahl: Add) |
| Alt+R / T / C / W / I | Regex / Textsuche / Ignore Case / Whole word / Invert match |
| Alt+M / Alt+H / Alt+Y | match only / whole line / Always |
| Alt+↓ | Verlauf der Suchtexte/-ausdrücke; in der Regelliste: Klappfeld der Referenz |
| Alt+S | Add References... |
| Leertaste / Strg+A in der Regelliste | Markierung der gewählten Regel / aller Regeln umschalten |
| Alt + unterstrichener Buchstabe | Buttons und Checkboxen (Add, Update, Delete, Clear, Move up/down, Bold, Italic, Font, Size, Font options) |

Favoriten werden im Dialog **Filter Favorites** verwaltet (Button "Favorites..." der Filteransicht, View → Filter Favorites..., Strg+Umschalt+D – auch ohne offene Datei): oben die Liste mit festem Kopf (Symbole, Name, Suchtext/-ausdruck, Beschreibung; die Breiten von Name und Beschreibung lassen sich mit den Trennern im Kopf ändern, Doppelklick stellt die Standardbreite her – gilt nur bis zum Schließen), darunter Add / Update / Delete / Clear / Move up / Move down und der Bearbeitungsbereich: Suchtext/-ausdruck mit dem Verlauf der Filter-Eingabe, eine Statuszeile mit laufender Syntaxprüfung, Name und Beschreibung. Gruppen mit mehreren Ausdrücken erscheinen als "[n] erster Ausdruck"; ihr Name und ihre Beschreibung sind änderbar, die Ausdrücke bleiben. Ein doppelter Favorit wird nicht übernommen, der vorhandene wird gewählt. OK speichert, Apply speichert und lässt den Dialog offen, Cancel verwirft (schon ab einer Änderung mit Rückfrage). Die Favoriten gehören zum Konfigurationssatz des aktiven Tabs. Details: `docs/Decisions.md` §41.

| Taste im Favoriten-Dialog | Funktion |
|---|---|
| Enter in Eingabezeile, Name oder Beschreibung | Update des gewählten Favoriten (ohne Auswahl: Add) |
| Alt+S / Alt+M / Alt+O | Eingabezeile / Name / Beschreibung |
| Alt+R / T / C / W / I, Alt+↓ | Optionen wie in der Filteransicht, Verlauf; Alt+↓ in der Liste: Klappfeld der Referenz |
| Alt+F | Add References... |
| Leertaste / Strg+A in der Liste | Markierung des gewählten / aller Favoriten umschalten |

**Referenzen** (Phase 14): Ein Konfigurationssatz kann Highlighting-Regeln und Favoriten eines anderen als Referenz einbinden ("Add References..." in beiden Dialogen und auf den Seiten des Dialogs der Konfigurationssätze: Quellsatz wählen, Einträge abhaken). Eine Änderung am Original wirkt dann in allen referenzierenden Sätzen. Die Spalte "Ref" zeigt einen blauen Pfeil nach rechts oben für eine Referenz (Zeile hellblau) und magentafarbene, auffächernde Pfeile für einen Eintrag, den andere Sätze referenzieren (Zeile hellmagenta). Ein Klick auf das Symbol oder Alt+↓ klappt die Namen der Sätze aus, mit "Break Reference(s)" für lokale Kopien. Update, Delete und Clear fragen nach, wenn Referenzen betroffen sind; das Löschen einer Referenz entfernt nur die Referenz. Änderungen an anderen Sätzen gelten erst mit OK/Apply. In der Registry steht für eine Referenz nur `Id` und `RefSet` (Details: `docs/Decisions.md` §43).

**Konfigurationssätze** bündeln Highlighting-Regeln, Such-Favoriten und optionale Standards der Anzeige (Schrift, Größe, Auszeichnung, Farben, Kodierung). Jeder Tab hat seinen Satz: Beim Öffnen wird der erste Satz gewählt, dessen Namensmuster auf die Datei passt (Glob – ohne `\` nur der Dateiname, `*` innerhalb eines Ordners, `**` auch über Ordner hinweg – oder regulärer Ausdruck auf den Pfad, jeweils ohne Groß-/Kleinschreibung), sonst "[default]"; von Hand wechselt man ihn über die Auswahl in der Symbolleiste oder View → Configuration Set. Der Dialog **Configuration Sets** (Strg+Umschalt+K) ist modal: links die Sätze in der Reihenfolge der Musterprüfung ([default] mit Schloss immer oben; Auge = in den Auswahllisten, Blatt mit Stern = Muster wirkt beim Öffnen – Tooltips erklären die Symbole; in Klammern = nicht in den Auswahllisten, * = ungespeichert) mit New, Copy, Delete (bei [default]: Reset) und Move up/down; rechts die Seiten General (Name, Beschreibung, Sichtbarkeit, Namensmuster mit Testpfad), Highlighting, Favorites und Display. Änderungen an Regeln und Anzeige wirken sofort in den Tabs des Satzes; OK/Apply speichern alle Sätze, Cancel verwirft sie. Gespeichert unter `HKCU\Software\Aargenveldt\AVTail\ConfigSets`; die Schlüssel von vor Phase 13 werden beim ersten Start übernommen (Details: `docs/Decisions.md` §42).

| Taste im Dialog der Konfigurationssätze | Funktion |
|---|---|
| Strg+Tab / Strg+Umschalt+Tab | Nächste / vorige Seite |
| Alt+W / Alt+Y | New / Copy |
| Alt + unterstrichener Buchstabe | Felder der Seiten General und Display |

**Einstellungen** stehen im Dialog **Tools → Options…** (Alt+O, O): links die Gruppen (General, Opening Files, Display, Follow Tail, Toolbar, Filter, Highlighting & Search, Encoding & Line Endings, Copy, Diagnostic Logging, dazu drei Seiten "Advanced: …" mit technischen Werten – Puffer, Takte, Aktivitätsanzeigen, Farben und Maße der linken Leiste – mit einem hervorgehobenen Warnhinweis), rechts die Optionen der Gruppe mit Bereich, "Info" (Beschreibung in eigenem Fenster) und "Reset" (Standardwert). Das Suchfeld (Strg+F) findet Optionen über alle Gruppen; die Gruppenliste zeigt die Trefferzahl. Ungültige Werte erscheinen rot und verhindern OK/Apply; Reset/Undo gibt es je Seite und für alles. Auf der Seite Toolbar wird die Symbolleiste zusammengestellt (Buttons, Trenner, Anzeigeart Symbol/Text/beides, Breite des Pfadfelds). Die meisten Optionen wirken sofort; Schrift, Farben, Kodierung und Zeilenumbruch gelten als Programmstandard für neu geöffnete Dateien (soweit der Konfigurationssatz nichts anderes vorgibt). Gespeichert unter `HKCU\Software\Aargenveldt\AVTail\Settings` (das Logging weiter unter `…\Logging`, das Öffnen mit Wildcards unter `…\Open`); ein Wert gleich dem Standard wird nicht gespeichert (Details: `docs/Decisions.md` §45).

Das Anwendungs-Icon wird von `tools/make_icon.py` erzeugt (reines Python ohne Zusatzpakete): `python tools/make_icon.py` schreibt `src/AVTail/resources/AVTail.ico` neu. Die Symbole der Symbolleiste stammen aus den [Fugue Icons](https://p.yusukekamiyamane.com/) von Yusuke Kamiyamane (CC BY 3.0, Quellen und Lizenz in `third_party/fugue-icons/`); `python tools/make_toolbar_icons.py` erzeugt daraus `src/AVTail/resources/toolbar/*.ico`.

Die Lizenztexte aller Fremdkomponenten fasst der Build in `THIRD-PARTY-NOTICES.txt` zusammen (`cmake/GenerateThirdPartyNotices.cmake`, Quellen: `third_party/licenses/` und `third_party/fugue-icons/LICENSE-ICONS.md`). Die Datei ist in die EXE eingebettet (Help → Third-Party Licenses, Button "Licenses..." im About-Dialog) und liegt jedem Release bei (`tools/Sign-Release.ps1`). Die Texte in `third_party/licenses/` stammen aus den Quellarchiven der eingesetzten Versionen (PCRE2 10.47, toml++) – bei einem Update der vcpkg-Baseline mit aktualisieren.

Testdateien lassen sich mit `TestDataGenerator.exe` erzeugen (Bedienung siehe `requirements/[09] Testdatengenerator.md` bzw. `TestDataGenerator.exe --help`).

---

## Release signieren

Veröffentlichte Builds werden signiert, damit sich jederzeit nachprüfen lässt, ob eine EXE seit der Veröffentlichung verändert wurde. Das ist **keine** offizielle Signatur einer Zertifizierungsstelle – Windows/SmartScreen zeigt weiterhin "Unbekannter Herausgeber". Die spätere offizielle Signatur (SignPath Foundation) ist in `docs/ToDo.md` unter "Offizielle Code-Signatur" vorgemerkt.

Zwei Ebenen:

| Ebene | Was | Pflicht |
|---|---|---|
| **Signierte Prüfsummen** | `SHA256SUMS.txt` (SHA-256 aller Dateien des Releases) plus `SHA256SUMS.txt.sig`, signiert mit einem SSH-Schlüssel (`ssh-keygen -Y sign`, Namensraum `avtail-release`) | ja |
| **Authenticode** | Signatur direkt in der EXE mit einem selbst ausgestellten Zertifikat; `Get-AuthenticodeSignature` meldet `HashMismatch`, sobald die EXE verändert wurde | optional |

Die **privaten** Schlüssel kommen nie ins Repo; ins Repo gehören nur die öffentlichen Teile unter `tools/release-signing/`. Alle Namen und Kommentare verwenden das Pseudonym – keine Benutzer- oder Rechnernamen (siehe [Lokale Spuren](#lokale-spuren-im-build)).

### Einmalige Vorbereitung: SSH-Signaturschlüssel

Voraussetzung: Windows-Feature "OpenSSH-Client" (ab Windows 10 vorinstalliert; prüfen mit `ssh -V`, nötig ist OpenSSH 8.1 oder neuer).

1. **Schlüssel erzeugen** (PowerShell). Der Kommentar `-C` ist Pflicht – ohne ihn schreibt `ssh-keygen` `Benutzer@Rechner` in den öffentlichen Schlüssel:

   ```powershell
   ssh-keygen -t ed25519 -C "aargenveldt AVTail release" -f "$env:USERPROFILE\.ssh\avtail_release_ed25519"
   ```

   Nach einer **Passphrase** wird gefragt – unbedingt eine setzen. Es entstehen `avtail_release_ed25519` (privat) und `avtail_release_ed25519.pub` (öffentlich).

2. **Privaten Schlüssel sichern:** die Datei `avtail_release_ed25519` plus Passphrase offline aufbewahren (z.B. verschlüsselter USB-Stick und Passwortmanager). Geht sie verloren, kann kein Release mehr mit demselben Schlüssel signiert werden; wird sie kopiert, kann jemand anderes Releases fälschen.

3. **Öffentlichen Schlüssel ins Repo legen** – als `allowed_signers`-Datei, gegen die `Verify-Release.ps1` prüft:

   ```powershell
   New-Item -ItemType Directory -Force tools\release-signing
   $pub = (Get-Content "$env:USERPROFILE\.ssh\avtail_release_ed25519.pub").Trim()
   [IO.File]::WriteAllText("$PWD\tools\release-signing\allowed_signers", "aargenveldt namespaces=`"avtail-release`" $pub`n")
   ```

4. **Fingerabdruck notieren und veröffentlichen** (README der Release-Seite, Release-Notes) – so fällt auf, wenn jemand den öffentlichen Schlüssel austauscht:

   ```powershell
   ssh-keygen -l -f "$env:USERPROFILE\.ssh\avtail_release_ed25519.pub"
   ```

5. **Pfad hinterlegen** (dauerhaft für den Benutzer, damit `-KeyFile` entfallen kann):

   ```powershell
   [Environment]::SetEnvironmentVariable('AVTAIL_SIGNING_KEY', "$env:USERPROFILE\.ssh\avtail_release_ed25519", 'User')
   ```

   Danach eine neue Konsole öffnen.

6. `tools/release-signing/allowed_signers` committen.

### Optionale Vorbereitung: Authenticode-Zertifikat (selbst ausgestellt)

1. **Zertifikat erzeugen** – im Zertifikatspeicher des Benutzers (`Cert:\CurrentUser\My`), 5 Jahre gültig:

   ```powershell
   $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=Aargenveldt (AVTail, self-signed)' -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(5)
   ```

2. **Öffentlichen Teil ins Repo legen** – `Verify-Release.ps1` prüft damit, dass die EXE mit genau diesem Zertifikat signiert wurde:

   ```powershell
   Export-Certificate -Cert $cert -FilePath tools\release-signing\AVTail-codesign.cer
   ```

3. **Sicherung mit privatem Schlüssel** (PFX, passwortgeschützt) – nur auf ein Offline-Medium, nie ins Repo. Das Laufwerk `E:` steht hier für den Sicherungsdatenträger:

   ```powershell
   Export-PfxCertificate -Cert $cert -FilePath E:\AVTail-codesign.pfx -Password (Read-Host -AsSecureString 'PFX-Passwort')
   ```

4. **Fingerabdruck hinterlegen:**

   ```powershell
   [Environment]::SetEnvironmentVariable('AVTAIL_CODESIGN_THUMBPRINT', $cert.Thumbprint, 'User')
   ```

5. `tools/release-signing/AVTail-codesign.cer` committen.

Das Zertifikat **nicht** unter "Vertrauenswürdige Stammzertifizierungsstellen" eintragen – das bringt für die Prüfung nichts und würde dem Rechner erlauben, allem zu vertrauen, was mit diesem Schlüssel signiert ist. Auf einem neuen Rechner wird es aus der PFX-Sicherung importiert (`Import-PfxCertificate -CertStoreLocation Cert:\CurrentUser\My`). Benötigt wird außerdem `signtool.exe` aus dem Windows SDK (wird mit den Visual-Studio-C++-Komponenten installiert; das Skript sucht es selbst).

### Release erstellen

1. Alles committen – das Skript lehnt Builds aus einem Arbeitsstand mit offenen Änderungen ab (Version endet auf `+`).
2. Beide Release-Builds bauen (siehe [Build auf der Konsole](#build-auf-der-konsole)), je in der passenden Konsole:

   ```bat
   cmake --build --preset release
   cmake --build --preset x86-win7-release
   ```

   Beide Builds prüfen die EXE dabei auf lokale Spuren und brechen sonst ab.
3. Im Repo-Verzeichnis signieren:

   ```powershell
   .\tools\Sign-Release.ps1
   ```

   bzw. mit Authenticode:

   ```powershell
   .\tools\Sign-Release.ps1 -Authenticode
   ```

   `ssh-keygen` fragt nach der Passphrase. Das Skript kopiert die EXEs als `AVTail-x64.exe` und `AVTail-x86.exe` sowie `THIRD-PARTY-NOTICES.txt` nach `dist\AVTail-<Version>\`, signiert sie optional per Authenticode, schreibt und signiert `SHA256SUMS.txt` und prüft das Ergebnis am Schluss selbst mit `Verify-Release.ps1`.
4. Den **ganzen Ordner** veröffentlichen (EXEs, `THIRD-PARTY-NOTICES.txt`, `SHA256SUMS.txt`, `SHA256SUMS.txt.sig`).

Parameter von `Sign-Release.ps1`:

| Parameter | Bedeutung | Vorgabe |
|---|---|---|
| `-KeyFile <Pfad>` | privater SSH-Schlüssel | `AVTAIL_SIGNING_KEY` |
| `-Authenticode` | EXEs zusätzlich per Authenticode signieren | aus |
| `-CertThumbprint <Hex>` | Zertifikat in `Cert:\CurrentUser\My` | `AVTAIL_CODESIGN_THUMBPRINT` |
| `-TimestampUrl <URL>` | RFC-3161-Zeitstempeldienst für Authenticode, z.B. `http://timestamp.digicert.com` – übertragen wird nur der Hash. Bei einem selbst ausgestellten Zertifikat ohne praktischen Nutzen | kein Zeitstempel |
| `-OutputRoot <Pfad>` | übergeordneter Ordner des Release-Ordners | `dist\` im Repo |
| `-AllowDirty` | auch Builds mit offenen Änderungen annehmen (nur zum Ausprobieren) | aus |
| `-Force` | vorhandenen Release-Ordner ersetzen | aus |

### Release prüfen

```powershell
.\tools\Verify-Release.ps1 -Path .\dist\AVTail-<Version>
```

Geprüft werden die Signatur von `SHA256SUMS.txt` gegen `tools/release-signing/allowed_signers`, die Prüfsumme jeder aufgeführten Datei und – wo vorhanden – die Authenticode-Signatur der EXEs gegen `AVTail-codesign.cer`. Jede Zeile meldet `OK`/`FAIL`, am Ende steht `RESULT: OK` bzw. `RESULT: FAILED` (Exit-Code 1). Eine heruntergeladene einzelne EXE lässt sich auch ohne Skript prüfen: `Get-FileHash -Algorithm SHA256 AVTail-x64.exe` mit der Zeile in der (signaturgeprüften) `SHA256SUMS.txt` vergleichen. Auf Linux/macOS: `ssh-keygen -Y verify -f allowed_signers -I aargenveldt -n avtail-release -s SHA256SUMS.txt.sig < SHA256SUMS.txt` und `sha256sum -c SHA256SUMS.txt`.

### Lokale Spuren im Build

Release-Builds (`release`, `x86-win7-release`) prüfen `AVTail.exe` nach dem Linken (`cmake/CheckNoLocalTraces.cmake`) und schlagen fehl, wenn die EXE das Quell- oder Build-Verzeichnis, das Benutzerprofil oder `\Users\<Benutzername>\` enthält. Zusätzliche private Begriffe (z.B. Namen) stehen nur auf dem Build-Rechner in der Umgebungsvariablen `AVTAIL_PRIVATE_TRACES` (durch `;` getrennt, Groß-/Kleinschreibung egal), nie im Repo:

```powershell
[Environment]::SetEnvironmentVariable('AVTAIL_PRIVATE_TRACES', 'begriff1;begriff2', 'User')
```

Außerdem enthält die EXE nur den Dateinamen der PDB statt des vollen Pfads (`/PDBALTPATH:%_PDB%`), und Release-Builds verzichten auf Zeitstempel (`/Brepro`).

---

## Fehlerbehebung

| Symptom | Ursache / Abhilfe |
|---|---|
| `cmake --preset` meldet `Could not find toolchain file: "/scripts/buildsystems/vcpkg.cmake"` | `VCPKG_ROOT` ist nicht gesetzt – Konsole über `VsDevCmd.bat`/Developer Command Prompt öffnen (siehe oben) oder `VCPKG_ROOT` dauerhaft setzen. |
| `cmake` oder `ninja` wird nicht gefunden | Developer-Umgebung nicht geladen, oder die Komponente "C++-CMake-Tools für Windows" fehlt. |
| `VsDevCmd.bat` meldet `Der Befehl "vswhere.exe" ist entweder falsch geschrieben …` | Harmlos, wenn danach die Umgebung steht (`cmake --version` funktioniert, `VCPKG_ROOT` ist gesetzt) – tritt auf, wenn der Visual-Studio-Installer-Ordner nicht im `PATH` liegt. |
| Compiler/Linker für die falsche Architektur, Linkfehler mit `x86`/`x64`-Mischung | Konsole mit falscher `-arch` geöffnet – für `x86-win7*` eine Konsole mit `-arch=x86`, für `default`/`release` mit `-arch=x64` verwenden. |
| vcpkg bricht mit fehlendem/ungültigem Baseline-Commit ab | Keine Internet-/Git-Verbindung beim ersten Konfigurieren, oder die `builtin-baseline` passt nicht zur vcpkg-Instanz – siehe `docs/Decisions.md` §4. |
| `LNK1168: "bin\AVTail.exe" kann nicht zum Schreiben geöffnet werden` | AVTail läuft noch (z.B. eine Testinstanz) – beenden und erneut bauen. |
| Sonderzeichen erscheinen in der Anzeige als `â` o.ä. | Nicht-ASCII-Zeichen direkt im Quelltext: MSVC liest Quelldateien ohne BOM als Windows-1252. Im Code Unicode-Zeichen als Zahlenwert schreiben (z.B. `static_cast<wchar_t>(0x2191)`), siehe `docs/Decisions.md` §23. |
