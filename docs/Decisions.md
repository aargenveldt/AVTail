# AVTail – Architektur- und Technologieentscheidungen

Dieses Dokument hält fest, **warum** AVTail so gebaut ist, wie es gebaut ist – und
warum nicht anders. Der Code zeigt das *Was*; hier steht das *Warum*. Wird eine
Entscheidung später revidiert, wird der jeweilige Eintrag aktualisiert (nicht nur
ergänzt), damit dieses Dokument immer den aktuellen Stand *und* seine Begründung
zeigt.

## 1. Sprache & GUI: C++ mit rohem Win32-API

**Entscheidung:** C++ (kein reines C, kein Rust), GUI direkt über die Win32-API,
ohne zusätzliches GUI-Framework (kein MFC/WTL/Qt/wxWidgets).

**Warum:**
- Kernanforderungen sind eine einzige kleine EXE, keine zu installierende
  Laufzeitumgebung, geringer Speicher- und CPU-Verbrauch. Das schließt .NET,
  eine Python-Umgebung o.ä. von vornherein aus.
- Die Textanzeige muss ohnehin ein selbstgebautes, owner-drawn Steuerelement
  sein (virtualisiertes Rendering riesiger Dateien) – Standard-Controls wie
  RichEdit/ListView tragen das nicht. Dieser Aufwand fällt unabhängig von der
  Sprache an.

**Verworfene Alternativen:**
- **Reines C:** hätte dieselbe EXE-Größe/Laufzeit-Eigenschaft geliefert, aber
  ohne eingebaute Regex-Unterstützung (ohnehin eine C-Bibliothek nötig) und mit
  spürbar mehr Handarbeit bei Datenstrukturen (Tabs, Profile, Merklisten,
  Highlighting-Regeln) als in C++.
- **Rust + `windows-rs`:** technisch machbar (siehe unten, Regex-Alternativen
  existieren), aber bewusst verworfen: Rust wäre die Erstsprache für den
  Projektverantwortlichen gewesen, und die Win32-GUI-Ökosystem-Dokumentation
  (Tutorials, Referenzcode für Custom-Controls, Owner-Draw, Docking-Layouts)
  ist in C++ deutlich umfangreicher. Der Sicherheitsgewinn von Rust hätte sich
  ohnehin nur außerhalb der GUI-Schicht ausgezahlt (WNDPROC-Callbacks mit
  C-ABI und Rohzeigern sind in beiden Sprachen unsafe-artiger Code).
- **C++ mit GUI-Framework (MFC/WTL/Qt/…):** hätte Entwicklungszeit gespart,
  widerspricht aber der expliziten Vorgabe "kein zusätzliches Framework" sowie
  dem Ziel einer möglichst kleinen, abhängigkeitsfreien EXE.

## 2. Regex-Engine: PCRE2

**Entscheidung:** PCRE2 (statisch gelinkt), Ziel-Target `PCRE2::8BIT`.

**Warum:** Für Phase v2 sind komplexe Filterbeziehungen geplant (ein Treffer
löst die Anwendung weiterer Ausdrücke auf Folgezeilen aus, bedingt durch
Start-/Endebedingungen). Dafür werden ggf. Backreferences und Lookaround
gebraucht – Features, die `std::regex` zwar teilweise, aber inkonsistent und
langsam unterstützt.

`PCRE2::8BIT` (nicht `16BIT`/`32BIT`/`POSIX`) reicht, weil AVTail einfache
Text-/UTF-8-Dateien zeilenweise verarbeitet, keine UTF-16/UTF-32-Codepoints
direkt durchsucht.

**Verworfene Alternativen:**
- **`std::regex`:** keine zusätzliche Abhängigkeit, aber bekannt langsam und
  ohne Lookaround-Unterstützung – ungeeignet für v2.
- **RE2:** garantiert lineare Laufzeit (kein Backtracking-Risiko), unterstützt
  aber ebenfalls keine Backreferences/Lookaround – schließt v2 aus.
- **Rust `fancy-regex`/`pcre2`-Crate:** wäre im Rust-Szenario die Wahl gewesen
  (siehe Abschnitt 1) – mit dem Sprachwechsel entfallen.

## 3. Build-System: CMake statt .vcxproj

