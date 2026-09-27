# Datei-Fenster-Design und Handling

### Zusammenfassung für Fortsetzung in neuem Chat

**Projekt:** AVTail (`D:\dev\AVTail`) – C++/Win32-GUI-Tool zum Verfolgen großer Textdateien (Tail-Tool), kein GUI-Framework, kleine abhängigkeitsfreie EXE. Alle Architekturentscheidungen samt Begründung stehen in docs/Decisions.md (11 Abschnitte, wird bei Revisionen aktualisiert, nicht nur ergänzt).

#### Bisher gebaute Schichten (alle committet, git log neuester zuerst)

1. **`7121b26`** `FileWatchHandler` (src/FileWatchHandler.h/.cpp) – Hintergrund-Thread über `FileWindow`
2. **`f708f0c`** `FileWindow::Refresh()` erweitert um `RotatedFromPath()`, Fenster bleibt bei Änderung erhalten
3. **`367376d`** `FileWindow`: Umbau von Memory-Mapping auf `ReadFile` + `Refresh()` (Wachstum/Rotation)
4. **`0fdc8f7`** `avtail::log` Logging-Modul
5. **`7b871ad`** `FileWindow` (ursprünglich Memory-Mapped, später verworfen)
6. **`38c36f1`**, **`5145c50`** – Projekt-Grundgerüst (CMake/vcpkg, Win32-Fenster, PCRE2)

#### Kernkomponenten im Detail

**`avtail::FileWindow`** (src/FileWindow.h/.cpp): Bounded-Memory-Fenster über beliebig große Dateien. Liest per `ReadFile` mit `OVERLAPPED::Offset/OffsetHigh` (Windows-Äquivalent zu `pread`) an expliziten 64-Bit-Offsets in einen eigenen `std::vector<std::byte>`-Puffer – **nicht** Memory-Mapped. Grund: Ein aktives `MapViewOfFile` blockiert `SetEndOfFile`-Verkleinerungen eines Schreibers mit `ERROR_USER_MAPPED_FILE` (1224), unabhängig von Sicht-Größe/-Dauer – unvereinbar mit der harten Vorgabe "Schreiber niemals behindern". `Refresh()` erkennt Wachstum/Schrumpfung/Rotation via Probe-Reopen + `GetFileInformationByHandle`-Identitätsvergleich (reines Polling, kein eigener Thread), lässt das aktuelle Fenster bei Änderungen unangetastet (Aufrufer entscheidet, ob er `SetWindow()` erneut ruft). `RotatedFromPath()` liefert bei Rotation den neuen Pfad der alten Datei (`GetFinalPathNameByHandleW`, seit Vista verfügbar).

**`avtail::log`** (src/Logging.h/.cpp): Diagnose-Logdatei, Level `ERR/WRN/INF/DBG/TRC/VBS`, Zeilenformat `yyyy-MM-dd HH:mm:ss,fff | LEVEL | Thread | Klasse | Methode | Text` (Pipe-getrennt), `AVTAIL_LOG_TRC_SCOPE()`-RAII-Helfer für Methoden-Ein-/Ausprung, `ERR`/`WRN` werden sofort geflusht. **Noch nirgends aktiviert** (keine Config/CLI-Anbindung).

**`avtail::FileWatchHandler`** (src/FileWatchHandler.h/.cpp): Echter Hintergrund-Thread (bewusst, nicht Client-getrieben – überlebt eine blockierte GUI-Nachrichtenschleife), Standard-Zyklus 100ms (Konstruktor-Parameter). Liefert unveränderliche `shared_ptr<const FileWindowSnapshot>`-Snapshots statt mutierbarem Puffer (löst "Freeze"/"GUI braucht alte Daten" strukturell – Referenzzählung erledigt die Lebensdauer). Zwei `FileWindow`-Instanzen: Verfolgung (immer am Dateiende) + Anzeige (nur bei `RequestDisplayWindow()` bewegt). Events (`FileChangeKind`): `Loaded`, `Unchanged` (**Alive-Beacon** – Heartbeat, unterscheidet "keine Änderung" von "Thread tot"), `Appended`, `TruncatedInPlace`, `Rotated`, `Deleted` (über 3 Zyklen entprellt), `Overload`. Rapides Wachstum wird lückenlos in fenstergroßen Häppchen nachgelesen (kein Datenverlust für künftige Filterung), zeitbasiert (nicht häppchen-zahl-basiert) abgebrochen bei Zeitüberschreitung → `Overload`-Status, nächster Zyklus holt exakt dort auf.