**Entscheidung:** Reines CMake-Projekt (`CMakeLists.txt` + `CMakePresets.json`),
geöffnet in Visual Studio über dessen native CMake-Unterstützung ("Ordner
öffnen"), keine parallel gepflegte `.sln`/`.vcxproj`.

**Warum:** Visual Studio 2022 unterstützt CMake-Projekte nativ (IntelliSense,
Debugging, vcpkg-Manifest-Integration) – der ursprüngliche Wunsch nach einem
"Hybrid" aus CMake und VS-Projekt ist damit durch ein einziges Projektsystem
erfüllt, statt zwei Systeme zu pflegen, die sonst leicht auseinanderlaufen.
Bei Bedarf kann Visual Studio aus dem CMake-Cache jederzeit eine `.sln`
generieren.

## 4. Abhängigkeitsverwaltung: vcpkg (Manifest-Modus, VS-gebündelte Instanz)

**Entscheidung:** `vcpkg.json` im Manifest-Modus, gebaut mit der in Visual
Studio 2022 mitgelieferten vcpkg-Instanz
(`C:\Program Files\Microsoft Visual Studio\2022\Community\VC\vcpkg`).

**Warum:** Kein separater vcpkg-Download/-Setup nötig – die IDE bringt es
bereits mit. Manifest-Modus (statt "classic mode") hält Abhängigkeiten
projektlokal und reproduzierbar (`vcpkg.json` ist Teil des Repos).

**Stolperstein (für spätere Fehlersuche wichtig):** Die VS-gebündelte
vcpkg-Instanz ist **kein Git-Repository** (kein `.git`-Verzeichnis) – der
übliche Weg, den `builtin-baseline`-Commit-Hash für `vcpkg.json` per
`git rev-parse HEAD` zu ermitteln, funktioniert hier nicht. Der korrekte Hash
steht stattdessen im Feld `embeddedsha` der Datei
`VC\vcpkg\vcpkg-bundle.json` dieser Instanz. Ohne `builtin-baseline` bricht
`vcpkg install` mit der Fehlermeldung ab, dass ein Baseline-Commit fehlt.

**Verworfene Alternative:** Eigene, separat installierte vcpkg-Instanz mit
`VCPKG_ROOT`-Umgebungsvariable – hätte funktioniert, aber eine zusätzliche,
manuell zu pflegende Abhängigkeit außerhalb der ohnehin vorhandenen
VS-Installation bedeutet.

## 5. Statisches Linken (CRT + Bibliotheken)

**Entscheidung:** `CMAKE_MSVC_RUNTIME_LIBRARY` auf `MultiThreaded[Debug]`
(statische CRT) gesetzt, vcpkg-Triplet `x64-windows-static`.

**Warum:** Kernanforderung "keine zu installierende Laufzeitumgebung"
schließt auch die MSVC-Runtime-DLLs (`VCRUNTIME140.dll` etc.) ein – die
Release-EXE hängt dadurch nachweislich nur noch von `KERNEL32.dll` und
`USER32.dll` ab (per `dumpbin /dependents` geprüft), beides Bestandteil jeder
Windows-Installation. Ergebnis: 330 KB Release-EXE ohne jede externe
Abhängigkeit.

## 6. Datei-Zugriff: gleitendes Fenster per ReadFile

**Entscheidung:** Zugriff auf die überwachten Textdateien über ein
gleitendes Fenster um die aktuell sichtbare Position, das per `ReadFile` an
einem expliziten 64-Bit-Offset in einen app-eigenen Puffer gelesen wird –
statt die Datei vollständig in den Speicher zu laden. Für die
Volltext-Filterung wird ein separater, im Hintergrund-Thread aufgebauter
Zeilen-Offset-Index verwendet (noch offen).

**Verworfene Alternative – Memory-Mapped Files
(`CreateFileMapping`/`MapViewOfFile`):** ursprünglich die gewählte
Umsetzung dieses Fenster-Designs, nachträglich verworfen. Grund: Solange
irgendeine Sicht (`MapViewOfFile`) auf eine Datei besteht – unabhängig von
ihrer Größe oder Haltedauer –, schlägt ein `SetEndOfFile`-Aufruf eines
Schreibers, der die Datei *verkleinert* (In-Place-Truncate-and-Rewrite statt
Rename-Rotation), mit `ERROR_USER_MAPPED_FILE` (1224) fehl. Das ist eine
Eigenschaft des Mapping-**Objekts** selbst, nicht der Sicht-Größe/-Dauer,
bestätigt per gezieltem Test (`GetLastError()` nach fehlgeschlagenem
`SetEndOfFile`) – keine `CreateFileMapping`/`MapViewOfFile`-Variante
vermeidet das. Das widerspricht der Vorgabe "der schreibende Prozess darf zu
keinem Zeitpunkt behindert werden" (bei diesem einen, selteneren
Rotationsmuster), unabhängig davon, wie kurz die Sicht gehalten wird –
"Expositionsfenster verkleinern" wurde deshalb explizit auch verworfen, nicht
nur die ursprüngliche Umsetzung.

**Nie den schreibenden Prozess behindern:** Die Datei wird mit
`FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE` geöffnet, es werden
nirgends `LockFile`/`LockFileEx` oder ähnliche Sperren verwendet.
`ReadFile`/`WriteFile`/`SetEndOfFile` blockieren sich unter diesen
Sharing-Flags nicht gegenseitig – es gibt dadurch keinen Mechanismus mehr,
über den AVTail einen Schreiber behindern könnte (im Gegensatz zum
Memory-Mapping-Ansatz oben). Per Test bestätigt: ein `SetEndOfFile`-Aufruf
eines Schreibers gelingt jetzt auch dann, wenn `FileWindow` gerade ein
Fenster gelesen hat. Ein gleichzeitig schreibender Prozess bleibt für AVTail
weiterhin nur ggf. mit Verzögerung oder als unvollständige Zeile sichtbar
(`ReadFile` liefert dann schlicht weniger Bytes als angefragt, kein Fehler);
diese Unschärfe wird bewusst in Kauf genommen.

**Warum ein Fenster statt der ganzen Datei:** Kernanforderung ist ein
Speicherverbrauch, der "unwesentlich mehr als der Anzeigepuffer pro Datei"
beträgt – bei potenziell sehr großen Log-Dateien verbietet das ein
vollständiges Laden in den Speicher. Diese Entscheidung ist die Grundlage
dafür, warum "keine Mikro-Optimierung nötig, um Performance/Speicherverbrauch
zu erreichen" gilt: Das Ressourcenziel wird durch dieses Architektur-Design
erreicht, nicht durch getrickten Code (siehe Coding-Leitlinien).

**Umsetzungsstand:** Die Kernklasse `avtail::FileWindow`
(`src/FileWindow.h/.cpp`) ist implementiert und per Smoke-Test
(`src/SmokeTests.cpp`, ausführbar über `AVTailSmokeTests.exe`/`ctest`)
verifiziert – u.a. mit einem gezielten Test bei einem Datei-Offset deutlich
über 4 GiB (Sparse-Datei, kein realer Plattenplatzverbrauch), um eine
stille 32-Bit-Kappung auszuschließen, und mit `Refresh()`
(Wachstums-/Schrumpf-/Rotationserkennung: Datei-Identität via
`GetFileInformationByHandle` vergleichen, reines Polling – *wann* `Refresh()`
aufgerufen wird, ist Sache eines künftigen Aufrufers/Timers, `FileWindow`
selbst hat keinen Hintergrund-Thread).

`Refresh()` fasst das zuletzt per `SetWindow()` gelesene Fenster bei
`SizeChanged`/`Rotated` bewusst nicht an (kein technischer Zwang mehr dazu,
da der Puffer ein reiner App-eigener `std::vector` ist, nicht an ein
OS-Objekt gebunden) – ein Aufrufer kann den (dann veralteten) Inhalt also
weiter anzeigen, bis er selbst per `SetWindow()` weiterspringt. Bei
`Rotated` liefert `FileWindow::RotatedFromPath()` zusätzlich den Pfad, unter
dem die *vorherige* Datei jetzt zu finden ist (per
`GetFinalPathNameByHandleW` auf dem alten Handle ermittelt, bevor es
geschlossen wird – verfügbar seit Windows Vista, funktioniert also auch auf
dem Windows-7-Ziel aus Abschnitt 7). Das funktioniert zuverlässig bei
Rename-basierter Rotation; bei echtem Löschen (kein Rename) liefert es einen
leeren String. `FileWindow` nutzt das nur zur Information – es reagiert
selbst nicht darauf.

**Noch offen (spätere, eigenständige Schritte):**
- Der Zeilen-Offset-Index (siehe oben).
- Eine Handler-Klasse, die `Refresh()` zyklisch aufruft und
  Automatik-/Manuell-Modus der GUI bedient (Statusanzeige bei Shrink
  außerhalb des sichtbaren Bereichs, Reaktion auf Rotation).
- **Rotation per Rename "folgen":** die Möglichkeit, dass der Nutzer nach
  einer Rotation aktiv entscheidet, weiter die *alte* (jetzt unter
  `RotatedFromPath()` liegende) Datei zu beobachten, statt automatisch zur
  neuen zu wechseln – z.B. über eine zweite `FileWindow`-Instanz auf diesem
  Pfad. Baustein (`RotatedFromPath()`) ist vorhanden, das Feature selbst
  (UI/Handler-Verhalten) ist es noch nicht.