**Wichtiger im Zuge der Arbeit gefundener und behobener Bug:** `FileWindow::Refresh()` meldet Größenänderung nur beim *Übergang* zu einer neuen Größe, nicht erneut für eine bereits bekannte Größe. Der Overload-Rückstand wäre nie aufgeholt worden, da nach dem ersten Abbruch keine erneute `SizeChanged`-Meldung mehr kam. Fix: `PollFollowBuffer()` prüft bei `Unchanged` zusätzlich aktiv, ob noch ein Rückstand offen ist (`previousFileSize_ < followWindow_.FileSize()`).

#### Test-Infrastruktur

src/SmokeTests.cpp (+ `SmokeTests.h`) – alle Komponenten per Smoke-Test verifiziert, ausführbar über `AVTailSmokeTests.exe` (Konsolen-Target) oder `ctest`. 45 Testfälle, stabil über mehrere Durchläufe. **Eine Ausnahme:** der `Overload`-Test ist bewusst als einziger **nicht-deterministisch** dokumentiert (echtes Wand-Uhr-Timing) – sowohl im Code-Kommentar als auch in `Decisions.md` #11 vermerkt.

**Build-Hinweis:** Muss über die VS2022-x64-Entwicklungsumgebung konfiguriert/gebaut werden (`vcvarsall.bat x64`) – reines PowerShell/CMake ohne das schlägt mit fehlenden Standard-Headern fehl. VS-CMake-Pfad: `C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`. Der `default`-Preset baut **Debug** – spürbar langsamer bei STL-intensiven Hot-Loops (Checked Iterators, Debug-Heap); ein zeitbasierter Test musste dafür ca. 5x großzügiger bemessen werden als für Release erwartet.

#### Offene Punkte (laut `Decisions.md` #11, geplante "Manager"-Schicht oberhalb von `FileWatchHandler`)

- **Byte→Textzeilen-Konvertierung** (Zeichenkodierung, Zeilenende-Erkennung) – Sache der Manager-Klasse, nicht des Handlers.
- **Filterung/Suche** – künftiger Konsument des Event-Stroms, bewusst nicht Teil von `FileWatchHandler`.
- **Rotation per Rename tatsächlich folgen** – Baustein (`RotatedFromPath()`) vorhanden, Feature (Nutzer bleibt aktiv bei der alten Datei) noch nicht gebaut.
- Aktivierung von `avtail::log` (Config/CLI) – bewusst vertagt.
- Der eigentliche Text-Anzeige-Control (Decisions.md #1) existiert noch nicht – deshalb ist nichts in die echte GUI verdrahtet.
- Zeilen-Offset-Index für Volltext-Filterung (Decisions.md #6) – noch nicht begonnen.

#### Wichtige Arbeitsweise/Konventionen für dieses Projekt

- **Plan-Modus vor jeder nicht-trivialen Änderung**, mit explizitem Nutzer-Okay vor Umsetzung.
- **`Decisions.md` wird nach jeder Umsetzung revidiert** (nicht nur ergänzt) – Warum-Dokumentation inkl. verworfener Alternativen ist zentrales Projektprinzip.
- **Absolute Nicht-Verhandelbarkeit:** Der schreibende Prozess darf zu keinem Zeitpunkt behindert werden – auch nicht kurz/wahrscheinlich selten (führte zum Memory-Mapping→ReadFile-Umbau).
- Datei-Offsets immer `std::int64_t` (nie `size_t`/`long`/`DWORD`), Fenstergrößen dürfen `size_t` bleiben.
- Kommunikation auf Deutsch, Code/Kommentare auf Englisch.
- **Neu (laut aktuellem Memory-Eintrag, außerhalb dieses Gesprächs gesetzt):** Konfigurierbare Parameter (z.B. Zykluszeit, Fenstergröße), die künftig per Config/CLI einstellbar werden sollen, sind zusätzlich in docs/ToDo.md zu vermerken, nicht nur im Chat zu beantworten – **dieses Dokument existiert im bisherigen Gesprächsverlauf noch nicht und sollte im neuen Chat ggf. nachgezogen/geprüft werden** (z.B. ob `followWindowSize`, `pollInterval` dort schon stehen).

#### Nächster naheliegender Schritt

Die "Manager"-Klasse oberhalb von `FileWatchHandler` (Byte→Zeilen-Konvertierung, Dateilebenszyklus, Filterung/Suche, Verarbeitung/Weiterleitung der Handler-Events) – laut Nutzer der nächste architektonische Baustein.