**Verbindliche Regel – Datei-Offsets sind immer 64-Bit, unabhängig von der
Zielarchitektur:** Zu überwachende Dateien können >2GB bzw. >4GB groß werden.
Die Win32-API unterstützt große Dateien bereits seit Langem unabhängig von
der Prozessbreite (`SetFilePointerEx`, `GetFileSizeEx`, `ReadFile` mit
`OVERLAPPED::Offset/OffsetHigh` arbeiten intern mit 64-Bit-Offsets, auch im
32-Bit-Prozess) – das Datei-Fenster-Design selbst ist also nicht das
Problem. Das Risiko liegt in eigenem Code: `size_t` ist auf x86 nur 32 Bit,
und `long`/`DWORD` sind unter Windows *auf beiden Architekturen* nur 32 Bit
(LLP64-Modell) – jede dieser Typen würde einen Offset >4GB stillschweigend
kappen, ohne Compile-Fehler, und sich erst als falsch positionierter
Suchtreffer bemerkbar machen. Deshalb: **jeder Datei-Offset, jeder
Zeilen-Index-Eintrag und jede Suchtreffer-Position wird als `std::int64_t`
geführt**, nie als `size_t`, `long` oder `DWORD` – konsequent auf x86 und
x64 gleichermaßen. Die Fenster-*Länge* selbst (wie viele Bytes gelesen
werden) bleibt bewusst `size_t`/`DWORD`-groß, da sie immer klein/
viewport-groß ist – die Regel betrifft Positionen, nicht Längen.

## 7. 32-Bit-Build für Windows 7

**Entscheidung:** Zusätzlich zum 64-Bit-Build (moderne Windows-Baseline) gibt
es einen 32-Bit-Build (`x86-win7`/`x86-win7-release` Presets), der explizit
Windows 7 SP1 als Mindest-Zielsystem hat – es besteht realer Bedarf für
dieses Zielsystem.

**Warum diese zwei konkreten Maßnahmen nötig sind:**
- `_WIN32_WINNT`/`WINVER` wird für diesen Build auf `0x0601` (Windows 7)
  gesetzt (`AVTAIL_MIN_WINDOWS_VERSION` Cache-Variable, siehe
  `CMakeLists.txt`). Ohne das geben die Windows-SDK-Header stillschweigend
  auch neuere APIs frei; der Code kompiliert und linkt anstandslos, stürzt
  auf echtem Windows 7 aber zur Laufzeit mit "Entry Point Not Found" ab. Mit
  gesetzter Version wird die Verwendung einer zu neuen API stattdessen ein
  **Compile-Fehler** – der Fehler verschiebt sich dahin, wo er beim Entwickeln
  sofort auffällt, statt beim Anwender.
- Der Linker bekommt für diesen Build explizit `/SUBSYSTEM:WINDOWS,6.01`
  mitgegeben, damit der PE-Header keine höhere Mindest-OS-Version als
  Windows 7 einträgt – sonst kann Windows 7 die EXE beim Start ablehnen,
  selbst wenn der Code selbst kompatibel wäre.
- Der 64-Bit-Build bleibt unabhängig davon auf einer aktuellen
  Windows-Baseline (`0x0A00`), da er nie auf Windows 7 laufen muss – die
  Einschränkung gilt nur für den x86-Build, deshalb ist
  `AVTAIL_MIN_WINDOWS_VERSION` eine Preset-Variable und kein globaler Wert.

## 8. Lange Pfade: konsequent `\\?\`-Notation statt MAX_PATH

**Entscheidung:** Jeder Dateipfad wird vor dem Öffnen (`CreateFileW` & Co.)
über eine einzige, zentrale Hilfsfunktion in die erweiterte Pfad-Notation
(`\\?\...`, bis zu 32.767 Zeichen) überführt – nicht ad-hoc an einzelnen
Aufrufstellen.

**Warum:** Das klassische `MAX_PATH`-Limit (260 Zeichen) ist unter Windows
weiterhin real, und Log-/Textdateien liegen erfahrungsgemäß gerne in tief
verschachtelten Verzeichnisstrukturen (Build-Server, Deployment-Pfade). Ein
Tail-Tool, das genau solche Dateien überwachen soll, darf daran nicht
scheitern.

**Verworfene Alternative – `longPathAware`-Manifest-Opt-in (Windows 10
1607+):** Der modernere Weg, MAX_PATH transparent zu umgehen, ohne den
`\\?\`-Präfix selbst zu handhaben. Verworfen, weil er (a) zusätzlich eine
systemweite Registry-Policy voraussetzt, die nicht garantiert aktiv ist, und
(b) auf Windows 7 – einem expliziten Zielsystem, siehe Abschnitt 7 – gar
nicht existiert. Der `\\?\`-Präfix ist seit Windows XP/2000 verfügbar und
funktioniert dadurch identisch auf beiden Zielarchitekturen.

**Wichtige Stolperfallen für die Implementierung (zentrale Hilfsfunktion
muss das kapseln):**
- Der `\\?\`-Präfix funktioniert **nur mit den Unicode-(`W`)-Varianten** der
  Win32-Datei-APIs – das ist bereits durch `UNICODE`/`_UNICODE` in
  `CMakeLists.txt` sichergestellt, da TCHAR-Makros dadurch auf die
  `W`-Funktionen auflösen.
- Ein `\\?\`-Pfad wird von Windows **nicht mehr normalisiert** – er muss
  bereits vollständig aufgelöst und absolut sein (keine `.`/`..`-Segmente,
  keine Vorwärtsslashes). Vor dem Präfigieren ist daher immer erst
  `GetFullPathNameW` aufzurufen.
- **UNC-Pfade** (`\\server\share\...`) brauchen eine andere Präfix-Form:
  `\\?\UNC\server\share\...`, nicht einfach `\\?\` vor den Original-Pfad
  gesetzt.
- Ein bereits `\\?\`-präfigierter Pfad (z.B. aus einer Konfigurationsdatei)
  darf nicht doppelt präfigiert werden.

## 9. Anwendungs-Manifest: Common-Controls-v6 + DPI-Awareness (Per-Monitor-V2)

**Entscheidung:** Ein einziges eingebettetes Manifest (`resources/app.manifest`,
per `resources/AVTail.rc` als `RT_MANIFEST`-Ressource ID 1 eingebettet, kein
externes `.exe.manifest`) für beide Architekturen, mit:
- Common-Controls-v6-Abhängigkeit (themed Controls statt Windows-Classic-Look)
- DPI-Awareness gestaffelt: `dpiAwareness` (2016er Schema) fordert
  `PerMonitorV2 System` an; Windows 10 1607+ liest das und wählt
  Per-Monitor-V2. Windows 7/8/8.1 kennen dieses Schema-Element nicht,
  ignorieren es und fallen auf das ältere `dpiAware`-Element (2005er Schema,
  System DPI Aware) zurück – das Maximum, das Windows 7 überhaupt
  unterstützt. **Beide Elemente müssen als direkte Kinder eines einzigen
  `<asmv3:windowsSettings>`-Blocks stehen** (je mit eigenem `xmlns` an sich
  selbst) – zwei separate `windowsSettings`-Blöcke (einer pro Namespace)
  sind zwar laut XML-Namespace-Spezifikation äquivalent, werden aber von
  Windows' Manifest-Parser nicht zuverlässig verarbeitet. Zusätzlich trägt
  die `.rc`-Datei eine explizite `LANGUAGE LANG_NEUTRAL, SUBLANG_NEUTRAL`
  Direktive, damit die Ressource nicht an die Locale der Build-Maschine
  gebunden wird.
- Zusätzlich, redundant zum Manifest: ein Laufzeit-Fallback in `main.cpp`
  (`EnablePerMonitorV2DpiAwareness`), der `SetProcessDpiAwarenessContext`
  **dynamisch per `GetProcAddress`** lädt und aufruft (nicht direkt
  aufgerufen, da die Funktion und `DPI_AWARENESS_CONTEXT` in den
  Windows-SDK-Headern hinter einem `_WIN32_WINNT`-Guard stehen, den der
  x86/Windows-7-Build nicht erfüllt – siehe Abschnitt 7). Auf Windows 7
  liefert `GetProcAddress` schlicht `nullptr` (Funktion existiert dort nicht),
  der Aufruf wird dann übersprungen.

**Warum Per-Monitor-V2 trotz Mehraufwand statt einheitlich "System DPI
Aware":** Ursprünglich als offene Frage zurückgestellt (einheitlicher
Code-Pfad wäre laut Coding-Leitlinien die naheliegendere Wahl). Bewusste
Ausnahme davon, nach Abwägung durch den Projektverantwortlichen: AVTail läuft
überwiegend auf modernen Systemen, und gerade im Zielsetup sind
Mehr-Monitor-Umgebungen mit gemischter DPI üblich. Unscharfe Textdarstellung
soll vermieden werden, weil die eigentliche "Textarbeit" mit dem Tool in
langen Sitzungen ohnehin anstrengend genug ist. Die Mehrarbeit fiel in der
Umsetzung kleiner aus als befürchtet: Die Fallback-Kette im Manifest braucht
keine C++-Verzweigung nach Architektur – nur eine (auf Windows 7 wirkungslose)
`WM_DPICHANGED`-Behandlung, die das Fenster bei Monitorwechsel neu positioniert
(Schriftgrößen-/Layout-Neuberechnung folgt erst mit dem echten Text-Control).

**Wichtiger, unvollständig aufgelöster Befund:** Trotz mehrfach verifiziertem,
zur offiziellen Microsoft-Referenz identischem Manifest-Inhalt (Ressourcen-ID
1, Typ `RT_MANIFEST`=24, sprachneutral, nicht durch CMakes Post-Link-Schritt
verändert) ließ sich die tatsächliche Wirkung zur Laufzeit in dieser
Entwicklungsumgebung **nicht zweifelsfrei bestätigen**: Der Windows
Task-Manager zeigt für `AVTail.exe` unter "DPI-Bewusstsein" den Wert "Nicht
bekannt" statt einer der bekannten Kategorien (System/Pro-Monitor/Pro-Monitor
(v2)), obwohl derselbe Task-Manager diese Kategorien für andere Prozesse
korrekt anzeigt. Eigene automatisierte Prüfungen per P/Invoke
(`GetWindowDpiAwarenessContext`/`AreDpiAwarenessContextsEqual`) lieferten
zudem in sich widersprüchliche/unzuverlässige Ergebnisse (u.a. ein Testfenster
eines Wegwerf-Diagnoseprogramms, dessen Titel nachweislich korrekt im Binary
kodiert war, erschien trotzdem sichtbar nur als einzelnes Zeichen) – ein
Hinweis auf Eigenheiten dieser Automatisierungsumgebung, nicht notwendigerweise
auf einen Fehler in AVTail selbst. Der reale Funktionstest (sichtbare Schärfe
beim Ziehen zwischen zwei Monitoren mit unterschiedlicher DPI) war auf der
vorhandenen Ein-Monitor-Testmaschine ohnehin nicht durchführbar. Die
Laufzeit-Fallback-Lösung (siehe oben) wurde deshalb bewusst als zweite,
unabhängige Absicherung ergänzt, statt sich allein auf das (plausibel
korrekte, aber nicht abschließend verifizierte) Manifest zu verlassen.
**Bestätigt nach Einbau des Laufzeit-Fallbacks:** Der Task-Manager zeigt für
`AVTail.exe` jetzt korrekt "Pro Monitor (v2)" an. Der Laufzeit-Fallback war
also nicht nur vorsorgliche Doppelung, sondern hat den tatsächlichen
Unterschied gemacht – das Manifest allein hat auf diesem System nachweislich
NICHT gereicht, aus einem bis heute ungeklärten Grund (siehe oben: byte-genau
korrekter, mehrfach verifizierter Manifest-Inhalt). Für AVTail bedeutet das:
**der Laufzeit-Aufruf ist die tragende Absicherung, das Manifest bleibt
zusätzlich bestehen** (schadet nicht, hilft ggf. auf Systemen/Startpfaden, bei
denen aus anderen Gründen kein Fenster-Handle für den Laufzeit-Aufruf-Zeitpunkt
zur Verfügung steht, und ist ohnehin die von Microsoft dokumentierte Methode
erster Wahl). **Weiterhin offen:** warum das Manifest allein nicht griff, und
ein echter Mehr-Monitor-Test mit gemischter DPI, sobald Hardware dafür
verfügbar ist.

## 10. Diagnose-Logging in eine eigene Logdatei

**Entscheidung:** AVTail kann optional in eine eigene Logdatei schreiben
(`avtail::log`, `src/Logging.h/.cpp`). Zweck: Fehleranalyse auf
Produktivsystemen ohne Debugger-Zugriff, wenn sich ein Problem in der
Entwicklungsumgebung nicht reproduzieren lässt.

**Level (zunehmend verbos):** `ERR` (Fehler), `WRN` (Warnung), `INF` (Info),
`DBG` (Debugmeldung), `TRC` (Tracing – Methoden-Ein-/Ausprung), `VBS`
(Verbose – Zusatzmeldungen, die nicht in DBG passen). Ein konfigurierter
Mindest-Level lässt nur Meldungen bis zu dieser Verbositätsstufe durch.

**Zeilenformat (Pipe-getrennt):**
`yyyy-MM-dd HH:mm:ss,fff | LEVEL | Thread-Nummer | Klasse | Methode | Text`,
z.B. `2026-09-13 14:32:07,123 | INF | 12345 | FileWindow | Open | Datei
geöffnet`. Klasse/Methode werden automatisch aus `__FUNCTION__` am Aufrufort
gewonnen (`AVTAIL_LOG_*`-Makros) – kein manuelles, tippfehler- und
rename-anfälliges Mitführen von Klasse/Methode-Strings pro Aufruf.

**TRC-Scope-Helfer:** `AVTAIL_LOG_TRC_SCOPE()` am Methodenanfang loggt
Eintritt sofort und Austritt automatisch beim Verlassen des Scopes (RAII) –
auch bei frühem `return` oder einer Exception, damit Eintritt/Austritt nicht
auseinanderlaufen können.

**Persistenz:** `ERR`/`WRN` werden sofort per `FlushFileBuffers` auf die
Platte durchgeschrieben, die übrigen Level bleiben im schnelleren,
OS-gepufferten Modus. Anders als bei Abschnitt 6 (Zugriff auf fremde,
überwachte Dateien) geht es hier nicht um Rücksicht auf einen fremden
Schreiber, sondern um Persistenz bei einem Absturz/Hang von AVTail selbst –
deshalb der bewusst andere Trade-off (Durchschreiben statt reinem
Lesezugriff ohne Sperren).

**Umsetzungsstand:** Das Modul (Level-Filterung, Zeilenformat,
Thread-Sicherheit, TRC-Scope-Helfer) ist implementiert und per Smoke-Test
(`src/SmokeTests.cpp`, über `AVTailSmokeTests.exe`/`ctest`) verifiziert.
**Noch offen:** die eigentliche Aktivierung – ob/wohin geloggt wird, ist
aktuell nirgends fest verdrahtet und wird erst über eine spätere
Konfigurations- und/oder Kommandozeilenparameter-Anbindung eingeschaltet.

## 11. FileWatchHandler: Hintergrund-Thread über FileWindow

**Entscheidung:** `avtail::FileWatchHandler` (`src/FileWatchHandler.h/.cpp`)
überwacht eine Zieldatei auf einem **echten eigenen Hintergrund-Thread**
(nicht vom Client per Timer/Nachrichtenschleife angestoßen), zyklisch alle
`pollInterval` (Standard 100ms, Konstruktor-Parameter). Der Client greift nie
direkt auf `FileWindow` zu – das ist explizit nicht thread-sicher (siehe
Abschnitt 6); `FileWatchHandler` ist die Schicht, die das für einen
Hintergrund-Thread sicher macht, während Client-Threads lesend zugreifen.

**Warum ein echter Thread statt client-getriebenem Tick():** Bewusst
entschieden, damit die Datei-Überwachung unabhängig von einer ggf.
blockierten GUI-Nachrichtenschleife weiterläuft – genau das Szenario, das
vermieden werden sollte. Konsequenz: der Event-Callback feuert auf
`FileWatchHandler`s eigenem Thread, nie auf dem des Aufrufers.
`FileWatchHandler` kennt keine Win32-GUI-Spezifika (kein `HWND`, keine
Nachrichtenschleife) – Marshalling auf den UI-Thread (z.B. `PostMessage`) ist
Sache des Clients.

**Unveränderliche Snapshots statt mutierbarem Puffer:**
`std::shared_ptr<const FileWindowSnapshot>` statt eines Zeigers in einen
Puffer, den der Hintergrund-Thread jederzeit überschreiben könnte. Löst
strukturell: ein Client, der einen Snapshot hält (z.B. für die Anzeige),
behält ihn automatisch gültig, solange er ihn nicht durch einen neueren
ersetzt – kein eigener "Freeze"-Zustand, kein manuelles doppeltes Puffern
im Handler nötig.

**Zwei `FileWindow`-Instanzen:** eine "Verfolgungs"-Instanz, die jeden Zyklus
ans Dateiende gehalten wird (`FollowSnapshot()` – für Auto-Modus-Anzeige und
künftig Streaming-Filterung), und eine "Anzeige"-Instanz, die nur bei
explizitem `RequestDisplayWindow()` bewegt wird (manueller Modus,
`DisplaySnapshot()`). Beide werden ausschließlich vom Hintergrund-Thread
berührt. So verliert die Verfolgung nie den Anschluss ans Dateiende, während
der Nutzer manuell woanders schaut, und umgekehrt.

**Events (`FileChangeKind`):** `Loaded` (erster Read nach `Start()`),
`Unchanged` (**Alive-Beacon** – feuert jeden Zyklus ohne Änderung; ohne das
kann ein Client "keine Änderung" nicht von "Hintergrund-Thread reagiert
nicht mehr" unterscheiden), `Appended`, `TruncatedInPlace`, `Rotated`,
`Deleted` (entprellt über mehrere Zyklen, siehe unten), `Overload` (siehe
unten). `Appended` trägt `rapidGrowth`, `Rotated` trägt `rotatedFromPath`
(aus `FileWindow::RotatedFromPath()`, Abschnitt 6).

**Rapides Wachstum – keine Lücke für künftige Filterung:** Wächst die Datei
innerhalb eines Zyklus um mehr als `followWindowSize`, wird der komplette
neue Bereich in fenstergroßen Häppchen nachgelesen und für jeden Häppchen
ein eigenes `Appended`-Event (`rapidGrowth = true`) gefeuert – lückenlos, in
Schreibreihenfolge, damit eine künftige Filter-/Suchkomponente jedes Byte
sieht. Nur der letzte (ggf. kürzere) Häppchen wird anschließend durch einen
zusätzlichen Lesevorgang zu einem sauberen, anzeigegroßen Fenster ergänzt.

**Overload-Status:** Kann ein solcher Aufhol-Vorgang nicht innerhalb einer
Zykluszeit abgeschlossen werden, wird er **zeitbasiert** (nicht
Häppchen-Zahl-basiert) abgebrochen – der aktuelle Stand wird nicht verworfen,
sondern der nächste Zyklus setzt exakt dort fort (`Refresh()` meldet für eine
Dateigröße, die es schon kennt, nur `Unchanged`, nicht erneut `SizeChanged` –
`FileWatchHandler` prüft deshalb bei `Unchanged` zusätzlich selbst, ob noch
ein Rückstand offen ist, statt sich allein auf den `Refresh()`-Rückgabewert
zu verlassen). `IsOverloaded()` bleibt `true`, bis der Rückstand vollständig
aufgeholt ist. Begründung (Projektverantwortlicher): ein einzelner Zyklus,
der beliebig lange läuft, ist entweder ein insgesamt ausgelastetes System
oder eine zu knapp gewählte Zykluszeit – in beiden Fällen soll der Zyklus
enden, nicht blockieren.

**Fehlerbehandlung im Thread:** Jede Zyklus-Iteration steht in einem
`try`/`catch(...)` – eine Exception, die aus der Einstiegsfunktion eines
`std::thread` entkommt, ruft `std::terminate()` und reißt den *gesamten*
Prozess mit, nicht nur diesen Thread. Ein Fehler im Client-Callback oder eine
`bad_alloc` beim Snapshot-Kopieren darf AVTail nicht abschießen; im Fangfall
wird `AVTAIL_LOG_ERR(...)` gerufen (Abschnitt 10) und weitergemacht.

**Umsetzungsstand:** Implementiert und per Smoke-Test verifiziert
(`src/SmokeTests.cpp`, `RunFileWatchHandlerSmokeTest`), inklusive
Alive-Beacon, gap-freiem rapidem Wachstum mit Byte-für-Byte-Rekonstruktion,
In-Place-Shrink (erneut mit Gegentest, dass der Schreiber nicht behindert
wird), Rename-Rotation samt `rotatedFromPath`, entprellter `Deleted`-Erkennung
und manuellem Anzeigefenster unabhängig vom Verfolgungspuffer.
**Ausnahme:** Der Overload-Test ist – anders als alle übrigen Tests in dieser
Datei – **nicht deterministisch**: er verlässt sich auf echtes
Wand-Uhr-Timing (dass sehr viele Häppchen-Lesevorgänge nicht innerhalb eines
sehr kurzen Zyklus-Intervalls fertig werden), nicht nur auf Programmlogik.
Großzügig bemessen (winziges Intervall, hohe Häppchen-Zahl), damit er auf
praktisch jeder realistischen Maschine zuverlässig auslöst, aber auf
ungewöhnlicher Hardware oder unter starker Systemlast grundsätzlich anders
ausfallen könnte.

**Noch offen (spätere, eigenständige Schritte – geplante Manager-Klasse
oberhalb von `FileWatchHandler`):**
- Zyklus-Aufruf ist vorhanden, aber niemand aktiviert `FileWatchHandler` in
  der echten Anwendung – wie bei Logging (Abschnitt 10) bewusst noch nicht
  verdrahtet, solange es keine GUI/Manager-Schicht gibt, die es konsumiert.
- **Byte→Textzeilen-Konvertierung** (Zeichenkodierung, Zeilenende-Erkennung):
  `FileWatchHandler` liefert rohe Bytes, keine Zeilen – das ist Sache der
  Manager-Klasse.
- **Filterung/Suche:** künftiger Konsument des Event-Stroms, bewusst nicht
  Teil von `FileWatchHandler` selbst.
- **Rotation per Rename tatsächlich folgen** (nicht nur `rotatedFromPath`
  kennen, sondern dem Nutzer erlauben, aktiv bei der alten Datei zu
  bleiben) – Baustein vorhanden (Abschnitt 6), Feature selbst noch nicht.
