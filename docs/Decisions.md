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

**Entscheidung:** PCRE2 (statisch gelinkt), Ziel-Target `PCRE2::16BIT` (mit
`PCRE2_UTF`, also echtes UTF-16 inkl. Surrogatpaar-Behandlung).

**Warum:** Für Phase v2 sind komplexe Filterbeziehungen geplant (ein Treffer
löst die Anwendung weiterer Ausdrücke auf Folgezeilen aus, bedingt durch
Start-/Endebedingungen). Dafür werden ggf. Backreferences und Lookaround
gebraucht – Features, die `std::regex` zwar teilweise, aber inkonsistent und
langsam unterstützt.

**Korrektur gegenüber der ursprünglichen Entscheidung (Text-Highlighting-
Session):** Ursprünglich war hier `PCRE2::8BIT` vorgesehen, mit der Annahme
"AVTail verarbeitet einfache Text-/UTF-8-Dateien zeilenweise, sucht nicht
direkt auf UTF-16/UTF-32-Codepoints". Das war eine Fehleinschätzung: Sowohl
das Text-Highlighting als auch die für v2 geplante Volltext-Filterung suchen
nicht auf rohen Datei-Bytes, sondern auf dem bereits von `TextDecoder` nach
UTF-16 dekodierten Zeilentext (`std::wstring`, Abschnitt 12, "Interne
Text-Repräsentation") – das ist die einzige Text-Repräsentation, mit der
diese Schichten überhaupt arbeiten. PCRE2 wird dafür wie jede andere native
Bibliothek in **drei eigenständigen, unabhängig gebauten Zielbreiten**
ausgeliefert (8-, 16-, 32-Bit-Code-Units – kein Aufsatz auf eine gemeinsame
Bibliothek, sondern derselbe Quellcode dreimal mit unterschiedlicher
`PCRE2_CODE_UNIT_WIDTH` übersetzt); `PCRE2::16BIT` passt darin exakt auf
`wchar_t` unter Windows und matcht direkt auf dem dekodierten Zeilentext –
ohne die in Abschnitt 12 als "zurückgestellt" vermerkte Byte→UTF16-
Offset-Umrechnung, die mit `PCRE2::8BIT` nötig gewesen wäre (inkl. deren
Sonderfällen bei Surrogatpaaren). `PCRE2::8BIT` wird im Projekt an keiner
Stelle mehr gebraucht (auch nicht in `TestDataGenerator`, das ohnehin keine
PCRE2-Abhängigkeit hat) und wurde ersatzlos verworfen, statt beide
Zielbreiten parallel zu pflegen.

**Verworfene Alternativen:**
- **`std::regex`:** keine zusätzliche Abhängigkeit, aber bekannt langsam und
  ohne Lookaround-Unterstützung – ungeeignet für v2.
- **RE2:** garantiert lineare Laufzeit (kein Backtracking-Risiko), unterstützt
  aber ebenfalls keine Backreferences/Lookaround – schließt v2 aus.
- **Rust `fancy-regex`/`pcre2`-Crate:** wäre im Rust-Szenario die Wahl gewesen
  (siehe Abschnitt 1) – mit dem Sprachwechsel entfallen.
- **`PCRE2::8BIT` (ursprüngliche Wahl):** siehe Korrektur oben – hätte für
  jede Match-Operation ein Re-Encoding UTF-16→UTF-8 sowie eine
  Offset-Rückrechnung UTF-8-Byte→UTF-16-Codeunit gebraucht, ohne dafür einen
  Gegenwert zu bieten.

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
- **Rotation per Rename "folgen":** Policy-Entscheidung gefallen (siehe
  Abschnitt 12) – AVTail folgt einer Rotation standardmäßig automatisch zur
  neuen Datei, im Automatik-Modus zwingend. Nur wenn der Nutzer gerade
  manuell einen anderen Teil der Datei inspiziert (manuelles Anzeigefenster
  aktiv), soll ihm die Möglichkeit angeboten werden, die *alte* (jetzt unter
  `RotatedFromPath()` liegende) Datei stattdessen unter gleichem Namen in
  einem neuen Tab zu öffnen – über eine zweite `FileWindow`/
  `FileWatchHandler`/`FileViewManager`-Instanz auf diesem Pfad. Baustein
  (`RotatedFromPath()`) ist vorhanden, das Feature selbst (Tab-UI, Angebot an
  den Nutzer) ist es noch nicht – hängt an der noch nicht existierenden
  Tab-Verwaltung der GUI-Schicht.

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
- `_WIN32_WINNT` wirkt nur auf AVTails eigenen Code, nicht auf vorkompilierte
  Bibliotheken. Seit MSVC 14.50 (Visual Studio 2026) unterstützt die
  statische STL Windows 7 nicht mehr: `libcpmt.lib(xtime.obj)` – über
  `std::chrono::steady_clock`, also auch `std::condition_variable::wait_for` –
  importiert `GetSystemTimePreciseAsFileTime` (Windows 8+) direkt. Der
  x86-Build definiert diesen Import-Eintrag deshalb selbst
  (`src/Common/Win7Compat.cpp`, `Win7CompatImports_x86.asm`): Er zeigt auf
  eine Funktion, die die API zur Laufzeit sucht und unter Windows 7
  `GetSystemTimeAsFileTime` nimmt. Verworfen: `steady_clock` im eigenen Code
  meiden (die STL nutzt ihn intern weiter) und das ältere Toolset 14.44 für
  x86 (zweites Toolset, auch für die vcpkg-Bibliotheken).
  `cmake/CheckWin7Imports.cmake` prüft nach jedem Linken, dass `AVTail.exe`
  keine bekannten Windows-8+-Importe hat und die Subsystem-Version 6.01
  nicht überschreitet.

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

### Englische Meldungen, Staffelung, Datenschutz (2026-11-28)

**Entscheidung:** Logmeldungen sind ab jetzt durchgängig englisch (auch
die bestehenden wurden übersetzt), Code-Kommentare bleiben wie sie sind.
Begründung: Das Log wird ggf. weitergegeben und maschinell durchsucht; die
Oberfläche ist ebenfalls englisch. Welche Meldung auf welches Level
gehört, legt `requirements/[08] Diagnose-Logging.md` („Inhalt der
Meldungen“) fest. Dateiinhalte werden auf keinem Level geloggt
(Festlegung des Projektverantwortlichen) – das Log darf weitergegeben
werden, ohne fremde Daten aus den angezeigten Dateien mitzunehmen.

**Nur das eigene Logging (Festlegung des Projektverantwortlichen):** Keine
Diagnose über `OutputDebugStringW`/`OutputDebugStringA`, `_RPT*`/
`_CrtDbgReport` o.ä. – auf dem Zielsystem liest niemand einen Debugger
mit. Die bisherigen `OutputDebugStringW`-Ausgaben (Filterstatus,
Zeilenlänge, „manual navigation stalled“ in `FileTab`) sind
Logmeldungen geworden.

**Abgedeckte Bereiche:** Start (Kopfzeilen, Umgebung: Windows-Version/
WOW64, Sprache, Codepages, DPI, Monitore, Arbeitsverzeichnis, Argumente),
Konfigurationssätze (geladen, Auswahl je Datei mit Begründung, Änderungen),
Öffnen (Suche/Glob, Rückfragen, Fehler mit Win32-Text), Kodierung (mit
Begründung: BOM, gültiges UTF-8, Fallback, Konfiguration), Dateibeobachtung
(Anhängen, Truncate, In-Place-Rewrite, Rotation, Zugriffsverlust,
Überlast, manueller Modus), Filter (Start mit Modus und Ausdrücken, Tail,
Pause/Fortsetzen/Stopp, Abschluss mit Treffern/Offset/Dauer, volle
Ergebnisliste), Highlighting/Favoriten, Fast Open, Registry-Schreibfehler
und Migration, Programmende mit Exit-Code. Hilfsfunktionen für
einheitliche Texte liegen in `src/Common/LogText.h` (Win32-Fehlertext
bevorzugt englisch, Bytes, Dauer, Tab-Kennung).

**Tab-Kennung:** Jeder Tab bekommt beim Anlegen eine fortlaufende Nummer
(`[tab N] `), die `FileTab` an `FileViewManager`, `FileWatchHandler` und
`LineFilterEngine` weitergibt – so lassen sich Meldungen der Hintergrund-
Threads einer Ansicht zuordnen, auch wenn dieselbe Datei zweimal offen ist.

**`IsEnabled` ohne Mutex:** Das wirksame Level steht in einem
`std::atomic<int>` (-1 = kein Log offen). Damit kosten die Logstellen in
Schleifen bei abgeschaltetem Level nur einen atomaren Ladevorgang.

**Absturzbericht (Festlegung des Projektverantwortlichen: Logzeile +
Minidump):** `src/AVTail/CrashHandler.cpp` wird nur bei aktivem Logging
installiert (`SetUnhandledExceptionFilter`, `std::set_terminate`,
`_set_purecall_handler`, `_set_invalid_parameter_handler`). Im Fehlerfall
schreibt ein eigener Thread (Platz auch bei Stack-Überlauf) eine ERR-Zeile
– Ausnahme, Code, `Modul+Offset`, bei Zugriffsverletzung die Adresse – und
`AVTail-<PID>-<Datum>-<Zeit>.dmp` neben die Logdatei. Danach geht die
Ausnahme an Windows weiter (`EXCEPTION_CONTINUE_SEARCH`, WER wie bisher).
`dbghelp.dll` wird schon bei der Installation geladen (System32, auf
Windows 7 ohne KB2533623 über den normalen Suchpfad). Dumptyp:
`MiniDumpNormal | WithThreadInfo | WithUnloadedModules` – Stacks, Threads,
Module, kein Heap (x64 ca. 60 KB, x86 ca. 40 KB). **Datenschutz:** Auch
ohne Heap können Stacks Bruchstücke angezeigter Dateien enthalten; der
Dump entsteht nur nach einem Absturz und muss vor der Weitergabe bewusst
beigelegt werden. **Grenzen:** `std::set_terminate` gilt in der MSVC-CRT
je Thread (hier: Hauptthread; in Hintergrund-Threads landet eine
unbehandelte C++-Ausnahme über den Filter als „C++ exception“).
Fail-Fast-Abbrüche (`__fastfail`, CFG-Verletzung, `/GS`-Überlauf,
0xC0000409) umgehen jeden Filter – dafür bleibt nur der WER-Bericht.

**Zustand auf Anforderung:** Help → Write Diagnostic State to Log
(`ID_HELP_DIAGNOSTIC_STATE`) schreibt per `WriteAlways` Fenster (Größe,
Position, DPI, Reiterposition), je Tab den Zustand (`FileTab::
DiagnosticState`: Pfad, Größe, Konfigurationssatz, Kodierung, Folgemodus,
Filter), alle Konfigurationssätze, Historien-/Fast-Open-Zahlen,
Öffnen-Einstellungen sowie Speicher, Handles, GDI- und USER-Objekte. Der
Eintrag ist ausgegraut, solange kein Log offen ist.

**Verifikation (2026-11-28):** x64 und x86 gebaut, Smoke-Tests grün.
Echte Instanz mit `--log-level=Vbs`: Anhängen, Truncate und Rotation
erscheinen als VBS/INF mit Tab-Kennung, der Zustandsbefehl und das
Programmende werden geschrieben. Absturz per Remote-Thread auf
`ntdll!strlen(1)` (x64 und x86): ERR-Zeile und Dump entstehen. (Ein
Remote-Thread mit Startadresse 0 eignet sich nicht als Test – CFG
beendet den Prozess per Fail-Fast.)

### Aktivierung über Kommandozeile und Registry ([13], 2026-11-22)

**Einschalten:** `main.cpp` wertet die Kommandozeile aus
(`src/Common/CommandLine.*`) und startet das Logging ganz am Anfang, vor
dem Hauptfenster (`src/AVTail/Startup.*`) – so landen auch Meldungen beim
Laden der Konfiguration im Log. Die Werte kommen einzeln aus Kommandozeile,
Registry (`HKCU\Software\Aargenveldt\AVTail\Logging`) oder Standard, in
dieser Reihenfolge (`log::ResolveConfig()`, `src/Common/LogConfig.*`). Eine
ungültige Angabe auf der Kommandozeile zählt als nicht angegeben (dann gilt
der Registry-Wert); `--no-log` schlägt alles. Ungültige Registry-Werte, die
tatsächlich zum Tragen kommen, schreibt AVTail als Warnung ins Log.

**Zeilenformat, ab jetzt mit Prozess-Id:**
`yyyy-MM-dd HH:mm:ss,fff | LEVEL | PID | TID | Klasse | Methode | Text`.
Beim Start schreibt `log::WriteAlways()` unabhängig vom Level eine
Kopfzeile (Version, Plattform, PID, Quelle der Aktivierung), die
Einstellungen und die Kommandozeile.

**Mehrere Instanzen, eine Datei (Diskussionspunkt aus [13]):** Alle
Instanzen schreiben in dieselbe Datei – ein Log, chronologisch, nach PID
filterbar. Verworfen: eine Datei je Instanz (verstreute Dateien ohne
Aufräumen) und „nur die erste Instanz loggt“ (gerade im Fehlerfall mit
mehreren Instanzen fehlt dann das Log).
- Die Datei ist mit Freigabe für Lesen, Schreiben und Löschen geöffnet.
- Ein benannter Mutex `Local\AVTail.Log.<FNV-1a des Pfads in
  Großbuchstaben>` umschließt jedes Schreiben: ans aktuelle Dateiende
  springen, Größe prüfen, ggf. rotieren, Zeile schreiben. Ein verlassener
  Mutex (`WAIT_ABANDONED`, eine Instanz ist beim Schreiben beendet worden)
  gilt als erhalten.
- **Rotation durch eine andere Instanz:** Danach zeigt das eigene Handle
  auf `AVTail.1.log`, und diese Datei ist voll. Nur in diesem Fall
  vergleicht die Instanz die File-Id ihres Handles mit der unter dem Pfad;
  ist sie verschieden, öffnet sie neu, statt selbst zu rotieren. Die
  Zusatzkosten fallen also nur bei vollem Handle an.
- **Älteste Generation:** wird vor dem Löschen umbenannt
  (`*.del-<PID>-<Ticks>`). Unter Windows 7 blockiert eine gelöschte, aber
  noch von einer anderen Instanz geöffnete Datei sonst ihren Namen.
- **Gescheiterte Rotation** (eine Generation ist ohne `FILE_SHARE_DELETE`
  geöffnet): Die Datei wächst weiter; der nächste Versuch erst nach einem
  Achtel der Maximalgröße (mindestens 64 KB), nicht bei jeder Zeile.
- **0 Generationen:** Die Datei wird an der Grenze geleert; die anderen
  Instanzen schreiben ans neue Ende derselben Datei weiter.
- **Überschreiben beim Start** (`--log-overwrite`, `Overwrite`): nur, wenn
  keine andere Instanz die Datei zum Schreiben offen hat (Probe: Öffnen mit
  Freigabe nur zum Lesen); sonst wird angehängt und das in der Kopfzeile
  vermerkt. Reine Leser (z.B. AVTail, das die eigene Logdatei anzeigt)
  stören nicht.
- Eine einzelne Zeile über der Grenze wird trotzdem geschrieben.

**Nicht öffenbar:** AVTail läuft ohne Logging weiter. Der Hinweis mit Pfad
und Fehlerursache ist eine `MessageBox` mit `MB_TOPMOST` in einem eigenen
Thread – damit nicht-modal gegenüber dem Hauptfenster, und höchstens einmal
je Lauf. Ob stattdessen ein Toast erscheint, wird Konfigurationsoption
(`OpenErrorNotice`, siehe docs/ToDo.md).

**Verifikation:** Smoke-Tests `[CommandLine]`, `[LogConfig]`, `[SharedLog]`.
`[SharedLog]` startet den Testläufer dreimal als Schreiber
(`AVTailSmokeTests.exe --log-writer …`), die gleichzeitig 3×1500 Zeilen mit
32 KB Grenze schreiben; geprüft wird, dass jede Zeile genau einmal und
vollständig vorkommt und keine Datei die Grenze überschreitet. Dazu Rotation
mit wenigen Generationen, 0 Generationen, Überschreiben bei belegter und
freier Datei, nicht öffenbarer Pfad. In der Anwendung (x86) geprüft: zwei
Instanzen in dieselbe Datei, Anlegen fehlender Verzeichnisse, Registry mit
ungültigen Werten, `--no-log`, Hilfe, Meldung zu unbekannten Parametern,
Hinweis bei nicht öffenbarer Datei (im Vordergrund).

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

**Noch offen (spätere, eigenständige Schritte):**
- Zyklus-Aufruf ist vorhanden, aber niemand aktiviert `FileWatchHandler` in
  der echten Anwendung – wie bei Logging (Abschnitt 10) bewusst noch nicht
  verdrahtet, solange es keine GUI gibt, die es konsumiert.
- ~~Byte→Textzeilen-Konvertierung~~ – erledigt, siehe Abschnitt 12
  (`FileViewManager`/`TextDecoder`).
- **Filterung/Suche:** künftiger Konsument des Event-Stroms (Abschnitt 12),
  bewusst nicht Teil von `FileWatchHandler` oder `FileViewManager` selbst.
- **Rotation per Rename tatsächlich folgen:** Policy entschieden (Abschnitt
  12), UI/Tab-Umsetzung noch offen – Baustein (`rotatedFromPath`) vorhanden,
  Feature selbst noch nicht.

## 12. Management-Ebene: `FileViewManager`/`TextDecoder` – Rohbytes zu Text

**Entscheidung:** Oberhalb von `FileWatchHandler` (Abschnitt 11) sitzt
`avtail::FileViewManager` (`src/FileViewManager.h/.cpp`) als dünne
Management-Schicht, die selbst keine Datei-Handles oder Threads besitzt,
sondern ausschließlich `FileWatchHandler`s veröffentlichte Byte-Snapshots
liest und an `avtail::TextDecoder` (`src/TextDecoder.h/.cpp`) weiterreicht.
`FileViewManager` ist die Infrastruktur-Schicht für Clients (typischerweise
die künftige GUI) – ihre Aufgabe ist, Rohbytes in Textzeilen zu überführen;
Such- und Filteroperationen darauf sind bewusst ausgeklammerte, spätere
Schritte (siehe "Noch offen" unten), die auf denselben Bausteinen aufbauen
werden.

### Kodierungserkennung

**Entscheidung:** Ein eigener, von den Follow-/Display-Fenstern
unabhängiger Sondierungs-Lesevorgang der ersten ~4 KB der Datei ab
Datei-Offset 0 (`DetectEncoding()`), da `FileWatchHandler`s Follow-Fenster
bei einer bereits großen Bestandsdatei beim `Start()` auf die *letzten*
`followWindowSize` Bytes positioniert wird (Abschnitt 11) – eine BOM am
echten Dateianfang wäre über `FollowSnapshot()`/`DisplaySnapshot()` sonst
nie sichtbar. Konfigurierbar per `EncodingConfig`:
- **`Mode::Auto`:** BOM prüfen (`FF FE 00 00`/`00 00 FE FF`/`FF FE`/
  `FE FF`/`EF BB BF` → UTF-32LE/BE, UTF-16LE/BE, UTF-8) – **längste Muster
  zuerst**, da die UTF-16LE-BOM ein Byte-Präfix der UTF-32LE-BOM ist; wer
  zuerst das kurze Muster prüft, erkennt jede UTF-32LE-Datei fälschlich als
  UTF-16LE. Ohne BOM: Heuristik (`LooksLikeValidUtf8()` – die Sonde muss
  vollständig als gültiges UTF-8 validieren, eine am Sondenende
  abgeschnittene Mehrbyte-Sequenz zählt nicht als Fehler) → bei Erfolg
  UTF-8, sonst `fallbackEncoding`.
- **`Mode::Static`:** exakt `staticEncoding`, es wird überhaupt nicht in die
  Datei geschaut.

**Echte UTF-16/UTF-32-Unterstützung statt nur Erkennen-und-Fallback:**
bewusste Entscheidung (Projektverantwortlicher), obwohl Abschnitt 2 im
Kontext der PCRE2-Wahl von "einfachen Text-/UTF-8-Dateien" spricht – die
BOM-Signalisierung in der Anforderung war absichtlich und es gibt keinen
Grund, das nicht von Anfang an sauber zu unterstützen, zumal die
Byte→Codeunit-Behandlung ohnehin in einer eigenen, gekapselten Decoder-
Einheit lebt (siehe unten) und dadurch keine Mehrarbeit an anderer Stelle
verursacht.

**Rotation/In-Place-Truncate:** `RedetectEncodingOnRotation()` wird bei
`Rotated` **und** `TruncatedInPlace` aufgerufen – ein In-Place-Truncate
wird für die Kodierungserkennung wie eine Rotation behandelt, weil manche
Logger genau das statt eines Renames als Rotationsstrategie nutzen (siehe
`FileChangeKind::TruncatedInPlace`s eigener Kommentar in Abschnitt 11).
Wird eine BOM gefunden, gilt die neue Kodierung; ohne BOM wird die zuvor
erkannte Kodierung beibehalten – die Heuristik wird bei einer Rotation
bewusst **nicht** erneut versucht, nur beim allerersten `Start()`.

**Laufzeit-Override durch den Nutzer:** `FileViewManager::SetEncodingOverride()`
(feste Kodierung, wie ein nachträglich gesetztes `Mode::Static`, bindend
auch für künftige Rotationen) und `SetEncodingAuto()` (zurück zu `Mode::Auto`,
sofortige Neusondierung). Beide sind asynchron – wie schon
`RequestDisplayWindow()` bei `FileWatchHandler`, angewendet zu Beginn des
nächsten Zyklus auf dem Hintergrund-Thread (siehe unten, Thread-Modell) –
und lösen ein frisches `Loaded`-Event aus: das aktuelle Follow-Fenster wird
komplett neu unter der neuen Kodierung dekodiert und an den Client
geliefert, statt nur künftige Zeilen zu betreffen. Ein Client muss ein
solches Event genauso behandeln wie das ursprüngliche `Loaded` (bisherigen
Zeilenbestand aus dem Follow-Strom verwerfen und neu aufbauen).

### Zeilenende-Erkennung

**Entscheidung:** Konfigurierbarer `LineEndingMode` (`Lf`, `Cr`, `CrAndLf`).
`CrAndLf` ist zugleich der "Automodus" – kein Erkennungsversuch, sondern ein
robuster Default, der CR und LF unabhängig voneinander als Trigger
behandelt. Unabhängig vom Modus wird ein `\r` unmittelbar vor einem
auslösenden `\n` immer aus dem Zeileninhalt entfernt (Windows-CRLF darf nie
als Steuerzeichen im angezeigten Text auftauchen). Im `CrAndLf`-Modus
zusätzlich: ein `\n` unmittelbar nach einem auslösenden `\r` gehört zum
selben Terminator (kein zweiter, leerer Zeilenumbruch) – die CRLF-Klammer
von der anderen Seite betrachtet.

**Kodierungsabhängiges Scannen:** Für UTF-8/Ansi (1 Byte/Codeunit) ist
reines Byte-Scannen nach `0x0A`/`0x0D` sicher (UTF-8-Folgebytes sind immer
`≥ 0x80`). Für UTF-16/UTF-32 wäre das falsch – das einzelne Byte `0x0A`
kann als unteres Byte eines völlig anderen 16-/32-Bit-Codeunits auftauchen.
`FindLineBoundaries()` scannt deshalb in Schritten von `CodeUnitSize(encoding)`
(1/2/4 Byte) und prüft je Encoding/Byte-Reihenfolge das vollständige
Codeunit-Muster für LF/CR.

### Nahtstellen zwischen aufeinanderfolgenden Rohdatenpuffern

**Beobachtung aus dem bestehenden `FileWatchHandler`-Code:** Aufeinander-
folgende Follow-Fenster überlappen nicht "zufällig", sondern nach festem
Muster – ein gewöhnliches (nicht-rapides) Wachstum liefert immer "die
letzten `followWindowSize` Bytes ab neuem Dateiende" (bei kleinem Zuwachs
also fast vollständige Überlappung mit dem vorherigen Fenster), während
Rapid-Growth-Häppchen lückenlos und überlappungsfrei aneinandergereiht sind.

**Lösung – Offset-Buchführung statt naiver Konkatenation:**
`StreamingTextDecoder` führt intern `pendingStartOffset_`/`pendingBytes_`
(den noch nicht zu einer vollständigen Zeile gehörenden Rest) und
rekonziliert jeden `Feed()`-Aufruf anhand des absoluten Datei-Offsets:
- Fenster liegt (teilweise) vor dem erwarteten nächsten Offset →
  Überlappung, nur der wirklich neue Rest wird verarbeitet (deckt den
  Normalfall oben ab).
- Fenster beginnt exakt am erwarteten Offset → Normalfall.
- Fenster beginnt dahinter (Lücke) → sollte laut lückenfreiem
  `FileWatchHandler`-Design nicht vorkommen, wird aber defensiv abgefangen:
  anhängiger Rest wird verworfen (kann ohnehin nie mehr vervollständigt
  werden), Verarbeitung setzt sauber am neuen Offset fort, statt dauerhaft
  fehlausgerichtet zu bleiben.

**Zweistufiges Leftover (Zeile + Codeunit):** Ein Puffer kann nicht nur
mitten in einer Zeile enden, sondern bei Mehrbyte-Kodierungen sogar mitten
in einem Codeunit (z.B. UTF-16 an ungeradem Byte-Offset). `Feed()` richtet
deshalb den Pufferanfang einmalig nach jedem `Reset()` auf eine gültige
Codeunit-Grenze aus (`AlignmentSkip()`) – das schließt auch den Fall ein,
dass ein Fenster noch *vor* dem Ende einer Mehrbyte-BOM beginnt (z.B. ein
Display-Fenster, das auf Datei-Offset 0 springt): auch dann werden die
BOM-Bytes übersprungen statt als Zeileninhalt durchzureichen.

**Follow-Strom vs. Display-Fenster – unterschiedliche Behandlung der
Ränder, bewusst verschieden:**
- **Follow (Live-Tail):** Der Rest nach der letzten vollständigen Zeile
  wird trotzdem angezeigt (`StreamingTextDecoder::PendingLeftover()`,
  `TextLine::isLeftover = true`, `DecodeLineText()` hängt "…" an) – der
  Nutzer soll sehen, was gerade geschrieben wird, auch unvollständig. Erst
  beim nächsten `Feed()` wird er ggf. zur echten Zeile vervollständigt oder
  weiter fortgeschrieben.
- **Display (manuelles Positionieren):** `DecodeWindowedLines()` verwirft
  sowohl das führende Fragment (Fensteranfang ist keine gesicherte
  Zeilengrenze, außer bei `windowStartOffset == contentStartOffset`, also
  dem echten Dateianfang) als auch den Leftover-Rest am Ende komplett –
  ein manuelles Fenster hat keinen "nächsten Aufruf", der beide je
  vervollständigen könnte, also bleibt nur der gesicherte Teil dazwischen
  als Anzeigequelle.

### Interne Text-Repräsentation

**Entscheidung:** Dekodierte Zeilen liegen für die Anzeige immer als
`std::wstring` (UTF-16) vor, unabhängig von der Quellkodierung – das
künftige eigene owner-drawn Textcontrol rendert über die Win32-`W`-APIs
(Abschnitt 1), die ohnehin UTF-16 erwarten. `DecodeLineText()` dekodiert
**on-demand** (nicht eager pro erkannter Zeile): `TextLine` selbst trägt nur
rohe, kopierte Bytes (`fileOffset` + `std::vector<std::byte> bytes`) – klein
genug (eine Logzeile), dass eine eigene Kopie billiger und unproblematischer
ist als eine Referenz auf den ephemeren `FileWindowSnapshot`, aus dem sie
gelesen wurde (eine Referenz würde diesen sonst nur wegen einer einzigen
gehaltenen Zeile im Speicher halten).

**Zeichenposition für künftiges Highlighting bewusst zurückgestellt:** Für
den jetzigen Schritt genügen Datei-Offset + Rohlänge pro Zeile, keine
Zeichen-genaue Fundstellen-Position.

**Nachtrag (Text-Highlighting-Session):** Die hier ursprünglich erwartete
Byte→UTF16-Umrechnung war eine Fehlannahme, die auf der ursprünglich
gewählten Zielbreite `PCRE2::8BIT` beruhte (siehe Korrektur in Abschnitt 2).
Highlighting matcht auf dem bereits dekodierten `std::wstring` (UTF-16) via
`PCRE2::16BIT`, liefert Treffer also direkt als UTF-16-Codeunit-Offsets in
genau diesem String – keine Byte→UTF16-Umrechnung, kein separates
Surrogatpaar-Sonderfallhandling auf AVTail-Seite nötig (PCRE2 selbst zählt
mit `PCRE2_UTF` bereits korrekt in vollen Codepoints, nicht in halben
Surrogates).

**Kodierungsfehler:** nie ein Abbruch, immer Ersatzzeichen U+FFFD – je
ungültigem Byte (UTF-8) bzw. unpaarigem Surrogat (UTF-16) bzw.
ungültigem Codepoint (UTF-32) genau ein Ersatzzeichen. Für `Ansi` wird
`MultiByteToWideChar()` mit der konfigurierten Codepage verwendet (0 = vom
System vorgegebene Codepage).

### Thread-Modell und Architektur

`FileViewManager` besitzt keinen eigenen Thread – der
Zeilen-Callback feuert wie bei `FileWatchHandler` auf dessen
Hintergrund-Thread. Ein anstehender Laufzeit-Kodierungswechsel
(`SetEncodingOverride()`/`SetEncodingAuto()`) wird nicht sofort auf dem
aufrufenden (Client-)Thread angewendet, sondern nur als Anfrage vermerkt und
zu Beginn des nächsten `FileWatchHandler`-Zyklus auf dessen
Hintergrund-Thread abgearbeitet (`ApplyPendingEncodingChangeIfAny()`) –
damit feuert der Zeilen-Callback ausnahmslos auf einem einzigen Thread,
ein Client muss nie zwei verschiedene Threads für denselben Callback
behandeln.

Bewusst als zwei unabhängige Bausteine getrennt:
- **`TextDecoder`** (`Encoding`, `EncodingConfig`, `DetectEncoding()`/
  `RedetectEncodingOnRotation()`, `LineEndingMode`, `TextLine`,
  `DecodeLineText()`, `DecodeWindowedLines()`, `StreamingTextDecoder`) –
  reine, von `FileWatchHandler` unabhängige Rohbytes-zu-Text-Logik.
- **`FileViewManager`** – verdrahtet `FileWatchHandler` mit `TextDecoder`,
  übersetzt `FileChangeEvent` in `LineChangeEvent`.

Grund für die Trennung: Eine künftige Gesamtdatei-Filterung (siehe unten)
braucht einen eigenen, sequenziellen Scan ab Dateianfang – unabhängig vom
Follow-/Display-Fenster, vermutlich über eine eigene `FileWindow`-Instanz.
Da `StreamingTextDecoder::Feed()` lediglich aufeinanderfolgende Byte-Chunks
in Datei-Reihenfolge erwartet (nicht zwingend von `FileWatchHandler`), kann
derselbe Decoder-Baustein später auch von diesem Gesamtdatei-Scan
angetrieben werden, statt die Rohbytes→Text-Logik ein zweites Mal zu bauen.

**Ereignismodell – inkrementell, nicht mehr fensterbasiert:** Anders als ein
früherer Entwurf dieser Schicht liefert `LineChangeEvent::newLines` nur die
*seit dem letzten Event neu erkannten* Zeilen, nicht den kompletten
aktuellen Sichtbereich – `FileViewManager` hält selbst keine wachsende
Zeilenhistorie. Ein Client, der eine Scrollback-Historie will, hängt
`newLines` an sein eigenes Modell an; das ist zugleich exakt die Form, die
ein künftiger Streaming-Such-/Filter-Konsument braucht ("Suchoperationen
sind Streamingoperationen auf der Textdatei").

**Umsetzungsstand:** Implementiert und per Smoke-Test verifiziert
(`RunTextDecoderSmokeTest`/`RunFileViewManagerSmokeTest` in
`src/SmokeTests.cpp`) – BOM-Erkennung aller unterstützten Kodierungen inkl.
Präfix-Kollision UTF-16LE/UTF-32LE, Heuristik-Fallback, alle drei
Zeilenende-Modi inkl. CRLF-Sonderbehandlung, führendes-Fragment-/
Leftover-Verwerfen im Display-Pfad, Nahtstellen-Fortsetzung über mehrere
`Feed()`-Aufrufe inkl. eines Codeunit-Splits mitten in einem UTF-16-Zeichen,
Überlappungs- und Lücken-Rekonzilierung, Ersatzzeichen-Verhalten, sowie
End-zu-Ende über `FileViewManager` (Start mit BOM-Erkennung, Append,
manuelles Anzeigefenster, Laufzeit-Kodierungswechsel, Rotation mit neuer
BOM). Gebaut und getestet für beide Zielarchitekturen (Abschnitt 7).

**Nachtrag (Konsolidierungs-Session) – `StreamingTextDecoder` verwarf einen
unbestätigten Fensteranfang nicht:** `DecodeWindowedLines()` verwirft schon
immer die erste gefundene Zeile, wenn das Fenster nicht exakt an
`config.contentStartOffset` beginnt (`dropFirst` oben) – ein `Reset()` bei
`StreamingTextDecoder` hatte diese Prüfung nicht. `FileViewManager::OnFileChangeEvent()`
ruft bei `Loaded` aber `decoder_.Reset(followSnapshot->windowStart, config)`
auf, und `windowStart` liegt bei einer bereits großen Bestandsdatei mitten in
der Datei (Abschnitt 11: "die letzten `followWindowSize` Bytes"), nicht an
`contentStartOffset`. `Feed()` behandelte die Bytes bis zum ersten
gefundenen Zeilenende trotzdem als vollständige, echte Zeile – tatsächlich
ein Fragment, dessen wahrer Anfang vor dem Fenster liegt und nie gelesen
wurde. Sichtbar wurde das erst, wenn ein Client (siehe Abschnitt 15) weit
genug zurückscrollte, um diese erste Zeile zu erreichen: sie brach sichtbar
mitten im Satz ab.

**Behoben:** `StreamingTextDecoder` merkt sich jetzt
(`discardLeadingFragment_`), ob die – ggf. nach Codeunit-Ausrichtung
resultierende – Startposition nach einem `Reset()` oder einer
Lücken-Wiederherstellung in `Feed()` exakt `config.contentStartOffset`
entspricht. Ist das nicht der Fall, wird die erste in diesem Zyklus
gefundene Zeile verworfen statt zurückgegeben (ihre Bytes werden trotzdem
normal konsumiert, nur nicht als `TextLine` gemeldet) – dieselbe Politik wie
`DecodeWindowedLines()`, nur für den Streaming-Pfad nachgezogen.
`PendingLeftover()` liefert währenddessen ebenfalls nichts, aus demselben
Grund (eine noch nicht terminierte Zeile mit unbestätigtem Anfang ist keine
echte "live mitwachsende" Zeile). Per Smoke-Test verifiziert
(`RunTextDecoderSmokeTest`, mehrere neue Fälle inkl. Lücken-Wiederherstellung
und dem Zusammenspiel mit Codeunit-Ausrichtung).

**Noch offen (spätere, eigenständige Schritte):**
- **Suchoperationen** (Streaming über die Textdatei) und **Filteroperationen**
  (Gesamtdatei rückwirkend + ab Aktivierung fortlaufend, letzteres als zwei
  parallele Teiloperationen) – künftige Konsumenten von
  `StreamingTextDecoder`/`LineChangeEvent`, bewusst nicht Teil dieser
  Schicht selbst.
  - Der Gesamtdatei-Anteil einer Filterung braucht einen eigenen,
    sequenziellen Scan-Baustein oberhalb von `FileWindow` (nicht
    `FileWatchHandler`) – siehe "Thread-Modell und Architektur" oben.
    **Filterung umgesetzt (Engine), siehe Abschnitt 20.**
  - ~~Byte→UTF16-Offset-Mapping für Fundstellen-Highlighting~~ – entfällt,
    siehe Nachtrag oben und Abschnitt 2 (`PCRE2::16BIT` matcht direkt auf
    UTF-16, kein Mapping nötig).
- **`FileViewManager` ist noch nicht in der echten Anwendung aktiviert** –
  wie bei `FileWatchHandler` (Abschnitt 11) bewusst zurückgestellt, bis es
  eine GUI-Schicht gibt, die es konsumiert.
- Rotation-Folgen-Policy (siehe Abschnitt 6) ist entschieden, aber die
  Tab-UI für die "bei der alten Datei bleiben"-Ausnahme fehlt noch.

## 13. Anzeige-Ebene: `TextViewControl` – erste Minimalimplementierung

**Entscheidung:** `avtail::TextViewControl` (`src/TextViewControl.h/.cpp`)
ist AVTails eigenes, owner-drawn Text-Anzeige-Control (Abschnitt 1 begründet
schon, warum kein RichEdit/ListView) – ein gewöhnliches Win32-Kindfenster
einer eigenen Fensterklasse (`AVTailTextView`), kein WTL/ATL. Bewusst
zunächst nur die für "rudimentäre Textausgabe" nötige Teilmenge der vollen
Feature-Spezifikation (siehe "Noch offen" unten):

- Reine Textanzeige ohne Zeilenumbruch; horizontaler und vertikaler
  Rollbalken sind die **nativen** Win32-Rollbalken des Kindfensters
  (`WS_HSCROLL`/`WS_VSCROLL` + `SetScrollInfo`/`WM_HSCROLL`/`WM_VSCROLL`),
  keine selbstgezeichneten. Das liefert "kein Rollbalken, wenn der Inhalt
  ohnehin passt" und "Anfasser schrumpft, aber nie unter eine
  Mindestgröße" automatisch durch Windows selbst (`SetScrollInfo` blendet
  einen Balken von sich aus aus, wenn `nMax - nPage + 1 <= nMin` und
  `SIF_DISABLENOSCROLL` nicht gesetzt ist) – kein eigener Code nötig, um
  genau dieses vom Feature-Wunsch geforderte Verhalten nachzubilden.
- Tastaturnavigation wie spezifiziert: Hoch/Runter (zeilenweise), Bild
  Hoch/Runter (seitenweise, eine Zeile Überlappung), Strg+Pos1/Ende (Anfang/
  Ende des Puffers), Links/Rechts (horizontal um eine Zeichenbreite), Pos1/
  Ende ohne Zusatztaste (horizontal ganz links/rechts). Zusätzlich, über die
  Spezifikation hinaus: Mausrad (vertikal, `SPI_GETWHEELSCROLLLINES` Zeilen
  pro Rastung) – naheliegende Ergänzung für ein Scroll-Control, die nichts
  kostet.
- Auto-/Manuell-Modus: `IsAutoScroll()`/`SetAutoScroll()`. Die beiden in der
  Spezifikation genannten **Standard-Policies** sind fest einprogrammiert
  (`ScrollVerticalTo()`): Scrollen weg vom Ende verlässt den Automodus,
  Erreichen des Endes (gleich auf welchem Weg) aktiviert ihn wieder. Die
  jeweilige *nicht-Standard*-Alternative ("Automodus nur manuell" /
  "Automodus halten") ist nicht umgesetzt, da das eine Konfigurationsebene
  voraussetzt, die es noch nicht gibt (siehe "Noch offen").
- Schrift/Farben: fest verdrahtete Standardwerte aus der Spezifikation –
  Cascadia Mono, sonst Consolas, sonst Courier New (Verfügbarkeit per
  `EnumFontFamiliesExW`-Sondierung geprüft, längste-zuerst-Problem gibt es
  hier nicht, da es um Namens- statt Präfix-Vergleiche geht), sonst
  `FIXED_PITCH|FF_MODERN` ohne festen Namen (überlässt Windows selbst die
  Wahl einer dann beliebigen Monospace-Schrift). 10 Punkt, schwarz auf
  weiß. Keine Benutzer-Konfiguration in dieser Phase.
- Eigenes Doppelpuffern (Speicher-`HDC`+Bitmap, neu erzeugt bei
  Größenänderung, per `BitBlt` in `WM_PAINT` geblittet) statt der
  Standard-Fensterhintergrundfarbe – `WM_ERASEBKGND` wird unterdrückt
  (Rückgabe 1, kein Aufruf von `DefWindowProc`), da `WM_PAINT` ohnehin jedes
  Pixel selbst neu zeichnet (`ExtTextOutW` mit `ETO_OPAQUE` pro Zeile plus
  ein abschließendes Auffüllen des Rests unterhalb der letzten Zeile).
  Vermeidet Flackern ohne die Komplexität eines Renderers, der nur
  geänderte Bereiche neu zeichnet.

**Bewusste Vereinfachung für diese Phase – Datenquelle und
Rollbalken-Modell:** Auf ausdrücklichen Wunsch des Projektverantwortlichen
(zwei gezielte Rückfragen vor der Umsetzung, siehe unten) ist
`TextViewControl` in dieser Phase **vollständig entkoppelt** von
`FileWatchHandler`/`FileViewManager` – es kennt weder Datei noch Kodierung,
sondern nimmt Zeilen ausschließlich über `SetLines()` (kompletter Ersatz,
wie ein frisch geöffneter Datei-/Anzeigewechsel – springt an dessen Ende
und folgt ab dort, siehe unten) und `AppendLines()` (Zuwachs, genau die
Form, die ein künftiges `FileViewManager::LineChangeEvent::newLines`
liefern wird) entgegen und hält seinen **gesamten** Inhalt im Speicher. Der
vertikale Rollbalken bezieht sich entsprechend auf die Zeilenanzahl des
geladenen Puffers, nicht auf eine Dateigröße, von der nur ein Fenster im
Speicher ist – das spezifizierte Verhalten ("Rollbalken orientiert sich an
Dateigröße, nicht am Ladefenster") ist erst mit der echten
FileViewManager-Anbindung sinnvoll umsetzbar (dafür gibt es dort bereits
die Bausteine: `RequestDisplayWindow()`/`DisplayLines()`) und wird dann
nachgezogen, statt jetzt auf einem synthetischen Demo-Puffer vorgezogen zu
werden.

**Warum "an das Dateiende springen und folgen" der Standard von
`SetLines()` ist, statt am Anfang zu beginnen:** AVTail ist ein
Tail-Werkzeug – das Verhalten von `tail -f` (Datei öffnen heißt: an ihr
Ende springen und ihr folgen) ist die naheliegendere Grunderwartung als die
eines allgemeinen Text-Betrachters, der am Anfang beginnt. `SetLines()`
setzt deshalb `autoScroll_` implizit (über denselben Mechanismus wie jedes
andere Erreichen des Endes) statt am Anfang zu positionieren.

**main.cpp-Demo:** Da es noch keine echte Dateianbindung gibt, erzeugt
`main.cpp` einen synthetischen Demo-Puffer (300 Zeilen, jede zehnte davon
absichtlich sehr breit, um den horizontalen Rollbalken zu zeigen) und
hängt per `SetTimer` einmal pro Sekunde eine weitere Zeile an – einzig, um
das Auto-Modus-Verhalten (Folgen, Verlassen bei manuellem Scrollen,
Wiedereintritt bei Strg+Ende) ohne echte Datei sichtbar zu machen. Entfällt
vollständig, sobald `FileViewManager` angebunden ist.

**Verworfene Alternative – eigene (owner-drawn) Rollbalken statt der
nativen:** Wäre nötig gewesen, wenn schon jetzt Zusatzinformation *auf* den
Rollbalken selbst dargestellt werden sollte (z.B. Fundstellen-Marker als
Minimap-artige Striche im Rollbalken-Track). Die Spezifikation sieht
Status-Symbole aber explizit in einem separaten, schmalen Rand **links**
neben dem Text vor (siehe "Noch offen" unten), nicht im Rollbalken selbst
– native Rollbalken sind deshalb (mindestens vorerst) ausreichend und
sparen die Mindestgrößen-/Hover-/Drag-Logik, die native Balken kostenlos
mitbringen.

**Umsetzungsstand:** Implementiert (`SetLines`/`AppendLines`/
`IsAutoScroll`/`SetAutoScroll`, Rendering, beide Rollbalken, Tastatur- und
Mausrad-Navigation, Schrift-Fallback-Kette, Doppelpufferung) und manuell
per Screenshot-gestütztem End-to-End-Test verifiziert: Rendering inkl.
langer Zeilen, automatisches Folgen neuer (per Timer angehängter) Zeilen,
Verlassen des Automodus durch manuelles Hoch-Scrollen bei gleichzeitig
weiter wachsendem Puffer (Anzeige bleibt stehen), Wiedereintritt in den
Automodus per Strg+Ende, horizontales Scrollen inkl. des spezifizierten
Sonderfalls "nach rechts positioniert, aktuelle Zeile ist kürzer → nichts
sichtbar", sowie Fenstergrößenänderung zur Laufzeit. Kein automatisierter
Test (siehe "Noch offen") – anders als bei jeder bisherigen Schicht
(Abschnitte 6/10/11/12), da die öffentliche Schnittstelle an ein echtes
`HWND` gebunden ist (z.B. für Textmessung per `GetDC`) und es dafür anders
als bei den reinen Logikschichten darunter noch keine testfreundliche,
von Windows-Fensterhandles unabhängige Aufteilung gibt.

**Noch offen (spätere, eigenständige Schritte):**
- ~~Anbindung an `FileWatchHandler`/`FileViewManager`~~ – erledigt, siehe
  Abschnitt 14.
- ~~Datei-größen-orientiertes (statt zeilenanzahl-orientiertes) vertikales
  Scrollen für Dateien, die nicht mehr komplett in den Speicher passen~~ –
  erledigt, siehe Abschnitt 15. (Weiterhin offen dort: ein exakter,
  zeilengenauer Rollbalken für sehr große Dateien bräuchte den in Abschnitt
  12 genannten, noch nicht existierenden Zeilen-Offset-Index – der jetzige
  Rollbalken ist bewusst eine byte-genaue, aber zeilen-approximative
  Lösung.)
- **Tab-Leiste** für mehrere gleichzeitig angezeigte Dateien/Sichten
  (`TextViewControl` selbst zeigt genau eine Sicht; die Tab-Verwaltung ist
  eine Ebene darüber) – wird auch für die in Abschnitt 6/11 bereits
  entschiedene "bei der alten Datei nach Rotation bleiben"-Ausnahme
  gebraucht.
- **Die beiden Nicht-Standard-Policy-Optionen** ("Automodus nur manuell"
  statt automatischem Wiedereintritt am Dateiende; "Automodus halten"
  statt automatischem Verlassen bei manuellem Hoch-Scrollen) – setzt eine
  noch nicht existierende Konfigurationsebene voraus.
- **Benutzer-konfigurierbare Schrift/Schriftgröße/Vorder-/Hintergrundfarbe**
  – aktuell feste Standardwerte, siehe oben.
- **Fundstellen-/Muster-basiertes Einfärben/Hervorheben** einzelner Zeilen
  oder Zeilenteile (Such-Feature, baut auf den in Abschnitt 12 bereits
  zurückgestellten Streaming-Suchoperationen auf, plus dem dort ebenfalls
  zurückgestellten Byte→UTF16-Offset-Mapping für Fundstellen).
- **Textmarkierung/Zwischenablage** über ggf. mehrere Anzeigepuffer hinweg,
  invertierte Darstellung der Markierung.
- **Status-Symbol-Rand** links neben dem Text (z.B. Suchtreffer-Marker) –
  laut Spezifikation nicht zwingend Teil dieses Controls, kann auch ein
  eigenständiges, angedocktes Control sein; in letzterem Fall braucht es
  einen Synchronisationsmechanismus fürs gemeinsame Scrollen mit
  `TextViewControl`.
- **Spaltenorientierte Anzeige** (z.B. extrahierte Zeitstempel-Spalte,
  ein-/ausblendbare Spalten, einspaltiger Text als Sonderfall ohne
  Spaltentrennung).
- **Zeichenweise Auswahl innerhalb einer einzelnen angewählten Zeile**
  (Cursor und/oder Maus), Übernahme in die Zwischenablage.
- **DPI-Wechsel zur Laufzeit (`WM_DPICHANGED`):** `main.cpp` positioniert
  bislang nur das Fensterrechteck neu (Abschnitt 9) – eine Neuberechnung
  von Schriftgröße/Zeilenhöhe/Zeichenbreite für `TextViewControl` bei
  einem Monitorwechsel mit anderer DPI fehlt noch (jetzt, da das Control
  existiert, konkret umsetzbar).
- **Automatisierte Tests:** die reine Scroll-/Moduswechsel-Arithmetik
  (`ScrollVerticalTo`/`MaxTopLine`/etc.) müsste dafür von der
  `HWND`-Abhängigkeit (Textmessung, Neuzeichnen) entkoppelt werden – anders
  als bei den Schichten in Abschnitt 6/10/11/12 bislang nicht in einer
  eigenständigen, von Windows-Fensterhandles unabhängigen Form vorhanden.

## 14. `main.cpp`: `TextViewControl` an `FileViewManager` angebunden

**Entscheidung:** `main.cpp` zeigt jetzt eine echte, per Kommandozeile
übergebene Datei statt des synthetischen Demo-Puffers (Abschnitt 13). Der
erste Kommandozeilen-Parameter (`CommandLineToArgvW(GetCommandLineW(), …)`,
statt `wWinMain`s eigenem `pCmdLine`, damit ein in Anführungszeichen
übergebener Pfad mit Leerzeichen korrekt zerlegt wird) ist der Dateipfad;
fehlt er, zeigt ein `MessageBoxW` eine Verwendungshinweis und die Anwendung
beendet sich, statt mit leerem Fenster zu starten.

**Thread-Marshalling:** `FileViewManager::SetLineChangeCallback()` feuert auf
`FileWatchHandler`s Hintergrund-Thread (Abschnitt 11/12); `TextViewControl`
ist nicht threadsicher. Die Callback-Lambda in `wWinMain` kopiert das
`LineChangeEvent` deshalb einmal auf den Heap (`new`) und schickt nur den
Zeiger per `PostMessageW(hwnd, kLineChangeMessage, 0, …)` an den UI-Thread –
exakt das in Abschnitt 13 als "Noch offen" beschriebene Muster. `WindowProc`
übernimmt den Zeiger dort als `std::unique_ptr` (automatisches `delete`,
auch bei frühem `return`) und macht alles Weitere – Dekodierung,
`TextViewControl`-Zugriff – synchron auf dem UI-Thread.

**Dekodierung:** `FileViewManager::DisplayLines()` existierte für das
manuelle Anzeigefenster schon; für den Zeilen-Strom aus
`LineChangeEvent::newLines` gab es aber noch keinen Weg, an die *volle*
`DecoderConfig` (nicht nur `CurrentEncoding()`) heranzukommen, die
`DecodeLineText()` für eine korrekte `Ansi`-Codepage-Dekodierung braucht –
`FileViewManager::CurrentDecoderConfig()` (neuer, threadsicherer Getter,
gleiches Muster wie `CurrentEncoding()`) schließt diese Lücke.

**Zuordnung `FileChangeKind` → `TextViewControl`-Aufruf:**
- `Loaded`, `Rotated`, `TruncatedInPlace` → `SetLines()`: in allen drei
  Fällen hat `FileViewManager` seinen `StreamingTextDecoder` intern bereits
  zurückgesetzt und liefert in `newLines` den kompletten, frisch dekodierten
  Inhalt des aktuellen Verfolgungsfensters (siehe
  `FileViewManager::OnFileChangeEvent()`) – für die Anzeige ist das
  ununterscheidbar von einer frisch geöffneten Datei.
- `Appended`, `Overload` → `AppendLines()` (nur bei nicht-leeren
  `newLines`): der normale Zuwachs-Fall.
- `Unchanged` (Alive-Beacon), `Deleted` → keine Anzeigeänderung. Für
  `Deleted` bleibt bewusst der letzte Stand stehen, statt das Fenster zu
  leeren – es gibt noch keine UI-Möglichkeit, den Status "Datei verschwunden"
  anders sichtbar zu machen (siehe Tab-Leiste, "Noch offen" unten).

**Bewusst nicht angebunden – `pendingLeftover`:** `TextViewControl` kennt
nur `SetLines()`/`AppendLines()`, keine Operation, um die zuletzt angehängte
Zeile nachträglich zu ersetzen. Die noch nicht terminierte, live
mitwachsende letzte Zeile (`LineChangeEvent::pendingLeftover`) wird deshalb
in dieser Phase nicht angezeigt – erst mit vollständiger Zeile (nächstes
`Appended`-Event) erscheint sie. Zurückgestellt statt jetzt erzwungen, um
`TextViewControl` keine neue API nur für diesen einen Aufrufer aufzuzwingen;
siehe "Noch offen" unten.

**Sauberes Herunterfahren:** `WM_DESTROY` ruft zuerst
`FileViewManager::Stop()` (joint den Hintergrund-Thread – danach kann
garantiert kein neues `kLineChangeMessage` mehr gepostet werden), leert dann
per `PeekMessageW(..., PM_REMOVE)` gezielt nur diesen Nachrichtentyp aus der
Warteschlange (deren `LineChangeEvent`-Payload sonst leken würde oder –
schlimmer – nach der Zerstörung von `g_textView`/`g_fileViewManager`
zugestellt werden könnte) und erst danach werden beide `unique_ptr`s
zurückgesetzt.

**Fehlerfall `Start()` schlägt fehl:** (Datei zur Startzeit nicht lesbar) –
`MessageBoxW` mit Fehlermeldung, dann `DestroyWindow()`, was regulär über
`WM_DESTROY` aufräumt, statt eines Sonderpfads.

**Umsetzungsstand:** Implementiert und manuell End-to-End getestet (echte
Datei mit 50 Zeilen initial geladen, Sprung ans Ende wie spezifiziert;
zehn live per separatem Prozess angehängte Zeilen erscheinen automatisch im
Auto-Modus; sauberes Beenden über das Fenster-Schließen-Symbol). Kein
automatisierter Test – gleiche Begründung wie in Abschnitt 13
(`HWND`-Abhängigkeit).

**Noch offen (spätere, eigenständige Schritte):**
- **`pendingLeftover`-Anzeige** – siehe oben; braucht eine
  "letzte Zeile ersetzen"-Operation auf `TextViewControl`.
- **Tab-Leiste für `Rotated`/`Deleted`** (Abschnitt 13 "Noch offen") – bis
  dahin zeigt ein rotierter/gelöschter Dateiname keinen sichtbaren
  Sonderstatus außer dem Verhalten oben.
- **Kodierungs-/Zeilenende-Konfiguration per Kommandozeile oder GUI** – aktuell
  fest auf Auto-Erkennung bzw. `CrAndLf` verdrahtet (siehe
  `FileViewManager::SetEncodingOverride()`/`SetEncodingAuto()`, die dafür
  bereits bereitstehen).

## 15. Manuelles Navigationsfenster & dateigrößen-orientierter Rollbalken

**Ausgangsbefund (Konsolidierungs-Session):** Zwei Auffälligkeiten beim
Testen mit einer echten, bereits großen Datei:

1. Manuelles Hoch-Scrollen erreichte irgendwann eine Zeile, ab der nicht
   weiter Richtung Dateianfang gescrollt werden konnte – obwohl das
   erkennbar *nicht* die erste Zeile der Datei war (ihr Anfang fehlte
   sichtbar, der Text begann mitten im Satz).
2. Der vertikale Rollbalken orientierte sich am geladenen Zeilenpuffer,
   nicht an der tatsächlichen Dateigröße – exakt die in Abschnitt 13 als
   "Bewusste Vereinfachung" benannte, für später zurückgestellte Lücke.

**Ursachenanalyse ergab zwei getrennte Probleme, nicht eines:**

- **Ein echter Bug in `StreamingTextDecoder`** ließ die allererste Zeile
  eines Follow-Fensters, das nicht am echten Dateianfang beginnt (der
  Normalfall bei einer bereits großen Bestandsdatei), als vollständige Zeile
  durch, obwohl es nur ein Fragment war – bereits separat behoben und
  dokumentiert in Abschnitt 12 (Nachtrag). Diese Korrektur allein hätte
  Befund 1 nur in eine *korrekte, aber leere* Anzeige verwandelt (die
  fehlerhafte Zeile verschwindet einfach) – das eigentliche Problem (kein
  Weg, tatsächlich weiter zurück in die Datei zu kommen) bleibt bestehen,
  siehe unten.

- **Fehlendes unabhängiges Navigationsfenster:** `TextViewControl` hielt
  bislang *alles*, was ihm je per `SetLines()`/`AppendLines()` übergeben
  wurde, unbegrenzt im Speicher (Abschnitt 13) – manuelles Scrollen bewegte
  sich ausschließlich innerhalb dieses einen, an den Follow-Puffer
  gekoppelten Bestands. `FileWatchHandler`/`FileViewManager` hatten mit
  `RequestDisplayWindow()`/`DisplaySnapshot()`/`DisplayLines()` bereits seit
  Abschnitt 11/12 einen fertigen, von der Anwendung nie genutzten
  Baustein für genau ein unabhängiges, plattenbasiertes Anzeigefenster.

**Entscheidung – zwei getrennte, unabhängige Puffer in `TextViewControl`:**

- **Follow-Puffer** (`followLines_`): Spiegel von `FileWatchHandler`s
  Verfolgungsfenster, per `SetFollowLines()`/`AppendFollowLines()` stets
  aktuell gehalten – *unabhängig vom aktuellen Modus* (siehe unten), damit
  die Rückkehr in den Automodus nie auf veraltete Daten wartet. Neu:
  begrenzt auf ca. 4 MiB Zeileninhalt (`TrimFollowLinesToBudget()`) – vorher
  wuchs er (Abschnitt 13s `AppendLines()`) für die gesamte Sitzungsdauer
  unbegrenzt weiter, im Widerspruch zum Grundsatz "ein begrenzter Lesepuffer"
  (Abschnitt 6), den die Follow-Seite genauso einhalten soll wie die
  manuelle. Das Trimmen ist beweisbar unschädlich: Im Automodus ist die
  Anzeige immer an das Pufferende gepinnt (`ScrollVerticalTo(MaxTopIndex())`
  nach jedem Trim), Trimmen vom Anfang her kann dort also nie etwas
  Sichtbares erfassen; im manuellen Modus wird `followLines_` gar nicht
  gerendert.
- **Manueller Puffer** (`manualLines_`): nur während manueller Navigation
  befüllt, Quelle ist ein einzelnes `FileWatchHandler::RequestDisplayWindow()`-
  Fenster. `avtail::ManualWindowPlanner` (neu, `src/Common/ManualWindowPlanner.h/.cpp`,
  bewusst von `HWND` und `FileViewManager` entkoppelt – testbar wie
  `FileWindow`/`FileWatchHandler`/`TextDecoder`/`FileViewManager`, siehe
  Abschnitt 13s "Noch offen" dazu) entscheidet, *welches* Byte-Fenster
  angefragt wird und *wann*:
  - **Zentrierung:** `BeginAt(centerOffset, fileSize)` fordert ein
    Fenster von `Config::windowSize` Bytes (Default 1 MiB, wie
    `FileWatchHandler`s `followWindowSize`, aber davon unabhängig) zentriert
    um die aktuelle Position an – nicht durch unabhängiges Clamping pro
    Rand (das würde nahe einem Dateiende ein zu kleines Fenster liefern),
    sondern durch Verschieben des ganzen Fensters vor dem Clamp.
  - **Nicht bei jeder Zeile neu laden:** `OnViewportChanged(topOfViewOffset, fileSize)`
    wird bei *jedem* Scroll-Schritt aufgerufen, tut aber in der
    überwältigenden Mehrheit der Aufrufe nichts – ein Nachladen wird erst
    ausgelöst, wenn der verbleibende Puffer-Abstand zum Rand (in
    Scroll-Richtung) unter `Config::reloadMarginBytes` fällt (Start-Default:
    100 KB, wie in der Aufgabenstellung vorgeschlagen – ein fester
    Byte-Wert statt einer Bildschirmseiten-Schätzung, die eine
    durchschnittliche Byte-pro-Zeile-Kennzahl bräuchte, welche aktuell
    nirgends geführt wird). Kein Nachladen, wenn der genäherte Rand bereits
    der echte Dateianfang (`loadedRange_.start == 0`) bzw. das echte,
    aktuelle Dateiende ist – dort gibt es ohnehin nichts mehr zu holen.
  - **Unbemerktes Nachladen ("Doppelpufferung"):** `RequestDisplayWindow()`
    ist bewusst *fire-and-forget* (Abschnitt 11) und liefert kein Event bei
    Fertigstellung. `ManualWindowPlanner` meldet über `LoadedRange()`
    deshalb bis zum passenden `OnWindowServiced()`-Aufruf weiterhin das
    *alte* Fenster – `TextViewControl` zeigt entsprechend unverändert die
    alten, weiterhin gültigen Zeilen, bis das neue Fenster tatsächlich
    eingetroffen ist (`ProvideManualWindow()`). Der eigentliche Trick liegt
    dort: die aktuell oben sichtbare Zeile wird über ihren **Datei-Offset**
    identifiziert (nicht über ihren Array-Index – deshalb trägt jede
    `TextViewControl::DisplayLine` ihren `fileOffset`), der Puffer wird
    ausgetauscht, und dieselbe Offset-Position wird im neuen Puffer per
    Binärsuche (`FindLineIndexForOffset()`) wiedergefunden. Der Bildschirm
    bewegt sich dabei um keinen Pixel – das ist die "Unbemerktheit", nicht
    ein zweites, parallel gehaltenes `FileWindow` auf OS-Ebene (das gibt es
    weiterhin nur eines, siehe Abschnitt 11).
  - **Wie das Nachladen erkannt wird (Polling statt Event):** `main.cpp`
    merkt sich das zuletzt angefragte Byte-Fenster
    (`g_pendingManualWindowRequest`) und prüft es bei *jeder*
    `LineChangeEvent`-Nachricht (neuer Getter `FileViewManager::CurrentDisplayWindow()`)
    gegen `FileWatchHandler`s aktuelles Anzeigefenster. Kein eigener Timer
    nötig: `FileWatchHandler`s `Unchanged`-Alive-Beacon (Abschnitt 11) liefert
    ohnehin mindestens einmal pro Poll-Zyklus (Standard 100 ms) eine
    Nachricht auf dem UI-Thread, auch bei völlig unveränderter Datei.
  - **Moduswechsel selbst:** Der Instant, in dem `autoScroll_` von wahr auf
    falsch kippt (jeder erste Schritt nach oben, nicht erst beim Erreichen
    des Follow-Puffer-Randes – siehe unten "Verworfene Alternative"), löst
    sofort `BeginAt()` aus; bis das Fenster eintrifft, bleibt einfach der
    aktuelle (Follow-Puffer-)Inhalt sichtbar, da er ohnehin schon im
    Speicher ist. Erreichen des echten Dateiendes (beliebiger Weg –
    Standard-Policy aus Abschnitt 13 bleibt unverändert) beendet den
    manuellen Modus wieder automatisch. Ein Scrollbalken-Thumb-Drag oder
    Strg+Pos1 ist dagegen ein *Sprung* (`JumpToOffset()`), kein
    inkrementeller Schritt – landet der Sprung außerhalb des bereits
    geladenen Bestands, bleibt der Bildschirm bis zum Eintreffen der neuen
    Daten einfach stehen (keine "unbemerkte" Garantie für Sprünge über
    große Distanzen, nur für gewöhnliches Scrollen – siehe
    `JumpToOffset()`s Kommentar).

**Rollbalken-Skalierung:** `SCROLLINFO`s `nMin`/`nMax`/`nPos`/`nPage` sind
klassische 32-Bit-`int`, ein Datei-Offset ist laut Abschnitt 6 verbindlich
`std::int64_t` (Dateien > 2/4 GiB sind Kernanforderung). Ein roher Byte-Offset
passt also nicht direkt hinein. Lösung: eine feste Auflösung
(`kScrollRangeMax = 1'000'000` Schritte) – Position und Seitenlänge werden
per 64-Bit-Arithmetik in diesen Bereich skaliert (`offset * kScrollRangeMax / fileSize`)
und beim Zurückkonvertieren (Thumb-Drag) genauso zurückgerechnet. Das
"Page"-Maß (Thumb-Größe) wird, wo möglich, *exakt* aus dem geladenen Puffer
abgeleitet (Datei-Offset der Zeile `VisibleLineCount()` unterhalb der
obersten sichtbaren Zeile, minus deren eigener Offset) statt aus einer
angenommenen Bytes-pro-Zeile-Zahl – Letzteres nur als Fallback, solange
weniger als zwei Zeilen geladen sind. `fileSize_` wird bei *jedem*
`LineChangeEvent` aktualisiert (auch `Unchanged`, auch während manueller
Navigation anderswo in der Datei) – das behebt Befund 2 direkt: der
Rollbalken folgt einer wachsenden/schrumpfenden Datei jetzt unabhängig
davon, was gerade angezeigt wird.

**Verworfene Alternative – manuellen Modus erst beim Erreichen des
Follow-Puffer-Randes aktivieren:** Naheliegend, aber widerspricht der
Vorgabe "Für die Anzeige von Dateiinhalten, die der Benutzer manuell
ansteuert, ist ein davon unabhängiger Puffer vorgesehen" – der Follow-Puffer
sollte nie als (impliziter, zufälliger) Ersatz für den manuellen Puffer
dienen, auch nicht kurzzeitig. Stattdessen wird der manuelle Puffer *sofort*
beim ersten Hoch-Scrollen angefordert, zentriert um die aktuelle Position –
der Follow-Puffer bleibt bis zum Eintreffen nur als unveränderte, bereits
im Speicher stehende Übergangsanzeige sichtbar, nicht als dauerhafte
Datenquelle für manuelles Scrollen.

**Verworfene Alternative – ein dediziertes Fertigstellungs-Event für
`RequestDisplayWindow()`:** Hätte das Polling in `main.cpp` überflüssig
gemacht, aber `FileWatchHandler`s Event-Modell (Abschnitt 11) ist bewusst
schmal gehalten (`FileChangeKind` beschreibt Zustandsänderungen der
überwachten Datei, nicht Erledigungen von Client-Anfragen) – ein
Sonder-Event nur für diesen einen Aufrufer hätte diese Trennung aufgeweicht,
für einen Fall, der durch den ohnehin vorhandenen `Unchanged`-Herzschlag
bereits kostenlos abgedeckt ist (siehe oben).

**Verworfene Alternative – exakter, zeilengenauer Rollbalken:** Bräuchte
einen vollständigen, dateiweiten Zeilen-Offset-Index (Abschnitt 12s "Der
Zeilen-Offset-Index", weiterhin nicht existent) – ein sequenzieller Scan der
kompletten Datei allein für die Rollbalken-Positionierung stünde in
direktem Widerspruch zum Kernziel "kein vollständiges Laden in den Speicher"
(Abschnitt 6). Die jetzige, byte-genaue aber zeilen-approximative Lösung
ist als bewusster Zwischenschritt gedacht, nicht als Sackgasse: Der Index
kann später, wenn er für die ebenfalls zurückgestellte Such-/Filterfunktion
(Abschnitt 12) ohnehin gebaut wird, denselben Rollbalken-Code exakter
speisen, ohne dessen Schnittstelle (skalierte Position ↔ Datei-Offset) zu
ändern.

**Umsetzungsstand:** `TextDecoder`-Fix und `ManualWindowPlanner` sind per
Smoke-Test verifiziert (`RunTextDecoderSmokeTest`s neue/angepasste Fälle,
neues `RunManualWindowPlannerSmokeTest` – alle in `AVTailSmokeTests.exe`
grün). `TextViewControl`/`main.cpp`-Verdrahtung manuell geprüft: x64-Debug-Build
fehlerfrei, `AVTail.exe` lädt eine generierte 5-MB-Testdatei
(`TestDataGenerator`), bleibt beim Start korrekt am Dateiende, überlebt
mehrere Sekunden live angehängter Zeilen (`TestDataGenerator -a`) ohne
Absturz, und beendet sich sauber. **Keine interaktive UI-Prüfung des
eigentlichen Scroll-/Nachlade-/Rollbalken-Verhaltens** – dafür fehlt in
dieser Umgebung ein Automatisierungswerkzeug für native Win32-Fenster
(anders als beim webbasierten Browser-Pane); das bleibt für eine reale
Interaktions-/Screenshot-Sitzung offen. Kein automatisierter Test für
`TextViewControl` selbst – gleiche, unverändert gültige Begründung wie
Abschnitt 13 (`HWND`-Abhängigkeit).

**Noch offen (spätere, eigenständige Schritte):**
- **Zeilengenauer Rollbalken** – siehe "Verworfene Alternative" oben, hängt
  am noch nicht existierenden Zeilen-Offset-Index (Abschnitt 12).
- **Echte interaktive Verifikation** (Scrollen, Rand-Nachladen,
  Rollbalken-Drag, Datei-Wachstum/-Schrumpfen während manueller Navigation)
  in einer Umgebung mit Fenster-Automatisierung oder durch den
  Projektverantwortlichen selbst.
- **Sprung-Latenz sichtbar machen:** `JumpToOffset()` auf eine noch nicht
  geladene, weit entfernte Position (z.B. Strg+Pos1 bei einer riesigen
  Datei, oder ein großer Rollbalken-Drag) lässt den Bildschirm bis zum
  Eintreffen der Daten unverändert stehen – keine Ladeanzeige o.ä. Für die
  bisher spezifizierten Anwendungsfälle als ausreichend eingeschätzt
  (Vorgang dauert typischerweise deutlich unter 100 ms), aber nicht
  ausdrücklich mit dem Projektverantwortlichen abgestimmt.
- **Genauere Nachlade-Fertigstellungserkennung:** Der Abgleich in
  `main.cpp` (`CheckManualWindowCompletion()`) vergleicht nur den
  Start-Offset des bedienten Fensters gegen den zuletzt angeforderten –
  ausreichend robust, da `ManualWindowPlanner` nie zweimal hintereinander
  dieselbe Anfrage stellt, aber kein echter Anfrage-Zähler/-Generation wie
  er für striktere Garantien nötig wäre.
- Die in Abschnitt 6 als "spätere, eigenständige Schritte" benannte
  Datei-Rotation-Ausnahme (bei rotierter Datei in der alten Datei bleiben)
  bleibt unverändert offen und ist von diesem Abschnitt nicht betroffen –
  `SetFollowLines()` erzwingt bei `Rotated`/`TruncatedInPlace` weiterhin
  bedingungslos die Rückkehr in den Automodus (siehe oben).

**Nachtrag – sehr lange Zeilen (Bug, gefunden mit `test/m.wideline.txt`,
519 Zeilen à 10.000–30.000 Zeichen):** Manuelles Scrollen Richtung
Dateianfang funktionierte stets korrekt; Richtung Dateiende blieb es aber
bei einer bestimmten Zeile hängen (bei der 1-MiB-Standardfenstergröße und
~20 KB/Zeile bei ca. Zeile 52 – ziemlich genau `windowSize / durchschnittliche
Zeilenlänge`) und ließ sich auch durch Klick unterhalb des
Rollbalken-Schiebers nicht weiterbewegen (Schieber-Drag selbst
funktionierte, da `JumpToOffset()` dafür einen eigenen, margin-unabhängigen
Pfad nimmt – von der neuen Position aus griff dann aber wieder derselbe
Fehler).

**Ursache:** `ManualWindowPlanner::OnViewportChanged()` maß den
Sicherheitsabstand zum Fensterende ausschließlich an der obersten
sichtbaren Zeile (`topOfViewOffset`), nicht am unteren Bildschirmrand.
Bei kurzen Zeilen ist der Unterschied zwischen "oberste Zeile" und
"unterste sichtbare Zeile" ein paar hundert Byte – neben der 100-KB-Marge
vernachlässigbar. Bei zehntausende Zeichen langen Zeilen kann ein einziger
Bildschirm voller Zeilen aber selbst mehrere Hundert KB bis über 1 MiB
umfassen – vergleichbar mit oder größer als das ganze Fenster bzw. die
Reload-Marge. Die Prüfung meldete dann "noch genug Platz", obwohl der
untere Bildschirmrand das geladene Fenster bereits verlassen hatte – und
`TextViewControl`s eigener Index-Clamp (`MaxTopIndex()`, begrenzt durch
die Anzahl geladener Zeilen) griff, *bevor* die Margen-Prüfung je ausgelöst
hätte werden können. Für die Richtung "Dateianfang" ist die oberste Zeile
dagegen genau die richtige Vorderkante – deshalb blieb diese Richtung
unbeeinträchtigt.

**Behoben:** `OnViewportChanged()` nimmt jetzt zwei Datei-Offsets
(`topOfViewOffset`, `bottomOfViewOffset`) statt nur einem – `distanceToStart`
bezieht sich weiter auf die oberste Zeile, `distanceToEnd` jetzt auf die
unterste sichtbar gerenderte Zeile (`TextViewControl::ScrollVerticalTo()`
ermittelt sie über `topLineIndex_ + VisibleLineCount() - 1`, geklemmt auf
den geladenen Bestand). Zusätzlich zentriert ein ausgelöstes Nachladen jetzt
auf die Mitte des sichtbaren Bereichs (`topOfViewOffset` bis
`bottomOfViewOffset`) statt nur auf dessen oberste Zeile, damit das neue
Fenster beide Bildschirmränder mit besserer Wahrscheinlichkeit abdeckt statt
sofort erneut nachladen zu müssen. Per Smoke-Test verifiziert
(`RunManualWindowPlannerSmokeTest`, zwei neue Fälle) und end-to-end mit
`test/m.wideline.txt` nachvollzogen (Tastatur-Screenshot-Sitzung: Strg+Pos1
→ Zeile 1, danach wiederholt Bild-Runter → Zeile 519, das tatsächliche
Dateiende, ohne an Zeile 52 hängenzubleiben).

**Nachtrag – fehlender initialer Tastaturfokus (separater, verwandter
Befund):** Beim Reproduzieren des obigen Bugs per simulierter
Tastatureingabe fiel auf, dass `TextViewControl` nach dem Start
grundsätzlich keinen Tastaturfokus besitzt – nur ein direkter Linksklick
hinein (`TextViewControl::WM_LBUTTONDOWN` → `SetFocus()`) setzte ihn
bislang. Ohne vorherigen Klick liefen sämtliche Tastatureingaben (Pfeil-
tasten, Bild-Hoch/-Runter, Strg+Pos1/Ende) ins Leere, da sie beim
Eltern-Fenster ankamen, das sie nicht behandelt. **Behoben:** `main.cpp`s
`WindowProc` reicht `WM_SETFOCUS` jetzt an `TextViewControl` durch (deckt
sowohl den Programmstart als auch Alt-Tab/Titelleisten-Klick zurück in die
Anwendung ab) – das Eltern-Fenster selbst zeigt nichts an und hat keine
eigene Verwendung für Tastatureingaben.

## 16. Speicherbedarf: Beobachtung und Haupttreiber

**Beobachtung (Projektverantwortlicher):** ca. 10 MB Prozessspeicher im
Automatikmodus, ca. 16–20 MB im manuellen Modus – unabhängig von der
eigentlichen Dateigröße, wie es die Kernanforderung "unwesentlich mehr als
der Anzeigepuffer pro Datei" (Abschnitt 6) auch verlangt. Diese Größenordnung
und der Sprung zwischen den Modi sind erwartbar; hier explizit aufgeschlüsselt,
statt nur implizit aus den einzelnen Architekturentscheidungen ableitbar zu
sein.

**Haupttreiber, absteigend nach typischem Anteil (grobe Schätzung – hängt von
Fenstergröße, Bildschirmauflösung/Farbtiefe und tatsächlicher Zeilenlänge
der geöffneten Datei ab):**

1. **Eigener Doppelpuffer der Textanzeige** (`TextViewControl::backBufferBitmap_`,
   Abschnitt 13) – ein device-dependent Bitmap in Bildschirm-Farbtiefe
   (üblich 32 bpp), proportional zur Client-Fläche in Pixeln (`Breite × Höhe
   × 4 Byte`). Bei der in `main.cpp` verwendeten Standardfenstergröße
   (1000×700) allein schon ≈ 2,7 MB – unabhängig vom Anzeigemodus, wird bei
   jeder Fenstergrößenänderung neu erzeugt (`ResizeBackBuffer()`), die alte
   Bitmap wird dabei freigegeben.
2. **`TextViewControl`s Zeilenpuffer** (`followLines_`/`manualLines_`,
   Abschnitt 15) – der mit Abstand dateiabhängigste und größte Posten:
   - Der Inhalt liegt **dekodiert** als `std::wstring` (UTF-16) vor, nicht
     als Rohbytes (Abschnitt 12) – bei den in der Praxis üblichen
     Single-Byte-Quellkodierungen (UTF-8/Ansi) verdoppelt allein die
     Dekodierung den Speicherbedarf gegenüber der Rohbyte-Spanne der
     Zeilen.
   - Dazu kommt Container-/Allokator-Overhead: jede `DisplayLine` trägt
     zusätzlich einen `std::int64_t`-Dateioffset, und jede Zeile ist eine
     eigene Heap-Allokation statt eines zusammenhängenden Puffers – bei
     kurzen Zeilen (z.B. kompakte Log-Zeilen) ist dieser Overhead pro Zeile
     nicht vernachlässigbar.
   - `followLines_` ist auf `kFollowLinesBudgetBytes` (4 MiB
     **Rohbyte-Spanne**, siehe Abschnitt 15) begrenzt – real werden daraus
     eher 8–10 MB dekodierter Text plus Overhead.
   - **Im manuellen Modus kommt `manualLines_` (bis zu
     `ManualWindowPlanner::Config::windowSize`, Standard 1 MiB
     Rohbyte-Spanne, real ≈ 2 MB dekodiert) zusätzlich hinzu, nicht
     anstelle von `followLines_`** – Abschnitt 15s bewusste Entscheidung,
     den Follow-Puffer auch im manuellen Modus im Hintergrund
     weiterzupflegen (für einen verzögerungsfreien Rücksprung in den
     Automatikmodus, siehe `ResumeFollowing()`). Das ist die Hauptursache
     des beobachteten Sprungs von ca. 10 MB auf 16–20 MB.
3. **`FileWindow`-Rohpuffer** (`buffer_`, Abschnitt 6) – zwei Instanzen
   (`followWindow_`, `displayWindow_`, Abschnitt 11), je bis zu ihrer
   konfigurierten Fenstergröße (Standard 1 MiB bzw. das zuletzt angeforderte
   manuelle Fenster). `std::vector::resize()` gibt einmal erreichte
   Kapazität nicht automatisch wieder frei – ein einmal großes Fenster hält
   seine Kapazität auch nach einer späteren kleineren Anfrage.
4. **`FileWindowSnapshot`-Kopien** (Abschnitt 11) – jede
   Fensteraktualisierung publiziert eine *eigene* Kopie der Rohbytes
   (unveränderliche Snapshots für Thread-Sicherheit, siehe dort) – faktisch
   eine zweite Kopie derselben Daten neben `FileWindow::buffer_` selbst, so
   lange der jeweils aktuelle Snapshot gehalten wird.
5. **Prozess-/Laufzeit-Grundlast** – statisch gelinkte CRT (Abschnitt 5),
   geladene Systembibliotheken (`KERNEL32.dll`/`USER32.dll`/`GDI32.dll` u.a.),
   Heap-Verwaltungsstrukturen, Stack, GDI-Objekte (Font-Handle,
   Device-Contexts) – niedriger einstelliger MB-Bereich, unabhängig von
   Datei oder Modus.

**Nicht relevant für den beobachteten Unterschied:**
`StreamingTextDecoder::pendingBytes_` (im Normalfall immer klein –
höchstens eine unterminierte Zeile; seit Abschnitt 17 auch für den
Extremfall einer nie terminierenden Zeile hart begrenzt, nicht nur "im
Normalfall klein") und `ManualWindowPlanner` selbst (hält keine
Zeilendaten, nur Offsets/Grenzen als reine Zahlen).

**Zusammenhang mit künftiger Konfigurierbarkeit:** Punkte 2 und 3 oben sind
direkt durch genau die Parameter bestimmt, die in `docs/ToDo.md`
("Konfigurierbare Parameter") als künftige Konfigurationsoptionen
vorgemerkt sind (Fenstergröße des manuellen Puffers, Follow-Zeilenpuffer-
Budget, Follow-Fenstergröße des `FileWatchHandler`) – eine künftige
Konfigurationsschicht für diese Werte ist also unmittelbar auch ein
Speicherbedarf-Regler, nicht nur ein Verhaltens-Regler.

## 17. Robustheit bei extrem langen Zeilen: harte Speichergrenzen + Status

**Anlass:** Abschnitt 15 identifizierte einen Grenzfall (dort als "Nachtrag:
sehr lange Zeilen" dokumentiert): Ist eine einzelne Zeile länger als das
manuelle Anzeigefenster, wandert `ManualWindowPlanner` bei jedem
erfolglosen Nachladeversuch weiter Richtung Dateianfang, bis entweder eine
Zeilengrenze gefunden wird oder Offset 0 erreicht ist (dort bleibt die
Anzeige dann leer stehen) – beweisbar endlich, aber ohne Obergrenze für die
Anzahl der Versuche. Auf Nachfrage identifiziert: ein analoges, aber
unabhängiges Problem existiert im Follow-Modus – `StreamingTextDecoder`s
`pendingBytes_` (die noch nicht terminierte, "live" mitwachsende letzte
Zeile) hatte keinerlei Obergrenze.

**Auftraggeber-Vorgabe:** Dies ist ein Grenzfall, mit dem unter normalen
Umständen nicht zu rechnen ist – aber falls ein Logging-Prozess außer
Kontrolle gerät und endlos Text ohne Zeilenumbruch anhängt, oder eine
Binärdatei fälschlich als Textdatei geöffnet wird, soll AVTail sich
konsistent verhalten und **unter keinen Umständen Speicher akkumulieren** –
das gefährdet sonst die Stabilität eines Produktivsystems, auf dem das Tool
ggf. unbeaufsichtigt läuft. Zusätzlich vorgegeben: die betroffenen
Zustände sollen als Status/Werte vorgesehen werden, die später (z.B. in
einer Statuszeile) angezeigt werden können, inklusive der bisher größten
beobachteten Zeilenlänge; Änderungen sollen über ein Event signalisiert
werden.

**Umgesetzt – zwei unabhängige, hart wirkende Maßnahmen:**

### a) Follow-Modus: `StreamingTextDecoder::maxLineBytes` (Standard 8 MiB)

`Feed()` begrenzt `pendingBytes_` jetzt in einer echten Schleife (nicht nur
einer einmaligen Prüfung pro Aufruf – wichtig, weil ein einzelner Aufruf
theoretisch beliebig viele Bytes auf einmal liefern könnte, auch wenn das
im aktuellen Code durch die Follow-Fenstergröße faktisch begrenzt ist):
Überschreitet die noch unterminierte Zeile `maxLineBytes`, wird sie in
exakt `maxLineBytes` großen Stücken als eigene `TextLine` mit neuem Feld
`isTruncated = true` gemeldet (`DecodeLineText()` hängt dafür
`"...[gekuerzt]"` an, unterscheidbar vom `"..."` einer echten, noch
wachsenden `isLeftover`-Zeile) – die Bytes werden dabei sofort aus
`pendingBytes_` entfernt, nie über den nächsten `Feed()`-Aufruf hinaus
gehalten. Ein noch **unbestätigtes führendes Fragment**
(`discardLeadingFragment_`, Abschnitt 15) wird nach demselben Schema
begrenzt, aber *nicht* als Zeile gemeldet – es wäre ohnehin verworfen
worden, unabhängig von seiner Länge.

**Verifiziert nicht nur per Smoke-Test, sondern auch end-to-end:** eine
generierte 30-MB-Datei aus einer einzigen, nie terminierten Zeile, live um
weitere 100 MB (auf 150 MB Gesamtgröße) erweitert während AVTail sie im
Automodus verfolgte – der Prozessspeicher (`WorkingSet64`) blieb während
des gesamten Wachstums ab ca. 51 MB Dateigröße exakt bei 28,75 MB stehen,
kein einziges Byte Zuwachs trotz 99 MB weiter angehängter Daten.

### b) Manueller Modus: `ManualWindowPlanner::Config::maxConsecutiveEmptyReloads` (Standard 5)

`OnWindowServiced()` bekommt jetzt zusätzlich `containedAnyLines` (in
`TextViewControl::ProvideManualWindow()` einfach `!lines.empty()` – die
Information liegt an dieser Stelle ohnehin schon vor). Bleiben
`maxConsecutiveEmptyReloads` Nachladeversuche in Folge ergebnislos, wird
`IsStalled()` wahr, und `OnViewportChanged()` fordert ab dann **keine**
weiteren Fenster mehr an, bis eine frische `BeginAt()` (neue Zentrumsposition
– der Nutzer ist z.B. anderswo hingesprungen) den Zähler zurücksetzt. Ein
einzelner erfolgreicher Nachladevorgang setzt `IsStalled()` ebenfalls sofort
zurück (kein "Erfolgsserie gegen Fehlerserie aufrechnen" nötig – ein Erfolg
ist schon beweiskräftig genug). Damit ist die in Abschnitt 15 beschriebene
Wanderung jetzt hart auf `maxConsecutiveEmptyReloads` Versuche begrenzt,
statt (schnell, aber unbegrenzt oft) bis Offset 0 zu laufen.

### Status/Diagnose-Werte + Event (Auftraggeber-Vorgabe)

Bewusst **keine neue, parallele Event-Infrastruktur** – beide Zustände
werden in die jeweils schon vorhandenen, etablierten Kanäle eingehängt:

- **Follow-seitig** (`followLineLengthCapped`, `maxObservedLineBytes`): neue
  Felder auf `LineChangeEvent` (Abschnitt 12), von `FileViewManager` bei
  *jedem* Event befüllt (auch beim `Unchanged`-Alive-Beacon) – ein Client
  muss dafür nichts Neues verstehen, nur die beiden Felder mit dem vorherigen
  Event vergleichen, um eine Änderung zu erkennen. `MaxObservedLineBytes()`
  ist dabei auf `maxLineBytes` gedeckelt (jede gemeldete Zeile ist per
  Konstruktion höchstens so lang) – das Erreichen dieses Werts ist selbst
  schon die Information "mindestens eine Zeile hat die Grenze erreicht",
  ergänzend zu `IsCurrentLineTruncated()` (nur die *aktuell* geschriebene
  Zeile).
- **Manuell-seitig** (`ManualWindowPlanner::IsStalled()`): neuer,
  flankenerkennender Callback `TextViewControl::ManualStallStatusChangedCallback`
  (analog zu `ManualWindowRequestCallback`/`ManualWindowReleaseCallback`,
  Abschnitt 15) – feuert nur bei tatsächlicher Änderung, forciert `false`
  sobald `!autoScroll_` nicht mehr gilt (deckt sowohl das reguläre Verlassen
  des manuellen Modus als auch einen spät eintreffenden,
  bereits-überholten `ProvideManualWindow()`-Aufruf ab, der sonst
  fälschlich "stalled" für eine gar nicht mehr aktive manuelle Sitzung
  melden könnte).

**Noch keine sichtbare Statuszeile:** Beide Kanäle sind bewusst nur bis
`main.cpp` verdrahtet (heute `FileTab`), dort nur als Meldung im
Diagnose-Log (bis 2026-11-28 `OutputDebugStringW`, siehe Abschnitt 10)
(`ReportFollowLineLengthStatusIfChanged()`/das Lambda an
`SetManualStallStatusChangedCallback()`) – exakt wie vom
Projektverantwortlichen umrissen ("vorsehen, dass sie **später** … zur
Anzeige kommen können"): die Infrastruktur ist fertig, eine echte
GUI-Statusanzeige ist bewusst nicht Teil dieser Änderung (siehe
`docs/ToDo.md`, dort als eigener Punkt nachgetragen).

**Verworfene Alternative – `maxLineBytes` als Teil von `DecoderConfig`:**
`DecoderConfig` wird auch von den zustandslosen Funktionen
(`DecodeWindowedLines()`, `DecodeLineText()`) verwendet und ändert sich zur
Laufzeit (Kodierungswechsel, Abschnitt 12) – `maxLineBytes` ist dagegen ein
reiner Betriebs-Sicherheitswert, gebunden an die Lebensdauer der
`StreamingTextDecoder`-Instanz (wie `FileWatchHandler`s
`followWindowSize`), keine Datei-Eigenschaft. Stattdessen ein eigener,
separater Konstruktorparameter – genau wie `followWindowSize` kein Teil
irgendeiner "Datei-Konfiguration" ist.

**Verworfene Alternative – Prüfung nur einmal pro `Feed()`-Aufruf statt
einer Schleife:** Hätte für den heutigen, einzigen Aufrufer
(`FileWatchHandler`, dessen Follow-Fenster ohnehin nie mehr als
`followWindowSize` Bytes pro Zyklus liefert) ausgereicht, da
`maxLineBytes` (Standard 8 MiB) größer ist als `followWindowSize` (Standard
1 MiB). Verworfen, weil die Vorgabe "unter keinen Umständen Speicher
akkumulieren" als **Eigenschaft der Klasse selbst** verstanden wird, nicht
als "hält nur unter der aktuell einzigen bekannten Aufrufweise" – eine
Schleife kostet nichts Zusätzliches und macht die Garantie robust gegen
künftige, heute nicht vorhergesehene Aufrufer.

## 18. Text-Highlighting: Engine + Rendering

**Entscheidung:** Neues Modul `avtail::CompiledHighlightRules`
(`src/Common/Highlighting.h/.cpp`) implementiert das Regelwerk aus
[10] AVTail - Text Highlighting.md – reine, HWND-unabhängige Logik im
selben Stil wie `FileWindow`/`TextDecoder`/`ManualWindowPlanner`, per
Smoke-Test verifizierbar (`RunHighlightingSmokeTest`). `TextViewControl`
(`src/AVTail/TextViewControl.h/.cpp`) rendert die daraus resultierenden
`StyledSegment`s; `main.cpp` verdrahtet eine fest programmierte
Beispiel-Regelliste (`BuildExampleHighlightRules()`). Bewusst **nicht**
Teil dieser Änderung: die zentrale Pool-/Verweislisten-Verwaltung (global
vs. dateispezifisch), jede Persistenz/Konfigurations-UI dafür – siehe
`docs/ToDo.md`. *Stand GUI-Phase 10:* Die Beispielliste ist entfallen; die
Regeln kommen aus der Registry und werden im Highlighting-Dialog bearbeitet
(Abschnitt 34).

**Datenmodell** (`HighlightRule`/`HighlightStyle`/`WordBoundaryConfig`):
jede Formatierungsoption (Vordergrund-/Hintergrundfarbe, Schriftart,
-größe, Auszeichnung) ist per `std::optional` einzeln setzbar – die
Grundlage für das in [10] verlangte Layering (siehe unten).

**Matching direkt auf UTF-16, nicht auf UTF-8-Bytes:** siehe die Korrektur
in Abschnitt 2/12 weiter oben – `PCRE2::16BIT` matcht direkt auf dem schon
dekodierten `std::wstring`-Zeilentext, kein Byte→UTF16-Offset-Mapping
nötig. Wortgrenzen-Klassifikation (`\p{Z}`/`\p{P}`/`\p{Cc}`, siehe [10]
"ganzes Wort suchen") läuft über drei einmalig kompilierte 1-Zeichen-Muster
derselben PCRE2-Instanz statt über CRT-`iswspace`/`iswpunct` – garantiert
dieselbe Unicode-Tabellen-Version wie die eigentliche Regel-Suche.

**Prioritäts-/Layering-Algorithmus** (`ComputeStyledSegments()`): erste
(höchstpriorisierte) G-Regel mit Treffer gewinnt für die ganze Zeile;
F-Regeln vor ihr werden immer angewendet, F-Regeln danach nur bei
`highlightAlways`. Die betroffenen Text-Intervalle werden per
Grenzpunkt-Sweep (alle Spannen-Start-/Endpunkte als Stützstellen) in
atomare Teilintervalle zerlegt, statt ein Array pro Zeichen zu füllen –
bewusst so, weil die Kosten dadurch mit der Anzahl der Regel-**Treffer**
skalieren, nicht mit der Zeilenlänge (Prämissen-Dokument: Speicherverbrauch
darf mit keiner Eingabegröße unbegrenzt wachsen, auch nicht mit einer
sehr langen Zeile, siehe Abschnitt 17). Pro Intervall werden alle dort
zutreffenden F-Regeln in aufsteigender Priorität übereinandergelegt
(`ApplyOverlay()`) – nur von einer Regel explizit gesetzte Optionen
überschreiben, der Rest bleibt vom darunterliegenden Layer erhalten.

**"Fund invertieren" bei null Rohtreffern:** liefert bewusst **keinen**
Treffer (nicht "die ganze Zeile") – Klärung während dieser Session, in
[10] nachgetragen.

**Rendering (`TextViewControl`):** `DisplayLine` trägt jetzt optionale
`StyledSegment`s; eine unstilisierte Zeile (der häufige Fall) läuft
unverändert über einen einzigen `ExtTextOutW`-Aufruf. Für eine stilisierte
Zeile zeichnet `DrawStyledLine()` pro Segment einzeln, mit einem
lazy befüllten Font-Cache (`highlightFontCache_`, Schlüssel Familie +
Punktgröße + Dekoration-Bitmask). "Gesperrt" wird über
`SetTextCharacterExtra()` nachgebildet, "doppelt durchgestrichen" (keine
LOGFONT-Entsprechung) über zwei manuell gezeichnete Linien.

**Hintergrundfarben-Leck (Nachtrag, beim manuellen Testen gefunden):**
`DrawStyledLine()` ändert `SetTextColor`/`SetBkColor` pro Lauf, ohne sie am
Ende zurückzusetzen – jede nachfolgende Fläche, die sich auf den
"aktuellen" DC-Zustand verließ (Leerzeilen unterhalb des geladenen
Bestands, der Rest unterhalb der letzten Zeile, der Leerraum rechts neben
kurzem Text *innerhalb* einer bereits stilisierten Zeile, und – zunächst
übersehen – sogar der Fast-Path einer unstilisierten Zeile direkt nach
einer stilisierten Vorzeile), übernahm dadurch die zuletzt gesetzte
Highlighting-Farbe statt der Standardfarbe. Behoben: an allen betroffenen
Stellen wird vor dem jeweiligen Füllen explizit auf
`kBackgroundColor`/`kTextColor` zurückgesetzt, statt sich auf den
DC-Zustand vom Funktionsanfang zu verlassen.

### Variable Zeilenhöhe

**Anlass:** [10] verlangt "Die Zeilenhöhe wird dabei vom höchsten
vertikalen Platzbedarf bestimmt" – eine Zeile mit einer großformatig
hervorgehobenen Stelle muss höher werden als ihre Nachbarn. Die erste
Umsetzungsstufe hatte das bewusst zurückgestellt (feste `lineHeightPx_`,
größerer Text wurde an der Zeilenbox geclippt), weil das praktisch jede
höhenabhängige Berechnung in `TextViewControl` betrifft
(`VisibleLineCount()`, `MaxTopIndex()`, das Rendering selbst). In dieser
Folge-Session umgesetzt.

**Cache pro `DisplayLine`-Instanz, nicht separat/offset-indiziert:** Da
eine `DisplayLine` nach Erzeugung nie mutiert wird (nur per
`SetFollowLines()`/`AppendFollowLines()`/`ProvideManualWindow()`/Trim
ersetzt oder verworfen, Abschnitt 15), lebt und stirbt ein
Höhen-Cache-Eintrag automatisch mit seiner Zeile – kein zusätzliches
Speicherbegrenzungs-/Invalidierungs-Problem, das beim Trimmen aktiv
nachgeführt werden müsste. Zwei neue `mutable`-Felder auf `DisplayLine`
(`cachedHeightPx`, `cachedBaselineOffsetPx`, -1 = unberechnet) –
`mutable`, weil die Berechnung on-demand über eine `const`-Methode
(`EnsureLineMetricsCached()`) erfolgt, obwohl `ActiveLines()` nur `const&`
liefert.

**Ascent/Descent getrennt maximieren, nicht `tmHeight` insgesamt (Modus
`SharedBaseline`, Standard):** eine Zeile, die einen Font mit großem
Ascent UND einen anderen Font mit großem Descent gleichzeitig enthält,
braucht für beide unabhängig Platz – sonst landet die gemeinsame
Grundlinie an der falschen Stelle und ein Font überlappt/schneidet in die
Nachbarzeile (vertikale Unterschneidung). `maxAscent = max(...tmAscent)`,
`maxBelowBaseline = max(...tmHeight - tmAscent + tmExternalLeading)`,
Zeilenhöhe = Summe, Grundlinien-Versatz = `maxAscent`. Für eine
unstilisierte oder nur farblich (nicht größen-/schriftartlich)
hervorgehobene Zeile ist das Ergebnis exakt `lineHeightPx_`/`fontAscentPx_`
der Standardschrift – **keine Verhaltensänderung**, solange keine Regel
eine abweichende Schriftgröße setzt.

### Zweiter Ausrichtungsmodus: `VerticalAlignment::Centered`

**Anlass:** [10] sieht als Konfigurationsoption auch "vertikal zentriert"
statt gemeinsamer Grundlinie vor (Abschnitt "Optionen für das
Highlighting"). War zunächst nur als fehlender Rendering-Pfad in
`docs/ToDo.md` vermerkt (nicht nur als fehlender Konfigurationsschalter –
Klarstellung auf Nachfrage). In dieser Folge-Session ergänzt.

**Trivialer Ansatz (Auftraggeber-Entscheidung):** kein Grundlinien-
Ausgleich. Die Zeilenhöhe ist schlicht das größte `tmHeight` aller in der
Zeile benutzten Fonts (`EnsureLineMetricsCached()`s zweiter Zweig); jeder
Lauf wird beim Zeichnen bezogen auf sein **eigenes** `tmHeight` vertikal in
dieser Box zentriert (`DrawStyledLine()`:
`runY = rowTop + (rowHeight - eigenesTmHeight) / 2`, kein Bezug mehr auf
einen zeilenweiten `baselineOffsetPx`). Bei stark unterschiedlichen
Ascent-/Descent-Verhältnissen zwischen den Fonts einer Zeile wirkt das
optisch unruhig (keine gemeinsame Grundlinie) – das ist bewusst in Kauf
genommen, nicht ausgeglichen: "Sollte ein Benutzer tatsächlich Fonts mit
stark abweichendem Ascent und Descent im Regelwerk wählen, dann muss er
mit dem unruhigen Output leben."

**`TextViewControl::VerticalAlignment` (Enum: `SharedBaseline`/
`Centered`) + `SetVerticalAlignment()`:** anwendungsweite Einstellung,
Standard `SharedBaseline` (der in [10] spezifizierte Standard). Noch kein
Aufrufer setzt `Centered` – keine Konfigurationsschicht/UI dafür bisher
(siehe `docs/ToDo.md`), die Umschaltung ist aber bereits vollständig
funktionsfähig (manuell per Screenshot verifiziert, siehe unten) und
behandelt den einzigen dabei neu entstehenden Sonderfall korrekt:
`SetVerticalAlignment()` invalidiert den Höhen-/Grundlinien-Cache **aller**
aktuell geladenen Zeilen (`followLines_` UND `manualLines_` – beide können
unter dem alten Modus gecachte Werte tragen) und stößt eine
`MaxTopIndex()`-Neuberechnung an (wie bei einer Fenstergrößenänderung) –
ohne das würde eine bereits gecachte Zeile so lange im alten Modus
weiterrendern, bis sie zufällig ersetzt wird.

**Manuell verifiziert (Screenshot-gestützt):** mit `Centered` sitzt ein
großformatig hervorgehobenes Wort sichtbar auf einer anderen (tieferen)
Grundlinie als der umgebende Text derselben Zeile – im Gegensatz zum
`SharedBaseline`-Screenshot, wo es auf derselben Grundlinie sitzt –, ist
aber korrekt vertikal in seiner (durch das größte `tmHeight` bestimmten)
Zeilenbox zentriert.

**`VisibleLineCount()`/`MaxTopIndex()` – Vorwärts-/Rückwärts-Durchlauf
statt fixer Division:** `CountLinesForward(startIndex, budgetPx)` zählt
vorwärts ab `startIndex`, wie viele Zeilen in `budgetPx` passen (mindestens
eine, auch wenn schon die erste allein das Budget sprengt – gleiche
Floor-Semantik wie die alte `max(1, …)`-Formel). `FindTopIndexForBottom()`
ist der spiegelbildliche Rückwärts-Durchlauf ab dem Zeilenende – die neue
Grundlage von `MaxTopIndex()` (ersetzt `size - VisibleLineCount()`, das mit
variabler Höhe nicht mehr stimmen würde, da `VisibleLineCount()` jetzt
selbst von der Startposition abhängt). Beide holen sich EIN `HDC` für den
ganzen Durchlauf statt eines pro Zeile. Bei leerem Puffer (z.B. direkt nach
`Create()`) fällt `VisibleLineCount()` auf die alte feste Schätzung
zurück (`FlatLineCountEstimate()`, gebraucht von
`UpdateVerticalScrollBar()`s Bytes-pro-Bildschirm-Schätzung).

**Bild-Hoch/-Runter bleiben zeilenbasiert** (Auftraggeber-Entscheidung):
"eine Zeile Überlappung" zählt weiterhin Zeilen, nicht Pixel-Distanz – nur
die Pixel-*Positionierung* dieser Zeilen ist jetzt variabel. Keine
Umstellung auf reine Pixel-basierte Seitengröße.

**`ResolveFont()` wird `const`:** `highlightFontCache_` ist ein reiner
Cache (`mutable`); der bisherige `EnsureFont()`-Aufruf darin entfällt
ersatzlos (redundant – `font_` ist immer schon gültig, sobald eine
`DisplayLine` existieren kann, da `SetFollowLines()` selbst `EnsureFont()`
als ersten Schritt aufruft) – löst den Const-Konflikt, ohne echte
Nicht-Cache-Zustandsfelder `mutable` machen zu müssen.

**Rendering:** `PaintToBackBuffer()`s feste `for`-Schleife
(`y += lineHeightPx_`) wurde zu einer `while (y < height)`-Schleife, die
pro Iteration die tatsächliche (gecachte) Höhe der jeweiligen Zeile
erfragt – der bisherige separate "Rest unterhalb der letzten Zeile"-Block
entfällt ersatzlos (die Abbruchbedingung der Schleife deckt das ab).

**Manuell verifiziert (Screenshot-gestützt, kein automatisiertes
GUI-Test-Setup vorhanden – siehe Abschnitt 13):** eine Zeile mit einem
Wort in deutlich größerer, fetter Schrift rendert sichtbar höher als ihre
Nachbarn, mit korrekt gemeinsamer Grundlinie; `MaxTopIndex()`s
Rückwärts-Durchlauf positioniert bei einer Datei, die nicht komplett ins
Fenster passt und mehrere überhöhte Zeilen enthält, den Automodus trotzdem
exakt auf die letzte Zeile; Bild-Hoch/-Runter mit Zeilen-Überlappung über
überhöhte Zeilen hinweg funktioniert; Fenstergrößenänderung (inkl. sehr
klein) und Tastaturnavigation bleiben stabil.

**Umsetzungsstand:** Per Smoke-Test verifiziert
(`RunTextDecoderSmokeTest`: mehrschrittige und Einzelaufruf-Kürzung,
Zusammenspiel mit `discardLeadingFragment_`, `Reset()`-Verhalten,
`DecodeLineText()`-Markierung; `RunManualWindowPlannerSmokeTest`: Zähler,
`IsStalled()`, Reset durch Erfolg und durch frisches `BeginAt()`) sowie
end-to-end mit einer realen, live wachsenden 30→150-MB-Einzeilendatei (siehe
oben) – Speicherverbrauch nachweislich konstant über einen vollständigen
Testlauf mit `AVTailSmokeTests.exe` (alle Fälle grün) und einer manuellen
`AVTail.exe`-Sitzung.

**Noch offen (spätere, eigenständige Schritte, siehe auch `docs/ToDo.md`):**
- **Echte Statuszeile/UI-Anzeige** für beide Werte – aktuell nur bis
  zum Diagnose-Log verdrahtet (siehe oben).
- **Konfigurierbarkeit** von `maxLineBytes` und
  `maxConsecutiveEmptyReloads` per Kommandozeile/Konfigurationsdatei – in
  `docs/ToDo.md` vorgemerkt.
- Der manuelle "Stall"-Zustand ist bewusst nur an eine *Richtung*
  (Fenster-Rand-Nachladen) gebunden, nicht an "diese Datei hat generell ein
  Zeilenlängenproblem" – ein `IsStalled()==true` an einer Stelle der Datei
  sagt nichts über andere Stellen aus, und ein Sprung (`BeginAt()`)
  anderswohin startet bewusst mit einer sauberen Weste. Das ist Absicht
  (siehe "Verworfene Alternative" bei Abschnitt 15 zur Zentrierung), aber
  noch nicht mit dem Projektverantwortlichen als *das* gewünschte
  Langzeitverhalten bestätigt.

## 19. Anzeigefehler bei In-Place-Truncate+Rewrite eines verfolgten Files

**Anlass:** Beim manuellen Testen während der Text-Highlighting-Session
(Abschnitt 18) gemeldeter Anzeigefehler, der mit dem Highlighting-Code
nichts zu tun hat (`Highlighting.h/.cpp` separat verifiziert): eine bereits
verfolgte Textdatei wurde mehrfach in Notepad++ um Zeilen ergänzt und
gespeichert; danach fehlte wiederholt das erste Zeichen einer neu
hinzugekommenen Zeile, bzw. es erschien eine zusätzliche Leerzeile, die
alle folgenden Zeilen um eine Position verschob. Notepad++ speichert dabei
**in-place per Truncate+Rewrite** (`CreateFileW(CREATE_ALWAYS)` +
`WriteFile` auf denselben Pfad, kompletter Puffer neu geschrieben), nicht
per Rename-basiertem atomarem Ersetzen – auf Nachfrage vom
Projektverantwortlichen bestätigt.

**Root Cause:** `FileWatchHandler::HandleSizeChanged()` (Abschnitt 11)
entscheidet "Truncate oder Wachstum" ausschließlich über
`newSize <= previousFileSize_` – ein reiner Vergleich der beiden
Poll-Schnappschussgrößen. Läuft ein Truncate+Rewrite komplett innerhalb
eines einzigen Poll-Intervalls ab **und** ist die Datei am Ende größer als
vorher (der Normalfall: die Bearbeitung hat Zeilen hinzugefügt), bleibt der
zwischenzeitliche Schrumpf vollständig unbeobachtet – der gesamte Vorgang
wird als gewöhnliches `Appended` gemeldet. `FileViewManager` setzt seinen
`StreamingTextDecoder` aber nur bei `Loaded`/`Rotated`/`TruncatedInPlace`
zurück (`OnFileChangeEvent()`), nie bei `Appended`. Ein derart falsch
klassifiziertes Ereignis lässt den Decoder auf seiner alten
Offset-Buchführung sitzen, obwohl der Dateiinhalt an genau dieser Stelle
inzwischen ein anderer ist.

**Wichtige Gegenprobe (per Analyse, nicht nur Vermutung):** Die
Überlappungs-/Skip-Logik in `StreamingTextDecoder::Feed()` (Abschnitt 12/15,
`discardLeadingFragment_`) selbst ist für einen **monotonen** Schreibvorgang
– jede spätere Lese-Momentaufnahme ist ein echtes Präfix-Verlängern der
vorherigen, unabhängig vom Poll-Timing – nachweislich robust; ein reines
Anhängen ans Dateiende (auch über Truncate+Rewrite-des-ganzen-Puffers mit
unverändertem Präfix) heilt sich unabhängig vom Zeitpunkt, zu dem der
Poll-Thread zuschlägt, korrekt selbst. Die eigentliche Lücke ist die
**Klassifikation** in `FileWatchHandler`, nicht die Offset-Arithmetik im
Decoder – erst wenn eine *bereits bestätigte* Zeile sich nachträglich
ändert (z.B. weil eine frühere Zeile mit editiert wurde, während
`FileWatchHandler` den zwischenzeitlichen Schrumpf verpasst hat), bleibt
der veraltete Inhalt für immer stehen: der Decoder hält ihn für
abgeschlossen und liest an dieser Stelle nie wieder nach.

**Reproduziert:** `RunTruncateRewriteRaceSmokeTest`
(`src/Common/SmokeTests.cpp`) treibt `FileViewManager` über einen echten
Poll-Thread (5ms Intervall) und echte Datei-I/O; 60 Speicherzyklen, jeder in
zwei `WriteFile`-Aufrufe mit kurzem `Sleep` dazwischen aufgeteilt (Split-
Punkt pro Zyklus versetzt, um den Poll bei unterschiedlicher Phase
"mid-rewrite" zu erwischen), ein Teil der Zyklen ändert dabei auch eine
bereits vorhandene frühere Zeile, nicht nur Anhängen ans Ende. Vor dem Fix
verlässlich reproduzierbar (u.a. eine längst überholte, mehrere Zyklen
alte Zeile blieb dauerhaft in der Anzeige stehen, obwohl die Datei
zwischenzeitlich mehrfach neu geschrieben wurde) – exakt die Symptomklasse
"veraltete/verschobene Zeile" aus der Bug-Meldung.

**Fix:** `FileWatchHandler::PreviousFollowWindowStillMatches()` – bevor ein
beobachteter Größenanstieg als gewöhnliches Wachstum durchgereicht wird,
liest die Methode exakt den Byte-Bereich des zuletzt veröffentlichten
Follow-Fensters (`FollowSnapshot()`) frisch aus der Datei und vergleicht ihn
mit dem zuletzt bekannten Inhalt. Bei einem echten Anhängen stimmt das immer
überein (ein Schreiber fügt nur Bytes *nach* dem bisher Bekannten hinzu);
weicht es ab (oder lässt sich der Bereich nicht mehr vollständig
zurücklesen), wird der Vorgang wie ein beobachteter Schrumpf behandelt –
`FireTruncatedInPlace()` (aus dem bisherigen Schrumpf-Zweig
herausgezogen, jetzt von beiden Aufrufstellen genutzt) feuert ein
`TruncatedInPlace`-Event, das `FileViewManager` korrekt zu einem vollen
Decoder-Reset veranlasst. `FileChangeKind::TruncatedInPlace`s
Kommentar wurde entsprechend erweitert (nicht mehr nur "Datei ist
geschrumpft", sondern allgemeiner "Inhalt an bekannten Offsets stimmt nicht
mehr"). Kosten: ein zusätzlicher Re-Read von bis zu `followWindowSize_`
Bytes, aber nur bei einem tatsächlichen Wachstums-Ereignis, nicht auf dem
100ms-Heartbeat-Pfad.

**Verifiziert:** `RunTruncateRewriteRaceSmokeTest` läuft nach dem Fix über
mehrere Wiederholungen hinweg zuverlässig grün (10+ Läufe ohne einen
einzigen Fehlschlag), während er vor dem Fix bei jedem Lauf fehlschlug.
Vollständige Suite (`AVTailSmokeTests.exe`) grün auf x64 (`build/default`)
und x86-win7 (`build/x86-win7`), je mehrfach wiederholt.

**Noch offen:**
- Die zweite, ursprünglich vermutete Ursache (rename-basiertes atomares
  Ersetzen, das in einem isolierten Testaufbau mit `MoveFileExW` ->
  `ERROR_ACCESS_DENIED` scheiterte) ist für dieses Symptom nicht relevant,
  da Notepad++ nachweislich nicht so speichert – aber ungeklärt bleibt, ob
  dieses `ACCESS_DENIED` ein Artefakt des minimalen Testaufbaus war oder
  ein echtes AVTail-Verhalten, das bei einem anderen Editor (der tatsächlich
  Rename-basiert speichert) zuschlagen würde. Nicht weiter verfolgt, solange
  kein realer Editor mit diesem Speichermuster bekannt ist.
- `FileViewManager::OnFileChangeEvent()`s separater `RedetectEncodingOnRotation()`-
  Probe-Read (Abschnitt 12) liest die Datei bei `TruncatedInPlace`/`Rotated`
  ein zweites Mal, unabhängig vom bereits von `FileWatchHandler` gelesenen
  `followSnapshot` – bei einem noch laufenden Schreibvorgang können beide
  Reads unterschiedliche Momentaufnahmen sehen. Für das hier untersuchte
  Symptom nicht ursächlich (kein BOM/keine Kodierungsumschaltung im
  Testfall), aber als separate, noch nicht bewertete Verbesserungsmöglichkeit
  notiert.

## 20. Zeilen-Filterung, Phase 1: Engine + Ergebnisliste

**Anforderung:** [11] AVTail - Zeilen Filterung.md. Diese Session setzt nur
Phase 1 um (Filterengine inkl. Verwaltung der Ergebnisliste); die Anzeige
(Phase 2) folgt in einer eigenen Session. Vorab mit dem Projektverantwortlichen
abgestimmt (Diskussionspunkte aus [11] plus Rückfragen):

- **Page-Verwaltung an der Nahtstelle CF+T:** Option 2 aus [11]
  (teilgefüllte letzte CF-Page bleibt stehen), aber mit **Füllstand pro
  Page** statt Leereinträgen/1-basiertem Index – erhält den direkten
  Positionszugriff (Anzeige, Phase 2) und lässt negative Indexwerte für
  Marker frei. Die dauerhafte Überschreitung um eine Page ist ausdrücklich
  zugelassen; Speichergrenze damit hart `maxBytes + pageBytes`.
- **Rollover** (`Rotated`/`TruncatedInPlace`): die gespeicherten Offsets
  beziehen sich auf eine Datei, die es so nicht mehr gibt → Liste wird
  verworfen, **ohne** "Anfang fehlt"-Merker (bezogen auf die neue Datei
  fehlt nichts). Laufendes/pausiertes CF beginnt wieder bei 0, T läuft in
  der neuen Datei weiter. Nebeneffekt: die Liste ist dadurch immer nach
  Datei-Offset sortiert – Grundlage für den stabilen Anker der Anzeige.
- **Start:** es gibt genau ein `Start(mode)`; bei CF+T werden beide
  Teiloperationen gestartet. Pause/Fortsetzen/Stopp wirken danach getrennt.
- **T-Pause:** Zusatz zu [11] – beim Fortsetzen wird ein Lücken-Marker
  (`kFilterMarkerTailGap`, -2) eingefügt, sofern in der Pause Zeilen
  übersprungen wurden.
- **Stopp-Marker** (`kFilterMarkerCfStopped`, -1): die fehlenden Treffer
  liegen *unterhalb* des Markers (zwischen Stopp-Position und Ende des
  CF-Bereichs) → Anzeige in Phase 2 mit **Pfeilen nach unten** (Abweichung
  vom ursprünglichen Text in [11], abgestimmt).
- **Filterausdrücke:** dieselben Suchoptionen wie beim Highlighting
  (Regex/Suchtext, Groß-/Kleinschreibung, ganzes Wort). "Fund invertieren"
  spielt für die Filterung keine Rolle (ein Treffer heißt immer "Ausdruck
  gefunden").
- **Threads/Events:** eigener Worker-Thread der Engine; alle Events feuern
  ausschließlich dort (ein Ausführungskontext, analog [04]).

**Bausteine:**

- **`Matcher.h/.cpp`** (`SearchPattern`, `CompiledMatcher`,
  `WordBoundaryClassifier`): die reine Suche aus `CompiledHighlightRules`
  herausgezogen, damit Highlighting und Filterung garantiert dieselbe
  Suchsemantik haben. `Highlighting` fügt nur noch Scope/Invertierung/
  Priorität/Stil-Layering hinzu – reiner Umbau, Highlighting-Smoke-Test
  unverändert grün. `HighlightRule` bleibt bewusst flach (kein
  eingebettetes `SearchPattern`), damit bestehende Regeldefinitionen
  unverändert bleiben.
- **`FilterResultStore`** – reine Logik, kein Thread. `FilterHit` ist genau
  16 Bytes (Offset int64, Zeilenlänge uint32, Filterindex int16 – negativ =
  Marker), Standard 8 MiB ≙ 524288 Treffer, 100-KiB-Page ≙ 6400 Treffer.
  Alle Pages liegen in **einer** dateisortierten Folge
  (`std::deque<std::unique_ptr<Page>>`); die ersten `cfPageCount_` gehören
  zum CF-Bereich. Neue CF-Pages werden an der Bereichsgrenze eingefügt – es
  werden nur Zeiger verschoben, nie Treffer kopiert. Regelwerk:
  - Modus CF: der erste Treffer, der nicht mehr passt, wird verworfen,
    "Ende fehlt" gesetzt, CF endet ([11]).
  - Tail-Modi: Verdrängung immer der ersten Page. Müsste dabei eine
    **T**-Page verdrängt werden, während CF noch offen ist, würde jeder
    weitere CF-Treffer vor bereits verdrängten Treffern landen → CF wird
    abgebrochen (`AppendOutcome::CurrentFileAborted`, Zustand `Aborted`).
    CF-Pages (auch die gerade beschriebene) dürfen dagegen verdrängt werden,
    CF schreibt dann einfach in eine neue erste Page weiter.
  - Ablöschen: laufendes CF → "Anfang fehlt"; nur T → neue, vollständige
    Liste.
- **`LineFilterEngine`**:
  - **CF** läuft auf dem Worker-Thread (`THREAD_PRIORITY_BELOW_NORMAL`) mit
    eigenem `FileWindow` + `StreamingTextDecoder` in 1-MiB-Blöcken ab
    `contentStartOffset` – die in Abschnitt 12 vorgesehene
    Wiederverwendung des Decoders für einen sequenziellen Gesamtdatei-Scan.
    Ziel: im Modus CF die jeweils aktuelle Dateigröße (bewegliches Ende),
    bei CF+T die Nahtstelle B.
  - **T** hängt als zweiter Empfänger am Event-Strom des `FileViewManager`
    (neu: `SetLineObserver()`) und wertet dessen neue Zeilen direkt auf dem
    `FileWatchHandler`-Thread aus; neue Treffer wecken nur den Worker. Ein
    Höchststand (`tailNextOffset_`) verwirft erneut gelieferte Zeilen (z.B.
    das synthetische `Loaded` nach einem Kodierungswechsel).
  - **Nahtstelle B:** T wird mit dem ersten Zeilen-Event nach dem Start
    wirksam; B = Offset der ersten neuen Zeile, sonst Beginn der
    unvollständigen letzten Zeile, sonst Dateigröße. CF nimmt nur Zeilen vor
    B, T nur ab B – exakte Partition, auch für eine Zeile, die gerade über B
    hinweg geschrieben wird. CF beginnt bei CF+T erst, wenn B bekannt ist
    (spätestens nach einem Poll-Intervall).
  - **Generationszähler** (Start/Rollover) verwirft Ergebnisse eines
    Blocks, den der Worker noch aus der alten Datei gelesen hat.
  - **Events** (`FilterEvent`, gebündelte Flags plus kompletter
    `FilterStatus`): `listReset`, `resultsChanged`, `evicted`, `progress`
    (Prozent bezogen auf das bewegliche Ziel), `currentFileFinished`,
    `stateChanged`. Zustandswechsel sofort, alles andere höchstens alle
    100 ms.
  - Die Engine muss vor `FileViewManager::Start()` konstruiert und nach
    `FileViewManager::Stop()` zerstört werden (Observer-Registrierung ist
    wie der Line-Callback nur vor `Start()` erlaubt).
- **`main.cpp`:** fest verdrahtete Beispiel-Filterliste
  (`BuildExampleFilters()`), Steuerung per Funktionstaste im
  Nachrichtenloop (F5 Start CF+T, Shift+F5 CF, Ctrl+F5 T; F6
  Pause/Fortsetzen CF, Shift+F6 Stopp CF; F7 Pause/Fortsetzen T; F8
  Ablöschen; F9 Status + erste/letzte Treffer), Ausgabe nur per
  `OutputDebugStringW`.

**Verifiziert:** `RunFilterResultStoreSmokeTest` (Page-Geometrie, Überlauf
in allen drei Modi, CF-Pages vor T-Pages, teilgefüllte CF-Page bleibt stehen,
CF-Abbruch statt T-Verdrängung, Stopp-Marker-Position, Ablöschen) und
`RunLineFilterEngineSmokeTest` (echte Datei-I/O über `FileViewManager`:
CF über ~2,5 MiB mit Ausdruck-Priorität, Events; CF+T mit parallelem
Anhängen – jeder Treffer genau einmal, sortiert; T-Pause mit Lücken-Marker;
Ablöschen; Rollover per In-Place-Truncate+Rewrite; CF-Stopp; CF mit voller
Liste; leere Filterliste), beide in `src/Common/FilterSmokeTests.cpp`.
Gesamte Suite grün auf x64 und x86-win7, x64 mehrfach wiederholt ohne
Ausfall.

**Noch offen:**
- **Phase 2 – Anzeige:** umgesetzt, siehe Abschnitte 21–23.
  vorgeschlagen und im Grundsatz abgestimmt
  (Vererbung): zuerst eine gemeinsame Basisklasse (`TextViewBase`: Fenster,
  Fonts, Back-Buffer, `DrawStyledLine`, Zeilenhöhen, horizontales Scrollen,
  Eingabe → virtuelle Scroll-Aktionen) aus `TextViewControl` herausziehen,
  dann `FilterResultView` daneben. Begründung: `TextViewControl`s gesamte
  Navigation (Rollbalken, `ManualWindowPlanner`, Nachladefenster) rechnet in
  Datei-Byte-Offsets; Filtertreffer liegen dünn und ungleichmäßig verteilt,
  ein Byte-Fenster enthält mal keinen, mal Hunderttausende davon. Die
  Trefferansicht navigiert stattdessen über die Position in der Liste
  (exakter, zeilengenauer Rollbalken möglich) mit dem Datei-Offset als
  stabilem Anker (`LowerBound()`), lädt den Text fensterweise per
  Offset/Länge nach (aufeinanderfolgende Zeilen in einem Lesevorgang) und
  zeigt die Marker als synthetische Zeilen (↑ verdrängter Anfang, ↓ Ende
  fehlt bzw. CF gestoppt, Lücken-Marker nach T-Pause).
- Eine Zeile, deren Rohbytes an der Nahtstelle B bei gleichzeitigem
  Overload (Follow-Puffer hinter der Dateigröße) nur teilweise geschrieben
  waren, kann in diesem seltenen Fall weder von CF noch von T erfasst
  werden (B = Dateigröße fällt dann mitten in die Zeile) – bewusst in Kauf
  genommen.
- Nach einem Kodierungswechsel bleiben bereits gefundene Treffer stehen
  (Offsets bleiben gültig), sie werden nicht unter der neuen Kodierung neu
  bewertet.

## 21. `TextViewBase`: gemeinsame Basis für Haupt- und Trefferansicht

**Anlass:** Phase 2 der Zeilen-Filterung (Abschnitt 20, "Noch offen"): die
Trefferliste bekommt ein eigenes Steuerelement (`FilterResultView`), das per
Vererbung auf dem vorhandenen Anzeige-Control aufbaut – vom
Projektverantwortlichen so gewünscht. Direkt von `TextViewControl` zu erben
scheidet aus, weil dessen gesamte vertikale Navigation (Rollbalken in
Datei-Bytes, `ManualWindowPlanner`, Follow-/Manual-Puffer) für eine dünn
besetzte Trefferliste nicht passt und in einer Unterklasse nur mitgeschleppt
und bekämpft würde. Deshalb zuerst dieser reine Umbau ohne
Verhaltensänderung.

**Entscheidung:** Neue abstrakte Basisklasse `TextViewBase`
(`src/AVTail/TextViewBase.h/.cpp`) mit allem, was von der Datenquelle
unabhängig ist: Fensterklasse/WndProc, Standardschrift und
Highlight-Font-Cache, Double-Buffer-Rendering, `DrawStyledLine()`, variable
Zeilenhöhe inkl. `VerticalAlignment` (Abschnitt 18), horizontales Scrollen,
Tastatur/Mausrad/Rollbalken-Dispatch. `DisplayLine` und `VerticalAlignment`
wandern mit (für Aufrufer über `TextViewControl::DisplayLine` weiterhin
unverändert erreichbar – `main.cpp` musste nicht angepasst werden).
`TextViewControl` erbt davon und behält nur Follow-/Manual-Puffer,
`ManualWindowPlanner`, den dateigrößen-skalierten Rollbalken und alle
Modus-Übergänge.

**Schnittstelle (Template-Method-Muster)** – die Basis ruft, die abgeleitete
Klasse entscheidet:
- `ActiveLines()` – der gerade gerenderte Puffer.
- `ScrollVerticalTo(index)` – Pfeiltasten, Bild↑/↓, Mausrad,
  Rollbalken-Pfeile; zuständig für Klemmen, Modus-/Nachladelogik,
  vertikalen Rollbalken, Neuzeichnen.
- `UpdateVerticalScrollBar()`.
- `JumpToStart()`/`JumpToEnd()` – Strg+Pos1/Strg+Ende, `SB_TOP`/`SB_BOTTOM`
  (bei `TextViewControl`: Sprung zu Offset 0 bzw. Follow-Modus).
- `OnVerticalThumb(trackPos)` – Ziehen des Schiebers; was eine Position
  bedeutet, weiß nur die abgeleitete Klasse (bei `TextViewControl` die
  `kScrollRangeMax`-Skalierung auf Datei-Bytes).
- `ForgetLineMetrics()` – Zeilenhöhen-Cache in ALLEN Puffern verwerfen
  (`SetVerticalAlignment()`).
- `OnLayoutChanged()` – nach Größen-/Metrikänderung neu klemmen
  (`TextViewControl`: im Follow-Modus wieder ans Ende heften).

**Zerstörung:** der Basis-Destruktor läuft, wenn der abgeleitete Teil
bereits abgebaut ist – eine von `DestroyWindow()` ausgelöste Nachricht
dürfte dann keine virtuelle Methode mehr erreichen. Das Fenster wird deshalb
vorher vom Objekt gelöst (`GWLP_USERDATA` = 0), `OnDestroy()` (nicht
virtuell) danach direkt aufgerufen. Zusätzlich löst `WM_NCDESTROY` die
Verbindung, falls das Fenster zuerst von außen zerstört wird, damit der
Destruktor es nicht ein zweites Mal zerstört.

**Verifiziert:** Build x64 und x86-win7 ohne Warnungen, Smoke-Suite grün
(betrifft das Control nicht direkt, aber den gemeinsamen Build). Manuell in
der echten Anwendung per Tastatur-/Nachrichten-Automation plus Screenshots
mit einer 50000-Zeilen-Datei (ca. 3 MB): Start im Follow-Modus am
Dateiende, Highlighting unverändert; Anhängen folgt dem Ende; Bild↑ ×3
wechselt in den manuellen Modus (exakt 3 × Seitenhöhe); Anhängen im
manuellen Modus bewegt die Ansicht nicht; Strg+Pos1 springt an den
Dateianfang (Nachladen über `JumpToStart()`); Strg+Ende zurück in den
Follow-Modus inkl. der zwischenzeitlich angehängten Zeilen; Verkleinern des
Fensters hält das Ende; horizontales Scrollen; `SB_TOP`/`SB_BOTTOM` direkt
ans Control; Beenden ohne Absturz/Fehlerbericht.

**Noch offen:** `FilterResultView` selbst (Abschnitt 20, "Noch offen").

## 22. Verzögertes Highlighting: erst beim Zeichnen, nur sichtbare Zeilen

**Anlass:** Vom Projektverantwortlichen gemeldet: deutliche Hänger beim
schnellen seitenweisen Scrollen, offenbar an den Puffergrenzen. Vermutet
wurde zunächst die neue Debug-Ausgabe der Filter-Engine (Abschnitt 20).

**Messung** (temporäre, per Umgebungsvariable aktivierte Zeitmessung im
UI-Thread, nicht eingecheckt; 300000-Zeilen-Datei, ca. 19 MB, schnelles
Bild↑ per Eingabe-Automation): beim Eintreffen eines manuellen
Nachladefensters (1 MiB, 16549 Zeilen) kostete `DecodeDisplayLines()` in
`main.cpp` – Dekodieren **plus Highlighting jeder einzelnen Zeile**,
synchron im UI-Thread –

| Stand | Build | Highlighting | Dekodieren + Highlighting |
|---|---|---|---|
| `00f416b` (vor Abschnitt 20/21) | Debug | an | 958 ms |
| `a0165cc` (nach Abschnitt 21) | Debug | an | 965 ms |
| `00f416b` | Debug | aus | 84 ms |
| `a0165cc` | Release | an | 115 ms |

Die Filter-Engine war dabei nicht aktiv (ihre Ausgaben entstehen nur bei
laufender Filterung); Abschnitte 20/21 sind nicht die Ursache. Die
Ursache ist das Highlighting aus Abschnitt 18, das für jede Zeile eines
kompletten Nachladefensters vorab lief – im Debug-Build rund 53 µs pro
Zeile –, obwohl immer nur eine Bildschirmseite davon sichtbar ist. Vor
Abschnitt 18 lag derselbe Pfad unter 100 ms, deshalb trat das Problem
"früher" nicht auf.

**Entscheidung:** Highlighting erfolgt – wie [10] es ohnehin formuliert
("Das Text Highlighting erfolgt zum Anzeigezeitpunkt") – erst beim
Zeichnen/Vermessen einer Zeile:

- `TextViewBase::SetSegmentProvider()` nimmt eine Funktion Text →
  `StyledSegment`s entgegen (`main.cpp`: `CompiledHighlightRules::
  ComputeStyledSegments()`); `TextViewBase::SegmentsOf()` berechnet die
  Segmente einer Zeile beim ersten Zugriff und legt sie in
  `DisplayLine::segments` ab (`segmentsComputed` als Merker, beide
  `mutable` wie der Zeilenhöhen-Cache). Alle Leser in `TextViewBase`
  (Fast-Path-Prüfung, Zeilenhöhe, `DrawStyledLine()`) gehen über
  `SegmentsOf()`.
- Die Zeilenhöhen-Arithmetik (`CountLinesForward()`/
  `FindTopIndexForBottom()`) fragt ohnehin nur etwa eine Bildschirmseite
  ab – damit wird auch nur diese hervorgehoben.
- `main.cpp`s `DecodeDisplayLines()` dekodiert nur noch.
- `ForgetLineMetrics()` wird durch `ForEachLineBuffer()` ersetzt: die
  abgeleitete Klasse liefert alle ihre Puffer, die Basis verwirft darüber
  selbst jede Cache-Art (Zeilenhöhen bei `SetVerticalAlignment()`,
  Segmente + Zeilenhöhen bei `SetSegmentProvider()` – z.B. für eine
  künftige Regel-Rekonfiguration).
- Thread: der Provider läuft ausschließlich auf dem UI-Thread – derselbe,
  der `CompiledHighlightRules` (nicht thread-sicher) auch vorher schon
  allein benutzte.

**Ergebnis** (gleiche Messung, Debug): Dekodieren eines Nachladefensters
66–72 ms, gesamter UI-Block beim Eintreffen 100–115 ms (vorher ca.
1000 ms); `WM_PAINT` inkl. Highlighting der sichtbaren Zeilen 2–3 ms;
Tastendruck im Mittel 2,7 ms. 1500 × Bild↑ über fünf Nachladefenster
hinweg, Highlighting korrekt; Regel mit vergrößerter Schrift (variable
Zeilenhöhe) im Follow-Modus beim Anhängen korrekt; Smoke-Suite grün auf
x64 und x86-win7. Die `FilterResultView` profitiert davon automatisch.

**Noch offen:**
- Die verbleibenden ~100 ms (Debug; Release etwa ein Zehntel) sind das
  Zerlegen und Dekodieren des ganzen 1-MiB-Fensters
  (`FileViewManager::DisplayLines()` + `DecodeLineText()`), weiterhin im
  UI-Thread. Ließe sich bei Bedarf auf den `FileWatchHandler`-Thread
  verlagern (Fenster dort vor-dekodieren) – derzeit nicht nötig.

## 23. `FilterResultView`: Anzeige der Filter-Ergebnisliste (Phase 2)

**Anforderung:** [11] AVTail - Zeilen Filterung.md, Abschnitt "Anzeige".
Vom Projektverantwortlichen abgestimmt: Trefferansicht unterhalb der
Hauptansicht mit verschiebbarem Trenner, ausgeblendet bis zum ersten
Filterstart; Folgen wie in der Hauptansicht (Scrollen nach oben verlässt es,
Strg+Ende bzw. Erreichen des Endes nimmt es wieder auf), kein eigenes
Bedienelement.

**Bausteine:**
- **`FilterResultView : TextViewBase`** (`src/AVTail/FilterResultView.h/.cpp`)
  – erbt Rendering, Highlighting (verzögert, Abschnitt 22), Fonts und
  Eingabe, ersetzt nur die vertikale Navigation (Abschnitt 21):
  - **Zeilenmodell:** Zeile 0 ggf. Marker "Anfang verdrängt", dann je
    Listeneintrag eine Zeile, am Ende ggf. Marker "Ende fehlt". Die Liste
    liegt komplett im Speicher, die Zeilenzahl ist exakt → **zeilengenauer
    Rollbalken** (ab 1 000 000 Zeilen skaliert, praktisch nicht erreichbar).
  - **Fenster:** geladen werden höchstens `kWindowHits` (600) Einträge bzw.
    `kWindowTextBudgetBytes` (2 MiB) Rohtext um die sichtbare Position;
    näher als `kReloadMarginRows` (100) am Fensterrand → neues Fenster um
    die Zielposition. Beim Neuladen werden bereits geladene Zeilen (gleicher
    Offset/gleiche Länge) inkl. berechnetem Highlighting übernommen – neu
    gelesen werden nur neue Treffer.
  - **Anker:** wie in der Hauptansicht der Datei-Offset (Liste ist nach
    Offset sortiert, Abschnitt 20). Ändert sich die Liste während manueller
    Navigation, wird zuerst geprüft, ob sich der geladene Ausschnitt nur in
    der Liste verschoben hat (CF hat davor eingefügt) – dann nur Index
    nachführen, sonst über `LowerBound()` um die oberste sichtbare Zeile neu
    laden.
  - **Marker-Zeilen** (grau, je 20 Zeichen): ↑ (U+2191) Anfang verdrängt;
    ↓ (U+2193) Ende fehlt bzw. CF gestoppt; … (U+2026) Lücke nach T-Pause.
    Ursprünglich war für die Lücke ⋯ (U+22EF) vorgesehen – fehlt in der
    Standardschrift (Kästchen), daher das in WGL4 enthaltene U+2026.
  - **Ein Puffer statt zwei** – bewusste Vereinfachung gegenüber [11]
    ("doppelte Pufferhaltung während der manuellen Navigation"): der Grund
    für die zwei Puffer der Hauptansicht (asynchrones Nachladen von der
    Platte, das Dateiende darf dabei nicht verloren gehen) entfällt hier –
    das Listenende ist über den Index im Speicher jederzeit verlustfrei
    erreichbar, die wenigen Zeilen eines Fensters werden synchron gelesen.
- **`FilterLineReader`** (`src/Common`) – liest Trefferzeilen per
  Offset/Länge über ein eigenes `FileWindow`; Treffer mit höchstens
  `kMaxGapBytes` (4 KiB) Abstand werden zu einem Lesevorgang von höchstens
  `kMaxRunBytes` (1 MiB) zusammengefasst ([11]: "Direkt aufeinander
  folgende Zeilen in der Ergebnismenge in einem Vorgang einlesen"). Nicht
  lesbare Zeilen (Datei inzwischen kürzer) → leerer Eintrag +
  `incomplete`, kein Abbruch. Smoke-Test `RunFilterLineReaderSmokeTest`.
- **`LineFilterEngine::CopyWindow()`** – Ausschnitt + Gesamtzahl + beide
  Merker aus einem Lock, damit Fenster und Rollbalken nie aus zwei
  Listenständen stammen.
- **`main.cpp`:** `FilterViewSource` (Adapter Engine + Reader +
  `FileViewManager::CurrentDecoderConfig()`); Engine-Events werden
  gebündelt per `PostMessage` (`kFilterChangeMessage`, höchstens eine
  unterwegs, `listReset` wird gesammelt) an den UI-Thread übergeben;
  Trenner als Streifen Hauptfenster zwischen beiden Controls
  (`LayoutChildren()`, Ziehen per Maus, Startaufteilung 60/40); Filterstatus
  im Fenstertitel (es gibt noch keine Statusleiste).

**Verifiziert** (echte Anwendung, Eingaben per `PostMessage`/
`SendMessage` direkt an die AVTail-Fenster, Screenshots):
300000-Zeilen-Datei – CF+T liefert 68572 Treffer (= erwartete Anzahl),
Ende sichtbar, Highlighting korrekt; T folgt beim Anhängen; F7-Pause →
Treffer aus der Pause fehlen, Lücken-Marker; Shift+F6 während CF läuft →
Stopp-Marker nach dem letzten CF-Treffer, T-Treffer danach; manuelle
Navigation inkl. Fenster-Nachladen, Anhängen bewegt die manuelle Ansicht
nicht; `SB_TOP`/`SB_BOTTOM`; 600000-Zeilen-Datei, jede Zeile ein Treffer –
nur CF: 518400 Treffer (81 Pages), ↓-Marker am Ende; CF+T: Anfang
verdrängt (erster Treffer 076800), ↑-Marker oben; Trenner ziehen; Beenden
ohne Absturz. Smoke-Suite grün auf x64 und x86-win7.

**Nebenbefund Quelltext-Kodierung:** die Marker-Zeichen standen zuerst als
UTF-8-Literale im Quelltext (`L'↑'`). MSVC liest Quelltexte ohne BOM als
Windows-1252 – angezeigt wurde "â". Jetzt als Zahlenwert
(`static_cast<wchar_t>(0x2191)`); die übrigen Quelltexte enthalten keine
Nicht-ASCII-Zeichen.

**Noch offen:**
- Nicht automatisiert prüfbar und daher nur von Hand zu testen: Ziehen
  des Rollbalken-Schiebers in der Trefferansicht.
- Eine Zeile der Trefferansicht zeigt nicht, welcher Filterausdruck
  getroffen hat (`FilterHit::filterIndex` ist vorhanden) und bietet keinen
  Sprung zur Fundstelle in der Hauptansicht – beides naheliegende
  Erweiterungen, nicht spezifiziert.
- Statusanzeige nur im Fenstertitel – eine echte Statusleiste fehlt
  weiterhin (siehe auch Abschnitt 17).

## 24. GUI Phase 1: Titelzeile, Hauptmenü, Anzeige in Tabs

**Anforderung:** [12] GUI (in Phasen).md, Phase 1. Ausgangsstand ist in
`docs/GUI-Baseline.md` festgehalten. Rückfragen und Antworten des
Projektverantwortlichen (im Folgenden "Rückfrage n"):
1. Recent-Liste in **HKCU** statt HKLM (pro Benutzer).
2. Bereits offene Datei erneut öffnen → **Rückfrage**, ob eine zweite
   Ansicht geöffnet werden soll; Ja = weiterer Tab, Reiter nummeriert
   ("MyFile.txt (1)", "MyFile.txt (2)") – so lassen sich mehrere
   Filtersätze parallel verfolgen; Nein = zum offenen Tab wechseln.
3. "Follow Tail" aus = Start am Dateianfang im manuellen Modus; passt die
   Datei auf eine Seite, ist das Ende sichtbar und das Folgen aktiv.
4. Oberflächensprache später wählbar; Start mit Englisch, das zugleich
   Fallback für unbekannte Sprachen ist.
5. Tastenkürzel Strg+O, Strg+W/Strg+F4, Strg+(Umschalt+)Tab; Mittelklick
   auf einen Reiter schließt ihn.
6. Kommandozeile: beliebig viele Pfade, je ein Tab (Tail-Modus); ohne
   Argument leeres Hauptfenster.
7. Recent-Einträge nicht existierender Dateien nur ausblenden; Netzwerkpfade
   ungeprüft anzeigen (erster Ansatz).
8. Mehrfachauswahl im Öffnen-Dialog; auch per Kommandozeile geöffnete
   Dateien kommen in die Recent-Liste.
9. T-Symbol nur bei laufendem (nicht pausiertem) T.
10. Aktivitätsanzeige zählt angehängte Zeilen; Overload = rot;
    Rotation/Truncate zählen als Änderung, nicht als Zeilen.
11. Dateigröße unter 1 KiB in Bytes ("512 B").

**Bausteine:**
- **`FileTab`** (`src/AVTail/FileTab.h/.cpp`) – alles, was zu einer
  angezeigten Datei gehört und bis dahin als globale Variablen in
  `main.cpp` lag: `FileViewManager`, `LineFilterEngine` mit eigenem
  (heute noch fest verdrahtetem) Filtersatz, Haupt- und Trefferansicht,
  Trenner (Abschnitt 23), `ActivityMeter`. Jeder Tab hat ein eigenes
  **Container-Fenster**, das zugleich **Ziel der `PostMessage`s** der
  Hintergrund-Threads ist (Zeilen-Events, Filter-Events). Damit braucht es
  keine Tab-IDs/Nachschlagetabellen, und beim Schließen eines Tabs werden
  nach dem Joinen der Threads gezielt nur die noch wartenden Nachrichten
  dieses Fensters abgeräumt (`DiscardPendingMessages()`). Alle Tabs laufen
  permanent weiter (Follow-Puffer, T-Filter, CF bis zum Ende) – Sichtbarkeit
  ist reine Fenstersache. Die Highlighting-Regeln teilen sich alle Tabs
  (`shared_ptr`, nur UI-Thread); eigene Regelsätze je Datei sind eine
  spätere Phase.
- **`MainWindow`** (`src/AVTail/MainWindow.h/.cpp`) – Titelzeile, Menü,
  Accelerator-Tabelle, Tab-Leiste. Die Tab-Leiste ist ein **natives
  Tab-Control**, das nur die Reiter zeichnet; die Tab-Container liegen als
  Geschwister darüber (nicht als Kinder des Tab-Controls). Schließen:
  der rechte Nachbar wird aktiv, sonst der linke ([12]); "Close
  other/right/left/all" laufen über dieselbe Routine (`CloseTabs()`).
  Menüpunkte, die nichts bewirken würden, werden ausgegraut.
- **Titelzeile:** `AVTail - <Dateiname> (<Größe>)` des aktiven Tabs, live
  über den Change-Callback des Tabs; `FormatFileSize()`
  (`src/Common/DisplayText`): B unter 1 KiB, sonst KiB/MiB/GiB mit einer
  Nachkommastelle, Punkt als Dezimaltrenner; rundet ein Wert auf 1024.0,
  wird die nächste Einheit genommen. Der Filterstatus ist aus dem Titel
  verschwunden (jetzt Reiter-Symbol bzw. F9-Diagnose).
- **Öffnen-Dialog** (`OpenFileDialog.cpp`): `IFileOpenDialog` +
  `IFileDialogCustomize::AddCheckButton()` für "Follow Tail" – ab Vista,
  also auch Windows 7; keine eigene Dialogvorlage/Hook-Prozedur nötig, und
  die gelieferten Pfade sind nicht auf MAX_PATH begrenzt (Abschnitt 8).
  Verworfen: `GetOpenFileName` mit Hook-Vorlage (alter Dialogstil,
  deutlich mehr Code für eine Checkbox). Voraussetzung: STA-COM in
  `wWinMain`. Der Dialog pumpt die Thread-Nachrichten, die Tabs
  aktualisieren sich also während er offen ist weiter ([12]).
- **"Follow Tail" aus:** `FileTab` ruft nach dem *ersten* `Loaded`
  `TextViewControl::ShowFileStart()` (= Strg+Pos1-Sprung). Passt die Datei
  auf eine Seite, steht die Ansicht schon oben und folgt einfach weiter
  (Rückfrage 3); spätere `Rotated`/`TruncatedInPlace` werden wie bisher als
  neue Datei verfolgt.
- **Mehrfachansichten:** Pfadvergleich über den vollständigen Pfad
  (`GetFullPathNameW`) ohne Groß-/Kleinschreibung (`SamePath()`).
  `RenumberViews()` vergibt Nummern stabil (neue Ansicht = höchste + 1) und
  nimmt sie der letzten verbliebenen Ansicht wieder ab.
- **Recent-Liste:** Logik in `RecentFileList` (`src/Common`, ohne
  Persistenz), Speicherung in `RecentFilesRegistry` unter
  `HKCU\Software\Aargenveldt\AVTail\RecentFiles` (Werte "0", "1", …).
  **HKCU statt HKLM** (Rückfrage 1): unter HKLM darf ein normaler Benutzer
  ohne Adminrechte nicht schreiben, und die Liste ist benutzerbezogen. Vor
  jedem Ändern und beim Aufklappen des File-Menüs wird die Liste neu aus
  der Registry gelesen – parallel laufende Instanzen überschreiben sich so
  höchstens in einem schmalen Zeitfenster, statt sich gegenseitig ganze
  Listen zu verwerfen. Das Untermenü wird beim Aufklappen des **File**-
  Menüs (nicht erst des Untermenüs) neu aufgebaut, weil nur dann noch
  entschieden werden kann, ob "Open Recent Files" selbst ausgegraut sein
  muss. Kürzel `&0`–`&9` (der Ziffernblock liefert bei NumLock dieselben
  Zeichen), Haken für offene Dateien, `&` im Pfad verdoppelt. Pfade über
  50 Zeichen kürzt `AbbreviatePath()` nach [12]: Laufwerk bzw. erste fünf
  Zeichen bleiben, Dateiname möglichst vollständig (sonst
  "erste 10…10 vor der Extension.ext"), vom Verzeichnis so viele ganze
  Ordner von hinten wie passen.
- **Reiter** (Owner-Draw, `TCS_OWNERDRAWFIXED`): Name gekürzt per
  `AbbreviateFileName()` (n = 30, mindestens 20), dann ein Abstand von der
  Breite eines "W", dann Filtersymbol und Aktivitätsanzeige. Den Platz für
  die Symbole reserviert ein **Trick**: eine Image-Liste mit einem leeren
  Bild genau dieser Breite – das Tab-Control rechnet sie in jede
  Reiterbreite ein, gezeichnet wird das Bild nie. Verworfen: angehängte
  Leerzeichen im Reitertext (abhängig von Schrift/Laufweite) und
  `TCS_FIXEDWIDTH` (alle Reiter gleich breit). Größen relativ zur
  UI-Schrift (Segoe UI aus `SPI_GETNONCLIENTMETRICS`); leicht erhöhter
  Innenabstand (`TCM_SETPADDING`), damit die fünf Balken unterscheidbar
  bleiben (Balkenabstand 1 px).
  **Aktiver Reiter** (Nachtrag auf Wunsch des Projektverantwortlichen):
  Name in Fettschrift und eine Akzentleiste oben in der
  Systemhervorhebungsfarbe (`COLOR_HIGHLIGHT`). Das Tab-Control bekommt die
  *fette* Schrift, weil es die Reiterbreiten nach seiner Schrift bemisst –
  sonst würde der Name auf dem aktiven Reiter abgeschnitten; inaktive
  Reiter werden normal gezeichnet und haben dadurch etwas Luft. Die Leiste
  sitzt um `SM_CYEDGE` unter der Oberkante von `rcItem`: den Rahmen dort
  zeichnet das Theme erst nach dem Owner-Draw und überdeckte sie sonst
  teilweise (gemessen).
- **`ActivityMeter`** (`src/Common`): Zeilen/s über die letzten 3 s →
  1–5 leuchtende Balken (blau ≤ 10, grün ≤ 20, gelb ≤ 50, orange ≤ 100,
  rot darüber), keiner ohne Zeilen, grau nach 10 s ohne jede Änderung.
  Overload = rot für die Dauer des Fensters; das erste Laden zählt nicht
  (ein frischer Tab ist grau). Zeit wird hineingereicht (testbar ohne
  Warten); Speicher je Ereignis ein Eintrag, begrenzt durch den Poll-Takt.
- **Filtersymbol:** laufendes CF hat Vorrang (Dreieck mit zwei
  Querstrichen darüber, der untere doppelt so stark wie der obere – Nachtrag
  des Projektverantwortlichen; grün mit laufendem T, magenta ohne), sonst
  laufendes T (leuchtend grünes Dreieck, grau wenn die Aktivitätsanzeige
  grau ist); pausierte Teiloperationen zeigen nichts (Rückfrage 9). Das
  Dreieck hat in allen Varianten dieselbe Größe und Lage (die Querstriche
  liegen in einem fest dafür reservierten Bereich darüber), gezeichnet
  Zeile für Zeile statt per `Polygon()` – pixelgenau und deckungsgleich.
- **Aktualisierung der Reiter:** 500-ms-Timer; neu gezeichnet werden nur
  Reiter, deren Anzeige sich gegenüber dem zuletzt gezeichneten Stand
  geändert hat – nötig, weil z.B. das Grauwerden ohne eigenes Ereignis
  eintritt. **Fehler behoben:** bei diesem Neuzeichnen erneuert das
  Tab-Control den Hintergrund nicht zuverlässig – nach dem Ende einer
  CF-Suche blieb unter dem grauen T-Dreieck ein grüner Rand des vorherigen
  (damals anders platzierten) Symbols stehen. Der Symbolbereich wird jetzt
  vor dem Zeichnen mit der Reiter-Hintergrundfarbe gefüllt; die Farbe wird
  im "W"-Abstand zwischen Name und Symbol aus dem Reiter selbst gelesen
  (`DrawThemeBackground(TABP_TABITEM)` war unter Windows 11 sichtbar
  heller als der tatsächliche Hintergrund). Die Akzentleiste des aktiven
  Reiters wird danach als Letztes gezeichnet. Hinweis zur Prüfung: solche
  Reste zeigen nur Bildschirmaufnahmen (`CopyFromScreen`) – `PrintWindow`
  lässt das Fenster vollständig neu zeichnen und verdeckt den Fehler.
- **About-Dialog** (`AboutDialog.cpp`, Vorlage `IDD_ABOUT`): Icon, Name,
  Autor, Hinweis auf die Mitwirkung von Claude, Version, ListView mit
  Komponente/Version/Lizenz/Website. Versionen von PCRE2 und MSVC kommen aus
  deren Makros (`PCRE2_MAJOR/MINOR`, `_MSC_FULL_VER`) und stimmen so auch
  nach Updates. Links per Custom-Draw (blau, unterstrichen), Hand-Cursor
  über Subclassing, Klick öffnet per `ShellExecuteW`.
- **Version** 1.0.0 einmalig in `project(... VERSION ...)` (Wurzel-
  `CMakeLists.txt`) → generiertes `AVTailVersion.h` → `VERSIONINFO` und
  About-Dialog.
- **Icon** (vorläufig): erzeugt von `tools/make_icon.py` (reines Python,
  Supersampling-Rasterung einer 256er-Vektorvorlage; 16–64 px als 32-bit-DIB,
  256 px als PNG; Strichstärken mindestens ein Zielpixel, kleine Größen mit
  weniger, dickeren Textzeilen). Fensterklasse lädt große und kleine Größe
  explizit (`LoadImageW`), sonst wäre das Titelleisten-Icon unscharf
  herunterskaliert.
- **Texte/Sprache** (Rückfrage 4): alle sichtbaren Texte stehen in
  `resources/AVTail.rc` (`STRINGTABLE`, Menü, Dialogvorlage), heute nur
  Englisch und als `LANG_NEUTRAL` – damit bleibt diese Fassung Fallback,
  wenn später Sprachblöcke hinzukommen. Zugriff über `LoadStr()`/
  `FormatStr()` (`Strings.h`). Diagnose-Ausgaben bleiben deutsch/unberührt.

**Verifiziert** (x86-win7-Debug, echte Anwendung, Eingaben per
`PostMessage`/`SendMessage` an die AVTail-Fenster, Screenshots per
`PrintWindow`): Icon und `VERSIONINFO` in der EXE; mehrere Pfade per
Kommandozeile, leerer Start; Reiterwechsel per Klick und Strg+Tab;
Titelzeile mit Größe; Rückfrage bei bereits offener Datei mit Nummerierung
und deren Rücknahme nach dem Schließen; Close mit Übergang auf den rechten
Nachbarn; Öffnen-Dialog (Filter, Vorauswahl "All files", Checkbox);
Start am Dateianfang (auch bei 2,7 MiB, jenseits des Follow-Fensters);
Recent-Menü (ausgegraut wenn leer, Reihenfolge, Haken, ausgeblendete
gelöschte Datei, Kürzung, Auswahl öffnet die Datei, Registry-Inhalt);
Reiter mit gekürztem Namen, Aktivitätsanzeige bei 60 und 200 Zeilen/s
(4 bzw. 5 Balken), Grauwerden, T-Symbol, CF-Symbol grün/magenta (275-MB-
Datei); About-Dialog, Schließen über OK und Titelleiste. Smoke-Suite
(neu: DisplayText, RecentFileList, ActivityMeter) grün auf x86-win7 Debug,
x64 Release und x86-win7 Release; beide Release-Builds ohne Warnungen.

**Nebenbefunde:**
- **Quelltext-Kodierung (erneut):** zweimal landete ein `–` als echtes
  UTF-8-Zeichen im Quelltext (Werkzeug-bedingt) und erschien als "â€“".
  Unverändert gilt: Quelltexte nur ASCII, Sonderzeichen als
  `\uXXXX`-Escape.
- **Schreiber, die Lesezugriffe nicht teilen:** PowerShells `Add-Content`
  (5.1) öffnet mit `FileShare.Write` (ohne Read) und scheitert deshalb,
  solange AVTail die Datei offen hat – ein Schreiber mit
  `FileShare.ReadWrite` funktioniert. AVTail selbst teilt alles
  (Abschnitt 6); ein Schreiber, der jeden gleichzeitigen Leser verbietet,
  ist mit *jedem* Tail-Programm unvereinbar, das ein Handle offen hält.
  Nur zur Kenntnis – betrifft die Prämisse "Schreiber nie behindern" nur
  für solche Schreiber.
- **Startverzögerung durch Smoke-Tests:** das Hauptfenster erschien erst
  nach ~3 s (auch im Release-Build, ohne Datei). Ursache waren nicht
  Defender/SmartScreen, sondern die sieben Smoke-Test-Aufrufe in
  `wWinMain` (Testdateien schreiben, auf Poll-Zyklen der Dateiüberwachung
  warten) – ohne sie ~0,2 s. Sie stammten aus der Zeit vor dem eigenen
  Testläufer und sind entfernt; die Smoke-Tests laufen nur noch über
  `AVTailSmokeTests.exe`/`ctest`, die dieselben (und mehr) Prüfungen
  enthalten.

**Noch offen:**
- Von Hand geprüft (nicht automatisierbar) durch den
  Projektverantwortlichen, alles in Ordnung: Öffnen-Dialog bis zum
  tatsächlichen Öffnen, Klick auf einen Link im About-Dialog,
  Menübedienung mit Maus/Tastatur inkl. Ziffern-Kürzel, Mittelklick auf
  einen Reiter.
- Das Schließen per Mittelklick soll per Konfiguration abwählbar werden
  (Vorgabe des Projektverantwortlichen, in `docs/ToDo.md` vermerkt).
- Texte, die Windows selbst liefert, erscheinen in der **Systemsprache**,
  nicht in der Oberflächensprache: Schaltflächen der MessageBox ("Ja/Nein"),
  Rahmen des Öffnen-Dialogs. Für eine durchgängig wählbare Sprache wäre die
  Rückfrage (Rückfrage 2) als eigener Dialog umzusetzen.
- Bei "Follow Tail" aus ist für einen Augenblick das Dateiende zu sehen,
  bis das manuelle Fenster am Anfang geladen ist (ein Poll-Zyklus) – bei
  großen Dateien.
- DPI: die Reiter-Metriken (Schrift, Symbolgrößen) werden einmal beim
  Start bestimmt; ein DPI-Wechsel zur Laufzeit skaliert sie nicht mit
  (gleicher offener Punkt wie in Abschnitt 7).
- Kein Tooltip mit dem vollständigen Pfad auf gekürzten Reitern; keine
  Statusleiste (siehe Abschnitt 17/23).

## 25. GUI Phase 2: Hover-Info und Kontextmenü der Tabs

**Anforderung:** [12] GUI (in Phasen).md, Phase 2. Zwei Lesarten ohne
Rückfrage festgelegt:
- Unter "Open..." steht zweimal "Open Terminal"; der erste Eintrag (CMD.EXE)
  ist – wie in der Menüskizze darüber – "Open Console".
- Das Kontextmenü wirkt auf den **angeklickten** Reiter, ohne ihn vorher zu
  aktivieren; Close other/right/left beziehen sich auf ihn.

**Bausteine:**
- **Hover-Info:** `TCS_TOOLTIPS`; das Tab-Control legt je Reiter ein Tool
  an und fragt den Text per `TTN_GETDISPINFOW` beim Elternfenster ab
  (`idFrom` = Reiterindex). Der vollständige Pfad passt nicht in die
  80 Zeichen von `szText` – deshalb zeigt `lpszText` auf einen Puffer des
  Hauptfensters (`tooltipText_`). `TTM_SETMAXTIPWIDTH` auf die halbe
  Bildschirmbreite, damit lange Pfade an Leerzeichen umbrechen.
- **Kontextmenü:** Vorlage `IDR_TAB_CONTEXT_MENU` in `AVTail.rc`. Ausgelöst
  über `WM_RBUTTONUP` im bereits vorhandenen Subclassing des Tab-Controls
  (Abschnitt 24, Mittelklick) statt über `NM_RCLICK`: das trägt keine
  Position, und `GetMessagePos()` liefert die echte Cursorposition – mit
  den Koordinaten aus der Nachricht ist die Zuordnung eindeutig und auch
  automatisiert prüfbar. `TrackPopupMenu(TPM_RETURNCMD)`, der Befehl wird
  für den angeklickten Index ausgeführt.
  - **Close-Befehle:** dieselben Befehls-IDs wie im Hauptmenü; beide
    Menüs laufen über `ExecuteCloseCommand(id, index)` (Hauptmenü mit dem
    aktiven Tab). Ausgegraut wird nach dem angeklickten Tab.
  - **Copy to Clipboard:** `FileNameOf()`/`FolderOf()` (neu, ohne
    abschließenden Trenner, außer beim Laufwerksstamm "C:\") bzw. der
    vollständige Pfad, als `CF_UNICODETEXT`.
  - **Open Location:** `SHOpenFolderAndSelectItems` – Explorer im
    Verzeichnis, Datei markiert; gibt es die Datei nicht mehr, wird nur das
    Verzeichnis geöffnet.
  - **Open Console:** `%ComSpec%` per `CreateProcessW` mit
    `CREATE_NEW_CONSOLE` und dem Verzeichnis als aktuellem Verzeichnis. CMD
    kann ein UNC-Verzeichnis nicht als aktuelles Verzeichnis verwenden –
    dort `cmd /K pushd "<UNC>"`, das dafür einen temporären
    Laufwerksbuchstaben verbindet.
    **Immer im klassischen Konsolenfenster** (Wunsch des
    Projektverantwortlichen): ab Windows 10 kann ein Standard-Terminal
    (Windows Terminal) neu gestartete Konsolenprogramme übernehmen – dann
    erschien CMD als Tab von Windows Terminal. Deshalb wird dort
    `conhost.exe "<ComSpec>" …` gestartet; ein unter conhost gestartetes
    Programm bleibt immer im klassischen Fenster. conhost.exe gibt es nur
    als 64-Bit-Programm – der x86-Build erreicht es unter WOW64 über
    `%SystemRoot%\Sysnative` (System32 würde auf SysWOW64 umgeleitet, dort
    fehlt es). Unter Windows 7 ist conhost.exe nicht zum direkten Start
    gedacht, es gibt dort aber auch keine Übernahme – dort weiter direkt
    `cmd.exe` mit `CREATE_NEW_CONSOLE`. Versionsprüfung per
    `VerifyVersionInfoW` (der x86-Build zielt auf Windows 7, wo
    `IsWindows10OrGreater()` nicht deklariert ist).
  - **Open Terminal:** `wt.exe -d "<Verzeichnis>"`. Verfügbarkeit über
    `SearchPathW("wt.exe")` (App-Ausführungsalias im PATH) bei jedem Öffnen
    des Menüs – fehlt es (z.B. Windows 7), wird der Eintrag entfernt.
    `wt` zerlegt seine Kommandozeile selbst: `;` trennt dort Unterbefehle
    und wird als `\;` maskiert; ein abschließender Backslash ("C:\") würde
    das schließende Anführungszeichen maskieren und wird zu "C:\.".
  - Schlägt eine Aktion fehl, erscheint eine Meldung mit dem Pfad.
- **Nebenbefund (Fehler behoben):** `TrackPopupMenu` mit dem Hauptfenster
  als Besitzer löst dort `WM_INITMENUPOPUP` aus; `OnInitMenuPopup()` hat
  daraufhin die Close-Einträge des Kontextmenüs nach dem *aktiven* Tab
  umgestellt. Es behandelt jetzt nur noch das File-Menü.

**Verifiziert** (x86-win7-Debug, Rechtsklick per `WM_RBUTTONUP` an das
Tab-Control, Menüauswahl per Kürzel-Zeichen, Screenshots): Menüinhalt und
Ausgrauen je nach angeklicktem Reiter; Filename/Folder/Full Path in der
Zwischenablage; "Close left" auf einem nicht aktiven Reiter schließt nur
die Tabs links davon, der aktive bleibt aktiv; "Open Location" öffnet den
Explorer mit markierter Datei; "Open Console" öffnet ein klassisches
Konsolenfenster (`conhost.exe` als Kindprozess, x86 über `Sysnative`, x64
über `System32`) mit dem Verzeichnis der Datei als aktuellem Verzeichnis,
auch bei Windows Terminal als Standard-Terminal; "Open Terminal" öffnet ein Windows-Terminal-Fenster. Tooltips
sind registriert (ein Tool je Reiter). Release-Builds x64/x86-win7 ohne
Warnungen, Smoke-Suite grün (neu: `FolderOf()`).

**Noch offen / zu beachten:**
- Von Hand geprüft durch den Projektverantwortlichen, in Ordnung:
  Tooltip-Anzeige und Startverzeichnis des Terminals.
- Die Titelleiste der Konsole zeigt den Pfad von conhost.exe statt von
  cmd.exe (rein kosmetisch).
- "Open Terminal" startet das Standardprofil des Terminals (bei Windows 11
  meist PowerShell), nicht CMD.
- Kein Kontextmenü per Tastatur (Umschalt+F10/Kontextmenütaste) – die
  Reiter bekommen nie den Tastaturfokus.
- Verzeichnisse über MAX_PATH: CMD kann sie nicht als aktuelles
  Verzeichnis verwenden; die Shell markiert die Datei ggf. nicht (dann
  nur das Verzeichnis).

## 26. GUI Phase 3: Rollen der Reiterzeile bei sehr vielen Tabs

**Anforderung:** [12] GUI (in Phasen).md, Phase 3 – drei Buttons
rechtsbündig neben den Reitern (◀, ●, ▶); die Dreiecke rollen die Reiter,
ohne den aktiven Tab zu ändern; ● rollt den aktiven Tab mittig in den
sichtbaren Bereich; Ausgrauen, wenn links/rechts nichts herausgerollt ist
bzw. der aktive Tab schon sichtbar ist. Die Buttons erscheinen nur, wenn
nicht alle Reiter Platz haben (wie zuvor die eingebauten Pfeile des
Tab-Controls) – zunächst angenommen, vom Projektverantwortlichen bestätigt.

**Ansatz: natives Tab-Control behalten, nur das Rollen selbst steuern.**
Vorab geprüft (an der laufenden Anwendung, von außen): das Tab-Control
blendet bei Überlauf ein eigenes Up-Down-Control (`msctls_updown32`) mit
zwei Pfeilen ein; ist es verborgen, rollt das Tab-Control trotzdem per
`WM_HSCROLL(SB_THUMBPOSITION, n)` so, dass Reiter `n` der erste sichtbare
ist, und der aktive Tab bleibt dabei unverändert. Damit bleiben Aussehen,
Owner-Draw, Tooltips, Kontextmenü und Mittelklick der Reiter unangetastet.
Verworfen: eine komplett eigene Reiterleiste (deutlich mehr Code, eigenes
Zeichnen der Reiter, Risiko für alles bisher Abgenommene).

**Bausteine** (`MainWindow`):
- **Layout neu:** das Tab-Control umfasst nur noch die Reiterzeile
  (Höhe aus `TCM_ADJUSTRECT`), die Inhalte der Tabs liegen in voller Breite
  darunter (`TabContentRect()`). Bei Überlauf (Breite aller Reiter >
  Fensterbreite) wird das Tab-Control um die drei Buttons schmaler und die
  Buttons stehen rechts daneben – sie verdecken so nie einen Reiter, und das
  Tab-Control beschneidet die Reiter selbst an seinem Rand.
- **Eingebaute Pfeile unterdrückt** (`SuppressNativeUpDown()`): das
  Up-Down-Control wird nach jedem Layout gesucht und per Subclassing an
  jedem Anzeigen gehindert (`WM_WINDOWPOSCHANGING`: `SWP_SHOWWINDOW` weg,
  `SWP_HIDEWINDOW` dazu) – das Tab-Control legt es bei Bedarf neu an und
  zeigt es bei jeder Größenänderung wieder.
- **Zustand aus `TCM_GETITEMRECT`:** herausgerollte Reiter liegen bei
  negativem x bzw. jenseits des rechten Rands; der ausgewählte Reiter ragt
  ein paar Pixel über seinen Platz hinaus, das wird toleriert. Daraus:
  erster sichtbarer Reiter, Ausgrauen der Buttons
  (`UpdateTabScrollButtons()`, nach jedem Layout, Aktivieren und Rollen).
- **Rollen** (`ScrollTabsTo()`): begrenzt auf den kleinsten ersten Reiter,
  ab dem der letzte vollständig sichtbar ist – das Tab-Control selbst ließe
  bis zum letzten Reiter rollen und hätte rechts dann eine leere Fläche
  (beim ersten Test so beobachtet, als der letzte Tab zentriert wurde).
  "Mittig" (●) gilt deshalb, soweit es die Reiter zulassen.
- **Buttons:** Owner-Draw (`BS_OWNERDRAW`), flach in der Farbe der
  Reiterzeile mit dünnem Rahmen; Dreiecke spaltenweise pixelgenau
  gezeichnet wie die Reiter-Symbole, ● als kleiner Kreis; ausgegraut in
  `COLOR_GRAYTEXT`. Nach einem Klick geht der Tastaturfokus zurück an die
  Ansicht des aktiven Tabs.

**Verifiziert** (x86-win7 Release, 30 Tabs, Buttons per `WM_COMMAND`/
`BN_CLICKED`, Zustände per `IsWindowEnabled`, Bildschirmaufnahmen):
Start mit aktivem letzten Tab – ◀ aktiv, ● und ▶ grau; 12× ◀ – alle aktiv,
aktiver Tab unverändert; ● – letzter Tab sichtbar ohne leere Fläche; Wechsel
auf den ersten Tab (Strg+Tab) – ◀ und ● grau; 10× ▶, dann ● – zurück am
Anfang; ein Tab aus der Mitte wird mittig gerollt; "Close other" – Buttons
verschwinden; 5 Tabs: im schmalen Fenster erscheinen die Buttons, im
breiten verschwinden sie wieder. Builds x86-win7 Debug/Release und x64
Release ohne Warnungen.

**Noch offen / Ideen:**
- Rollen per Mausrad über der Reiterzeile – nicht gefordert, naheliegend.
- Nach einer Fenstervergrößerung/-verkleinerung kann der aktive Tab aus dem
  sichtbaren Bereich fallen (das Tab-Control rollt dabei nicht nach) –
  dafür ist ● da.
- Ein schmaler Rest des nächsten Reiters kann am rechten Rand vor den
  Buttons stehen (so zeichnet das Tab-Control angeschnittene Reiter).

## 27. GUI Phase 4: Symbolleiste

**Anforderung:** [12] GUI (in Phasen).md, Phase 4. Rückfragen, alle wie
empfohlen beantwortet: (1) Icons aus dem Fugue-Set herunterladen und ins Repo
übernehmen; (2) Einstellungen je Tab, ein neuer Tab startet mit den
Standardwerten; (3) "Follow Tail" folgt den bisherigen Regeln, Abwählen hält
die Anzeige an; (4) der Filter-Toggle blendet vor dem ersten Filterlauf eine
leere Trefferansicht ein, F5 blendet sie ein und drückt den Toggle,
Ausblenden lässt den Filter weiterlaufen; (5) Schriftliste ohne "@"- und
Symbolschriften; (6) ungültige Eingaben: Warnton, bisheriger Wert erscheint
wieder; (7) "Auto" zeigt die erkannte Kodierung mit an ("Auto (UTF-8)").

**Icons:** Fugue Icons von Yusuke Kamiyamane, CC BY 3.0 (freie, auch
kommerzielle Nutzung mit Namensnennung – im About-Dialog und in
`third_party/fugue-icons/`). Farbig, ~3750 Icons in einheitlichem Stil; als
Quelle die hochskalierte 32-px-Fassung (github.com/chrisjbillington/
fugue-2x-icons), damit es auch bei hoher DPI scharf bleibt. Verworfen:
Fluent UI System Icons (MIT, aber überwiegend einfarbig; farbige Varianten
nur für einen Teil der Motive), famfamfam Silk (CC BY, ähnlich, aber ohne
Motive für Schriftgröße/Zeilenabstand). Benutzt: `folder-open-document`,
`cross`, `funnel`, `highlighter-color`, `edit-size-up/-down`,
`arrow-circle-225-left` und `edit-line-spacing` – für Zeilenabstand +/−
mit den Overlays `plus`/`minus` des Sets zusammengesetzt, so wie Fugue seine
eigenen `--plus`/`--minus`-Varianten bildet (Alpha-Compositing, Ecke unten
rechts). `tools/make_toolbar_icons.py` (reines Python inkl. kleinem
PNG-Decoder) erzeugt daraus je Icon eine `.ico` mit 16/20/24/32 px; die
Leiste wählt die zur System-DPI passende Größe.

**Aufbau** (`MainToolbar`): ein eigenes Host-Fenster unter dem Menü (volle
Breite) mit einem nativen, flachen Toolbar-Control für die Buttons – Open,
Close, Filter (Toggle, `BTNS_CHECK`) und Highlighting mit Symbol und Text,
die übrigen nur mit Symbol, Text als Tooltip (`TBSTYLE_EX_MIXEDBUTTONS`).
Checkbox, die drei Comboboxen und das Pfadfeld sind echte Steuerelemente,
als Geschwister des Toolbar-Controls über Platzhaltern (Trennelemente
passender Breite) – so kommen ihre Benachrichtigungen direkt beim Host an.
Die Leiste kennt keine Tabs: sie meldet Bedienungen als Event an das
Hauptfenster, das sie auf den aktiven Tab anwendet und ihr per `Update()`
dessen Stand zurückgibt (`Update()` löst selbst keine Events aus). Ohne Tab
ist alles außer Open ausgegraut. Die Reiterzeile liegt jetzt unter der
Leiste.

**Einstellungen je Tab** (`FileTab`, wirken auf Haupt- und Trefferansicht):
- **Schrift/Größe/Zeilenabstand:** `TextViewBase::SetFont(face, size,
  extra)` erzeugt die Schrift neu und verwirft alle davon abgeleiteten
  Caches (Hervorhebungs-Schriften, Zeilenhöhen, Breiten); relative
  Schriftgrößen von Highlighting-Regeln beziehen sich jetzt auf die
  eingestellte Größe. Der zusätzliche Zeilenabstand liegt unter der Zeile
  (Grundlinie bleibt) und ist auf eine Zeilenhöhe der Schrift begrenzt
  ([12]); bei einem Schriftwechsel wird er nachgeklemmt. Leerer Face-Name =
  Standardschrift (`DefaultFontFace()`, Kette Cascadia Mono → Consolas →
  Courier New); Reset und die Auswahl der Standardschrift speichern "leer".
- **Kodierung:** `EncodingChoice` (`src/Common`, mit Smoke-Tests) – Einträge
  Auto, ASCII, ANSI, UTF8, Unicode, Unicode BigEndian ("Default" entfällt,
  solange der Standard "Auto" ist); Eingabe auch als Codepage-Nummer
  (65001/1200/1201/20127 werden auf die Einträge abgebildet, 12000/12001
  auf UTF-32, sonst ANSI mit dieser Codepage; geprüft per
  `IsValidCodePage()`). Umgesetzt über `FileViewManager::SetEncodingOverride()`
  bzw. `SetEncodingAuto()`; die Datei kommt danach als frisches `Loaded`
  zurück – eine manuell angesteuerte Position wird wiederhergestellt
  (`TextViewControl::ShowFileOffset()`), die Trefferansicht dekodiert ihre
  Zeilen neu (`FilterResultView::ReloadTexts()`).
- **Follow Tail:** `TextViewControl` meldet jeden Wechsel des Folge-Modus
  (`SetAutoScrollChangedCallback`). **Ausdrückliches Abwählen hält jetzt
  wirklich an**: bisher schaltete "Ende erreicht" sofort zurück ins Folgen –
  und die Anzeige steht beim Abwählen meist am Ende. Neu: `followLocked_`
  – nach `SetAutoScroll(false)` nimmt das Erreichen des Endes das Folgen
  nicht wieder auf; aufgehoben durch den Haken, Strg+Ende oder eine neue
  Datei (Rotation; ein bloßer Kodierungswechsel setzt die Sperre wieder).
  Normales Scrollen behält die bisherigen Regeln.
- **Filter-Toggle:** `FileTab::SetFilterViewVisible()`; die zuletzt
  gezogene Aufteilung bleibt beim erneuten Einblenden erhalten.

**Comboboxen:** Auswahl aus der Liste wirkt sofort (`CBN_SELENDOK`),
Handeingabe beim Verlassen (`CBN_KILLFOCUS`) oder mit Enter (Subclassing des
Eingabefelds; Escape stellt den Wert wieder her). Schriftliste: Owner-Draw,
jeder Eintrag in seiner eigenen Schrift, oben die Standardschrift, dann
Consolas (falls nicht selbst Standard), Trennzeile (nicht wählbar), dann
alle übrigen alphabetisch; Autovervollständigen ergänzt beim Tippen den
ersten passenden Eintrag und markiert die Ergänzung (nur beim Verlängern
der Eingabe, damit Rücktaste/Entf nicht sofort wieder ergänzen). Eine
Combobox markiert bei jeder Größenänderung ihren Text – das wird nach
Layout/Anzeige wieder aufgehoben.

**Fehler gefunden und behoben** (beide in `TextViewControl`):
- Beim Verlassen des Folge-Modus (Abwählen, aber auch Hochscrollen in einer
  kleinen Datei) blendet sich der Rollbalken für einen Moment aus, solange
  das manuelle Fenster noch geladen wird; die dadurch ausgelöste
  `OnLayoutChanged()` klemmte die Position auf den noch leeren manuellen
  Puffer – das Fenster zentrierte sich dann auf den **Dateianfang**. Jetzt
  bleibt die Position in dieser Lücke unangetastet.
- Eine bisher wirkungslose Zeile `autoScroll_ = true` am Ende von
  `ScrollVerticalTo()` schaltete mit der neuen Sperre das Folgen
  stillschweigend wieder ein – entfernt.

**Verifiziert** (x86-win7 Debug, Bedienung per Nachrichten an Toolbar-Host,
Comboboxen und Checkbox, Bildschirmaufnahmen): alle Buttons inkl.
Ausgrauen an den Grenzen (Schriftgröße 4/99, Zeilenabstand 0/Zeilenhöhe),
Reset, Highlighting-Hinweis, Close; Schrift per Liste und per Eingabe
(Schreibweise wird vereinheitlicht), ungültige Schrift/Größe/Codepage →
alter Wert; Kodierung UTF-16-Datei: "Auto (UTF-16 LE)", UTF8, 1200 →
"Unicode", 1252, "auto"; Filter-Toggle; Follow Tail aus am Dateiende hält
bei angehängten Zeilen (200 und 30000 Zeilen), an → folgt wieder;
Pfadfeld mit live aktualisierter Größe; ohne Tab alles außer Open grau.
Smoke-Suite grün auf x86-win7 Debug/Release und x64 Release, Release-Builds
ohne Warnungen.

**Noch offen:**
- Von Hand geprüft durch den Projektverantwortlichen, in Ordnung: echte
  Tastatur-/Mausbedienung der Comboboxen (Autovervollständigen beim Tippen,
  Enter/Escape, Aufklappen) und Tooltips der Symbol-Buttons. Noch zu prüfen:
  Darstellung bei höherer DPI.
- "Default" in der Kodierungsliste und eine vom Benutzer vorgegebene
  Standardschrift kommen mit der Konfigurationsschicht (`docs/ToDo.md`).
- Tastaturnavigation in die Leiste (Tab/Alt-Kürzel) gibt es nicht – sie ist
  mausorientiert, wie die Leisten vergleichbarer Programme.

**Nachtrag – zwei vom Projektverantwortlichen gemeldete Fehler:**
- **Ungleichmäßige/überlappende Zeilen ab ~12 pt:** `EnsureLineMetricsCached()`
  maß bei Zeilen mit Highlighting-Segmenten die Grundschrift auf dem
  übergebenen DC – außerhalb des Zeichnens (Scrollen, Sichtbarkeits-
  berechnung) war das ein frisches `GetDC()` mit der *Systemschrift*. Diese
  Zeilen bekamen so die Höhe der Systemschrift (~16 px) statt der
  eingestellten; bei 10 pt fiel das kaum auf, ab 12 pt wurden die Abstände
  ungleich, ab 14 pt überlappten die Zeilen. Jetzt wird `font_` für die
  Basismessung ausdrücklich ausgewählt. (Bestand seit Abschnitt 18,
  unsichtbar bis die Schriftgröße änderbar wurde.)
- **"Unicode" auf eine UTF-8-Datei zeigte nichts:** als UTF-16 gelesen
  enthält UTF-8-Text keinen Zeilenumbruch (`0A 00`) – die ganze Datei ist
  eine einzige, noch nicht abgeschlossene Zeile. Die zeigte AVTail bisher
  nie an, obwohl [03]/[04] das verlangen ("damit der Nutzer auch
  unvollständig bereits sehen kann, was gerade geschrieben wird") und
  `FileViewManager` sie in jedem Ereignis mitliefert
  (`LineChangeEvent::pendingLeftover`). Jetzt hängt `TextViewControl` sie im
  Folge-Puffer als letzte Zeile an und ersetzt sie bei jedem Ereignis
  (`SetFollowLines()`/`AppendFollowLines()` mit `pendingLine`,
  `followHasPendingLine_`); abgeschlossen kommt sie mit demselben
  Datei-Offset als normale Zeile. Gekennzeichnet ist sie durch das "..." am
  Ende, das der Decoder für solche Zeilen bereits anhängt. Im manuellen
  Modus wird sie – wie in [03] festgelegt – weiterhin verworfen.
  Verifiziert: UTF-8-Datei als "Unicode" → Zeichensalat; Zeile wird
  stückweise geschrieben → erscheint live, nach dem Zeilenende ohne
  Duplikat; 14 und 20 pt mit Highlighting gleichmäßig, auch nach Scrollen.

## 28. GUI Phase 5: Reiter verschieben, Position der Reiterleiste

**Anforderung:** [12] GUI (in Phasen).md, Phase 5: Reihenfolge der Tabs per
Drag & Drop ändern; Reiterleiste oben, unten, links oder rechts als
Benutzereinstellung, Standard oben (auch wenn beim Start keine Einstellung
gefunden wird). Rückfragen, alle wie empfohlen beantwortet:
(1) eigene Reiterleiste statt des nativen Tab-Controls, für alle vier
Positionen; (2) Umschalten über "View → Tab Position → Top/Bottom/Left/Right",
wirkt sofort, gespeichert in der Registry; (3) links/rechts als senkrechte
Liste mit waagerechter Schrift; (4) die Breite richtet sich nach dem
längsten Namen (max. 30 Zeichen plus Symbole), nicht vom Benutzer ziehbar;
(5) senkrechte Roll-Buttons ▲●▼ am unteren Ende; (6) unten: Akzentbalken an
der Unterkante des Reiters, Buttons rechts; (7) Drag & Drop: Ziehen beginnt
erst nach einigen Pixeln (ein einfacher Klick aktiviert weiterhin),
Einfügemarke zeigt das Ziel, Autoscroll am Rand, Escape bricht ab, der
gezogene Tab wird aktiv, die Reihenfolge wird nicht gespeichert.

**Warum kein natives Tab-Control mehr:** `TCS_BOTTOM` zeichnet mit
Visual Styles falsch (die Theme-Grafik bleibt "oben" ausgerichtet),
`TCS_VERTICAL` erzwingt `TCS_MULTILINE` und gedrehte Schrift, und Drag &
Drop müsste ohnehin komplett selbst gebaut werden. Das bisherige Control
war durch Owner-Draw (Abschnitt 24), Subclassing für Mittelklick/Tooltips
und die eigenen Roll-Buttons (Abschnitt 26) bereits zum größten Teil
selbst gezeichnet. `TabStrip` (`src/AVTail/TabStrip.h/.cpp`, Fensterklasse
"AVTailTabStrip") zeichnet deshalb alles selbst, doppelt gepuffert:
Reiter (aktiv: Fensterfarbe, fett, Akzentbalken an der Außenkante; Hover:
Mischfarbe), Filtersymbol und Aktivitätsanzeige (`DrawActivityMeter()`/
`DrawFilterSymbol()`, aus `MainWindow` hierher umgezogen), Trennlinien,
Einfügemarke und die drei Roll-Buttons. Die Aussage von Abschnitt 24/26
zum nativen Tab-Control (Owner-Draw, `SM_CYEDGE`-Versatz, Clamp mit
`MaxFirst`) ist damit überholt; Verhalten und Optik der Reiter bleiben
gleich. Die reine Geometrie (Offset, Sichtbarkeit, `EnsureVisible`,
Zentrieren, Einfügeposition, Zielindex) steckt UI-frei in
`src/Common/TabStripModel.h/.cpp` und ist per Smoke-Test abgedeckt
(`RunTabStripModelSmokeTest`).

**Bedienung:** Linksklick aktiviert, Mittelklick schließt, Rechtsklick
öffnet das Kontextmenü (Abschnitt 25), Mausrad rollt, Tooltip mit dem
vollen Pfad. Drag & Drop per `SetCapture`: ab `SM_CXDRAG`/`SM_CYDRAG`
Bewegung beginnt das Ziehen, die Leiste nimmt den Fokus (für Escape),
Einfügemarke zwischen den Reitern, Autoscroll alle 150 ms, solange der
Mauszeiger am Rand oder darüber hinaus steht; Escape oder Verlust der
Capture bricht ab. Beim Loslassen ordnet `TabStrip` seine Einträge um und
meldet `moved(from, to)`; `MainWindow::MoveTab()` zieht `tabs_` und den
aktiven Index nach. Die Reihenfolge wird nicht gespeichert.

**Position:** `MainWindow::LayoutChildren()` legt die Leiste an die
gewählte Seite des Bereichs unter der Symbolleiste, die Tab-Inhalte
füllen den Rest; ohne Tabs ist die Leiste ausgeblendet. Waagerecht ist sie
eine Zeile hoch, senkrecht so breit wie der breiteste Reiter (mindestens
12 Zeichenbreiten). Gespeichert wird beim Umschalten unter
`HKCU\Software\Aargenveldt\AVTail\Settings`, Wert `TabPosition` (REG_SZ
`Top`/`Bottom`/`Left`/`Right`; `src/AVTail/Settings.h/.cpp`); fehlt der
Wert oder ist er unbekannt, gilt `Top`. Das Menü "View" steht zwischen
"File" und "Help", die aktuelle Position ist per Radio-Haken markiert.

**Fehler unterwegs:** Nach dem Umschalten blieben Pixel der alten Leiste
stehen bzw. die Leiste war doppelt zu sehen – `SetWindowPos` kopierte den
alten Inhalt an die neue Stelle. Behoben mit `SWP_NOCOPYBITS` (Leiste und
`FileTab`) und einem `RedrawWindow(... RDW_ALLCHILDREN)` nach dem Wechsel.
Außerdem war der aktive Tab nach dem Wechsel nicht mehr sichtbar (andere
Ausdehnung, alter erster Reiter) – `SetTabPosition()` ruft jetzt
`SetActive()` und rollt ihn so in den sichtbaren Bereich.

**Verifiziert** (automatisiert, x86-win7 Debug): alle vier Positionen mit
Screenshots; Speichern in der Registry und Wiederherstellen beim Neustart;
waagerechtes und senkrechtes Drag & Drop mit korrekt nachgezogener
Tab-Reihenfolge (Strg+Tab-Abfolge); Abbruch mit Escape; Mittelklick
schließt; Roll-Buttons (zurück/zentrieren) bei 30 Tabs; Tooltips je
sichtbarem Reiter; Kontextmenü per Rechtsklick. Smoke-Suite grün auf
x86-win7 und x64, jeweils Debug und Release.

**Von Hand geprüft** durch den Projektverantwortlichen, in Ordnung: echtes
Ziehen mit der Maus (die automatisierten Tests schicken Nachrichten
direkt) und der Gesamteindruck in allen vier Positionen. Die Einstellung
zieht später in die Konfigurationsschicht um (`docs/ToDo.md`).

## 29. GUI Phase 6: Zeilenumbruch und Zeilenanfangs-Leiste

**Anforderung:** [12] GUI (in Phasen).md, Phase 6: wahlweise Umbruch am
rechten Fensterrand (Standard: aus, später konfigurierbar), Folgezeilen
eingerückt (2× Breite von "W"), ohne waagerechten Rollbalken; links eine
ständig sichtbare Leiste (12 px, dunkelgrau, schwarze Trennlinie) mit einem
Kreis (6 px, schwarzer Rand, hellgraue Füllung) je Zeilenanfang; 3 px
Abstand zwischen Leiste und Text. Rückfragen, wie empfohlen beantwortet,
mit einer Ausnahme bei (3): (1) gerollt wird nach Teilzeilen, auch
innerhalb einer Zeile, die höher als das Fenster ist; (2) zeichengenauer
Umbruch, kein Wortumbruch; (3) **je Tab, aber für Haupt- und Trefferansicht
getrennt** – die Trefferansicht bekommt in einer späteren Phase eine eigene
Kopfleiste mit dem Schalter, im Hauptmenü steht er schon jetzt; (4)
Symbolleisten-Button "Word Wrap", Menü "View → Word Wrap" (Alt+Z) und
"View → Word Wrap in Filter Results"; (5) alle Teilzeilen einer Zeile so
hoch wie ihre höchste Schrift; (6) "Dunkelgrau" = RGB 96/96/96, damit der
schwarze Kreisrand sichtbar bleibt; (7) die noch nicht abgeschlossene
letzte Zeile bekommt vorerst den normalen Kreis.

**Leiste:** `TextViewBase::PaintGutter()` zeichnet sie nach dem Text über
den linken Rand; der Text wird per Clip-Bereich rechts davon gehalten
(`TextLeftPx()`), so bleibt die Leiste auch beim waagerechten Rollen stehen
und kein Hervorhebungs-Lauf ragt hinein. Der Kreis sitzt mittig auf der
(ersten) Textzeile, ohne den zusätzlichen Zeilenabstand darunter; eine
oben angeschnittene, umbrochene Zeile zeigt keinen Kreis – ihr Anfang
liegt außerhalb des Fensters.

**Umbruch:** Die Logik ist UI-frei (`src/Common/TextWrap.h/.cpp`,
`textwrap::ComputeBreaks()`, Smoke-Test `RunTextWrapSmokeTest`): aus den
Zeichenbreiten und den Breiten von erster und Folge-Teilzeile die
Umbruchstellen; mindestens ein Zeichen je Teilzeile, Ersatzpaare bleiben
zusammen. Die Breiten misst `MeasureCharWidths()` je Lauf in dessen
Schrift (Highlighting kann Schriftart/-größe ändern), in Stücken von 4096
Zeichen mit `GetTextExtentExPointW()`; eine kurze, unformatierte Zeile
braucht nur eine einzige Messung. Das Ergebnis hängt an der `DisplayLine`
(`wrapBreaks`), gültig solange `wrapGeneration` dem Zähler der Ansicht
entspricht – Breitenänderung, Schrift, Highlighting-Regeln und Umschalten
zählen ihn hoch, statt alle Puffer zu durchlaufen. Eine umbrochene Zeile
ist für das Layout einfach eine höhere Zeile (Zeilenhöhe × Teilzeilen);
das passt zur variablen Zeilenhöhe aus Abschnitt 18.

**Rollen nach Teilzeilen:** Die senkrechte Position ist jetzt
`ScrollPos{line, row}` statt nur des Zeilenindex; der virtuelle
`ScrollVerticalTo()` nimmt eine solche Position, `ClampTopPos()`,
`MaxTopPos()`, `StepRows()` und `VisibleRowCount()` rechnen in Teilzeilen
(ohne Umbruch ist `row` immer 0 – Verhalten wie bisher). Die Folge-Policy
beider Ansichten vergleicht Positionen statt Zeilenindizes: schon eine
Teilzeile nach oben verlässt das Folgen, das Erreichen von `MaxTopPos()`
nimmt es wieder auf. Beim Austausch des Manual-Puffers bleibt die
Teilzeile erhalten (dieselbe Zeile wird über den Datei-Offset
wiedergefunden).

**Bedienung:** `FileTab::SetWordWrap()`/`SetFilterViewWordWrap()`; der
Symbolleisten-Button und Alt+Z wirken auf die Hauptansicht des aktiven
Tabs, der zweite Menüpunkt auf seine Trefferansicht. Beide Menüpunkte
zeigen den Stand per Haken und sind ohne Tab ausgegraut. Icon: aus den
Fugue-Icons `edit-alignment` (Textzeilen) und `arrow-return-180`
(Rücklauf-Pfeil, auf 20 px verkleinert, unten rechts) zusammengesetzt, so
wie die Zeilenabstand-Icons in Abschnitt 27 (`tools/make_toolbar_icons.py`).

**Verifiziert** (automatisiert, x86-win7 Debug, mit Screenshots): Leiste
und Kreise (6 px, mittig in der Leiste), Umbruch an/aus über Menü,
Symbolleiste und Alt+Z (echter Tastendruck), Menü-Haken; Folgen bleibt beim
Einschalten am Ende, eine Teilzeile nach oben beendet es, ganz nach unten
nimmt es wieder auf; Bild auf/ab nach Teilzeilen; Trefferansicht
unabhängig von der Hauptansicht; schmales Fenster und 14 pt werden neu
umbrochen; eine 1-MB-Zeile lässt sich teilzeilenweise durchrollen (Umbruch
der ganzen Zeile ~110 ms, Release). Smoke-Suite grün auf x86-win7 und x64,
jeweils Debug und Release.

**Beobachtet, nicht Teil von Phase 6:** Bei einer 1-MB-Zeile dauert das
erste Zeichnen nach jedem Neuladen des Manual-Fensters mehrere Sekunden.
Gemessen: die Zeit steckt vollständig im Highlighting dieser Zeile
(`SegmentsOf()` → Regel-Auswertung, ~8 s), ohne Umbruch genauso wie mit;
die Phase-5-Version verhält sich gleich. Siehe `docs/ToDo.md`.

**Von Hand geprüft** durch den Projektverantwortlichen, in Ordnung: der
Gesamteindruck von Leiste, Kreisen, Einzug und Icon. **Noch offen**
(später, `docs/ToDo.md` "Offene Prüfungen"): Bedienung mit echter
Maus/Tastatur über längere Zeit, auch bei laufend wachsender Datei mit
Umbruch.

**Nachtrag:** Die beobachtete Langsamkeit bei sehr langen Zeilen ist
behoben, siehe Abschnitt 30.

## 30. Highlighting sehr langer Zeilen: zwei quadratische Stellen beseitigt

**Anlass:** Beim Test von GUI-Phase 6 (Abschnitt 29) blockierte eine Zeile
von ~1 MB die Oberfläche beim ersten Zeichnen für rund 8 s (x86 Release) –
nach jedem Neuladen des Manual-Fensters erneut, weil die Segmente an der
`DisplayLine` hängen. Die Zeit steckte vollständig in
`CompiledHighlightRules::ComputeStyledSegments()`; Phase 5 verhielt sich
gleich. Testzeile: 16.000 × "0123456789a…Z-", Regeln aus dem
Beispiel-Satz bzw. im Smoke-Test `[0-9]+` (fett) und "XYZ-0" (blau) –
~32.000 Treffer.

**Ursache 1 – UTF-Prüfung bei jedem Suchschritt** (`RunRegex()`,
`src/Common/Matcher.cpp`): Die Muster sind mit `PCRE2_UTF` kompiliert;
`pcre2_match()` prüft dann bei jedem Aufruf die *ganze* Zeile auf gültiges
UTF-16. Alle Treffer einer Zeile zu finden heißt ein Aufruf je Treffer –
also Treffer × Zeilenlänge. **Lösung:** nur der erste Aufruf prüft, alle
weiteren laufen mit `PCRE2_NO_UTF_CHECK` (so von PCRE2 für wiederholtes
Suchen im selben Text vorgesehen). Voraussetzung ist, dass jeder weitere
Startpunkt auf einer Zeichengrenze liegt: nach einem leeren Treffer rückt
die Suche deshalb über ein ganzes Ersatzpaar statt nur um eine
UTF-16-Einheit. Ungültiges UTF-16 meldet weiterhin der erste Aufruf (dann,
wie bisher, kein Treffer). Gilt für Highlighting und Zeilen-Filterung
gleichermaßen (gemeinsamer Matcher); die Filterung sucht allerdings nur
bis zum ersten Treffer und war kaum betroffen.

**Ursache 2 – Sweep über alle Treffer je Teilintervall**
(`ComputeStyledSegments()`, Phase 3): Für jedes Teilintervall zwischen zwei
Grenzpunkten wurden *alle* Treffer auf Überdeckung geprüft – Grenzpunkte ×
Treffer. **Lösung:** ein echter Sweep – je Treffer ein Start- und ein
Ende-Ereignis, nach Position sortiert, dazu die Menge der aktiven Treffer,
geordnet nach Priorität (Listenindex). Weil jede Treffergrenze selbst ein
Grenzpunkt ist, deckt ein Treffer das Teilintervall [p, q) genau dann ab,
wenn er bei p aktiv ist – das Ergebnis ist identisch, die Reihenfolge des
Layerings (niedrigste Priorität zuerst) bleibt. Leere Treffer decken nichts
ab und entfallen.

**Ergebnis:** Smoke-Test mit der 1-MB-Zeile: nach Beseitigen nur der
zweiten Ursache noch 12,8 s (x86 Debug), mit beiden 0,17 s (Debug) bzw.
0,03 s (Release). In der Anwendung: 8× Bild auf durch die 1-MB-Zeile
(Release) von ~8,3 s auf 0,2 s ohne bzw. 0,3 s mit Umbruch.

**Tests** (`RunHighlightingSmokeTest`): die 1-MB-Zeile (Segmentanzahl und
Laufzeit < 2 s); mehrere verschachtelte, überlappende Regeln Zeichen für
Zeichen gegen eine einfache Referenz; leere Regex-Treffer rücken über ein
Ersatzpaar ("a*" auf U+1F600 + "a" → 0+0, 2+1, 3+0). Smoke-Suite grün auf
x86-win7 und x64, jeweils Debug und Release.

**Nicht geändert:** Highlighting wird weiterhin für die ganze Zeile
berechnet (nicht nur den sichtbaren Teil), und die Segmente gehen beim
Neuladen des Manual-Fensters verloren – bei linearem Aufwand (~30 ms für
1 MB) ist beides vorerst unkritisch.

## 31. GUI Phase 7: Zeilen markieren, kopieren, Goto Line

**Anforderung:** [12] GUI (in Phasen).md, Phase 7, samt der dort
eingearbeiteten "Details zum Kopieren mit Highlighting" und "Ergänzungen und
Festlegungen (Rückfragen zu Phase 7)" – alle Rückfragen wie empfohlen
beantwortet; Ergänzung des Projektverantwortlichen: der Goto-Dialog behält
die letzte Eingabe, markiert.

**Auswahlmodell** (`src/Common/LineSelection.h/.cpp`, Smoke-Test
`RunLineSelectionSmokeTest`): eine Zeile ist ein halboffener Bereich von
Schlüsseln – in der Hauptansicht Datei-Offsets (Zeilenanfang bis Anfang der
Folgezeile), in der Trefferansicht die Offsets der Treffer (bis zum nächsten
Treffer). Über Offsets statt Pufferindizes bleibt die Markierung beim
Rollen, beim Nachladen des Anzeigepuffers und beim Umschalten des Umbruchs
stabil, und aneinandergrenzende Bereiche verschmelzen von selbst – in der
Trefferansicht nach Listen-Nachbarschaft. Ist das Ende einer Zeile nicht
bekannt (letzte Zeile im Puffer), genügt `start + 1`; sie verschmilzt dann
nur nicht mit dem Nachbarn. Aufbau: feste Bereiche plus ein laufender
Bereich vom Anker zur aktuellen Zeile (Shift-Klick, Shift+Cursor, Ziehen);
Ctrl+Klick übernimmt ihn und beginnt einen neuen bzw. wählt eine markierte
Zeile ab (ein Bereich zerfällt dann in zwei). Die "aktuelle Zeile" ist das
zuletzt bewegte Ende, ohne Auswahl die letzte Zeile der Ansicht.

**Bedienung** (`TextViewBase`, beide Ansichten): Klick/Shift-/Ctrl-Klick;
Ziehen mit `SetCapture`, automatisches Rollen erst, wenn die Maus das
Fenster verlässt (so lassen sich oberste/unterste Zeile ohne Rollen
markieren), alle 60 ms um 1 + Abstand/Zeilenhöhe Zeilen (höchstens 20);
Shift+Cursor/Seite bewegen die aktuelle Zeile und halten sie sichtbar,
Cursor ohne Shift rollen wie bisher; Rechtsklick markiert eine nicht
markierte Zeile und öffnet das Kontextmenü (Copy, Copy with Highlighting,
Goto Line). Eine umbrochene Zeile wird auf jeder ihrer Teilzeilen
getroffen. Markierte Zeilen: Systemfarben über die volle Zeile samt
Teilzeilen, in der Grundschrift auf deren Grundlinie; ohne Fokus grau. Die
Marker-Zeilen der Trefferansicht sind nicht markierbar
(`DisplayLine::selectable`). Markieren in der Hauptansicht hält das Folgen
an (`SetAutoScroll(false)`, wie "Follow Tail" aus). Damit dabei bis zum
Eintreffen des ersten Manual-Fensters kein leeres Bild erscheint, zeigt
`TextViewControl::ActiveLines()` so lange weiter den Folge-Puffer
(`topLineIndex_` zeigt bis dahin ohnehin in ihn). Die Markierung der
Hauptansicht verfällt bei Rotation/Kürzung der Datei, die der
Trefferansicht bei einem Neustart der Filterung.

**Ziel-Ansicht:** Copy und Goto beziehen sich auf die Ansicht mit dem Fokus,
sonst auf die zuletzt markierte (`FileTab::TargetView()`). Nach dem
Goto-Dialog geht der Fokus ausdrücklich an diese Ansicht zurück – beim
Schließen eines Dialogs gibt Windows ihn sonst über das Hauptfenster an die
Hauptansicht, und ein folgendes Copy ginge an die falsche Ansicht (beim
Test gefunden).

**Copy** (Ctrl+C, Ctrl+Einfg; `FileTab::CopySelection()`): die Zeilen in
Dateireihenfolge, mit CRLF verbunden, ohne CRLF am Ende; die nicht
abgeschlossene letzte Zeile ohne das "..." der Anzeige. Die Hauptansicht
liest direkt aus der Datei (`FileLineScanner`, s.u.) – die Markierung kann
weit über den geladenen Ausschnitt hinausreichen; die Trefferansicht holt
die Treffer der markierten Bereiche aus der Engine und liest sie über die
vorhandene Datenquelle. Über 100 MB Text fragt AVTail vorher nach. Liegt
der Fokus in einem Eingabefeld der Symbolleiste, bleibt Ctrl+C dort
(`MainWindow::PreTranslateMessage()`).

**Copy with Highlighting** (Ctrl+Shift+C): derselbe Text plus "HTML Format"
(CF_HTML) – `BuildClipboardHtml()` (`src/Common/ClipboardHtml.h/.cpp`,
Smoke-Test `RunClipboardHtmlSmokeTest`): Kopf mit den UTF-8-Byte-Offsets,
je Zeile ein `<div>` in der Grundschrift der Ansicht, die Segmente aus
denselben Highlighting-Regeln als `<span>` mit Inline-Styles (Farben,
Schrift, Größe, fett/kursiv/unterstrichen/durchgestrichen, doppelt
durchgestrichen, gesperrt). Ein Hintergrund, der die Zeile lückenlos
abdeckt (Regel für die ganze Zeile), sitzt am `<div>` – volle Breite.
Leerzeichenfolgen bleiben über `&nbsp;` erhalten (jedes Leerzeichen nach
einem Leerzeichen und am Zeilenanfang), nicht über `white-space:pre` – das
beachten nicht alle Zielprogramme. Über ~10 MB Text nur reiner Text, mit
Hinweis. RTF vorerst nicht ([12]).

**Goto Line** (Ctrl+G; `GotoLineDialog`, `FileTab::GotoLine()`): relativ zur
aktuellen Zeile, an erster/letzter Zeile begrenzt; das Ziel wird markiert
(mit "Select range" der Bereich ab der aktuellen Zeile), damit ist es die
neue aktuelle Zeile und Enter im nächsten Aufruf springt von dort weiter;
Ctrl+Enter bzw. OK mit Ctrl erweitert die bestehende Auswahl. Ein Ziel
außerhalb des sichtbaren Bereichs steht danach möglichst senkrecht mittig
(bei Umbruch seine erste Teilzeile – `TextViewBase::CenteredTopPos()`).
Hauptansicht ([12] Rückfrage 6): statt den Anzeigepuffer schrittweise
nachzuladen, zählt ein Hintergrund-Thread die Zeilen in der Datei
(`FileLineScanner::SeekLines()`), danach wird einmal gesprungen
(`TextViewControl::ShowLineCentered()` – im Puffer direkt, sonst über das
Manual-Fenster, mittig erst, wenn es da ist). Wartecursor; ESC bricht ab.
Trefferansicht: synchron in der Trefferliste, Marker werden übersprungen.

**`FileLineScanner`** (`src/Common`, Smoke-Test `RunFileLineScannerSmokeTest`,
UTF-8 und UTF-16LE, mit 8-Byte- und 1-MiB-Blöcken): liest mit dem Dekodierer
der Anzeige (gleiche Zeilengrenzen, aktuelle Kodierung) über ein eigenes
`FileWindow`. Vorwärts lesen (Copy) über den `StreamingTextDecoder` ab einer
Code-Einheit vor dem Zeilenanfang – er verwirft das erste Stück als
möglichen Zeilenrest, das ist dann genau der Rest des Terminators der
Vorzeile. Zählen (Goto) über die neue Funktion `FindLineStarts()`: nur die
Offsets der Zeilenanfänge, keine Kopie je Zeile – 2 Mio. Zeilen in
Sekundenbruchteilen statt mehrerer Sekunden (gemessen, Debug). Rückwärts
blockweise vor dem Zeilenanfang, Blöcke wachsen, solange keine Zeilengrenze
darin liegt. Nicht berücksichtigt: die 8-MiB-Kürzung überlanger Zeilen
der Anzeige (Abschnitt 17) – eine solche Zeile zählt hier als eine.

**Fehler im Dekodierer behoben:** Im Modus CR+LF beendete ein CR als letztes
Byte eines Datenstücks die Zeile sofort; kam das LF erst im nächsten Stück,
entstand eine zusätzliche leere Zeile. Gefunden beim blockweisen Lesen,
möglich aber auch im Folge-Modus, wenn ein Schreiber "\r" und "\n" getrennt
schreibt. Jetzt bleibt ein CR am Ende offen, bis klar ist, ob ein LF folgt
(nicht in der angezeigten unvollständigen Zeile); wer weiß, dass am Ende
eine Zeilengrenze liegt (rückwärts zählen), sagt das per
`endIsLineBoundary`. Neuer Smoke-Test dafür.

**Verifiziert** (automatisiert, x86-win7 Debug): Klick, Shift-/Ctrl-Klick,
Abwählen per Ctrl-Klick, Ziehen samt beschleunigtem Rollen über den Rand,
Shift+Cursor/Bild auf mit echten Tasten; Folgen hält beim Markieren an;
Copy (Bereich + Einzelzeile, umgekehrte Richtung, unvollständige letzte
Zeile ohne "...", Trefferansicht); Goto in einer Datei mit 2 Mio. Zeilen
(−1.500.000 ab der letzten Zeile → Zeile 500.000 mittig; erneut mit Enter
→ an Zeile 1 begrenzt; +5 mit Select range → Zeilen 1–6; +1.999.990 → Zeile
1.999.996), Ctrl+Enter erweitert, Enter ersetzt, ESC schließt ohne Sprung,
Goto in der Trefferansicht; Copy with Highlighting mit dem HTML aus der
Zwischenablage geprüft. Smoke-Suite grün auf x86-win7 und x64, jeweils
Debug und Release.

**Von Hand geprüft** durch den Projektverantwortlichen, in Ordnung: Einfügen
von "Copy with Highlighting", Ziehen mit echter Maus samt Rollen am Rand,
Abbruch eines langen Sprungs mit ESC, Gesamteindruck der Markierungsfarben.

**Nachtrag – zwei Wünsche aus der Prüfung:**
- **Stärkere Beschleunigung beim Ziehen über den Rand:** Zeilen je Takt
  (60 ms) jetzt quadratisch im Abstand d (in Zeilenhöhen): 1 + d + d²/4,
  höchstens 2000 – statt linear 1 + d, höchstens 20. Gemessen je 1 s:
  d = 1 → ~50 Zeilen, d = 10 → ~600, d = 40 → ~7.000.
- **Zweimal ESC verwirft die Markierung** der Ansicht – beim Bewegen/Rollen
  mit der Tastatur gab es dafür keinen Weg. Zwei ESC hintereinander, ohne
  andere Taste dazwischen, die zweite innerhalb einer Sekunde
  (`kDoubleEscapeMs`, `TextViewBase::OnKeyDown()`). Ein einzelnes ESC
  ändert nichts; läuft ein "Goto Line", bricht ESC weiterhin diesen ab
  (`MainWindow::PreTranslateMessage()` kommt vorher). In [12] ergänzt.
  Verifiziert mit echten Tasten: ESC → bleibt, ESC–Pfeil–ESC → bleibt,
  ESC–ESC → verworfen.

## 32. GUI Phase 8: Edit-Modus für eine Zeile

**Anforderung:** [12] GUI (in Phasen).md, Phase 8, samt "Ergänzungen und
Festlegungen (Rückfragen zu Phase 8)" – alle Rückfragen wie empfohlen
beantwortet, mit zwei Abweichungen des Projektverantwortlichen: ohne
markierte Zeichen kopiert Copy im Edit-Modus nichts (statt der ganzen
Zeile), und Ctrl+A markiert die ganze Zeile.

**Caret-Logik** (`src/Common/LineCaret.h/.cpp`, Smoke-Test
`RunLineCaretSmokeTest`): Positionen sind UTF-16-Indizes zwischen den
Zeichen, nie mitten in einem Ersatzpaar. Wortweise wie in
Windows-Eingabefeldern – Ctrl+Rechts über den Rest des Worts und die
folgenden Trennzeichen an den nächsten Wortanfang, Ctrl+Links an den
Anfang des aktuellen bzw. vorigen Worts. Die Trennzeichen kommen aus
derselben Quelle wie die Suche nach ganzem Wort in [10]
(`CompiledHighlightRules::WordBoundaries()` →
`WordBoundaryClassifier::IsSeparatorChar()`, heute die Standardwerte von
`WordBoundaryConfig`). Bei Umbruch gehört eine Position genau an einer
Umbruchstelle zur folgenden dargestellten Zeile – so führt "rechts" am Ende
einer dargestellten Zeile an den Anfang der nächsten, wie in [12]
beschrieben. `CharSelection`: feste Bereiche (Ctrl+Ziehen) plus der
laufende Bereich vom Anker zum Caret, sortiert und verschmolzen – dasselbe
Prinzip wie `LineSelection` (Abschnitt 31), nur innerhalb der Zeile.

**Edit-Modus** (`TextViewBase`, beide Ansichten): Die Zeile wird über ihren
`fileOffset` gehalten (`editKey_`) – wie die Zeilenmarkierung bleibt sie
damit über das Nachladen des Puffers hinweg erhalten; ist sie nicht
geladen, gibt es kein Caret. Start per Doppelklick (Fensterklasse jetzt mit
`CS_DBLCLKS`), per "langsamem Doppelklick" (zweiter einfacher Klick auf die
bereits als einzige markierte Zeile nach Ablauf der Doppelklickzeit, ohne
Ziehen und ohne Shift/Ctrl – beim Loslassen) oder F2 für die aktuelle
Zeile. Eine Markierung über die Zeile hinaus wird verworfen; in der
Hauptansicht hält der Start das Folgen an. Ende per ESC (die Zeile bleibt
markiert; erst ein anschließendes 2x ESC verwirft sie), Klick auf eine
andere Zeile (wirkt dann wie in Phase 7), Goto Line, sowie jede
programmatische Änderung der Zeilenmarkierung (Rotation, Neustart der
Filterung).

*Ergänzung:* Das Wiederaufnehmen des Folgens (`ResumeFollowing()`) beendet
den Edit-Modus – sonst liefe die Zeile mit dem Caret aus dem Bild. Sie
bleibt die aktuelle Zeile. F2 in der Hauptansicht hält dann wieder an und
holt sie zurück (`DeferEditMode()`): Ist sie im Follow-Puffer, wird wie
"Follow Tail" aus angehalten und nach dem Laden des Manual-Fensters der
Edit-Modus begonnen (das Caret rückt die Zeile ins Bild); sonst ein Sprung
auf die Zeile (mittig), danach der Edit-Modus.

Tastatur: Links/Rechts (mit Ctrl wortweise), Pos1/Ende auf Zeilenanfang/
-ende, Hoch/Runter nur bei Umbruch zwischen den dargestellten Zeilen an
gleicher waagerechter Position (gemerkt über mehrere Schritte), nie aus der
Zeile hinaus; Shift markiert mit, Ctrl+A die ganze Zeile. Bild auf/ab,
Ctrl+Pos1/Ende, Mausrad und Rollbalken rollen wie bisher. Das Caret wird
nach jeder Bewegung sichtbar gehalten – senkrecht, und ohne Umbruch auch
waagerecht mit etwas Abstand zum Rand. Maus: Klick setzt das Caret und
verwirft die Markierung, Shift+Klick markiert ab dem Anker, Ziehen
markiert, Ctrl+Ziehen fügt einen unabhängigen Bereich hinzu (Ctrl+Klick
ohne Ziehen setzt nur das Caret); ein Klick hinter das Ende einer
dargestellten Zeile setzt das Caret an deren Ende. Ziehen über den Rand
rollt, ohne Umbruch auch waagerecht.

Treffer und Darstellung: Die x-Positionen aller Caret-Positionen der
Edit-Zeile werden mit den Schriften ihrer Highlighting-Läufe gemessen
(`MeasureCharWidths()`, Abschnitt 29) und für diese Zeile
zwischengespeichert – neu bei anderer Zeile, anderer Länge (die noch
wachsende letzte Zeile) oder geänderter Darstellung (`wrapGeneration_`).
Die Edit-Zeile erscheint mit ihrem Highlighting, umgeben von einem
1-px-Rahmen in Markierungsfarbe über alle dargestellten Zeilen; markierte
Zeichen werden je Highlighting-Lauf in dessen Schrift mit den
Markierungsfarben übermalt (ohne Fokus grau). Caret: das System-Caret
(2 px, Höhe der Textzeile), nur mit Fokus; beim Zeichnen ausgeblendet und
danach neu positioniert.

**Kopieren** (`FileTab::CollectEditSelection()`): die markierten Bereiche in
der Reihenfolge ihrer Position, jeder als eigene Zeile, mit CRLF getrennt,
nach dem letzten keines; ohne markierte Zeichen nichts. Die Hauptansicht
liest die Zeile dafür aus der Datei (ohne das "..." der noch nicht
abgeschlossenen letzten Zeile, aktuelle Kodierung). Copy with Highlighting
schneidet die Segmente der ganzen Zeile auf jeden Bereich zu. Edit-Menü
und Kontextmenü fragen `HasCopyableSelection()` – im Edit-Modus die
Zeichen-, sonst die Zeilenmarkierung.

**Verifiziert** (automatisiert, x86-win7 Debug, echte Tasten): Doppelklick
und langsamer Doppelklick starten den Modus, F2 in der Trefferansicht;
ohne Markierung bleibt die Zwischenablage unverändert; Ctrl+Rechts
wortweise, Ctrl+Shift+Rechts markiert ein Wort samt folgendem Trennzeichen,
Shift+Ende, Ctrl+A; zwei Mausbereiche (zweiter mit Ctrl) kommen als zwei
Zeilen; ESC beendet den Modus, danach wird wieder die ganze Zeile kopiert;
waagerechtes Mitrollen zum Caret; mit Umbruch: Shift+Runter ab Pos1
markiert genau die erste dargestellte Zeile, Runter über die letzte hinaus
bleibt in der Zeile, Rahmen über alle Teilzeilen; Copy with Highlighting
aus der Trefferansicht mit zugeschnittenem Highlighting. Smoke-Suite grün
auf x86-win7 und x64, jeweils Debug und Release.

**Von Hand geprüft** durch den Projektverantwortlichen, in Ordnung:
Bedienung mit echter Maus (Treffsicherheit des Carets, langsamer
Doppelklick, Ziehen über den Rand), Gesamteindruck von Rahmen, Caret und
markierten Zeichen.

**Nachtrag – Pos1/Ende nach der Prüfung:** Ctrl+Pos1/Ende rollten im
Edit-Modus wie sonst an Anfang/Ende der Datei – für den Benutzer zu
unerwartet (falscher Kontext). Jetzt (in [12] nachgeführt): ohne Umbruch
wirken Ctrl+Pos1/Ende wie Pos1/Ende, also Anfang/Ende der Zeile; mit
Umbruch gehen Pos1/Ende an Anfang/Ende der dargestellten Zeile des Carets,
Ctrl+Pos1/Ende an Anfang/Ende der Textzeile; Shift markiert jeweils mit.
Dafür merkt sich der Edit-Modus, an welchem Ende das Caret an einer
Umbruchstelle steht (`editCaretAtRowEnd_`, `EditCaretRow()`): die Position
hinter dem letzten Zeichen einer dargestellten Zeile ist dieselbe wie der
Anfang der nächsten – nach Ende, nach einem Klick hinter das Ende einer
dargestellten Zeile und nach Hoch/Runter dorthin steht das Caret jetzt am
Ende der Zeile (wie in Editoren mit weichem Umbruch) statt am Anfang der
folgenden; beim Klick ersetzt das das bisherige "vor dem letzten Zeichen".
Verifiziert mit echten Tasten: ohne Umbruch Ctrl+Ende, dann
Ctrl+Shift+Pos1 → die ganze Zeile; mit Umbruch Pos1 + Shift+Ende → genau
eine dargestellte Zeile, das Caret danach am rechten Rand dieser Zeile;
Ctrl+Pos1 + Ctrl+Shift+Ende → die ganze Textzeile.

## 33. GUI Phase 9: Kopf- und Eingabebereich der Filteransicht

**Anforderung:** [12] GUI (in Phasen).md, Phase 9, samt "Ergänzungen und
Festlegungen (Rückfragen zu Phase 9)" und [A1] (Favoriten als Gruppen).
Alle Rückfragen wie empfohlen beantwortet, mit diesen Vorgaben des
Projektverantwortlichen: Standard "kein Tail"; F5 bleibt für eine spätere
manuelle Aktualisierung frei, Start/Pause/Stopp liegen auf F9/Ctrl+F9/
Shift+F9, Clear auf Ctrl+F8 (F8 allein "zu gefährlich"); der Verlauf ist
immer global. Zur Anordnung der Eingabezeile (in [12] widersprüchlich)
entschied der Projektverantwortliche: Optionen rechts der Eingabezeile.

**Engine** (`src/Common/LineFilterEngine.*`, `Matcher.*`): Jeder Ausdruck
ist jetzt eine `FilterExpression` (Muster + `invert`); ein Treffer ist
`HasMatch != invert`. `StopTail()` beendet nur das Tail-Filtern.
`ValidateRegex()` prüft einen Ausdruck vor dem Start und liefert die
PCRE2-Meldung samt Position für die rote Fehleranzeige.

**Modell ohne Fensterbezug** (`src/Common/FilterInputModel.*`, Smoke-Test
`RunFilterInputModelSmokeTest`): `FilterEntry` (Text, Modus, Optionen,
Beschreibung) und `FilterGroup` (Id, Name, Beschreibung, Einträge – [A1]:
jeder Favorit ist eine Liste, eine direkte Eingabe eine Gruppe mit einem
Element), `FilterHistory` (MRU, Kapazität 50, ein erneut verwendeter
Eintrag wandert an den Kopf), `AddFavorite()` (kein inhaltsgleicher
Doppeleintrag), `AutoComplete()` (Favoriten vor dem Verlauf, Bezeichner
oder erster Ausdruck, Groß-/Kleinschreibung egal), der Listenfilter
(`BuildFilterListRows()`, Treffer an beliebiger Stelle von Bezeichner und
Ausdruck), alle Statustexte aus [12] (`FilterStatusText()`) und der
Rückgängig-Stapel der Eingabezeile (`EditUndoStack`, höchstens 50
Schritte).

**Fenster** (`src/AVTail/FilterPanel.*`, `FilterDropDown.*`,
`IndicatorDrawing.*`): Das Panel liegt zwischen Trenner und
Trefferansicht. Kopfzeile: Statussymbol und Aktivitätsanzeige (30 %
größer als im Reiter; die Zeichenroutinen sind dafür aus `TabStrip.cpp`
nach `IndicatorDrawing` gewandert), Start/Neu starten, Pause/Fortsetzen,
Stopp, Clear, "Filter Tail", das Statuslabel (füllt den Rest; Tooltip mit
dem vollen Text, Kontextmenü "Copy") und rechts Ein-/Ausklappen.
Eingabezeile: Favorites… und Add, die Eingabezeile (Monospace-Schrift der
Ansichten, füllt den Rest) mit Stift und Listen-Button, rechts davon
Regex|Textsearch, Ignore Case, Whole word, Invert match. Die Text-Symbole
(".*", "Aaa", "Ab", "ab", "!") und die Dreiecke zeichnet die Anwendung zur
Laufzeit in die Bildliste; die übrigen Symbole sind Fugue-Icons. Das Panel
kennt keine Engine: es meldet Bedienungen als `Command`, `FileTab` steuert
den Lauf und gibt den Zustand per `Update()` zurück (Takt 500 ms).

Symbole der Favoriten (Nachtrag aus einem Seitenzweig des
Projektverantwortlichen): Favorites… zeigt `star--pencil`, Add
`star--plus`; der einfache Stern (`favorite-mark`) kennzeichnet nur noch
einen gewählten Favoriten in der Eingabezeile und den Favoritenbereich der
Liste.

**Ein-/Ausklappen** (`FileTab::LayoutChildren()`): Die Filteransicht ist
immer vorhanden und startet eingeklappt. Eingeklappt bleibt die Kopfzeile
unten sichtbar (`kCollapsedKeepsHeader` = true); die Alternative aus [12]
– nur ein halbtransparenter Anfasser auf der Hauptansicht
(`TextViewBase::SetGripVisible()`, AlphaBlend) – ist umgesetzt und per
Konstante wählbar. F4 und der Symbolleisten-Button "Filter" klappen um.

**Lauf** (`FileTab::StartFilter()` usw.): Start prüft jeden Ausdruck,
startet CF bzw. mit Haken "Filter Tail" CF+T, nimmt die Gruppe in den
Verlauf und klappt die Ansicht aus. Pause/Fortsetzen und Stopp wirken auf
den ganzen Lauf; der Haken schaltet während eines Laufs mit Tail das Tail
um, sonst wirkt er beim nächsten Start. "Fortsetzen" ist gesperrt, sobald
die Eingabe vom laufenden Ausdruck abweicht (Alternative: Neu starten
hervorheben, `kChangedWhilePausedHighlightsRestart`). Statussymbol grau,
wenn pausiert; grauer Kreis, wenn gestoppt bzw. fertig ohne Tail.

**Eingabeverhalten** ([12] "Eingabeverhalten"): Liste als eigenes
Popup ohne Aktivierung (`WS_EX_NOACTIVATE`, der Fokus bleibt in der
Eingabezeile) mit Favoritenbereich (ein-/ausklappbar, Ctrl+Leertaste),
Verlauf, festen Symbolspalten, hervorgehobenen Listenfilter-Treffern und
Größen-Anfasser (Größe gilt für die Sitzung). Eine gewählte Gruppe mit
mehreren Einträgen macht die Eingabezeile "nur lesen"; ein gewählter
Favorit zeigt den gelben Stern (ein Kind-Static im Edit-Control, damit
das Neuzeichnen des Controls ihn nicht überdeckt). Autovervollständigung
mit markiertem Rest, Rückgängig mit zusammengefassten Tippfolgen
(getrennt nur durch Navigationstasten), 3x ESC innerhalb von 1,5 s stellt
den Stand vom Beginn der Editiersitzung her, Ctrl+A/Dreifachklick
markieren alles, eigenes Kontextmenü (Undo, Cut, Copy, Paste, Delete,
Select All).

**Hotkeys** (`FileTab::HandleFilterHotkey()`, aus
`MainWindow::PreTranslateMessage()` für den aktiven Tab): F6, F4, F9/
Ctrl+F9/Shift+F9, F7, Ctrl+F8, Alt+R/T/C/W/I (auch während der Eingabe),
Alt+Cursor runter, Ctrl+D, Ctrl+Shift+D, Ctrl+E. Das Entwickler-Provisorium
F5–F9 und `BuildExampleFilters()` sind entfallen.

**Persistenz** (`src/AVTail/FilterLibraryRegistry.*`): Programmweite
Daten in `FilterLibrary` (gehört dem Hauptfenster). Verlauf unter
`HKCU\Software\Aargenveldt\AVTail\FilterHistory`, Favoriten unter
`…\FilterFavorites\[default]`; je Gruppe ein Unterschlüssel "0", "1", …
(Werte Id, Name, Description) und je Eintrag ein Unterschlüssel (Text,
Mode "Regex"|"Text", IgnoreCase, WholeWord, Invert, Description). Geladen
beim Start; bei jeder Änderung wie die Recent-Liste erst frisch gelesen,
dann geändert und ganz neu geschrieben – parallele Instanzen überschreiben
sich so nicht gegenseitig. Neue Favoriten erhalten eine GUID als Id. Mit
der Konfigurationsschicht zieht das dorthin um (`docs/ToDo.md`).

Nicht in dieser Phase (Platzhalter ohne Funktion): der Favoriten-Dialog
(Ctrl+Shift+D) und der Gruppen-Dialog (Stift, Ctrl+E) – Gruppen mit
mehreren Einträgen entstehen erst mit ihm.

**Verifiziert** (automatisiert, x86-win7 Debug, echte Tasten, Screenshots):
eingeklappt/ausgeklappt, Start, Regex-Fehleranzeige samt Blinken bei Add,
Pause, gesperrtes Fortsetzen nach geänderter Eingabe, Treffer, Liste mit
Favoriten und Verlauf, Listenfilter, Auswahl, Autovervollständigung,
Rückgängig, 3x ESC, Stern, Kontextmenü; Verlauf und Favoriten überstehen
einen Neustart (Registry vorher gesichert und danach wiederhergestellt);
Tooltip des Statuslabels mit dem vollen Text; die Anfasser-Variante
(`kCollapsedKeepsHeader` = false, testweise gebaut): Anfasser sichtbar,
Klick klappt aus, F4 klappt wieder ein. Dabei gefunden und behoben: beim
Start fehlte der Anfasser, bis die Ansicht einmal aus- und eingeklappt
war (`FileTab::Open()` setzt ihn jetzt gleich mit dem Callback).
Smoke-Suite grün auf x86-win7 und x64, jeweils Debug und Release.

**Nachtrag – Rückmeldungen zur Prüfung:** Liste mit der Maus und die
gezeichneten Symbole vom Projektverantwortlichen geprüft, in Ordnung.
Geändert (in [12] nachgeführt):

- *Statusanzeige:* Statussymbol und Aktivitätsanzeige stehen in einem
  gemeinsamen Rahmen mit gerundeten Ecken (`indicatorFrame_`). Die Höhe der
  Anzeigen ist so gewählt, dass die fünf Balken sie ohne Rest füllen; der
  graue Kreis wird symmetrisch um die Mitte gezeichnet (`Ellipse()` lässt
  den rechten/unteren Rand aus – er saß einen halben Pixel zu hoch).
- *Flackern der Kopfzeile:* Das Panel zeichnet doppelt gepuffert und löscht
  den Hintergrund nicht mehr gesondert (`WM_ERASEBKGND`); `Update()` fasst
  Toolbar-Buttons und gezeichnete Bereiche nur noch bei einer Änderung an,
  `SetBounds()` ohne Änderung tut nichts.
- *"Filter Tail" wirkt sofort:* Neu `LineFilterEngine::EnableTail()` –
  schaltet in einem Lauf ohne Tail das Tail zu (Modus wird CF+T, die Liste
  bleibt, `FilterResultStore::SwitchToTailMode()`). Läuft CF noch, teilt
  eine neue Nahtstelle die Datei wie beim CF+T-Start; da CF im Modus CF
  schon über sie hinaus gelesen haben kann, liegt sie nie vor der von CF
  erreichten Position (`currentFileResumeOffset_`), und CF-Treffer eines
  Blocks, während dessen T zugeschaltet wurde, ab der Nahtstelle entfallen.
  Ist CF regulär fertig und lief noch nie T, setzt CF an seiner Position
  fort (`FilterResultStore::ReopenCurrentFile()`) – so werden die Zeilen
  nachgeholt, die seit dem Ende angehängt wurden. Abwählen pausiert T in
  der Engine; `FileTab::EffectiveFilterStatus()` behandelt ein so
  pausiertes T als aus (Symbol, Statustext, Pause/Fortsetzen), ein
  erneutes Anwählen setzt fort und markiert die Lücke. Eine Pause per
  Button/Ctrl+F9 (`runPaused_`) bleibt davon unberührt. Smoke-Tests:
  Zuschalten während CF und nach CF – jeder Treffer genau einmal; nach
  Stopp nicht möglich.
- *Trefferansicht ohne Tail:* `FilterResultView::SetAutoFollow(false)` –
  bleibt am Anfang der Ergebnisse, auch wenn das Ende erreicht wird; ein
  noch nicht volles Fenster nimmt neue Treffer hinter sich auf. Mit Tail
  (auch nachträglich zugeschaltet) folgt sie wie bisher.
- *Aktivitätsanzeige:* "grau nach 10 s ohne Änderung der Datei" gilt nur
  noch, solange allein das Tail filtert – bei der Suche über die Datei
  ändert sich die Datei nicht, die Anzeige blieb deshalb grau.

Verifiziert mit echten Tasten: 144-MiB-Datei, in die laufend geschrieben
wird – Suche ohne Tail mit farbiger Durchsatzanzeige, Ansicht am Anfang;
F7 schaltet das Tail während der Suche zu (Symbol CF+T) und wieder ab;
kleine Datei: nach Ende der Suche F7 – Tail-Symbol, die inzwischen
angehängten Zeilen kommen nach.

**Nachtrag 2 – "Follow Filter Tail", Optionen-Leiste:** Die Prüfpunkte des
ersten Nachtrags sind in Ordnung. "Filter Tail" (was gefiltert wird) und
das Folgen der Anzeige sind jetzt getrennt (in [12] nachgeführt):

- *"Follow Filter Tail"* – Tristate-Checkbox rechts neben "Filter Tail"
  (`BS_AUTO3STATE`, Standard grau), Shift+F7 schaltet wie ein Klick durch.
  `FilterResultView::FollowPolicy` ersetzt `SetAutoFollow()`: `Never`
  (folgt nie, beim Start am Anfang der Ergebnisse), `Auto` (wie die
  Hauptansicht; zusätzlich beendet der Edit-Modus das Folgen –
  `OnSelectionStarted()`), `Always` (springt beim Umschalten ans Ende;
  jede Änderung der Liste holt die Ansicht wieder ans Ende).
  `FileTab::ApplyFollowPolicy()` leitet die Policy aus der Checkbox ab –
  ohne aktives Tail immer `Never` – und läuft bei jedem Start, bei
  "Filter Tail" und im Takt der Kopfzeile. Schaltet der Benutzer "Filter
  Tail" zu und steht die Checkbox auf grau, springt die Anzeige ans Ende
  (`FilterResultView::ShowEnd()`).
- *"Whole word" ausgegraut:* Die gezeichneten Glyphen sind fast schwarz –
  die automatische Graudarstellung deaktivierter Toolbar-Buttons ließ sie
  unverändert. Die Optionen-Leisten haben deshalb eine eigene
  ausgegraute Bildliste (`disabledImages_`, Glyphen in
  `COLOR_GRAYTEXT`). Ein deaktivierter, aber angehakter Button wird auch
  damit nicht grau gezeichnet: Bei Regex wird der Haken abgenommen und
  gemerkt (`wholeWordKept_`), bei der Textsuche wiederhergestellt – wirksam
  ist die Option ohnehin nur dort.
- *Abstand nach Regex|Textsearch:* Die beiden Buttons stehen in einer
  eigenen Toolbar (`modeBar_`), `kOptionsGapPx` (8 px bei 96 dpi) davor –
  ein Trenner zeichnet in einer flachen Toolbar eine Linie, ein leerer
  Platzhalter-Button erhielt die Einheitsbreite der Toolbar.

Verifiziert mit echten Tasten bei laufend wachsender Datei: grau – F7
springt ans Ende und folgt, Mausrad nach oben beendet das Folgen;
abgewählt – nach Rollen ans Ende kein Folgen; angewählt – springt ans
Ende und folgt. "Whole word" grau bei Regex, aktiv bei Textsuche, nach
Rückkehr zu Regex wieder grau.

**Von Hand geprüft** durch den Projektverantwortlichen, in Ordnung: alle
Punkte der Phase 9 einschließlich beider Nachträge.

**Nachtrag 3 – "Filter Tail" und "Follow Filter Tail" als Buttons:** Statt
der beiden Checkboxen stehen in der Kopfzeile zwei Toolbar-Buttons
(`tailBar_`) – dieselbe Formensprache wie Start, Pause, Stopp und die
Options-Buttons. Die Symbole zeichnet die Anwendung (wie `.*`, `Aaa`, …):
"Filter Tail" ist das Dreieck der Statusanzeige (grün gedrückt, sonst
grau), "Follow" ein Dreieck auf einem Strich (blau; Automatik mit kleinem
"A", immer gedrückt, nie grau mit rotem Querstrich). Ein Toolbar-Button
kennt nur gedrückt/nicht gedrückt – der dritte Zustand steckt deshalb im
Symbol (`TB_CHANGEBITMAP`, `FilterPanel::SyncTailButtons()`). Für Symbole
aus mehreren Farben zeichnet `RenderGlyphLayers()` Ebenen übereinander.
Klick und Shift+F7 schalten jetzt Automatik → immer → nie → Automatik (bei
der Checkbox war die Reihenfolge durch `BS_AUTO3STATE` vorgegeben). Die
Beschriftung der Buttons steht jetzt standardmäßig auf "Symbol und Text"
(`kLabels`) wie die Symbolleiste der Anwendung. Zunächst auf dem Branch
`filter-tail-buttons` zur Erprobung.

**Nachtrag 4 – vor dem Merge:** Der Eingabebereich zeigt wieder nur
Symbole – eine eigene Einstellung `kInputLabels` neben `kLabels` (Kopfzeile:
Symbol und Text). Start/Neu starten und Pause/Fortsetzen haben eine feste
Breite nach der längeren Beschriftung (`FixButtonWidth()`); die Toolbar
übernimmt `cx` nur in einem eigenen `TB_SETBUTTONINFO` nach dem Text, daher
setzt `SetButton()` sie bei jedem Wechsel erneut. "Filter Tail" ohne aktive
Suche wechselt direkt in den Tail-Modus: `EnableTail()` lässt nach Stopp,
Abbruch oder voller Liste T allein weiterlaufen (die Liste bleibt; lief T
schon bzw. fehlte das Ende, setzt `tailGapPending_` an der Nahtstelle einen
Lücken-Marker, `FilterResultStore::ClearMissingAtEnd()`), `FileTab` startet
bei geänderter Eingabe bzw. ohne Lauf einen neuen Lauf im Modus T. Die
Symbolleiste des Hauptfensters hat statt der Checkbox "Follow Tail" einen
Umschalt-Button mit demselben Folge-Symbol; die gemeinsamen Zeichenroutinen
liegen in `src/AVTail/GlyphDrawing.*`. Smoke-Test 11 entsprechend: nach
Stopp T zuschalten, erneut nach einem T-Stopp mit Lücken-Marker.

## 34. Highlighting-Dialog (GUI-Phase 10)

**Entscheidung:** Der Dialog aus [12] Phase 10 bearbeitet die
Highlighting-Regeln des Konfigurationssatzes "[default]". Die Regeln liegen
in der Registry, die feste Beispielliste in `main.cpp` ist entfallen.

**Rückfragen und Festlegungen** (in [12] nachgeführt):

1. *"Default" in der Farbauswahl* bedeutet "nicht gesetzt": Die Regel legt
   die Farbe nicht fest, nach dem Layering aus [10] wirkt die Farbe einer
   niedriger priorisierten Regel bzw. die Standardanzeige.
2. *HighlightAlways* ([10]) ist bedienbar – Toggle-Button "Always" neben
   match only/whole line, nur bei match only aktiv (bei whole line wird der
   Haken wie bei "Whole word" abgenommen und gemerkt), dazu ein Symbol
   (`∀`) in der Regelliste.
3. *Startbestand:* Ohne gespeicherte Regeln ist die Liste leer – kein
   Highlighting.
4. *Aufruf:* Symbolleiste "Highlighting" (jetzt auch ohne Tab aktiv – die
   Regeln gelten für alle Tabs), View → "Highlighting Rules..." und
   Strg+H. Ist der Dialog offen, holt ein Aufruf ihn nur nach vorn.
5. *OK mit nicht übernommenen Eingaben:* Rückfrage Ja/Nein/Abbrechen
   ("übernehmen?"); Ja führt Apply bzw. – ohne aktuellen Eintrag – Add aus.
6. *Zählung für die Cancel-Warnung:* Eine per Move verschobene Regel zählt
   als verändert (die Position bestimmt die Priorität), die dabei
   übersprungene Nachbarregel nicht; ist die ursprüngliche Reihenfolge
   wiederhergestellt, zählt kein Verschieben mehr.
7. *Demotext:* variable Zeilenhöhe – ein Eintrag ist so hoch wie sein
   Demotext, mindestens die Standardhöhe (auch bei kleinerer Schrift); die
   Mindestgröße des Dialogs rechnet mit zehn Einträgen in Standardhöhe.

**Aufbau:**

- `HighlightRuleList` (`src/Common/HighlightRuleList.*`) – das
  Bearbeitungsmodell ohne Fensterbezug: Einträge (`HighlightRuleEntry` =
  GUID nach [A1], `HighlightRule`, die zuletzt explizit gewählten
  "Custom"-Farben), aktueller Eintrag, Add/Apply/Delete/Clear/Move nach
  [12], `CountChanges()` gegen den Stand beim Öffnen. Dazu die benannten
  Farben (Gray1 dunkel bis Gray7 hell in gleichen Stufen) und die Texte
  der Schriftgröße (`"+10%"`…`"-30%"`, `"12"`; 4–99 pt). Smoke-Test
  `RunHighlightRuleListSmokeTest`.
- `HighlightRulesRegistry` – `HKCU\Software\Aargenveldt\AVTail\
  HighlightRules\[default]\0, 1, …`; ein fehlender Wert heißt "nicht
  gesetzt" (Farben, Schrift, Größe, Auszeichnung). Der Verlauf der
  Suchtexte des Dialogs liegt global unter `HighlightHistory` (Format wie
  `FilterHistory`, n = 50). Die Registry-Helfer stehen jetzt gemeinsam in
  `RegistryValues.*`.
- `SearchInput` – die Eingabezeile der Filteransicht samt Optionen,
  Ausklappliste, Autovervollständigung, Rückgängig, 3× Esc und
  Kontextmenü, aus `FilterPanel` herausgelöst (eigenes Kindfenster,
  `WS_EX_CONTROLPARENT`). Der Stift (Gruppe bearbeiten) ist optional; die
  Optionen stehen rechts neben der Eingabe oder rechtsbündig darüber. In
  einem Dialog nimmt die Eingabezeile Enter und Esc selbst
  (`WM_GETDLGCODE`). Die Filteransicht verhält sich unverändert.
- `HighlightRuleListView` – selbst gezeichnete Liste: sechs
  stellungsgebundene Symbole (Modus, Ignore Case, Whole word, Invert,
  match only/whole line, Always), der Ausdruck mit "…", rechts der Demotext
  "Lorem ipsum dolor" im Stil der Regel (gemeinsame Grundlinie; doppelt
  durchgestrichen und gesperrt nachgebildet). Ohne Fokus ist die Auswahl
  hellblau statt grau – auf Weiß sonst kaum zu sehen.
- `HighlightRulesEditor` – das eigenständige Control (für den späteren
  Dialog der Konfigurationssätze). `Arrange()` rechnet das Layout einmal für
  die Mindestgröße und einmal zum Anordnen: Buttonleiste mit Lücken von 8 px
  bis zur halben Buttonbreite; Farbgruppen mittig, Beschriftung über bzw.
  bei Platz links der Combobox; Optionen der Eingabe darüber bzw. daneben,
  sobald die Eingabezeile dabei ihre Anfangsbreite behält;
  Darstellungsoptionen im Fließlayout (Abstände 8 bis 30 px, danach
  mittig). Die Farb-Comboboxen sind selbst gezeichnet (Kästchen mit
  schwarzem Rand und Name). Die Schriftliste teilt sich der Dialog mit der
  Symbolleiste (`FontComboSupport`, `FontList.*`). Schrift- und
  Größenauswahl sind ausgegraut, solange die Checkbox davor nicht gesetzt
  ist, und zeigen dann den geltenden Wert (Standardschrift, 10 pt).
- `FontOptionsDialog` – modal (Vorlage `IDD_FONT_OPTIONS`): unterstrichen,
  durchgestrichen, doppelt durchgestrichen, gesperrt, Schrift und Größe
  (je mit "(Default)"); "Defaults" stellt alles auf Standard. Explizit
  gewählte Schrift/Größe setzen im Dialog die Checkboxen, "(Default)"
  nimmt sie zurück.
- `HighlightRulesDialog` – eigenes Fenster, vom Hauptfenster besessen
  (immer davor, nicht modal), `WS_THICKFRAME` mit `WM_GETMINMAXINFO` aus
  der Mindestgröße des Controls; Standardgröße = Mindestgröße plus
  160 × 60 px, mittig über dem Hauptfenster, nicht gespeichert. Die
  Tastatur des Dialogs läuft über `MainWindow::PreTranslateMessage()` →
  `IsDialogMessage()` (Tab, Mnemonics, Enter = OK, Esc = Cancel) – ohne
  Beschleuniger und Filter-Hotkeys des Hauptfensters.
- *Live-Vorschau:* Jede Änderung der Liste (Add, Apply, Delete, Clear,
  Move) übersetzt die Regeln neu (`MainWindow::ApplyHighlightRules()`) und
  gibt sie allen Tabs (`FileTab::SetHighlightRules()`); die Lambdas der
  Ansichten halten den Regelsatz per `shared_ptr`, ein neuer Provider
  verwirft die berechneten Segmente. OK speichert, Cancel stellt den Stand
  vom Öffnen wieder her.

**Weitere Festlegungen (ohne Rückfrage):**

- Enter in der Eingabezeile führt Apply aus, ohne aktuellen Eintrag Add.
- Hotkeys im Dialog: Alt+R/T/C/W/I wie in der Filteransicht, Alt+M/H
  match only/whole line, Alt+Y Always, Alt+↓ Verlauf; Mnemonics Add (A),
  Apply (P), Delete (D), Clear (E), Move up (U), Move down (N), Bold (B),
  Italic (L), Font (F), Size (Z), Font options (O), Foreground (G),
  Background (K).
- Ein regulärer Ausdruck wird vor Add/Apply geprüft; ein Fehler lässt die
  Eingabezeile blinken und nennt PCRE2s Meldung.
- Add/Apply nehmen den Ausdruck in den Verlauf auf.
- Die Schriftgrößen-Auswahl ist eine reine Liste (kein Eintippen); die
  Schriftliste enthält alle installierten Schriften.

Verifiziert mit echten Tasten (x64 und Win7-x86-Build): leere Liste mit
Hinweis; drei Regeln per Tastatur angelegt (whole line mit Hintergrund,
Regex match only rot fett, Text match only mit Always und +30 %), Live-
Vorschau in der Hauptansicht (größeres "WARN" mit gemeinsamer Grundlinie);
Move up; Cancel-Warnung mit "3 highlighting rules"; Rückfrage bei OK mit
geändertem Ausdruck, "Nein" schließt ohne Übernahme; Registry-Inhalt
geprüft; nach Neustart dieselbe Liste. Mindestgröße, breites Layout
(Beschriftungen links, Optionen neben der Eingabe), Farbliste und
Schriftoptionen-Dialog per Screenshot. Filteransicht nach dem Herauslösen
von `SearchInput` unverändert (Eingabe, Enter, Optionen, Liste).

**Von Hand geprüft** durch den Projektverantwortlichen, in Ordnung:
Bedienung, Live-Vorschau, OK/Cancel samt Rückfragen, Farbdialog,
Schriftoptionen, Verlauf, Filteransicht nach dem Umbau – außer der
Größenänderung.

**Nachtrag 1 – Rückmeldung zur Prüfung** (in [12] nachgeführt):

- *Beschriftung der Farbauswahl:* über der Combobox linksbündig, links
  daneben weiter rechtsbündig (`SS_LEFT`/`SS_RIGHT` je nach Layout).
- *match only / whole line* teilen sich einen Button (`kCmdScope`), jeder
  Klick schaltet um; Symbol und Text zeigen den Zustand
  (`ShowScope()`). Der Button behält die Breite der längeren Beschriftung
  (eigener `TB_SETBUTTONINFO` mit `cx` nach dem Text, wie in der
  Filteransicht). Alt+M/Alt+H setzen den Zustand direkt.
- *Schrift und Größe:* Beschriftung (Static mit Mnemonic, führt zur
  Checkbox), dann die Checkbox ohne Text, dann die Combobox. Kleiner als
  das Kästchen geht die Checkbox nicht – dessen Größe gibt das System vor
  (`SM_CXMENUCHECK`); das Fenster ist jetzt nur so breit wie das Kästchen.
  Eine ohne Text gezeichnete Checkbox zeigt keinen Fokusrahmen.
- *Größe eintippen:* Die Größenauswahl ist eine editierbare Combobox (im
  Control und im Schriftoptionen-Dialog). Gültig sind 4–99 Punkt (halbe
  Punkte) und ±10/20/30 % (`ParseFontSizeText()`); eine ungültige Eingabe
  meldet Apply/Add bzw. OK des Schriftoptionen-Dialogs und setzt den Fokus
  auf das Feld. Beim Verlassen wird eine gültige Eingabe vereinheitlicht
  ("+20 %" → "+20%"). Eine editierbare Combobox markiert ihren Text beim
  Setzen und bei jedem Verschieben/Vergrößern – ausgegraut wäre er dann
  hellgrau auf Blau kaum lesbar. `SelectFontSize()` und `Arrange()` nehmen
  die Markierung deshalb zurück (`CB_SETEDITSEL` mit -1), solange das Feld
  keinen Fokus hat.
- *Reste beim Größenändern:* Die flachen Toolbars und das Eingabe-Control
  zeichnen keinen eigenen Hintergrund; beim Verschieben blieben Reste
  alter Rahmen stehen. `HighlightRulesDialog::Layout()` zeichnet jetzt
  alles samt Kind-Fenstern neu (`RedrawWindow(… RDW_ALLCHILDREN)`), die
  Fensterklasse hat `CS_HREDRAW | CS_VREDRAW`.
- *Anfangsgröße:* Konfigurationsoption `kInitialSize`
  (`HighlightRulesDialog.cpp`): "Minimal" (Mindestgröße des Controls,
  Standard) oder "Optimiert" (bisheriges Verhalten: Mindestgröße plus
  160 × 60 px).

Verifiziert (Win7-x86-Build): Anfangsgröße minimal, Beschriftungen
linksbündig darüber, Umschalten match only ↔ whole line per Alt+H/Alt+M,
"15%" mit Meldung abgelehnt, "17" übernommen (Demotext größer, im
Schriftoptionen-Dialog vorbelegt), nach mehrfacher Größenänderung keine
Reste.

## 35. Hauptansicht folgt der aktuellen Zeile der Trefferansicht

**Entscheidung:** Wird eine Zeile der Trefferansicht zur aktuellen Zeile
(Linksklick, Shift-/Ctrl-Klick, Ziehen, Cursor/Seite mit oder ohne Shift – also
jede Änderung der Markierung durch den Benutzer, nach der
`LineSelection::Current()` gesetzt ist), wird dieselbe Zeile in der
Hauptansicht zur aktuellen und einzigen markierten Zeile
(`FileTab::SyncMainViewToFilterLine()`, aus dem SelectionChangedCallback
der Trefferansicht). Schlüssel ist der Datei-Offset des Zeilenanfangs – in
beiden Ansichten derselbe (#31).

- *Folgen:* Ein aktives "Follow Tail" der Hauptansicht endet dabei immer
  (`SetAutoScroll(false)`, wie bei "Goto Line" und beim Markieren in der
  Hauptansicht selbst – [12] Phase 7, Rückfrage 4).
- *Sichtbar machen:* Verschoben wird nur, wenn der Anfang der Zeile (ihre
  erste Teilzeile) nicht ganz sichtbar ist
  (`TextViewBase::IsLineStartVisible()`). Dann stehen bis zu n Zeilen über
  ihr (`TextViewBase::ContextTopPos()`); n ist die Konfigurationsoption
  `kFilterSyncContextLines` (0–20, Standard 3, `FileTab.cpp`,
  docs/ToDo.md). Platz für den Kontext ist nur, was neben der ganzen (ggf.
  umbrochenen) Zeile bleibt – ist sie höher als das Fenster, steht ihr
  Anfang oben. Von der obersten Kontextzeile sind ggf. nur ihre unteren
  Teilzeilen zu sehen. Am Dateiende wird wie überall auf die letzte volle
  Seite geklemmt; die Zeile steht dann tiefer.
- *Nicht geladen:* Liegt die Zeile außerhalb des geladenen Puffers der
  Hauptansicht, springt diese wie bei "Goto Line" über ein Manual-Fenster
  (`TextViewControl::ShowLineWithContext()`, `contextOnJump_` analog zu
  `centerOnJump_`); positioniert wird, sobald das Fenster da ist.
- *Cursortasten in beiden Ansichten:* Abweichend von #31 bewegen
  Cursor hoch/runter und Bild auf/ab ohne Modifier – in Haupt- und
  Trefferansicht – die aktuelle Zeile; sie ist danach die einzige
  markierte und bleibt sichtbar (`TextViewBase::MoveCurrentLineBy()`).
  Tastenschema ("Cursortasten" schließt Bild auf/ab ein): ohne Modifier
  die aktuelle Zeile bewegen, Shift markieren (wie bisher, mit Ctrl+Shift
  bleiben weitere Markierungen), Ctrl nur rollen. Mausrad und Rollbalken
  rollen ebenfalls nur. Ohne (geladene) aktuelle Zeile markiert der erste
  Tastendruck die oberste sichtbare. In der Hauptansicht endet dabei wie
  bei jedem Markieren das Folgen (Rückfrage 4 zu Phase 7); dort führt die
  Bewegung die Trefferansicht nicht mit (nur Trefferansicht → Hauptansicht).
- *Nicht mitgeführt:* 2x ESC (Markierung verworfen) lässt die Hauptansicht
  unverändert. "Goto Line" in der Trefferansicht setzt die Markierung
  programmatisch und meldet sich nicht über den Callback – führt also
  (noch) nicht mit. Rollen der Trefferansicht (Mausrad, Rollbalken,
  Ctrl+Cursor) ändert die aktuelle Zeile nicht und damit auch die
  Hauptansicht nicht.
- *Markierung ohne Fokus:* Die bisherige Farbe der Markierung in der
  Ansicht ohne Fokus (`COLOR_BTNFACE`, auf Weiß kaum sichtbar) war zu
  dezent – gerade jetzt, wo die Hauptansicht die aktuelle Zeile der
  Trefferansicht markiert, während der Fokus in der Trefferansicht bleibt.
  Ohne Fokus wird `COLOR_HIGHLIGHT` zu 45 % auf den Hintergrund gemischt
  (`kInactiveSelectionPercent`, `SelectionBackground()` in
  `TextViewBase.cpp`; bei Standardfarben ein kräftiges Hellblau), Text in
  normaler Farbe. Gilt für markierte Zeilen und die markierten Zeichen
  des Edit-Modus in beiden Ansichten.

## 36. F6 wechselt zwischen Haupt- und Trefferansicht, Eingabezeile auf F3

**Entscheidung:** Seit die Trefferansicht die Hauptansicht mitführt (#35),
wird ein Wechsel zwischen den beiden Ansichten per Tastatur gebraucht. F6
ist dafür die unter Windows verbreitete Taste (Wechsel zwischen
Fensterbereichen). Die bisherige Belegung von F6 aus [12] Phase 9
(Eingabezeile der Filteransicht aktivieren, Rückfrage 3) zieht auf F3 um –
thematisch neben F4 (Filteransicht ein-/ausklappen).

- *F6 / Shift+F6* (`FileTab::SwitchViewFocus()`, aus
  `HandleFilterHotkey()`): Hat die Hauptansicht den Fokus, geht er in die
  Trefferansicht, die dafür ggf. ausgeklappt wird; von überall sonst im
  Tab (Trefferansicht, Kopf- und Eingabebereich) in die Hauptansicht. Bei
  zwei Ansichten ist eine Richtung genug – Shift+F6 wirkt gleich;
  Ctrl+F6 bleibt frei.
- *F3* (nur ohne Ctrl/Shift – Shift+F3/Ctrl+F3 bleiben für ein späteres
  "Weitersuchen" frei): Eingabezeile aktivieren, die Filteransicht ggf.
  ausklappen – wie zuvor F6. Der Tooltip der Eingabezeile nennt jetzt F3.
- Abweichung von [12] Phase 9, Rückfrage 3 (dort F6 für die
  Eingabezeile); `docs/Tastenbelegung.md` und README sind nachgeführt.

## 37. Sofortiges Neuzeichnen beim Ziehen des Trenners

**Problem:** Beim Ziehen des Trenners zwischen Haupt- und Filteransicht
blieben Grafikartefakte stehen, bis die Maustaste losgelassen wurde.
`WM_PAINT` wird erst erzeugt, wenn keine anderen Meldungen – auch keine
Mausmeldungen – mehr anstehen; während des Ziehens kommt also laufend
`WM_MOUSEMOVE`, und die durch `LayoutChildren()` verschobenen bzw.
vergrößerten Bereiche (Hauptansicht, Kopf-/Eingabebereich, Trefferansicht,
der Trenner selbst als Hintergrund des Tab-Containers) wurden nicht
gezeichnet.

**Entscheidung:** `FileTab::WndProc()` ruft nach jedem `LayoutChildren()`
während des Ziehens `RedrawWindow(container, RDW_UPDATENOW | RDW_ERASENOW |
RDW_ALLCHILDREN)` – nur die ohnehin ungültigen Bereiche werden sofort
gezeichnet, nichts zusätzlich invalidiert. Mausbewegungen, die die
Trennerposition nicht ändern, lösen kein Layout aus.

- *Verworfen:* `SWP_NOCOPYBITS`/`DeferWindowPos` allein beheben das
  verzögerte Zeichnen nicht; ein Ziehen mit nur einer Vorschau-Linie
  ("XOR-Trenner", Layout erst beim Loslassen) wäre flackerfrei, zeigt aber
  das Ergebnis erst am Ende – das Live-Verhalten soll bleiben.

## 38. Ganzzeilen-Highlighting bis zum rechten Rand

**Entscheidung (Wunsch des Projektverantwortlichen):** Der Hintergrund einer
G-Regel ("ganze Zeile", [10]) endet nicht mehr am Ende des Zeilentexts,
sondern reicht bis zum rechten Rand. Wählbar über
`kWholeLineHighlightToRightEdge` (`TextViewBase.cpp`, Standard `true`;
`false` = bisheriges Verhalten) – Konfigurationskandidat in
`docs/ToDo.md`.

- *Rechter Rand:* ohne Zeilenumbruch das Ende der längsten Zeile
  (`maxLineWidthPx_`, wie der waagerechte Rollbereich – die Füllung wird
  also mitgerollt); mit Umbruch der Rand der Ansicht, für jede Teilzeile
  (auch die vor dem Umbruch, deren Rest bisher in der Grundfarbe blieb).
- *Engine:* Die Segmente decken weiterhin nur den Text ab.
  `CompiledHighlightRules::ComputeStyledLine()` liefert zusätzlich
  `StyledLine::lineBackground` – den Hintergrund der gewinnenden G-Regel,
  unabhängig davon, ob eine F-Regel die letzten Zeichen anders einfärbt;
  leer ohne G-Treffer oder wenn die G-Regel keinen Hintergrund setzt.
  `ComputeStyledSegments()` bleibt als Hülle (Kopieren mit Highlighting,
  Smoke-Tests). Der `SegmentProvider` von `TextViewBase` liefert jetzt
  `StyledLine`; `DisplayLine::lineBackground` wird zusammen mit den
  Segmenten berechnet und zwischengespeichert (#22).
- *Zeichnen:* `DrawStyledRow()` füllt nach dem letzten Lauf bis zum
  rechten Rand mit `lineBackground`, danach wie bisher in der Grundfarbe.
  Eine Zeile mit Füllung, aber ohne Segmente (leerer Text, z.B. `^$` als
  Regex) nimmt nicht mehr den Fast-Path. Markierte Zeilen sind unverändert
  (Systemfarben über die volle Breite). Gilt für Haupt- und
  Trefferansicht.
- *Nicht betroffen:* "Copy with Highlighting" (HTML) – dort gibt es keinen
  rechten Rand.

## 39. Dateien per Drag & Drop öffnen

**Entscheidung:** Das ganze Hauptfenster ist Ablageziel für Dateien aus dem
Explorer. Klassisches `DragAcceptFiles()`/`WM_DROPFILES` statt eines
OLE-`IDropTarget`: einfacher, ohne `OleInitialize()`, und es reicht für
Dateien. `WM_DROPFILES` geht an das nächste Fenster der Elternkette mit
`WS_EX_ACCEPTFILES` – nur das Hauptfenster hat es, also kommt jede Ablage
(Reiterleiste, Ansichten, Filterbereich, Symbolleiste) dort an.

- `MainWindow::OnDropFiles()` sammelt zuerst alle Pfade und gibt die
  Ablage frei (`DragFinish()`), holt das Fenster nach vorn und öffnet dann
  jede Datei wie aus dem Öffnen-Dialog: `OpenFile(path,
  kDefaultFollowTail)` – eigener Tab, Rückfrage bei bereits geöffneter
  Datei, Eintrag in der Recent-Liste. Ordner werden übergangen (der
  Dialog ließe sie auch nicht zu); Reihenfolge wie vom Explorer geliefert.
- *Bekannte Einschränkung:* Läuft AVTail mit Administratorrechten,
  blockiert die Benutzeroberflächen-Isolation (UIPI) Ablagen aus dem
  normalen Explorer. Bewusst nicht per `ChangeWindowMessageFilterEx()`
  geöffnet.
- `docs/Tastenbelegung.md` und README nennen die Mausaktion.

## 40. Ergänzungen zum Highlighting-Dialog (GUI-Phase 10A)

**Entscheidungen** (Rückfragen zu Phase 10A, vom Projektverantwortlichen
beantwortet):

- *Markieren:* Die Regelliste hat links je Eintrag eine Checkbox, im
  Kopfbereich eine dreistufige Checkbox (an = alle, aus = keiner,
  gemischt = einige; daneben "n of m marked"). Markieren ist vom aktuellen
  Eintrag getrennt: ein Klick auf die Checkbox ändert nur die Markierung,
  ein Klick in den Rest der Zeile wählt den aktuellen Eintrag. Leertaste
  schaltet die Markierung des aktuellen Eintrags, Strg+A wirkt wie die
  Kopf-Checkbox (sind Einträge markiert, alle Markierungen entfernen,
  sonst alle markieren). Checkboxen und Kopf werden mit dem Theme
  gezeichnet (`uxtheme`, Fallback `DrawFrameControl`).
- *Modell:* `HighlightRuleList` merkt sich die Markierungen per Id
  (`marked_`), sie überleben also Verschieben. Markierungen zählen nicht
  als Änderung. Sind Einträge markiert, wirken Delete und Move up/down auf
  sie, sonst wie bisher auf den aktuellen Eintrag.
- *Delete:* entfernt alle markierten; neu aktuell wird der erste
  verbleibende Eintrag hinter dem ersten markierten, ohne einen solchen
  der davor. Ab zwei markierten fragt eine Sicherheitsabfrage mit der
  Anzahl nach; sind alle markiert, wirkt Delete wie Clear (ohne die
  zweite Abfrage von Clear).
- *Move up/down:* in einem Durchlauf von vorn (bzw. hinten) tauscht jeder
  markierte Eintrag mit dem nicht markierten Nachbarn – ein Block am
  Listenanfang (bzw. -ende) bleibt stehen, die übrigen rücken auf, ihre
  Reihenfolge untereinander bleibt. Der aktuelle Eintrag bleibt derselbe
  (per Id nachgeführt). Jede verschobene Regel zählt als Änderung (wie
  Phase 10, Rückfrage 6).
- *Tooltips der Liste:* ein Tooltip-Tool, dessen Rechteck dem Abschnitt
  unter der Maus folgt (`HitTest()`, `TTM_NEWTOOLRECT`, Mausnachrichten
  per `TTM_RELAYEVENT`). Symbolplätze zeigen den Zustand ("Highlighting
  whole line", "Case-sensitive", bei nicht anwendbarer Option z.B.
  "Whole words: not available for regular expressions"), die Mitte den
  vollen Suchtext/-ausdruck (umbrochen), der Demotext keinen Tooltip.
- *Farbauswahl:* Tooltip mit Erklärung und aktueller Farbe ("current: Red
  (RGB 255, 0, 0)", bei Default nur "Default"). Der bisher ungenutzte
  Tooltip-Text der Schriftoptionen hängt jetzt am Button "Font options...".
- *match only / whole line:* Der Tooltip zeigt den Zustand als Titel mit
  seinem Symbol (`TTM_SETTITLE` mit Icon – Standard-Tooltip, auch unter
  Windows 7), darunter die bisherige Erklärung; die anderen Buttons der
  Toolbar ohne Titel. Lange Toolbar-Tooltips werden umbrochen.
- *Apply des Dialogs:* OK, Apply und Cancel mittig unter dem Control. Apply
  übernimmt wie OK (inkl. Rückfrage bei nicht übernommenen Eingaben) und
  setzt den Ausgangsstand neu (`HighlightRuleList::Rebase()`); Cancel
  verwirft danach nur, was seitdem geändert wurde. Apply ist immer
  aktiv: auch nicht übernommene Eingaben (Farbe, Schrift, ...) sollen
  damit übernommen werden können, und deren Änderung meldet nicht jedes
  Steuerelement. Ohne Mnemonic, wie OK und Cancel. Der Button der Regelliste, der die
  gewählte Regel überschreibt, heißt deshalb "U&pdate" statt "Apply"
  (Rückmeldung: zweimal "Apply" wäre missverständlich; Alt+U gehört
  "Move up", Alt+P bleibt).
- *Wechsel des Konfigurationssatzes:* vorbereitet
  (`HighlightRulesDialog::SwitchConfigSet()`,
  `MainWindow::OnHighlightConfigSetChanged()`). Liegen Änderungen vor,
  fragt eine MessageBox (Name des bisherigen Satzes, Anzahl der
  geänderten Regeln) – Ja übernimmt sie in den bisherigen Satz, Nein
  verwirft sie; danach zeigt der Dialog die Regeln des neuen Satzes. Nicht
  übernommene Eingaben zählen dabei nicht. Aufgerufen wird es erst mit den
  Konfigurationssätzen (`docs/ToDo.md`).

Verifiziert (Win7-x86- und x64-Build, Smoke-Tests für das Modell): zwei
Einträge markiert ("2 of 5 marked", Kopf gemischt), Move up rückt auf,
Tooltips für Kopf, Modus-Symbol und langen Ausdruck, Farb-Tooltip "Red
(RGB 255, 0, 0)", Titel mit Symbol bei whole line und match only, Delete
zweier markierter mit Abfrage, Apply schreibt die Registry und der Dialog
bleibt offen, Strg+A/Leertaste, Cancel nach Apply ohne Rückfrage. Die
Abfrage beim Satzwechsel mit einem vorübergehenden Testbefehl (nicht
eingecheckt).

**Nachtrag 1 – Kopf der Regelliste** (Rückmeldung des
Projektverantwortlichen):

- Der Kopf ist wie bei einer Listenansicht formatiert: je Spalte ein
  Header-Element im Theme (`HP_HEADERITEM`, ohne Theme `DrawEdge`) mit
  Überschrift – Checkbox, "Options", "Searchtext/-expression", "Demo".
  Die Spaltengrenzen kommen aus denselben Funktionen wie die Zeilen
  (`PatternLeft()`, `DemoLeft()`), die letzte Spalte reicht bis an den
  rechten Rand.
- Der Kopf ist immer sichtbar: Der Rollbalken ist jetzt ein eigenes
  Scrollbar-Control (`SB_CTL`) unterhalb des Kopfs statt `WS_VSCROLL` am
  ganzen Fenster; die Zeilen enden links davon (`RowsRight()`), das
  Fenster hat `WS_CLIPCHILDREN`. Der Rollbalken ist immer da (bei wenigen
  Einträgen deaktiviert), damit sich die Spalten nicht verschieben.
- "n of m marked" steht nicht mehr im Kopf, sondern als zweite Zeile im
  Tooltip der Kopf-Checkbox.

Verifiziert (Win7-x86, 16 Regeln): Kopf mit Überschriften bleibt beim
Rollen ans Ende stehen, Tooltip "2 of 16 marked", Spalten folgen der
Breite des Dialogs.

## 41. Favoriten-Dialog (GUI-Phase 11)

**Aufbau** – wie der Highlighting-Dialog (§34/§40), damit beide Controls
später im Bearbeitungsdialog der Konfigurationssätze wiederverwendet
werden können:

- *Gemeinsame Basis:* Die Liste mit Kopf, Checkboxen, Rollbalken
  (`SB_CTL`), Tooltips und Tastatur steckt jetzt in `CheckListView`;
  `HighlightRuleListView` und `FavoritesListView` liefern nur Spalten,
  Zeilen und Tooltip-Texte. Das Bearbeitungsmodell (aktueller Eintrag,
  Markierungen per Id, Add/Update/Delete/Clear/Move, Zählung der
  Änderungen) ist die Vorlage `EditableList<Entry, Traits>`
  (`src/Common/EditableList.h`); `HighlightRuleList` und `FavoriteList`
  sind Ausprägungen davon (Smoke-Tests für beide).
- *Control* `FavoritesEditor`: Liste, Buttonleiste (wie Phase 10),
  `SearchInput` mit Beschriftung links in der Zeile der Optionen (neue
  `SearchInput::Config::labelId`), Statuszeile, Name (anfangs 20× "W",
  höchstens die Hälfte der Mindestbreite) und Beschreibung; zusätzliche
  Breite geht im Verhältnis 1:3 an Name und Beschreibung. Mindesthöhe
  mit zehn Listeneinträgen.
- *Dialog* `FavoritesDialog`: nicht modal, vom Hauptfenster besessen,
  OK/Apply/Cancel, Größe nicht gespeichert, Anfangsgröße "Minimal" wie
  beim Highlighting-Dialog. `MainWindow::ShowFavoritesDialog()` öffnet ihn
  aus View → Filter Favorites..., Strg+Umschalt+D (Accelerator, auch ohne
  offene Datei) und dem Button "Favorites..." der Filteransicht (Callback
  von `FileTab`); die bisherige Meldung "folgt später" ist entfernt.

**Entscheidungen** (Rückfragen zu Phase 11, vom Projektverantwortlichen
beantwortet):

- *Verlauf der Eingabe:* der der Filter-Eingabe (`FilterLibrary::history`,
  beim Öffnen kopiert), ohne Favoriten – [12] spricht vom Verlauf "für
  das Highlighting", gemeint ist der Filterverlauf. Das Bearbeiten trägt
  nichts in den Verlauf ein.
- *Cancel:* Rückfrage schon ab einer Änderung (`CountChanges() >= 1`);
  Nein kehrt zum Dialog zurück. Wie beim Highlighting-Dialog fragen OK
  und Apply bei nicht übernommenen Eingaben nach (Update bzw. Add).
- *Gruppen:* `SearchInput::LoadGroup()` zeigt bei mehreren Einträgen den
  ersten Ausdruck grau und "nur lesen" (Optionen gesperrt), die
  Statuszeile "Group of n search texts/expressions - read only, Update
  keeps them (Esc: edit as a single text)". Update übernimmt Name und
  Beschreibung und behält die Einträge samt ihrer Beschreibungen.
- *Statuszeile:* laufende Prüfung mit `ValidateRegex()`; grau "Valid
  regular expression", ein Fehler in Rot (dunkelrot statt Grau, damit er
  auffällt), bei Textsuche leer. `SS_ENDELLIPSIS`, der Tooltip zeigt den
  vollen Text.
- *Doppelte Favoriten:* `FindSameFavorite()` (gleiche Ausdrücke und
  Optionen, Name/Beschreibung zählen nicht) – bei Add wie bei Update
  (dort ohne den Eintrag selbst). Hinweis, keine Übernahme, der vorhandene
  Favorit wird aktuell.
- *Spaltenbreiten:* zwei Trenner im Kopf (`CheckListView`:
  Trefferbereich ±4 px, Cursor `IDC_SIZEWE`, Ziehen mit Capture,
  Doppelklick = Standardbreite). Name und Beschreibung behalten die
  gezogene Breite, der Suchtext füllt den Rest und behält mindestens
  60 px; wird es eng, geben zuerst die Beschreibung, dann der Name nach
  (bis 30 px). Standardbreite 6× "W" + 12 px. Nicht gespeichert, nur in
  der Favoritenliste.
- *Weitere Tasten:* Enter in Name oder Beschreibung wirkt wie Enter in
  der Eingabezeile (Update, ohne aktuellen Eintrag Add) – sonst löste es
  OK des Dialogs aus. Mnemonics Alt+S (Eingabe), Alt+M (Name), Alt+O
  (Beschreibung).
- *Speichern:* OK/Apply schreiben `FilterLibrary::favorites` und
  `HKCU\…\FilterFavorites\[default]` (`SaveFilterFavorites()`) und
  füllen die Ausklappliste aller Tabs neu (`FileTab::RefreshFilterList()`).
- *Wechsel des Konfigurationssatzes:* wie §40 vorbereitet
  (`FavoritesDialog::SwitchConfigSet()`), noch ohne Aufrufer.
- *Tooltips der Ausklappliste:* ein Tooltip-Tool, dessen Rechteck der
  Zeile unter der Maus folgt (`TTS_ALWAYSTIP`, die Liste wird nie aktiv);
  Text aus `FilterListTipText()`: bei einem Favoriten mit Name und/oder
  Beschreibung zuerst "Name: Beschreibung", "Name" bzw. "Beschreibung",
  darunter jeder Ausdruck in einer eigenen Zeile.

Verifiziert (Win7-x86- und x64-Build, Smoke-Tests für `FavoriteList`):
Liste mit Kopf, Symbolen und Ellipsen, Tooltips von Symbol (Gruppe) und
langem Ausdruck, Gruppe grau mit Hinweis, Statuszeile gültig/Fehler (rot),
Trenner ziehen (beide), Hinweis bei Duplikat, Update des Namens,
Cancel-Rückfrage mit Rückkehr, OK schreibt die Registry, Tooltips der
Ausklappliste (Name+Beschreibung, nur Name bei Gruppe, nur Beschreibung),
Button "Favorites..." öffnet den Dialog.

Die GUI-Tests senden keine globalen Eingaben mehr (`keybd_event`/
`mouse_event`): Diese landen im Vordergrundfenster und haben beim Test
die Claude-Desktop-App getroffen (Esc brach den Lauf ab). Tasten und
Klicks gehen per `PostMessage` an das Zielfenster; Strg-Kombinationen
(Strg+Umschalt+D, Strg+A) lassen sich so nicht nachbilden und sind von
Hand zu prüfen (`docs/ToDo.md`).

**Nachtrag 1 – Favorit per Strg+D bei offenem Dialog** (Entscheidung des
Projektverantwortlichen): Strg+D bzw. "Add" der Filteranzeige fügt den
Favoriten wie bisher am Ende der Favoriten an und speichert ihn. Ist der
Dialog offen, erscheint er dort ebenfalls als letzter Eintrag
(`FileTab::SetFavoriteAddedCallback()` →
`FavoritesDialog::AppendSavedFavorite()` →
`EditableList::AppendUnchanged()`). Er kommt auch in den Ausgangsstand
des Dialogs: Er zählt nicht als Änderung, Cancel verwirft ihn nicht (er ist
ja schon gespeichert), und OK/Apply schreiben ihn mit – vorher ging er
beim nächsten OK des Dialogs verloren. Steht derselbe Favorit (gleiche Id
oder gleicher Inhalt) schon in der Liste des Dialogs, wird nichts
angehängt.

Verifiziert (Win7-x86, Smoke-Test): Dialog offen, Name eines Eintrags
geändert, in der Filteransicht "fatal.*" hinzugefügt → erscheint als
letzter Eintrag; Cancel fragt nach genau einer Änderung, die Registry
behält "fatal.*"; erneut geöffnet, "panic" hinzugefügt, OK → beide
gespeichert.

## 42. Konfigurationssätze (GUI-Phase 13)

**Modell** (`src/Common/ConfigSet.h/.cpp`, Smoke-Test "ConfigSet"): Ein
`ConfigSet` hat eine Id ("[default]" oder eine GUID), Name, Beschreibung,
"Show in selection lists", das Namensmuster (Berücksichtigung an/aus,
Glob/Regex, Muster), Highlighting-Regeln, Such-Favoriten und optionale
Anzeige-Standards (`DisplayDefaults`). Dazu `ChooseConfigSet()` (Wahl beim
Öffnen), `ConfigSetSelectionOrder()` (Auswahllisten), `ConfigSetNameTaken()`/
`UniqueConfigSetName()` und die Liste des Dialogs `ConfigSetList` auf Basis
von `EditableList` – der Stern in der Liste ist `EntryChanged()`. Der Name
eines Satzes darf in der Arbeitsliste vorübergehend leer sein
(`ConfigSetTraits::Valid()` prüft nur die Id); geprüft wird er im Dialog.

**Namensmuster** (Rückfragen zu Phase 13):

- *Glob:* ohne `\` bzw. `/` wird nur der Dateiname geprüft, mit
  Trennzeichen der komplette Pfad. `*` passt auf beliebig viele Zeichen
  außer einem Trennzeichen, `**` auch über Trennzeichen hinweg (`**\` auch
  auf kein Verzeichnis), `?` auf genau ein Zeichen außer einem
  Trennzeichen; `\` und `/` gelten als gleich. Nicht erlaubt: `<`, `>`,
  `"`, `|` und Steuerzeichen (`ValidatePathPattern()`).
- *Regex:* sucht im kompletten Pfad, nicht verankert (PCRE2).
- Beide ohne Groß-/Kleinschreibung. Ein leeres oder ungültiges Muster passt
  nie. Es gilt der erste Treffer in der Reihenfolge der Liste, sonst
  [default]. Das Beispiel im Konzept (`*\services\*.log`) passte nach
  diesen Regeln nur eine Verzeichnisebene unter dem Laufwerk und ist in
  [12] zu `**\services\*.log` korrigiert.

**Registry** (`src/AVTail/ConfigSetRegistry.h`):
`HKCU\Software\Aargenveldt\AVTail\ConfigSets` mit `Order` (REG_MULTI_SZ,
die Ids außer [default] in Listenreihenfolge) und je Satz einem
Unterschlüssel `<Id>`: `Description` (auch bei [default]), `Name`,
`Visible`, `PatternEnabled`, `PatternMode` ("Glob"/"Regex"), `Pattern`,
die gesetzten Anzeige-Standards (`FontFace`, `FontSize`, `Decoration`,
`Foreground`, `Background`, `Encoding`) sowie `HighlightRules` und
`FilterFavorites` als Unterschlüssel im bisherigen Format. Unbekannte
Unterschlüssel werden hinten angehängt. Verlauf der Filter-Eingabe und des
Highlighting-Dialogs bleiben global.

*Migration* (Rückfrage): `HighlightRules\[default]` und
`FilterFavorites\[default]` von vor Phase 13 werden beim Start nach
`ConfigSets\[default]` übernommen und danach gelöscht, leere
Elternschlüssel ebenfalls. `RegCopyTreeW` scheiterte dabei; die Daten
gehen deshalb über die vorhandenen Lade-/Speicherfunktionen.

**Satz je Tab:** `FileTab::ConfigSetId()`; beim Öffnen per
`ChooseConfigSet()`. Auswahl über die Combobox der Symbolleiste (links der
Kodierung; letzter Eintrag "Edit configuration sets..." öffnet den Dialog,
ohne die Auswahl zu ändern) und View → Configuration Set (Untermenü mit
Haken). Reihenfolge beider: [default], dann die sichtbaren Sätze
alphabetisch ohne Groß-/Kleinschreibung; ein ausgeblendeter Satz erscheint
nur, solange er der des aktiven Tabs ist. Die übersetzten Regeln teilen
sich alle Tabs eines Satzes (`MainWindow::compiledRules_`). Beim Wechsel
des Satzes (von Hand oder per Tab-Wechsel) folgen die Favoriten der
Filteransicht und die offenen Highlighting-/Favoriten-Dialoge
(`SwitchConfigSet()` mit Rückfrage zu ungespeicherten Änderungen); deren
Titel nennt den Satz ("Highlighting Rules - Service logs").

**Anzeige-Standards** (Rückfragen): Schrift, Größe, Auszeichnung, Vorder-
und Hintergrundfarbe und – über [12] hinaus – die Kodierung. Sie gelten
beim Öffnen, beim Wechsel des Satzes (der Zeilenabstand bleibt) und beim
Reset der Symbolleiste (Zeilenabstand 0); [default] verwendet immer die
Standards des Programms. Grundfarben und -auszeichnung setzt
`TextViewBase::SetBaseStyle()`; weicht die Grundauszeichnung vom Standard
ab, nehmen die Textansichten den gestylten Zeichenpfad.

*Abweichungen vom Konzept:* Die Auszeichnung wird auf der Seite Display mit
sechs Checkboxen gewählt statt über den Schriftoptionen-Dialog – sichtbar
ohne weiteren Dialog im Dialog.

*Farbauswahl* `ColorChooser` (Rückmeldung zu Phase 13: vereinheitlicht):
ein Control aus Klappliste (Farbkästchen und Name; "Default" optional,
"Custom", die benannten Farben), Farbkreis-Button für den Farbdialog und
Tooltip mit der aktuellen Farbe. Der `HighlightRulesEditor` nutzt es mit
"Default" (= nicht gesetzt), die Seite Display ohne (nicht aktiviert =
Standard des Programms). Die eigenen Farben des Farbdialogs teilen sich
alle Farbauswahlen.

**Dialog** `ConfigSetsDialog` (View → Configuration Sets..., Strg+Umschalt+K,
letzter Eintrag der Combobox): modal mit eigener Nachrichtenschleife, das
Hauptfenster ist gesperrt. Offene Highlighting-/Favoriten-Dialoge fragen
vorher nach ihren Änderungen (Ja übernimmt, Nein verwirft, Abbrechen
öffnet den Dialog nicht; `CloseForConfigSets()`) und schließen sich.

- *Liste* (owner-draw): links drei Symbolspalten – Schloss ([default]),
  Auge (in den Auswahllisten; [default] immer), Blatt mit Stern (das Muster
  wirkt beim Öffnen: eingeschaltet und nicht leer) –, jede Zelle mit
  Tooltip (Zustand, beim Muster Art und Text; ein Werkzeug, dessen
  Rechteck der Zelle unter der Maus folgt). [default] fett mit
  Trennlinie, ausgeblendete Sätze
  grau und in Klammern, "*" für ungespeicherte Änderungen (auch für
  verschobene Sätze). New legt "New configuration set" (ggf. mit Nummer)
  am Ende an, Copy "X (Copy)" bzw. "X (Copy 2)" hinter dem Original – die
  Kopie von [default] ist ein gewöhnlicher Satz. Delete fragt nach; Tabs
  eines gelöschten Satzes wechseln mit OK/Apply zu [default]. Bei
  [default] heißt der Button Reset und leert nach Rückfrage Regeln und
  Favoriten. Move up/down nie vor [default].
- *Rechts* der Titel und ein Tab-Control mit General, Highlighting,
  Favorites, Display; die Seiten sind Kinder des Tab-Controls. Die Seite
  bleibt beim Wechsel des Satzes; New und Copy springen auf General und den
  Namen. Strg+Tab/Strg+Umschalt+Tab wechseln die Seite.
- *Prüfungen* beim Verlassen eines Satzes und bei OK/Apply: nicht
  übernommene Eingaben der Seiten Highlighting/Favorites (wie in deren
  Dialogen), leerer oder schon vergebener Name (ohne Groß-/Kleinschreibung),
  ungültiges Muster (auch wenn es nicht berücksichtigt wird) – mit Meldung,
  die Seite General wird gezeigt.
- *Vorschau:* Änderungen an Regeln und Anzeige wirken sofort in den Tabs
  des Satzes. Cancel nimmt nur die Vorschau der betroffenen Sätze zurück –
  ein Zurücksetzen aller Tabs hätte deren von Hand gewählte Schrift
  verworfen. OK/Apply speichern alle Sätze (`SaveConfigSets()`),
  übersetzen die Regeln neu und wenden die Anzeige-Standards nur auf Tabs
  an, deren Satz andere Standards hat oder gelöscht wurde; Favoriten der
  Filteransicht und Symbolleiste werden neu gefüllt.
- *Cancel* fragt ab einer Änderung nach und nennt die Anzahl der
  geänderten Sätze (`CountChanges()`, gelöschte zählen mit).
- Die Seite General hat kein `WS_CLIPCHILDREN`: Der Rahmen "File name
  pattern" zeichnet sein Inneres nicht selbst, dort blieb sonst der
  Hintergrund des Tab-Controls stehen. `FavoritesEditor` meldet Änderungen
  jetzt per Callback (für Stern und Vorschau).
- *Aufbauzeit* (Rückmeldung: merkliche Verzögerung beim Öffnen): Der
  Dialog legt alle vier Seiten mit ihren Controls an. Gemessen bis zur
  Anzeige ~860 ms, davon ein vermeidbarer Teil: Jedes `CB_ADDSTRING`
  zeichnet und berechnet die Liste neu (mit `WS_VSCROLL` etwa viermal so
  teuer). Die Listen werden jetzt mit `WM_SETREDRAW FALSE` (und
  `CB_INITSTORAGE`) gefüllt; die Schriftlisten der Seiten Highlighting und
  Display enthalten zunächst nur ihren Kopf (Standardschrift, Consolas,
  Trennzeile) und füllen sich beim ersten Fokus bzw. Aufklappen
  (`FontComboSupport::Fill(..., lazy)`, `EnsureFilled()`; eine schon
  gewählte Schrift bleibt gewählt). Danach ~440 ms; der Rest ist das
  Anlegen der Controls (je einige ms mit Theme). Nicht umgesetzt:
  Seiten erst beim ersten Zeigen anlegen – die Mindestgröße des Dialogs
  hängt von allen Seiten ab.
- *Tastatur-Hinweise:* Die eigenen Dialogklassen (Konfigurationssätze,
  Highlighting, Favoriten) erhalten vor dem Zeigen
  `WM_CHANGEUISTATE(UIS_INITIALIZE)` wie ein `DialogBox`: per Tastatur
  geöffnet sind die Mnemonics sofort unterstrichen, sonst ab Alt (der
  Zustand erreicht auch die Seiten unter dem Tab-Control).

Verifiziert (Win7-x86 und x64, nur `PostMessage`/`SendMessage` an die
Zielfenster, Registry gesichert): Migration der alten Schlüssel; Wahl beim
Öffnen (Glob auf den Dateinamen, Regex auf den Pfad, ausgeblendeter Satz
nicht in der Combobox); Umschalten per Combobox mit Live-Highlighting und
Anzeige-Standards; Highlighting-Dialog folgt dem Satz; Dialog: offener
Highlighting-Dialog ohne Änderungen schließt sich, Hauptfenster gesperrt,
alle Seiten, Seite bleibt beim Satzwechsel, Reset bei [default], New mit
Muster und Testpfad, Meldungen für ungültiges Muster und doppelten Namen,
Move up, Copy und Delete, Cancel-Rückfrage mit Anzahl und Rückkehr, Apply
schreibt die Registry, Display-Vorschau und deren Rücknahme bei Cancel,
Vorschau von Reset und Rücknahme, Löschen eines benutzten Satzes – der Tab
zeigt danach [default].

## 43. Referenzen zwischen Konfigurationssätzen (GUI-Phase 14)

**Modell** (`src/Common/ConfigSetReferences.h/.cpp`, Smoke-Test
"ConfigSetReferences"): `HighlightRuleEntry` und `FilterGroup` erhalten
`refSet`. Leer bedeutet lokal; sonst ist der Eintrag eine Referenz auf den
lokalen Eintrag `id` des Satzes `refSet`. Die Ids sind programmweit
eindeutig, eine Referenz trägt die Id ihres Originals. Referenzen auf
Referenzen gibt es nicht: Wer eine Referenz übernimmt, bekommt die auf das
Original (`MakeReference`, `NewReferences`).

- Der Inhalt einer Referenz ist eine Kopie des Originals, nur für Anzeige
  und Übersetzung. `RefreshReferences()` bringt die Kopien nach jeder
  Änderung auf den neuen Stand und entfernt Referenzen ohne Original.
- Vergleiche (`SameContent`, `SameFavorite`, damit `EditableList` und der
  Stern im Dialog der Sätze) zählen eine Referenz nur über `refSet` und
  `id`. Ändert sich nur das Original, ist das keine Änderung des
  referenzierenden Satzes.
- Weitere Bausteine:
  - `FindReferences`/`FindReferencesToSet`: Anzahl und Satznamen,
    alphabetisch ohne Groß-/Kleinschreibung.
  - `BreakReferences`/`BreakReferencesToSet`: lokale Kopien mit neuer Id an
    der Position der Referenz.
  - `DeleteReferences`, `UpdateOriginal`.
  - `CountOtherChanges`: Änderungen anderer Sätze für die Rückfragen.
  - `ReferenceSourceOrder`: [default], dann alphabetisch.

**Registry:** Ein Referenz-Unterschlüssel von `HighlightRules` bzw.
`FilterFavorites` enthält nur `Id` und `RefSet`; der Inhalt steht beim
Original.

- Beim Start werden doppelte Ids, die durch Kopien aus Phase 13 entstanden
  sind, neu vergeben (`DeduplicateEntryIds`). Referenzen ohne Original
  werden mit einer Warnung im Log verworfen. In beiden Fällen werden die
  Sätze gespeichert.
- Copy im Dialog der Sätze vergibt den lokalen Einträgen neue Ids
  (`RenewEntryIds`).

**Hauptfenster:** `MainWindow::compiledSource_` merkt die Regeln, aus denen
die Regeln eines Satzes übersetzt wurden. `ApplyRulesOf(sets)` übersetzt
nur Sätze neu, deren aufgelöste Regeln sich geändert haben. So erreicht
eine Änderung an einem Original auch die Tabs der referenzierenden Sätze,
in der Vorschau wie nach OK. Die Favoriten der Filteransicht sind die
aufgelösten des aktiven Satzes. Strg+D vergleicht mit dieser Liste, statt
neu aus der Registry zu laden; dort hätten Referenzen keinen Inhalt.

Behobene Fehler aus Phase 13:

- `ApplyHighlightRules` fiel bei einem im Dialog neu angelegten Satz auf
  [default] zurück. Die Vorschau landete so in dessen Tabs und blieb nach
  Cancel stehen. Jetzt gilt sie nur für vorhandene Sätze.
- Copy übernahm die Ids der Einträge.

**Anzeige** (`CheckListView`, `GlyphDrawing`):

- Spalte "Ref" zwischen Checkbox und Options, mit Tooltip im Kopf.
- Referenz: Pfeil nach rechts oben, dunkelblau (`kReferenceGlyphColor`),
  Zeile hellblau (`kReferenceTint`).
- Referenziertes Original: Punkt mit drei nach rechts auffächernden
  Pfeilen, dunkelmagenta (`kReferencedGlyphColor`), Zeile hellmagenta
  (`kReferencedTint`).
- Beide Symbole tragen ein ▾ und sehen unter der Maus bzw. gedrückt wie ein
  Button aus (Theme TOOLBAR). Die Glyphen werden 4fach überabgetastet
  gezeichnet (`RenderGlyphSmooth`).
- Die Auswahlfarbe hat Vorrang vor der Tönung.
- Die Eingabezeile (`SearchInput::SetReferenceMark`) bekommt dieselbe
  Tönung und links das Symbol, auf dem Platz des Favoriten-Sterns.
- Tooltip der Zelle: bei einer Referenz der definierende Satz, sonst Anzahl
  und Namen der referenzierenden Sätze.

**Klappfeld** (`ReferencePopup`): ein aktivierbares `WS_POPUP` unter der
Zelle. Gibt es darunter keinen Platz, erscheint es darüber, immer im
Monitor.

- Inhalt: Beschriftung, mehrzeiliges Textfeld (nur lesen, Text markiert),
  Button "Break Reference" bzw. "Break References". Ab acht Zeilen hat das
  Textfeld einen Rollbalken.
- Eigene Nachrichtenschleife mit `IsDialogMessage`: Tab wechselt, Esc
  schließt. Es schließt sich auch beim Klick daneben (Deaktivierung).
- Öffnen per Klick auf die Zelle oder mit Alt+↓ in der Liste.
- "Break References" warnt vorher mit Anzahl und Namen, Cancel ist die
  Vorgabe (`ConfirmWarning`).
- Das Textfeld hat ein eigenes Kontextmenü mit Copy und Select All
  (Subclass; Strg+A markiert alles). Das Standardmenü des Edit-Controls
  zeigte im Nur-Lesen-Modus lauter deaktivierte Punkte und die
  Unicode-Steuerzeichen, die dort nichts bewirken (Rückmeldung zu Phase 14).

**Rückfragen** (`ChoiceDialog`: `TaskDialogIndirect` mit eigenen Buttons,
comctl32 v6, ab Windows 7):

- *Update einer Referenz:* Original überschreiben (mit zweiter Warnung, die
  den definierenden und alle referenzierenden Sätze nennt) / Break
  Reference / Cancel (Vorgabe).
- *Update eines Originals:* Overwrite (Vorgabe) / Break References /
  Cancel.
- *Update mit Break:* Die Änderung geht in die lokale Fassung. Die
  Referenz wird zur lokalen Kopie mit der Änderung. Beim Original erhalten
  die referenzierenden Sätze den Stand vor der Änderung.
- *Delete/Clear:* Löschen einer Referenz ohne Rückfrage, nur die Referenz.
  Für referenzierte Originale en bloc mit Gesamtzahlen: Delete with
  References (zweite Warnung) / Break References / Cancel (Vorgabe).
- *Add* legt immer einen lokalen Eintrag an.

Die Logik steckt in `ReferenceEditing<Entry, List>` für beide Editoren. Der
Editor bekommt einen `ReferenceContext` (eigene Satz-Id, alle Sätze,
Ändern anderer Sätze); ohne Kontext ist alles abgeschaltet.

**Dialog "Add References"** (`AddReferencesDialog`, Button "Add
References..." in beiden Editoren; Alt+S im Highlighting-, Alt+F im
Favoriten-Editor): modal mit eigener Klasse.

- Combobox: [default], dann alle anderen Sätze alphabetisch, auch
  ausgeblendete, ohne den eigenen.
- Liste wie im Editor, nur lesend, Checkboxen mit dreistufigem Kopf. Die
  Spalte "Ref" zeigt die Symbole aus Sicht des Quellsatzes.
- Add References übernimmt die markierten Einträge und hebt die
  Markierungen auf. OK übernimmt und schließt, Exit schließt nur. Add
  References und OK nur bei Markierungen.
- Neue Referenzen kommen hinter den aktuellen Eintrag (`InsertAfterCurrent`,
  sonst ans Ende). Vorhandene bleiben, wo sie sind.

**Dialoge:**

- *Highlighting- und Favoriten-Dialog:* Arbeitskopie aller Sätze (aus
  `Callbacks::sets`) samt Ausgangsstand. Änderungen anderer Sätze gehen
  über den Kontext in die Arbeitskopie.
  - OK/Apply übergeben alle Sätze. `MainWindow` speichert jeden Satz, dessen
    Regeln bzw. Favoriten sich geändert haben, frischt die Referenzen auf
    und übersetzt neu.
  - Cancel verwirft. Die Vorschau der Regeln wirkt auf alle Sätze
    (`ApplyRulesOf`); die Rücknahme übersetzt den gespeicherten Stand.
  - Anzahlen der Rückfragen (Cancel, Satzwechsel, vor dem Dialog der Sätze)
    = eigene Änderungen + `CountOtherChanges`.
  - Beim Satzwechsel lädt der Dialog nach einem Commit den frischen Stand
    (`SwitchConfigSet(name, setId)`).
  - Strg+D in einen anderen Satz landet in dessen Arbeitskopie und
    Ausgangsstand.
- *Dialog der Konfigurationssätze:* Der Kontext der Seiten Highlighting und
  Favorites arbeitet auf der Liste; andere Sätze werden per `ReplaceAt`
  ersetzt und bekommen "*". Die Seiten laden ihren Satz mit frischen
  Referenz-Kopien. Die Vorschau der Regeln gilt allen Sätzen.
  - Delete bzw. Reset von [default]: Referenzieren andere Sätze seine
    Einträge, ersetzt eine Warnung mit Anzahl und Namen die gewohnte
    Rückfrage. OK macht die Referenzen zu lokalen Kopien und löscht dann,
    Cancel ist die Vorgabe.

*Rückmeldung zu Phase 14:* `HighlightRulesEditor::SetRules` leert jetzt
die Eingabe, wie es `FavoritesEditor::SetFavorites` schon tat. Vorher
blieb der Text eines gewählten Eintrags nach dem Wechsel des Satzes
stehen. Ohne aktuellen Eintrag galt er dann als "nicht hinzugefügt", und
jeder weitere Satz- oder Tab-Wechsel fragte nach.

*Konzeptlücke geschlossen:* `SameFavorite` unterscheidet jetzt Referenz und
lokalen Eintrag. Die Prüfung auf nicht übernommene Eingaben vergleicht
deshalb nur den Inhalt; sonst fragte OK bei einer gewählten Referenz
jedes Mal nach.

Verifiziert (Win7-x86 und x64, nur `PostMessage`/`SendMessage` an die Zielfenster,
TaskDialog-Buttons per `TDM_CLICK_BUTTON`, Registry gesichert):

- Laden mit aufgelöster Referenz und Verwerfen einer verwaisten.
- Highlighting-Dialog: Symbole und Tönung beider Seiten, Eingabezeile.
- Klappfeld per Alt+↓ mit dem Namen des Satzes bzw. der referenzierenden
  Sätze, Esc, Break.
- Cancel mit Rückfrage lässt die Registry unverändert, OK speichert die
  lokale Kopie.
- Update eines Originals mit Overwrite: der referenzierende Tab zeigt die
  Änderung. Update einer Referenz mit Break.
- Favoriten: Add References mit Kopf-Checkbox, Dubletten bei OK entfallen.
- Reset von [default] mit Warnung: Cancel ändert nichts, OK macht lokale
  Kopien.
- Delete with References: Cancel des Dialogs verwirft auch die Änderung des
  anderen Satzes, OK speichert beide.

## 44. Wildcards, Fast Open und Kommandozeile ([13])

Das Diagnose-Logging aus [13] steht bei Abschnitt 10 ("Aktivierung über
Kommandozeile und Registry").

**Umfang (2026-11-22, Commits `3f38470` … `3b61aab`):** Kommandozeile
(`--`/`/`-Parameter, `--no-glob`, `--fast-open`, `--`), Logging-Aktivierung,
eine gemeinsame Glob-Implementierung mit Zeichenklassen, Wildcards beim
Öffnen mit Toast statt Fehlermeldungen, Makros für Datum und Uhrzeit,
Fast-Open-Gruppen mit Dialog und Menü. Bedienung: README „Kommandozeile“
und „Fast Open“, Tasten: `docs/Tastenbelegung.md`. Offen (siehe
docs/ToDo.md): die Bereiche Logging und Öffnen im künftigen
Konfigurationsdialog. Die Prüfung von Hand (Dialog samt „...“-Button,
Menü-Tooltips, Toast, Logging mehrerer Instanzen) hat der
Projektverantwortliche am 2026-11-28 ohne Befund abgeschlossen.

### Eine Glob-Implementierung (`src/Common/Glob.*`)

**Entscheidung:** Der Musterabgleich der Konfigurationssätze (Abschnitt 42)
und die Expansion beim Öffnen nutzen dieselbe Implementierung
(`glob::Match`, `glob::Validate`, `glob::Expand`). Sie kennt jetzt auch
Zeichenklassen: `[abc]`, `[a-z]`, `[!abc]`; ein `]` direkt nach `[` bzw.
`[!` gehört zur Klasse, eine Klasse passt nie auf ein Pfadtrennzeichen.

**Bedeutungsänderung von `[` in bestehenden Mustern (Rückfrage zu [13]):**
Ein `[` in einem gespeicherten Namensmuster eines Konfigurationssatzes war
bisher ein gewöhnliches Zeichen und beginnt jetzt eine Klasse. Bestehende
Muster werden bewusst **nicht** umgeschrieben; ein wörtliches `[` schreibt
man `[[]`. Eine nicht geschlossene Klasse (`[abc`) ist ein Syntaxfehler und
erscheint in der Syntaxrückmeldung des General-Tabs
(`IDS_CS_PATTERN_UNCLOSED_CLASS`) – ein so betroffenes altes Muster fällt
also sichtbar auf, statt still anders zu passen. Verworfen: jedes `[` beim
Laden einmalig zu `[[]` umschreiben (ändert Benutzerdaten ohne Rückfrage),
Zeichenklassen nur beim Öffnen (zwei Glob-Dialekte im Programm).

**Expansion:** Das Muster wird gegen das Bezugsverzeichnis absolut gemacht
(`GetFullPathNameW` löst `.`/`..` auf und lässt Wildcards stehen) und ab
der Wurzel (Laufwerk bzw. `\server\share\`) Bestandteil für Bestandteil
abgearbeitet: wörtliche Bestandteile per `GetFileAttributesW`, solche mit
Wildcards per `FindFirstFileExW` (`FindExInfoBasic`,
`FIND_FIRST_EX_LARGE_FETCH`), alles mit `\?\`-Pfaden (lange Pfade).
- `**` als eigener Bestandteil: keine Ebene oder rekursiv beliebig viele;
  Ordner mit `FILE_ATTRIBUTE_REPARSE_POINT` (Junctions, symbolische
  Verknüpfungen) werden dabei nicht betreten – keine Endlosschleifen.
  Ein `srv*`-Bestandteil, der eine Junction trifft, folgt ihr dagegen (eine
  Ebene, keine Schleifengefahr).
- **Versteckt** sind Einträge mit Hidden- oder System-Attribut und Namen,
  die mit `.` beginnen. Sie zählen nur, wenn der Bestandteil wörtlich ist
  oder selbst mit `.` beginnt; versteckte Ordner betritt `**` nicht.
- Ergebnis: nur Dateien, volle Pfade ohne `\?\`, ohne Dubletten (`**\**`),
  sortiert nach vollem Pfad mit `StrCmpLogicalW` (ohne Groß-/
  Kleinschreibung, Zahlen natürlich: `app2` vor `app10`; daher neu
  `shlwapi` in `AVTailCommon`).
- Abbrechen wird je Verzeichnis abgefragt, der Fortschritt je Verzeichnis
  gemeldet; ein nicht lesbares Verzeichnis meldet `unreadable` (z.B.
  `ERROR_ACCESS_DENIED`), fehlende Pfade nicht.
- `glob::EscapeLiteral()` nimmt `[`, `*` und `?` aus fremdem Text (Makros)
  wörtlich (`[[]`, `[*]`, `[?]`).

**Verifikation:** Smoke-Test `[Glob]` (Abgleich mit Klassen, Prüfung,
natürliche Sortierung, Expansion in einem Verzeichnisbaum mit versteckten
Dateien/Ordnern, Punkt-Namen, Ordner mit Endung, relativen Mustern, `..`,
Abbruch, Fortschritt, einer Junction auf die Wurzel und einem Pfad über
MAX_PATH); `[ConfigSet]` um Klassen und die nicht geschlossene Klasse
ergänzt.

### Öffnen mit Wildcards (`MainWindow::OpenFiles`, `src/Common/FileCollector.*`)

**Ein Weg für alle Quellen:** Kommandozeile, Öffnen-Dialog und Drag & Drop
bilden ihre Argumente mit `ClassifyArgument()` auf `OpenSpec`s ab und rufen
`MainWindow::OpenFiles()`; Fast Open nutzt denselben Weg (`neverReopen`).
Ein Argument ist ein Muster, wenn es `*`, `?` oder `[` enthält – außer es
gibt eine Datei mit genau diesem Namen (nur `[` ist in Dateinamen erlaubt)
oder `--no-glob` ist gesetzt. Umgebungsvariablen werden nur in Mustern
ersetzt; ein ausdrücklich genannter Pfad bleibt unverändert. Relative
Angaben der Kommandozeile beziehen sich auf das beim Start gemerkte
aktuelle Verzeichnis (`main.cpp`), nicht auf eines, das ein Dialog später
gesetzt haben könnte.

**Einsammeln (`CollectFiles()`, ohne Fensterbezug, im Smoke-Test):** in der
Reihenfolge der Angaben, je Muster natürlich sortiert; Dubletten (ohne
Groß-/Kleinschreibung, nach Auflösen von `..`) werden übergangen und als
VBS geloggt; Muster ohne Treffer werden gesammelt.

**Ablauf in `OpenFiles()`:**
1. Enthält der Auftrag ein Muster, läuft das Einsammeln in einem eigenen
   Thread (`RunSearchWithProgress`): sofort Wartecursor, nach 1 s ein
   Dialog mit Zähler und „Cancel“; das Hauptfenster ist dann gesperrt. Ein
   `WM_QUIT` während der Suche bricht sie ab und wird danach erneut
   gestellt. Abbrechen öffnet nichts.
2. Muster ohne Treffer: ein Toast (alle Muster gemeinsam) und je Muster
   eine Warnung im Log.
3. Bereits geöffnete Treffer eines Musters: Standard still übergehen (VBS).
   Mit `Open\AskForDuplicates` = 1 eine gemeinsame Rückfrage. Ausdrücklich
   genannte Dateien fragt `OpenFile()` wie bisher einzeln; Fast Open
   öffnet nie erneut.
4. Mehr als `Open\ConfirmThreshold` (Standard 50, 0 = nie) Dateien: Task
   Dialog „Open all n“ / „Open only the first 50“ / „No“.
5. Öffnen; die Recent-Liste erhält die tatsächlich geöffneten Dateien.
   `OpenFile()` loggt jede geöffnete Datei (INF).

**Glob-Expansion bei `**\<Name>`:** Der Dateiname wird in derselben
Aufzählung geprüft, die die Unterordner liefert – jedes Verzeichnis wird
nur einmal gelesen (vorher zweimal). Ein nicht lesbares Verzeichnis wird
je Expansion höchstens einmal gemeldet.

### Toast (`src/AVTail/Toast.*`)

**Entscheidung (Rückfrage zu [13]):** Hinweise ohne Handlungsbedarf
(Muster ohne Treffer, auf Wunsch „Logdatei nicht öffenbar“) erscheinen als
Toast statt als Dialog. Eigenes Popup-Fenster (`WS_EX_NOACTIVATE`,
`WS_EX_TOOLWINDOW`, `WS_EX_LAYERED`, Besitzer = Hauptfenster), unten rechts
im Client-Bereich, folgt dem Hauptfenster bei `WM_MOVE`/`WM_SIZE`. Sichtbar
6 s, die letzten 0,5 s ausgeblendet; steht still, solange die Maus darauf
zeigt, danach noch mindestens 2 s; ein Klick schließt ihn. Höchstens 5
Zeilen, dann „... and n more“; Pfade kürzt `DT_PATH_ELLIPSIS` in der Mitte.
Es gibt nur einen Toast; ein neuer ersetzt den alten. Folge: Erscheinen
beim Start der Toast „Logdatei nicht öffenbar“ und einer zu Mustern ohne
Treffer, bleibt nur der zweite sichtbar (seltene Kombination, bewusst
hingenommen). Der Fenstertext enthält den ganzen Hinweis (Bildschirmleser,
GUI-Tests). Verworfen: Windows-Benachrichtigungen (WinRT) – brauchen eine
AppUserModelID samt Verknüpfung und fehlen unter Windows 7.

**Verifikation (x86, GUI über PostMessage):** Kommandozeile mit Mustern,
relativen Pfaden, Dubletten und einem Muster ohne Treffer (Reihenfolge der
Tabs im Log geprüft, Toast sichtbar und nach ~6 s weg, Bildschirmfoto);
60 Treffer mit „nur die ersten 50“ (50 geöffnet) und „Nein“ (keine);
Suche über `C:\Windows\**` mit Fortschrittsdialog und Abbrechen, nicht
lesbare Verzeichnisse je einmal im Log. Nicht in der GUI geprüft:
Drag & Drop mit Mustern und `AskForDuplicates` = 1 (beides derselbe Code
wie geprüft, nur ein anderer Auslöser).

### Makros (`src/Common/PathMacros.*`)

**Entscheidung:** `{x:NAME[:Param][:Format]}` wird vor der weiteren
Auswertung expandiert (Glob-Muster, Regex, Ordner, Basisordner). Präfix
`x` und Name ohne Groß-/Kleinschreibung; anderer Text mit `{`/`}` bleibt
unberührt (`{x}`, `{y:DATE}`), damit bestehende Muster keine Bedeutung
verlieren. Param wird nach der Grammatik des Makros gelesen – der TimeSpan
von TIMESTAMP enthält selbst Doppelpunkte –, danach muss `:` oder `}`
folgen. Format ist der Rest bis zum ersten `}` ohne `\` davor.

- **DATE**: lokales Datum, Param = Tage (`-1`, höchstens ±100 000). Das
  Format kennt nur die in [13] genannten Bezeichner (d, dd, M–MMMM, yy,
  yyyy, `.` = Datumstrenner des Benutzers, `\`); andere Längen (`ddd`,
  `yyy`) sind ein Fehler mit Position, damit Tippfehler nicht still ein
  falsches Datum liefern. `MMM` in Großbuchstaben (`JAN`), wie in [13]
  beschrieben.
- **TIMESTAMP / TIMESTAMPUTC**: Param = `[+|-][d.]HH:mm:ss[.f…]`, Format als
  Teilmenge der benutzerdefinierten .NET-Formate (Invariant Culture, also
  englische Namen; `:` und `/` wörtlich, Literale in `'…'`/`"…"`, `%`,
  `\`). Nachsichtig wie .NET: zu lange Folgen (`hhh`) gelten als die
  längste Form; nur `f`/`F` über 7 Stellen sind ein Fehler.
  Zeitrechnung: Offset auf den UTC-Zeitpunkt, dann (TIMESTAMP) in lokale
  Zeit mit der Sommerzeitregel jenes Zeitpunkts. DATE dagegen addiert
  Kalendertage zum heutigen lokalen Datum (kein 23-/25-Stunden-Effekt).
- Standardformate: DATE `yyyy-MM-dd`, TIMESTAMP `yyyyMMdd-HHmmss`.
- **Einfügen:** Der Wert wird für das Ziel geschützt – im Glob `[`, `*`,
  `?` als `[[]` usw., im Regex die Metazeichen mit `\` (sonst wäre der
  Punkt aus `dd.MM` ein beliebiges Zeichen), in Pfaden unverändert.
- `Validate` prüft nur die Syntax (für die laufende Rückmeldung im
  Dialog); ein Fehler macht die ganze Angabe ungültig, statt das Makro
  wörtlich stehen zu lassen.

**Verifikation:** Smoke-Test mit festem Zeitpunkt (TIMESTAMPUTC exakt;
DATE gegen dieselbe Windows-API gerechnet, weil die Zeitzone der
Testmaschine offen ist), Fehlerarten mit Positionen, Escaping für Glob und
Regex.

### Fast-Open-Modell (`src/Common/FastOpen.*`, `src/AVTail/FastOpenRegistry.*`)

**Entscheidung:** Eine Gruppe hat Id (GUID, nur für die Zuordnung im
Dialog), Name (eindeutig ohne Groß-/Kleinschreibung und Leerzeichen am
Rand), Beschreibung, „aktiv“, Basisordner und eine geordnete Liste von
Einträgen. Ein Eintrag ist Glob (Pfad oder Muster – ohne Wildcard ein
Pfad, wie bei `ClassifyArgument`) oder Regex mit Ordner und
„Unterordner einbeziehen“; ein leerer Ordner bedeutet den Basisordner.
Menü und Dialog sortieren natürlich nach Name (`glob::NaturalLess`), die
Reihenfolge in der Registry hat keine Bedeutung.

- **Auflösung** (`ResolveFastOpenGroup`): Makros mit einem Zeitpunkt für
  die ganze Gruppe (alle Einträge sehen dasselbe Datum, auch über
  Mitternacht), dann Umgebungsvariablen. Der Basisordner bezieht sich auf
  das Startverzeichnis. Jede OpenSpec trägt `neverReopen` – bereits
  geöffnete Dateien werden ohne Rückfrage übergangen ([13]).
- **Fehlerhafte Einträge** (Makro- oder Syntaxfehler, Wildcards im Ordner)
  werden übergangen und zurückgemeldet; ein fehlerhafter Basisordner
  übergeht die ganze Gruppe, weil sonst relative Einträge an einem falschen
  Ort suchen würden. Leere Muster zählen nicht als Fehler.
- **Registry:** `FastOpen\<n>` mit `Entries\<m>`, beim Speichern komplett
  neu geschrieben (wie die Highlighting-Regeln). Fehlende oder doppelte
  Ids werden beim Laden neu vergeben. (Der Schlüsselpfad war im Commit von
  Phase 6 ohne doppelte Backslashes und damit falsch; vor der ersten
  Nutzung in Phase 7/8 korrigiert.)

### Fast-Open-Dialog (`src/AVTail/FastOpenDialog.*`)

**Entscheidung:** Aufbau wie der Dialog der Konfigurationssätze, aber ohne
Seiten: links die Gruppen (nach Name sortiert, also keine Move-Buttons),
rechts Gruppe und Einträge zugleich. Eingaben wirken sofort auf die
Gruppe bzw. den Eintrag – Update-Buttons und die Rückfrage „nicht
übernommene Eingaben“ entfallen. Geprüft wird beim Verlassen der Gruppe
und bei OK/Apply (Name, mindestens ein Eintrag, Muster nicht leer, Makros,
Syntax, Ordner ohne Wildcards); fehlerhafte Einträge erscheinen in der
Liste rot.

- **New** legt die Gruppe mit einem leeren Glob-Eintrag an (gleich bereit
  für das erste Muster); **Delete** fragt nur, wenn ein Eintrag ein Muster
  hat ([13]: „mindestens ein Eintrag definiert“); **Clear** fragt immer.
- **Add** übernimmt Art und Ordner des aktuellen Eintrags (meist mehrere
  ähnliche Einträge, z.B. Regex im selben Ordner).
- **Rückmeldung** unter dem Muster: Fehler rot, sonst bei Makros der
  expandierte Wert, sonst eine Kurzhilfe. Unter dem Basisordner dasselbe
  (Makros, Umgebungsvariablen). Der **Testpfad** prüft ohne Dateisystem
  (`TestFastOpenEntry`), ein Regex-Eintrag meldet „nicht im Ordner“ bzw.
  „in einem Unterordner“ getrennt.
- **Preview** sucht mit dem Fortschrittsdialog der Dateisuche und zeigt je
  Eintrag das expandierte Muster und die Treffer (unter dem Basisordner
  relativ), Dubletten und fehlende Dateien gekennzeichnet, in einem
  modalen Textfenster.
- **Symbole** `*?` / `.*` stehen fett vor dem Eintrag und in den
  Radiobuttons; Tooltips an Gruppen, Einträgen und Buttons.
- **Ordnerauswahl für Folder (2026-11-28):** „...“ zwischen Folder und
  „Include subfolders“, wie das Feld nur bei Regex bedienbar. Startet im
  aktuellen Ordner des Eintrags (relativ zum Basisordner aufgelöst). Liegt
  der gewählte Ordner im Basisordner, wird er **relativ** eingetragen
  (`logs\sub`; der Basisordner selbst ergibt ein leeres Feld = Basisordner)
  – so bleibt der Eintrag richtig, wenn der Basisordner Makros enthält oder
  verschoben wird; sonst absolut.
- **Gesperrte Eingabefelder sichtbar (Festlegung des
  Projektverantwortlichen, 2026-11-28):** Windows füllt gesperrte Felder
  mit der Dialogfarbe, und der Theme-Rahmen ist unter Windows 11 fast weiß –
  Folder verschwand bei Glob scheinbar. Statt die Zeile auszublenden,
  bleiben alle Eingabefelder des Dialogs gesperrt sichtbar: Füllung 20 %
  in Richtung `COLOR_BTNSHADOW` (`WM_CTLCOLORSTATIC`), dazu ein Rahmen
  (70 %), den ein Subclass nach dem normalen Rahmen in `WM_NCPAINT`
  zeichnet (bei `WM_ENABLE` neu). Aus Systemfarben abgeleitet, also auch
  bei anderen Farbschemata passend.

### Makrohilfe im Fast-Open-Dialog ([13] „Überarbeitungen“, 2026-11-28)

**Entscheidung:** Eine eigene Zeile im Rahmen „Entries“ direkt über
„Pattern“ (Festlegung des Projektverantwortlichen; ein erster Entwurf
unter dem Rahmen war ungünstig): „Insert macro:“ (Alt+I), Combobox der
Makros, Info-Button, „Insert“ – in der Tab-Reihenfolge vor Pattern, die
Combobox in der Spalte der Eingabefelder.

- **Katalog:** `macros::Catalog()` (`src/Common/PathMacros.*`) liefert
  Name, Einfügetext (`{x:DATE}` usw. – das kürzeste gültige Makro) und
  Beispiele. Die Smoke-Tests prüfen, dass Einfügetext und Beispiele
  gültig sind und als Dateiname taugen (kein `:`/`/`), so dass Katalog und
  Expansion nicht auseinanderlaufen. Die Beschreibungen (Parameter,
  Formatelemente) stehen als Ressourcen in `AVTail.rc`; TIMESTAMP und
  TIMESTAMPUTC teilen sich den Text zu Offset und Format.
- **Beispiele live:** Hilfetext und Infofenster zeigen jedes Beispiel mit
  dem Wert, zu dem es *jetzt* expandiert – das erklärt Format und Offset
  ohne weitere Worte.
- **Ziel von Insert:** das zuletzt fokussierte Makrofeld (Pattern,
  Folder, Base folder; `EN_SETFOCUS`), anfangs Pattern; ist es gesperrt
  (Folder bei Glob), dann Pattern bzw. Base folder. Der Tooltip von
  „Insert“ nennt das Zielfeld. Eingefügt wird an der Cursorposition;
  eine Teilauswahl wird ersetzt. Ist der *ganze* Text markiert – das tut
  Windows beim Betreten per Tab –, wird ans Ende angehängt statt alles zu
  ersetzen. „Insert“ ist gesperrt, solange es keine Gruppe gibt.
- **Info-Button:** das Windows-Symbol „Information“
  (`LoadIconWithScaleDown(IDI_INFORMATION)`, kleines Format; comctl32 v6
  ist per Manifest ohnehin geladen), Rückfall auf den Text „i“.
- **Tooltips** an Combobox und Info-Button: ein eigenes Tooltip-Fenster,
  breiter (560 px bei 96 dpi) und 32 s sichtbar, Text des gewählten
  Makros; bei aufgeklappter Liste keiner.
- **Infofenster:** nicht modal, *Besitzer ist der Fast-Open-Dialog* – so
  bleibt es vor dem Dialog und damit vor dem Hauptfenster, ist bei
  gesperrtem Hauptfenster bedienbar und schließt automatisch mit dem
  Dialog. Erscheint rechts neben dem Dialog (sonst links, sonst
  darüber). Es folgt dem Wechsel in der Combobox; ein zweiter Klick holt
  es nach vorn. Mehrzeiliges, schreibgeschütztes Feld mit Zeilenumbruch,
  Schrift der Eingabefelder; Close, Esc oder das Systemmenü schließen.
  Die Tastatur läuft über die Nachrichtenschleife des Dialogs
  (`IsDialogMessage` je Fenster).

**Verifikation (2026-11-28):** x64 und x86 per Nachrichten an eine
Testinstanz (ohne Speichern beendet): Einfügen am Ende, in der Mitte, als
Ersatz einer Teilauswahl und bei ganz markiertem Text; Infofenster mit
Besitzer Dialog, Titel und Text folgen der Combobox, Esc schließt es.
Die Tooltips selbst (Mauszeiger) sind nicht automatisch geprüft – sie
zeigen denselben Text wie das Infofenster.

### Fast-Open-Menü und `--fast-open`

**Entscheidung:** Das Untermenü „Fast Open“ wird zur Laufzeit erzeugt und
hinter „Open Recent Files“ eingehängt, solange mindestens eine Gruppe
aktiv ist (Win32 kann Menüeinträge nicht ausblenden); „Fast Open
Groups…“ steht fest im File-Menü. Die Gruppen kommen bei jedem Aufklappen
frisch aus der Registry (eine andere Instanz kann sie geändert haben).

- **Tooltips im Menü:** ein Tracking-Tooltip, den `WM_MENUSELECT` rechts
  neben den markierten Eintrag setzt (`GetMenuItemRect` mit dem Popup);
  `WM_EXITMENULOOP` blendet ihn aus.
- **`--fast-open`:** Gruppen und Dateien bilden einen gemeinsamen
  `OpenFiles`-Auftrag in Reihenfolge der Kommandozeile (eine
  Dubletten-Erkennung). Unbekannte und deaktivierte Gruppen und
  fehlerhafte Einträge nur als Warnung ins Log.
- **Fehlende Dateien** eines Fast-Open-Eintrags (ausdrücklicher Pfad)
  erscheinen zusammen mit den Mustern ohne Treffer im Toast („Not found:“)
  statt je einer Fehlermeldung.

**Verifikation (x86, GUI nur über PostMessage an das Programm):**
Kommandozeile mit Datei und Gruppen (Groß-/Kleinschreibung, `/fast-open:`,
deaktiviert, unbekannt, Makro im Muster) – Log, Reihenfolge der Tabs,
Dubletten, Toast; Menü per `WM_INITMENUPOPUP` ausgelesen (nur aktive
Gruppen, sortiert) und eine Gruppe zweimal gewählt (nichts doppelt
geöffnet, keine Rückfrage); Menü-Tooltip über `SC_KEYMENU` und
Pfeiltasten an das Fenster (Bildschirmfoto); Dialog: Gruppenwechsel,
Testpfad, Preview, leerer/doppelter Name, ungültiger Regex, Apply
(Registry, Namen getrimmt), Cancel mit Rückfrage, New, Delete ohne
Rückfrage. Der „...“-Button (Shell-Dialog) wurde von Hand geprüft
(2026-11-28, in Ordnung).

## 45. Konfigurationsdialog ([14])

**Umfang (2026-11-28, Commits `cb0fd9c` … `e30f8ab`, eine Phase je
Commit):** Hervorhebung von „Follow Tail“, Schriftauswahl mit Gruppen,
der Dialog Tools → Options mit den Optionen der Stufen A und B aus
`docs/Konfigurationsgruppen.md`, der Editor der Symbolleiste und die
Verdrahtung aller Optionen. Die Stufe C (Gruppe „Advanced“) kam danach
(`16521b4`, `a175d92`, `d39256f`, Abschnitt „Stufe C“ unten). Tasten:
`docs/Tastenbelegung.md`; erledigte Kandidaten sind in `docs/ToDo.md` als
„Umgesetzt mit [14]“ markiert.

### Einstellungsmodell (`SettingsCatalog.*`, `AppSettings.*`, `src/Common/SettingsModel.*`)

**Entscheidung:** Ein Katalog beschreibt jede Option einmal: Schlüssel,
Registry-Unterschlüssel, Art (Bool, Int, Choice, Color, OptColor, Font,
Encoding, Text, LogFile, ByteSize, Toolbar), Gruppen, Standard, Grenzen
und Einheit, Texte (`IDS_OPT_*`). Dialog, Laden, Speichern, Prüfen und
Hilfetexte arbeiten nur mit dem Katalog.

- **Werte als Text:** `SettingsValues` (Schlüssel → Text) ist die gemeinsame
  Form für Registry, Dialog und Vergleich; `ToAppSettings()` macht daraus
  die typisierte Struktur, die das Programm liest (`CurrentSettings()`,
  nur auf dem UI-Thread).
- **Registry:** `HKCU\Software\Aargenveldt\AVTail\Settings`, die
  bisherigen Werte bleiben an ihrem Ort (`Open\AskForDuplicates`,
  `Open\ConfirmThreshold`, `Logging\*`, `Settings\TabPosition`) – keine
  Migration nötig. Ein Wert gleich dem Standard wird gelöscht, damit ein
  späterer anderer Standard greift. Ungültige Werte ergeben den Standard
  (WRN im Log).
- **Option „in mehreren Gruppen“:** eine Option kann auf mehreren Seiten
  stehen (z. B. Follow Tail on open unter Opening und Follow Tail); sie hat
  trotzdem nur einen Wert.

### Der Dialog (`OptionsDialog.*`)

**Entscheidung:** ein eigenes modales Fenster (kein Dialog-Template), links
die Gruppen, rechts eine rollbare Seite mit einer Zeile je Option: Titel,
Control, Bereich/Einheit, Buttons „Info“ und „Reset“, darunter rot der
Fehlertext. Die Zeilen werden bei jedem Gruppenwechsel neu aufgebaut; die
Werte (auch ungültige Eingaben) liegen in `values_`, der zuletzt
übernommene Stand in `applied_`.

- **Suche:** über alle Gruppen in Titel, Hilfe und Werten; Modi „Any word“,
  „All words“, „Exact phrase“; Anzeige „nur Treffer“ oder „übrige
  ausgegraut“. Die Gruppenliste zeigt die Trefferzahl, ohne Treffer auf der
  aktuellen Seite wird zur ersten Gruppe mit Treffern gewechselt. Modus und
  Anzeige werden gemerkt (`OptionsSearchMode`, `OptionsHideNonMatches`;
  Rückfrage 3).
- **Reset/Undo:** je Option (Reset auf den Standard), je Seite und für alles;
  Seite und alles mit Rückfrage samt Anzahl der betroffenen Optionen.
- **OK/Apply:** erst prüfen – bei ungültigen Werten Hinweis und Sprung zur
  ersten fehlerhaften Option; dann speichern, `SetCurrentSettings()`, und
  das Hauptfenster übernimmt (`MainWindow::OnSettingsApplied()`).
  Cancel/Schließen mit nicht übernommenen Änderungen fragt nach („Discard
  Changes“ / „Back to the Dialog“, mit Liste je Gruppe).
- **Info:** ein nicht modales Fenster mit der Beschreibung, Standard und
  Bereich, für lange Hilfetexte.
- **Menü:** eigenes Menü Tools → Options (Rückfrage 2). Mnemonic
  `T&ools` (Alt+O), weil Alt+T in der Filteransicht „Textsearch“ ist und
  bei offenem Tab vorher abgefangen wird; „Undo All C&hanges“ (Alt+H), weil
  Alt+G die Gruppenliste ist.

### Wann eine Option wirkt

**Entscheidung:** so viel wie möglich sofort beim OK/Apply; nur Werte, die
eine Datei beim Öffnen festlegt, gelten für danach geöffnete Dateien. Der
Hilfetext jeder Option sagt es.

- **Sofort:** Reiterleiste (Lage, Namenslänge, Mittelklick), Recent-Liste,
  Symbolleiste, Follow-Tail-Farben/-Leiste/-Marker, Beschriftung der
  Filteransicht (die Buttonleisten werden neu aufgebaut), Verläufe,
  Kontextzeilen, eingeklappter Kopfbereich, Pausenverhalten, Einzug,
  Ganzzeilen-Highlighting, vertikale Ausrichtung, Kopiergrenzen, Absturz-Dump.
  Die Wortgrenzen übersetzen die Highlighting-Regeln neu (auch
  Ctrl+Links/Rechts im Edit-Modus).
- **Ab dem nächsten Filterstart:** Wortgrenzen und Speicher der
  Ergebnisliste (`LineFilterEngine::SetConfig()` vor jedem `Start()`,
  `FilterResultStore::Reconfigure()`); ein laufender Filter bleibt.
- **Neue Dateien, Reset und Wechsel des Konfigurationssatzes:** Schrift,
  Größe, Zeilenabstand, Farben, Kodierung – der Programmstandard hinter den
  Vorgaben des Konfigurationssatzes (`ApplyDisplayDefaults()`). Ohne
  eigene Farbe gelten die Windows-Fensterfarben (wie es der Dialog als
  „System color“ zeigt), damit auch im Hochkontrastmodus.
- **Neue Dateien:** Zeilenumbruch (Startwert je Ansicht), Follow Tail beim
  Öffnen (jetzt auch für die Kommandozeile), Follow Filter Tail, Fallback
  der Kodierung, ANSI-Codepage, Zeilenende.
- **Logging:** Ausschalten wirkt sofort; Einschalten fragt „Start Now“ /
  „At the Next Start“. Level, Datei, Generationen und Größe öffnen ein
  laufendes Log sofort neu; Overwrite und die Art des Fehlerhinweises gelten
  beim nächsten Start. Ein zur Laufzeit gestartetes Log kennt die
  Kommandozeile nicht (es gilt nur die Registry).
- **View → Tab Position** schreibt dieselbe Einstellung (`TabPosition`);
  `Settings.cpp` entfällt.
- **Hochkontrast:** `WM_SETTINGCHANGE` (`SPI_SETHIGHCONTRAST`) und
  `WM_SYSCOLORCHANGE` zeichnen Symbolleiste, Tabs und Hinweisleiste neu.

### Follow Tail hervorheben (Phase 2)

**Entscheidung:** der Button „Following“/„Paused“ der Symbolleiste ist
farbig (grün/bernstein, Optionen `FollowColor`/`PausedColor`), angehalten
zeigt die Hauptansicht unten eine Hinweisleiste (`FollowBanner`, Klick
nimmt das Folgen wieder auf) und der Reiter eine Markierung. Ctrl+T schaltet
um. Im Hochkontrastmodus entfallen die eigenen Farben; Text und Symbol
wechseln weiter.

### Schriftauswahl mit Gruppen (Phase 3, `FontList.*`)

**Entscheidung:** die Schrift-Comboboxen zeigen „Monospaced“ und
„Proportional“ als einklappbare Kopfzeilen (Klick auf den Kopf in der
offenen Liste); anfangs ist nur Monospaced offen. Die gewählte Schrift
bleibt sichtbar, auch wenn ihre Gruppe eingeklappt ist. Die Kopfzeilen sind
nicht wählbar.

### Editor der Symbolleiste (Phase 5, `ToolbarLayoutEditor.*`)

**Entscheidung:** zwei Listen – links der Pool (der Trenner steht immer
oben und kann beliebig oft hinzugefügt werden), rechts die Leiste in ihrer
Reihenfolge mit einem Schalter je Button für die Anzeigeart (Symbol, Text,
beides). Darunter die Breite des Pfadfelds: Restbreite oder feste Breite
(40–4000 px). Gespeichert als Text (`SerializeToolbarLayout()`, z. B.
`Open:both;Close:both;|;FollowTail:both;Path:spring`); unbekannte oder doppelte
Einträge entfallen beim Lesen. Standard: wie bis [13], ohne Schrift- und
Größenauswahl, Follow Tail in einer eigenen Gruppe.

**Verifikation (x64, GUI nur über PostMessage an das Programm):** Suche
mit Trefferzahlen und Gruppenwechsel, Fehleranzeige, Apply mit
Registry-Prüfung (Standard löscht den Wert), Editor der Symbolleiste mit
sofortiger Übernahme. Phase 6: Registry-Vorgaben beim Start (Tabs links,
Namenslänge 20, Filterkopf nur Symbole), Apply zur Laufzeit (Namenslänge
40, Tabs unten, Filterkopf Symbol + Text), Rückfrage beim Einschalten des
Loggings mit „Start Now“, Neuöffnen des Logs nach einem Wechsel des Levels.
Beide Builds (x64, x86) mit den Smoke-Tests. Nicht automatisch geprüft:
Hochkontrastmodus, Windows 7.

### Stufe C: Advanced-Seiten

**Gliederung (Rückfrage):** drei Seiten statt einer langen – „Advanced:
Buffers“, „Advanced: Timing & Activity“, „Advanced: Colors & Markers“ – am
Ende der Gruppenliste (`SettingsGroup::Advanced*`, `IsAdvancedGroup()`).
Optionen und Standardwerte: `docs/Konfigurationsgruppen.md` Abschnitt 11.

**Warnhinweis (Vorgabe):** Auf jeder Advanced-Seite steht zwischen Titel und
Optionen ein selbst gezeichneter Hinweis (`SS_OWNERDRAW`, `DrawWarning()`):
Warnsymbol (`IDI_WARNING`, 32 px skaliert), fetter Text, bernsteinfarbener
Grund mit dunklem Rahmen; bei hohem Kontrast in den Systemfarben. Er rollt
nicht mit; der Bereich der Optionen beginnt darunter.

**Hilfetexte (Vorgabe):** ausführlich, in Absätzen (`\r\n\r\n` in der
STRINGTABLE): was der Wert steuert, was Erhöhen und Senken bewirkt, wann
eine Änderung sinnvoll ist, ab wann sie gilt.

**Wirkung (Rückfrage):** Was beim Öffnen einer Datei festgelegt wird
(Follow-Fenster, Höchstlänge einer Zeile, Polling-Takt, Debounce „gelöscht“
– Parameter von `FileViewManager`/`FileWatchHandler`), gilt für danach
geöffnete Dateien; ein laufender Watcher wird nicht neu aufgesetzt. Alles
andere wirkt sofort: Puffergrenzen über `TextViewControl::SetBufferConfig()`
und `FilterResultView::SetWindowConfig()` (ab dem nächsten Laden), die
Aktivitätsanzeigen über `ActivityMeter::SetConfig()`, Takte und Farben werden
an der Verwendungsstelle aus `CurrentSettings()` gelesen;
`TextViewBase::RefreshGutter()` bricht neu um, wenn sich die Textposition
ändert. Die Farben der Referenzen gelten beim nächsten Öffnen eines
Editierdialogs (die Symbole werden beim Anlegen der Listen gerendert).

**Abhängige Grenzen:** Der Katalog prüft jede Option für sich. Die
Abhängigkeiten setzt `ToAppSettings()` durch, statt Fehler zu melden: der
Nachladeabstand höchstens ein Viertel seines Fensters, der Durchmesser der
Markierung höchstens die Leistenbreite, die vier Stufen einer
Aktivitätsanzeige aufsteigend sortiert. Die Hilfetexte nennen das.

**Nicht aufgenommen:** Page-Größe der Ergebnisliste, Blockgröße/Event-Takt/
Thread-Priorität der Filterung, Lesebündelung der Trefferansicht, Zeichen
der Marker und die Beschleunigung beim Ziehen bleiben fest (nicht in der
Liste der Stufe C; `docs/ToDo.md`).

### Menü-Gegenstücke, Ctrl+Plus/Minus und Tooltips der Symbolleiste (2026-11-29)

Anlass: Seit [14] ist die Symbolleiste frei belegbar. Was nur dort
erreichbar war, fiel mit einem geänderten Layout weg; Buttons mit
Textbeschriftung und die Auswahlfelder hatten keinen Tooltip.

- **Regel:** Jede Funktion, die die Symbolleiste auslösen kann, hat ein
  Gegenstück im Hauptmenü. Neu: View → Filter Results View (F4 als
  Anzeige, die Taste behandelt weiter der Tab), View → Encoding (Einträge
  der Kodierungsauswahl, `MainToolbar::EncodingKinds()`, plus
  „Code Page...“ mit kleinem Eingabedialog `IDD_CODE_PAGE`, geprüft mit
  `ParseEncodingChoice()`/`IsValidCodePage()`), View → Font (Larger,
  Smaller, Font Size mit `MainToolbar::FontSizes()`, „Font...“ über
  `ChooseFontW` – Schnitt und Effekte des Standarddialogs bleiben
  unbenutzt –, Line Spacing Larger/Smaller), View → Reset Display, Edit →
  Copy Full Path (Gegenstück zum Pfadfeld). Open, Close, Follow Tail, Word
  Wrap, Highlighting und Konfigurationssatz hatten schon eins.
- **Ein Weg:** Die Menübefehle bauen ein `MainToolbar::Event` und gehen
  durch `OnToolbarEvent(event, fromToolbar=false)` – gleiche Grenzen und
  Logik wie die Leiste; nur der Fokus bleibt, wo er ist (die Leiste gibt
  ihn nach Buttons an die Ansicht zurück). Untermenüs werden in
  `WM_INITMENUPOPUP` am ersten Eintrag erkannt und neu aufgebaut
  (Optionspunkt am Stand des aktiven Tabs, ohne Tab ausgegraut).
- **Ctrl+Plus / Ctrl+Minus:** Accelerators auf `VK_OEM_PLUS`/`VK_ADD` bzw.
  `VK_OEM_MINUS`/`VK_SUBTRACT` (Haupttastatur und Ziffernblock; bei
  US-Belegung ist die Taste „=/+“ `VK_OEM_PLUS`). Menütext „Ctrl+Plus“.
- **Tooltips:** Buttons zeigen immer ihre Beschreibung (neue Texte mit
  Tastenkürzel für Open, Close, Filter, Word Wrap, Highlighting, Font +/-),
  auch bei Beschriftung mit Text. Comboboxen und Pfadfeld sind Geschwister
  des Toolbar-Controls und bekommen ein eigenes Tooltip-Fenster
  (`TTF_IDISHWND | TTF_SUBCLASS`, Text per `TTN_GETDISPINFOW`); bei
  Comboboxen mit Eingabefeld ist auch das Edit-Control angemeldet (dort
  kommt die Maus an). Über dem Pfadfeld steht der volle Pfad.

**Getestet** (x64 und x86-win7 Debug, Befehle per `WM_COMMAND`, Menü per
`WM_INITMENUPOPUP` ausgelesen): alle neuen Befehle samt Log, Codepage mit
ungültiger und gültiger Eingabe, Schriftdialog OK/Cancel, Copy Full Path,
Accelerator-Tabelle aus der EXE; Tooltips per Mauszeiger über Button,
Comboboxen (Eingabefeld und Pfeil) und Pfadfeld (x64). Die Tasten selbst
nicht per echter Tastatureingabe geprüft.

## 46. Export, Import und Konfigurationsdatei ([15])

**Umfang (2026-11-28, Commits `ee2f45d` … `46134fd`, eine Stufe je
Commit):** Phase 1 (Export und Import als TOML-Datei, Menü und
Kommandozeile) in S1–S3, Phase 2 (Konfiguration in einer Datei statt in der
Registry) in S4–S6, Phase 3 (Zusammenführen je Wert, Neuladen) am
2026-11-29. Tasten: `docs/Tastenbelegung.md`; Kandidaten und
Programmgröße: `docs/ToDo.md`.

| Stufe | Commit | Inhalt |
|---|---|---|
| S1 | `ee2f45d` | formatneutraler Baum, TOML-Writer, toml++-Reader |
| S2 | `39e08fb` | Zuordnung, Prüfung, Versionen, Zusammenführen |
| S3 | `bc8b30b` | Auswahl- und Importdialog, Menü, `--export-config`/`--import-config` |
| S4 | `b17ebfa` | `ConfigStore` – alle Zugriffe über den Speicher, keine Verhaltensänderung |
| S5 | `c2a8f65` | Datei-Backend, Auswahl beim Start, State-Datei, Startpuffer des Logs |
| S6 | `46134fd` | Umschalten zur Laufzeit, Registry löschen, About, Tooltip |

### Format und Bibliothek (Phase 1)

**Entscheidung:** TOML 1.0. Gelesen wird mit toml++ 3.4 (vcpkg
`tomlplusplus`, MIT), geschrieben mit einem eigenen Writer
(`src/Common/TomlFormat.*`), weil toml++ keine Kommentare ausgibt. Nur
`TomlFormat.cpp` bindet toml++ ein, header-only mit
`TOML_ENABLE_FORMATTERS=0` (CMake nimmt nur den Include-Pfad des
vcpkg-Targets, das `TOML_HEADER_ONLY=0` setzen würde); Gleitkomma- und
Datum/Zeit-Werte formatiert der Reader selbst. Das spart ca. 190 KiB, vor
allem die Ryu-Tabellen von `std::to_chars` (`docs/ToDo.md`,
„Programmgröße – Nachtrag [15]“).

**Nachtrag (2026-12-29, 1.8.4):** Gelesen wird jetzt mit toml++ 3.5.2 (1.8.2:
3.5.1, davor 3.4.0). Der Writer schreibt weiterhin TOML 1.0, der Reader
nimmt auch TOML 1.1 an, z. B. Zeilenumbrüche und ein Komma am Ende in
Inline-Tabellen, `\e` und `\xHH` in Strings, Uhrzeiten ohne Sekunden.
Grund: toml++ unterstützt TOML 1.1 seit 3.5.0 und hat es als Standard
eingestellt; AVTail übernimmt diesen Standard. Seit 3.5.2 ließe sich der
Reader mit `TOML_LANG_MINOR=0` vor dem Include in `TomlFormat.cpp` auf
TOML 1.0 beschränken (nicht gesetzt). Geprüft mit einem kleinen
Testprogramm gegen toml++ 3.5.2, mit und ohne diese Einstellung.

- **Zwischenmodell:** `cfg::Node` (`src/Common/ConfigTree.*`) – Tabelle,
  Liste, String, Integer, Boolean, Datum/Zeit, je mit Kommentar und
  Position (Zeile/Spalte für Warnungen). Ein weiteres Format (vorgemerkt:
  XML über XmlLite) braucht nur einen Reader und einen Writer.
- **Aufbau:** verschachtelt, Einträge kompakt – `[file]`, `[options]` mit
  `[options.<Unterschlüssel>]` (Logging, Open), `[[configSet]]` mit
  `[[configSet.rule]]` und `[[configSet.favorite]]` (Einträge als Liste
  einzeiliger Inline-Tabellen), `[[fastOpenGroup]]` (ebenso).
- **Writer:** je Tabelle erst die einfachen Werte, dann Untertabellen, dann
  Listen von Tabellen; verschachtelte Überschriften eingerückt. Strings mit
  `\` oder `"` (ohne `'` und Steuerzeichen) als Literal-String in einfachen
  Anführungszeichen – reguläre Ausdrücke und Pfade bleiben lesbar.
- **Leere Bereiche:** Eine leere Liste von Tabellen gibt es in TOML nur als
  `key = []` vor allen Tabellen. Ein leerer Bereich steht deshalb nur in
  `file.sections`; der Import wertet `sections` aus.
- **Kommentare:** aus dem Katalog des Konfigurationsdialogs (Titel und
  Hilfetext, Standard in Dateischreibweise, Bereich bzw. zulässige Werte),
  auf 100 Zeichen umbrochen – keine zweite Beschreibung.

### Zuordnung, Prüfung, Zusammenführen (`src/Common/ConfigExchange.*`)

**Entscheidung:** Zuordnung, Validierung, Versionen und Konfliktbehandlung
liegen ohne Fensterbezug in `AVTailCommon` (Smoke-Tests); die Optionen
kommen als `OptionSpec`-Liste herein (im Programm aus `SettingsCatalog`,
`CatalogOptionSpecs()` in `ConfigTransfer.cpp`).

- **Fehlertoleranz:** Unbekannte Schlüssel und falsche Typen: Warnung, der
  Wert entfällt. Zahlen außerhalb des Bereichs werden geklemmt (Warnung).
  Eine Regel mit ungültigem Ausdruck entfällt (wie im Highlighting-Dialog);
  ein ungültiger Ausdruck in einem Favoriten bleibt mit Warnung (wie im
  Favoriten-Dialog); ein ungültiges Muster eines Satzes wird abgeschaltet,
  eine ungültige Fast-Open-Gruppe deaktiviert. Fehlt `mode` einer Regel,
  gilt Regex – wie beim Lesen aus der Registry.
- **Versionen:** `formatVersion` fehlt → Version 1 mit Warnung; neuer als
  `kFormatVersion` → Ablehnung mit Meldung; älter → `MigrateTree()`.
- **Ersetzen:** Die Ids der Datei bleiben. Fehlt `[default]` in der
  Auswahl, bleibt der bisherige.
- **Zusammenführen:** Namenskonflikt → überschreiben (Id und Name des
  vorhandenen Eintrags bleiben), umbenennen („Name (Import)“, „Name
  (Import 2)“) oder überspringen, einzeln oder „für alle weiteren“ je
  Bereich, mit Abbruch. Ein umbenannter `[default]` wird ein normaler Satz.
  Kollidierende Ids erhalten neue, Referenzen innerhalb der Datei werden
  umgeschrieben; danach `DeduplicateEntryIds()` und
  `RefreshReferences()` (Referenzen ohne Original entfallen mit Warnung).
- **Ablauf in `MainWindow::ImportConfiguration()`:** Datei ganz lesen und
  prüfen → Auswahl → Rückfrage bei Ersetzen → offene Highlighting-/
  Favoriten-Dialoge schließen → alles auf Kopien anwenden → erst dann
  speichern und anwenden wie nach „Apply“ → Zusammenfassung (höchstens 30
  Warnungen, alle im Log; Inhalte nur ab Dbg).
- **Kommandozeile:** `--export-config=<Datei>` exportiert alles mit
  Erläuterungen ohne Rückfrage, meldet das Ergebnis und beendet sich;
  `--import-config=<Datei>` öffnet nach dem Start den Importdialog.

### Speicher-Abstraktion (`ConfigStore.*`, Phase 2)

**Entscheidung:** Alle Module greifen über `ActiveConfigStore()` zu,
bereichsweise (Optionen inkl. Logging, Sätze bzw. Regeln/Favoriten eines
Satzes, Fast Open, Recent-Liste, Verläufe, Zustand des
Konfigurationsdialogs). Der bisherige Registry-Code ist unverändert das
Registry-Backend im Namensraum `avtail::reg`; der Root-Schlüssel steht nur
noch in `RegistryValues.h` (`AVTAIL_REGISTRY_ROOT`). Die Logik darüber
(Verlauf mit Abgleich, Favorit hinzufügen) gilt für beide Backends.

### Datei-Backend (`ConfigFile.*`)

**Entscheidung:** zwei Dateien – `<EXE>.config.toml` im Format von Phase 1
mit allen Bereichen und immer mit Erläuterungen, `<EXE>.state.toml` für
Verläufe, Recent-Liste und Dialogzustand (eigene, schlichte Zuordnung
`BuildStateTree()`/`ParseState()`).

- **Lesen-Mischen-Schreiben:** ein benannter Mutex je Datei
  (`Local\AVTail.Config.<Hash des Pfads>`, Wartezeit 10 s). Vor jedem
  Lesen und Schreiben wird über Zeitstempel und Größe erkannt, ob die Datei
  von außen (andere Instanz, Editor) geändert wurde; dann wird sie neu
  gelesen und nur der eigene Bereich ersetzt. Getestet mit einer laufenden
  Instanz und einer von außen ergänzten Fast-Open-Gruppe: sie bleibt beim
  Speichern der Optionen erhalten.
- **Schreiben:** temporäre Datei im selben Verzeichnis, dann `MoveFileEx`;
  vorher die bisherige Fassung als `<Datei>.bak` (eine Generation, nur die
  Konfigurationsdatei – die State-Datei ändert sich bei jeder Eingabe).
  Der Dateikopf weist darauf hin, dass eigene Kommentare verloren gehen.
- **Nur-Lesen:** Datei oder Verzeichnis nicht beschreibbar (Prüfung beim
  Öffnen mit einer Probedatei) → Toast beim Start, ein weiterer bei der
  ersten nicht speicherbaren Änderung; die Änderungen gelten für die
  Sitzung. Scheitert ein Schreiben, wechselt die Sitzung ebenso.
  `SaveOptions()` meldet dann keinen Fehler (der Toast genügt).
- **Logging-Werte:** nur die in der Datei stehenden Optionen zählen als
  gesetzt (wie Registry-Werte); Kommandozeile > Datei > Standard.
- **Von außen kaputt gemacht:** Lässt sich die Datei bei laufender Instanz
  nicht mehr lesen, bleibt der bisherige Stand (WRN); das nächste Schreiben
  überschreibt sie, die kaputte Fassung liegt dann in `.bak`.

### Start

**Entscheidung:** `InitializeConfiguration()` läuft vor
`StartDiagnosticLogging()`: `--config-file` (relativ zum Startverzeichnis;
fehlt die Datei, wird sie aus den Standardwerten angelegt) > neben der EXE
> `%APPDATA%\Aargenveldt\AVTail\` > gemerkter Zeiger (Registry-Wert
`ConfigFile` im Root-Schlüssel) > Registry. Liegen Dateien an beiden
impliziten Orten, nennt ein Toast die verwendete.

- **Startpuffer des Logs** (`log::BeginStartupBuffer()`/
  `EndStartupBuffer()`): Bis das Log läuft, sammelt `Write()` alle Level mit
  Zeitpunkt und Thread; nach der Kopfzeile werden die Einträge ab dem
  Mindest-Level geschrieben, sonst verworfen (höchstens 5000). Das fängt
  auch die Warnungen beim Lesen der Registry vor dem Log-Start ein, die
  bisher verloren gingen.
- **Fehler beim Laden** (Syntax, nicht lesbar, neuere Version, Verzeichnis
  fehlt): TaskDialog mit „Exit AVTail“ (Exitcode 1) und „Use the registry
  for this session“; die Datei bleibt unverändert. Warnungen führen nur zu
  einem Toast mit der Anzahl.

### Umschalten und Aufräumen

**Entscheidung:** Tools → Configuration from File... / from Registry wirkt
sofort; der Haken markiert die aktive Quelle, ein Tooltip (Mimik des
Fast-Open-Menüs, `ShowMenuTip()`) nennt Datei, State-Datei und Nur-Lesen.

- **Dialog:** `IFileOpenDialog` ohne `FOS_FILEMUSTEXIST` (ein neuer Name
  legt die Datei an), vorbelegt mit der aktiven Datei bzw. der Datei neben
  der EXE, Checkbox „Remember this file“ über `IFileDialogCustomize`. Beim
  Markieren einer impliziten Datei wird sie gesperrt
  (`OnSelectionChange`); ein nur eingetippter Name wird bei OK geprüft, die
  Checkbox dann ignoriert (Log).
- **Vorhandene Datei:** Export des bisherigen Stands angeboten, dann laden;
  Fehler: Meldung, der bisherige Stand bleibt. **Neue Datei:** aus dem
  aktuellen Stand, samt Verläufen und Recent-Liste für die State-Datei.
- **Anwenden:** `ReloadConfiguration()` lädt alle Bereiche und wendet sie an
  wie „Apply“, ohne zurückzuschreiben (`CommitConfigSets(sets, false)`).
- **Zurück zur Registry:** Export angeboten, Zeiger entfernt; bei einer
  impliziten Datei erklärt der Text, dass sie beim nächsten Start wieder
  gilt.
- **Clear Configuration from Registry** (Menü und
  `--clear-configuration-from-registry`): Abfrage mit „Export first...“,
  „Delete“, „Cancel“; exportiert wird der Stand der Registry (das, was
  gelöscht wird). Nach dem Export folgt eine zweite Bestätigung. Gelöscht
  wird der Root-Schlüssel vollständig; auf der Registry fällt das Programm
  auf die Standardwerte zurück. Die Kommandozeile meldet das Ergebnis und
  beendet sich (Exitcode 1 nur bei einem Fehler).
- **About:** aktive Konfiguration (bzw. Registry, ggf. „read-only“) und
  State-Datei; toml++ steht in der Komponentenliste.

**Getestet** (x64, per PostMessage): Anlegen über `--config-file` ohne
Registry-Änderung (Export vorher/nachher verglichen), State-Datei,
Mischen mit Änderung von außen samt `.bak`, Nur-Lesen, kaputte Datei mit
beiden Wegen, Reihenfolge EXE/AppData mit Toast, Zeiger merken, beim Start
verwenden und beim Umschalten entfernen, neue Datei aus dem aktuellen Stand,
`--clear-configuration-from-registry` mit Abbruch und mit Löschen, Löschen
über das Menü bei laufender Instanz (der Schlüssel bleibt auch nach dem
Beenden weg). Ein erster Fehler beim Löschen (zusätzliches `RegDeleteKeyW`
nach `RegDeleteTreeW`, das den Schlüssel schon selbst entfernt: Fehler 2)
ist behoben.

### Phase 3: Zusammenführen je Wert und Neuladen (2026-11-29)

Anlass: Im Test des Projektverantwortlichen blieben Änderungen zweier
Instanzen in *verschiedenen* Bereichen erhalten, wurden aber in der jeweils
anderen Instanz erst nach einem Neustart wirksam. Bei Änderungen im
*selben* Bereich (z.B. zwei verschiedene Optionen) überschrieb der zuletzt
Speichernde den ganzen Bereich.

- **Zusammenführen (`src/Common/ConfigMerge.*`, Smoke-Tests):**
  Dreiwege-Abgleich aus Basis, eigenem Stand und Stand der Datei. Optionen
  je Schlüssel, Konfigurationssätze und Fast-Open-Gruppen je Id
  (`SameContent()`); Reihenfolge die eigene, nur dort hinzugefügte Einträge
  hinter ihrem Vorgänger. Beide Seiten geändert: der eigene Stand gewinnt,
  WRN im Log. Hier gelöscht: bleibt gelöscht.
- **Basis:** `FileConfigStore` merkt sich je Bereich, was das Programm
  zuletzt geladen (`Load*()`) bzw. gespeichert hat; Regeln und Favoriten
  eines Satzes (`SaveConfigSetRules/Favorites`) aktualisieren Basis und
  Datei. Ein Export liest über `ReadSnapshot()`, damit die Basis bleibt.
  Registry-Modus: unverändert (keine Sperre über Instanzen hinweg).
- **Erkennen:** `CheckExternalChange()` liest eine geänderte Datei unter
  dem Mutex neu; ein Zähler (`generation`) wächst mit jedem von außen
  gelesenen Stand – auch wenn das beim Laden eines anderen Bereichs oder
  beim Speichern geschah –, ein zweiter mit jeder nicht lesbaren Fassung.
  Das Hauptfenster vergleicht mit dem zuletzt angewendeten Zähler.
- **Überwachung (`ConfigFileWatcher.*`):** `FindFirstChangeNotificationW`
  auf das Verzeichnis (Dateinamen, Schreibzeit, Größe) in einem eigenen
  Thread; höchstens eine Nachricht bis zur Quittung. Das Hauptfenster
  wartet `ConfigReloadDelayMs` und prüft dann; weitere Meldungen
  verlängern die Wartezeit **nicht** – im selben Verzeichnis kann laufend
  eine Logdatei wachsen, die Prüfung käme sonst nie. Zusätzlich beim
  Aktivieren der Anwendung (`WM_ACTIVATEAPP`). Eigene Schreibvorgänge
  ändern den Zähler nicht.
- **Anwenden:** `ReloadConfigAreas()` – Optionen wie „Apply“,
  Konfigurationssätze nur bei geändertem Inhalt (`CommitConfigSets(…,
  false)`), Fast-Open-Gruppen. Offene Dialoge sperren ihre Bereiche
  (`ConfigBusy` um Options-, Konfigurationssatz- und Fast-Open-Dialog;
  Import, Umschalten und Registry löschen sperren alles; der nicht modale
  Highlighting- bzw. Favoriten-Dialog sperrt die Sätze). Gesperrte Bereiche
  folgen beim Ende des Dialogs bzw. beim nächsten `WM_ACTIVATE`; bei OK
  greift das Zusammenführen. Hinweis per Toast (Option
  `ConfigReloadNotice`), Log immer.
- **Kaputte Datei:** einmal je Fassung ein Toast mit Fehler, der bisherige
  Stand bleibt; nach der Korrektur wird übernommen.
- **Tools → Reload Configuration (Alt+O, D):** schließt offene
  Highlighting-/Favoriten-Dialoge (Rückfrage), lädt alles neu wie beim
  Umschalten (`ReloadConfiguration()`), Toast. Im Datei-Modus bei nicht
  lesbarer Datei: Meldung, keine Änderung. Auch im Registry-Modus.
- **Optionen:** `ConfigAutoReload` (General, an), `ConfigReloadNotice`
  (General, `Toast`/`Log`), `ConfigReloadDelayMs` (Advanced: Timing &
  Activity, 300 ms, 50–5000).
- **Importdialog:** Zeitstempel des Exports in lokaler Zeit, die Änderung
  im Dateisystem zusätzlich bei mehr als 2 s Abweichung
  (`exchange::ParseTimestamp()`); „Choose what to import“ in eigener Zeile
  (das Pfadfeld mit `SS_PATHELLIPSIS` ist einzeilig und verschluckte den
  Zeilenumbruch).

**Getestet** (x64, Testdatei per `--config-file`, Änderungen von außen
simuliert): automatisches Übernehmen samt Toast; Aufschub bei offenem
Konfigurationsdialog und Übernahme nach Cancel; kaputte Datei mit Toast,
Übernahme nach der Reparatur; Zusammenführen (eigene Option per Import,
fremde Option in der Datei – beide bleiben); Reload Configuration von Hand
bei ausgeschaltetem AutoReload. Zwei echte Instanzen im Wechsel sowie die
Seiten des Konfigurationsdialogs mit den neuen Optionen nicht automatisch
geprüft.

## 47. Filteransicht: Spalten, Zeilennummer, Zeitstempel und Regex-Gruppen ([16])

**Umfang (2026-11-29, Branch `feature/16-filter-columns`, eine Stufe je
Commit):** Spaltenkopf und Spalten Zeile, Zeit, Gruppen vor dem Fundtext,
Zeilennummern samt Zählpass, Zeitstempel, gepackter Trefferdatensatz,
Regex-Gruppen, Ausdrucksnummer im Gutter, Kopieren mit Spalten, Optionen.
Tasten und Maus: `docs/Tastenbelegung.md` §4; Kandidaten und offene
Prüfungen: `docs/ToDo.md`, „Spalten der Filteransicht“.

| Stufe | Commit | Inhalt |
|---|---|---|
| S1 | `554d453` | gepackter `FilterHit` (16 Byte), Zeitanker im Tail |
| S2 | `67be796` | Zeilennummern, Zählpass, gleiche Zeilenteilung überall, CR-Fix |
| S3 | `659aa82` | Gruppen des ersten Treffers, Spaltenlayout `FilterGroupExtractor` |
| S4 | `045a4aa` | Spaltenkopf, Spalten, Breiten, Kopfmenü, Ctrl+L, Gutter |
| S5 | `745816a` | Kopieren als TSV und HTML-Tabelle, „Copy Text Only“ |
| S6 | `fa2b927` | Optionen auf der Seite Filter (und Export/Import) |
| S7 | (dieser) | Messung des Zählpasses, Doku, Benchmark-Schalter |

### Trefferdatensatz

**Entscheidung:** `FilterHit` ist ein gepackter 16-Byte-Datensatz – Offset
48 Bit, Länge 24 Bit, Ausdrucksindex 8 Bit mit Vorzeichen (negative Werte
sind Marker, darunter der Zeitanker), Zeilennummer 32 Bit (gesättigt, Anzeige
„>4G“), Zeitdelta 16 Bit. Leser bekommen den entpackten
`FilterResultEntry` mit aufgelöster Zeit und Zeilennummer.

- **Zeit:** Tail-Treffer speichern den Erkennungszeitpunkt als Delta zu
  einem unsichtbaren Anker-Eintrag je Seite (Auflösung `FilterTimeStep`,
  1 s oder 100 ms). Passt das Delta nicht mehr in 16 Bit (oder hat die
  Seite noch keinen Anker), wird ein neuer Anker gesetzt.
  CF-Treffer haben keine Zeit (die Zelle bleibt leer).
- **Auflösung je Lauf:** Der Speicher übernimmt `FilterTimeStep` beim
  Start des Filters; die Zehntel in der Zeitspalte folgen ebenfalls dem
  Lauf (`SetFilterExpressions(..., timeTenths)`), nicht der aktuellen
  Option. Zuerst folgten sie der Option: Wurde während eines Laufs auf
  100 ms umgestellt, rechnete der Speicher weiter in ganzen Sekunden ab
  dem Anker, und jeder Treffer zeigte das Zehntel des Ankers (gemeldet
  vom Projektverantwortlichen: „immer .5“). Die Umstellung wirkt jetzt
  erst beim nächsten Start.
- **Gemessen wird die Erkennung, nicht das Schreiben:** Die Zeit ist der
  Zeitpunkt des Ereignisses, in dem T die Zeile sieht – also auf das
  Abfrageraster gerundet. Schreibt ein Programm in festem Takt (etwa
  jede volle Sekunde), haben alle Treffer dieselbe Phase zum Raster und
  damit dasselbe Zehntel; das ist kein Fehler.
- **Grenzen aus der Packung:** höchstens 127 Ausdrücke je Filter (der
  Import kürzt mit Warnung), `MaxLineMiB` höchstens 16.

### Zeilennummern und Zählpass

- **CF:** absolute Zeilennummer, ab 1.
- **Tail:** zunächst relativ zum Tail-Start S gezählt; das Zählen läuft
  auch weiter, wenn der Tail-Filter pausiert oder gestoppt ist. Die Basis
  bei S wird bekannt, sobald CF bei S ankommt, sofort, wenn vor S nichts
  liegt (neue Datei nach einem Rollover), oder durch den Zählpass: ein
  Hintergrundlauf, der bis S nur Zeilenenden zählt. Bis dahin zeigt die
  Spalte die relative Nummer mit Vorzeichen `+`.
- **Gleiche Zeilenteilung:** CF, Zählpass und `FileLineScanner` (Goto
  Line, Copy) teilen überlange Zeilen an derselben konfigurierten Grenze,
  damit die Nummern übereinstimmen.
- **CR-Fix:** CF wertete im CR/LF-Modus die letzte Zeile vor S nie aus,
  wenn sie mit einem einzelnen CR endete; CF liest jetzt eine Code-Einheit
  über S hinaus.

**Messung** (2026-11-29, `AVTailSmokeTests --bench-line-count`, Datei
1 GiB, 12,62 Mio. Zeilen, CRLF, liegt im Dateicache; je drei Läufe, der
erste ist der kalte):

| Build | Zählpass | CF-Filter (ein Ausdruck) |
|---|---|---|
| Release x64 | 4,3 s (238 MiB/s), erster Lauf 4,7 s | 12,0 s (85 MiB/s) |
| Release x86 (Win7) | 5,4 s (189 MiB/s), erster Lauf 5,8 s | 15,0 s (68 MiB/s) |

**Entscheidung:** Der Zählpass ist standardmäßig an (`FilterLineCountPass`
= 1). Er ist etwa 2,8-mal so schnell wie ein CF-Lauf über dieselbe Strecke
und läuft nur, solange die Basis noch unbekannt ist; wer ihn nicht will,
schaltet ihn ab und bekommt die Basis dann mit CF.

**Programmgröße** (Release, `AVTail.exe`, gegen `f0370f1`, den Stand nach
[15]; der Fix `b3e98e1` dazwischen ist vernachlässigbar): x64 2.873.856 →
2.967.040 B (+3,2 %), x86 2.606.080 → 2.685.952 B (+3,1 %).

### Regex-Gruppen

- `CompiledMatcher` liefert seine Gruppen (Nummer, Name aus der
  Namenstabelle) und die Gruppen des **ersten** Treffers einer Zeile.
- **Layout** (`FilterGroupExtractor`): Spalten in Ausdrucksreihenfolge;
  benannte Gruppen gleichen Namens teilen sich eine Spalte, unbenannte
  heißen `Nr.Gruppe` (z. B. `1.2`). `FilterGroupScope` = alle Ausdrücke
  oder nur der Hauptausdruck; `FilterMaxGroupColumns` (Standard 6, 0–50)
  begrenzt die Zahl; die Zahl weggelassener Spalten steht im Tooltip des
  Spaltenkopfs.
- Die Zellen werden beim Zeichnen für die sichtbaren Zeilen bestimmt und
  zwischengespeichert, nicht beim Filtern (kein Speicher je Treffer).

### Oberfläche

- **TextViewBase-Hooks:** Präfix je Zeile (`LinePrefixPx`,
  `PaintLinePrefix`), virtuelle Gutterbreite, Gutter-Marker,
  `PreviewMessage`, `OnHorizontalScrolled`. Caret, Auswahl, Edit-Overlay,
  Umbruch und Breitenberechnung rechnen das Präfix ein; die Spalten
  scrollen horizontal mit dem Text.
- **Kopf:** eigene Fensterklasse `AVTailFilterColumnHeader` über der
  Ansicht (Koordinaten über `MapWindowPoints`, wegen `WS_EX_CLIENTEDGE`).
  Ziehen am Trenner, Doppelklick schaltet optimal/minimal, Kontextmenü
  blendet Spalten ein/aus und schaltet „Nur Fundtext“ (auch Ctrl+L, wenn
  der Filterbereich den Fokus hat). Gekürzte Zellen enden mit „…“ (die
  Zeitspalte ist rechtsbündig und kürzt vorne), Tooltip zeigt den
  vollen Inhalt.
- **Breiten:** Startbreite nach `FilterColumnWidth` (minimal, optimal oder
  feste Pixel). Spalten im Zustand „optimal“ wachsen mit neuen Treffern
  mit; eine von Hand gezogene Spalte bleibt fest.
- **Je Tab:** Spaltenauswahl und Breiten gehören zum Tab; die Optionen
  werden nur bei einer Änderung der Konfiguration neu angewendet, nicht
  bei jedem Neustart des Filters.
- **Gutter:** bei mehreren Ausdrücken die Ausdrucksnummer des Treffers in
  einem kleinen Kasten.

### Kopieren

- Copy schreibt die sichtbaren Spalten TAB-getrennt vor den Zeilentext
  (leere Zellen behalten ihre TABs); Copy with Highlighting schreibt eine
  HTML-Tabelle (`BuildClipboardHtmlTable`) mit hervorgehobenem Zeilentext.
- Nur Text: „Nur Fundtext“, der Kontextmenüpunkt „Copy Text Only“ (nur
  wenn Spalten sichtbar sind) und die Option `FilterCopyLineTextOnly`.

### Bekannte Randfälle

- **Doppelte Treffer nach `StopTail` + `EnableTail` bei laufendem CF**
  (nur Engine-Schnittstelle, vorher schon so, nicht Teil von [16]):
  T hat ab der Nahtstelle S1 schon gefiltert, wird allein gestoppt und
  wieder zugeschaltet; die neue Nahtstelle S2 liegt weiter hinten, CF
  läuft jetzt bis S2 und wertet die Zeilen zwischen S1 und dem Stopp
  ein zweites Mal aus. Die Tail-Nummern bleiben auf S1 bezogen und
  stimmen. Die GUI erreicht den Fall nicht: der Tail-Haken pausiert und
  setzt fort (`PauseTail`/`ResumeTail`, Nahtstelle bleibt), „Stop“ hält
  CF und T gemeinsam an (danach nur T mit Lücken-Marker). Relevant erst
  bei einem eigenen Stopp nur für T.
- Die Teilung überlanger Zeilen kann vom Chunk-Raster abhängen, wenn eine
  überlange Zeile über eine Chunk-Grenze reicht; die Nummern dahinter
  können dann zwischen den Zählern abweichen.

**Getestet:** Smoke-Tests für Packung, Anker, Zeilennummern (CF, Tail,
Zählpass, Übereinstimmung mit `FileLineScanner`), Gruppenlayout und -extraktion, HTML-Tabelle; alle auf
x64 und x86. In der GUI (x64, per PostMessage): Spalten mit
Gruppenspalten `level` und `1.2`, mitwachsende Zeitspalte, absolute
Tail-Nummern in CF+T, Kopieren als TSV, Copy Text Only, Ctrl+L als
Befehl, Optionsseite, Export aller Schlüssel. Nicht geprüft (siehe
`docs/ToDo.md`): Gutter-Nummern mit mehreren Ausdrücken, physisches
Ctrl+L, Ziehen der Trenner und Tooltips.

## 48. Zweite Ansicht ([17])

Optional eine zweite Ansicht (Reiterleiste + Inhalt) rechts neben der
ersten; Anforderung `requirements/[17] Zweite Ansicht.md`.

### Ansichtseinheit `TabView`

- **Eine Ansicht = eine Einheit:** `TabView` besitzt die Reiterleiste
  (`TabStrip`), die Tabs (`std::unique_ptr<FileTab>`), den aktiven Index
  und das Platzhalterfenster der leeren Ansicht (Hinweistext, Klick gibt
  Fokus, Rechtsklick Kontextmenü). `MainWindow` hält zwei davon
  (`views_`) und die Ansicht mit dem Fokus (`focused_`); alles Übrige
  (Symbolleiste, Status, Menü, Tastenkürzel, nicht modale Dialoge) richtet
  sich nach dem aktiven Tab der fokussierten Ansicht.
- **Warum keine zweite Instanz von `MainWindow`-Teilen:** Symbolleiste,
  Menü und Dialoge gibt es einmal; nur Reiterleiste und Tabliste sind je
  Ansicht. Die bisherigen Felder `tabStrip_`, `tabs_`, `activeIndex_`
  wurden dazu in `TabView` verschoben, die Methoden bekommen den
  Ansichtsindex als Parameter.
- **Index statt Zeiger in Callbacks:** Beim Ausblenden der ersten Ansicht
  rückt die zweite nach vorn (die beiden `unique_ptr` werden getauscht).
  Die Callbacks der Leiste halten deshalb den `TabView*` und ermitteln den
  aktuellen Index bei jedem Aufruf (`ViewIndex()`).
- **Lebensdauer:** In `WM_DESTROY` werden nur die Tabs zerstört
  (`DestroyTabs()`); die `TabView`-Objekte leben bis zum Destruktor, weil
  die Fensterprozedur der Leiste bis zuletzt `this` benutzt.

### Verschieben durch Umhängen

- Die Containerfenster der Tabs sind Kinder des Hauptfensters, nicht der
  Leiste. Verschieben in die andere Ansicht hängt daher nur den
  `unique_ptr` um und ordnet neu an – kein `SetParent`, kein neues Laden.
  Der Tab behält seinen vollen Zustand (Folgen, Bildlauf, Markierung,
  laufender Filter, Spalten); er wird im Ziel aktiv, das Ziel bekommt den
  Fokus.

### Duplikat als unabhängiger Tab

- Duplizieren öffnet die Datei in einem neuen, unabhängigen Tab (eigener
  Watcher, eigener Filter). Übernommen werden Konfigurationssatz, Follow
  Tail, Bildlaufposition (`ScrollPosition()`/`SetStartPosition()`, beim
  ersten Laden angewendet) und die Filtereingabe samt Tail-Haken
  (`PresetFilterInput()`); der Filter wird **nicht** gestartet.
- **Warum nicht geteilter Zustand:** Ein Tab, der zwei Fenster bedient,
  hätte Folgen, Bildlauf und Filter gekoppelt – gerade das will man beim
  Nebeneinander-Vergleichen nicht.

### Fokus, Darstellung, Trenner

- Fokuswechsel per Klick (`PreTranslateMessage`: Maus über das Fenster
  unter dem Klick, Tastatur über `GetFocus()`) und Ctrl+Shift+F6. Ctrl+Tab
  bleibt in der Ansicht.
- Rahmen (`FocusFrameColor`, bei hohem Kontrast `COLOR_HIGHLIGHT`) nur bei
  zwei Ansichten; der aktive Tab der inaktiven Ansicht ist gedimmt
  (`TabStrip::SetDimmed`).
- Senkrechter Trenner: Verhältnis bleibt beim Vergrößern, Mindestbreite je
  Ansicht, Doppelklick = Mitte.
- Reiterleiste links/rechts: eine gemeinsame senkrechte Leiste, geteilt in
  zwei Hälften mit Lücke – zwei schmale senkrechte Leisten nebeneinander
  würden zu viel Breite kosten.

### Ein- und Ausblenden

- Einblenden über das Tab-Kontextmenü (Move/Duplicate to Second View),
  View → Show Second View (leer) oder Öffnen mit Zielansicht 2.
- Ausblenden nur einer leeren Ansicht (oder über "Close All and Hide View"
  bzw. "Move All to Other View and Hide" – die Tabs kommen hinter die
  vorhandenen); die verbleibende wird die erste. `AutoHideEmptyView`
  (Standard aus) blendet eine leer gewordene Ansicht selbst aus.

### Öffnen mit Zielansicht

- `OpenSpec::view`/`CollectedFile::view`: 0 = Ansicht mit dem Fokus,
  1 = erste, 2 = zweite. Die Dublettenerkennung von `CollectFiles` und
  `AskForDuplicates` gelten je Ansicht – dieselbe Datei darf in beiden
  stehen.
- Ctrl+O und Recent: fokussierte Ansicht; Explorer-Drop: Ansicht unter der
  Maus (`DragQueryPoint`).
- Kommandozeile: Präfix `1:`/`2:` vor Datei oder Muster; Ziffern vor dem
  ersten `:` sind ein Präfix (ein Laufwerksbuchstabe nicht), andere Ziffern
  sind ein Argumentfehler (`InvalidView`), das Argument entfällt. Der
  Präfix gilt auch nach `--`.
- Fast Open: Zielansicht je Eintrag (`FastOpenEntry::view`, Registry-Wert
  `View`, Export `view = 2` nur für die zweite; Import: andere Werte als 1/2
  ergeben eine Warnung und die erste Ansicht).

### Drag & Drop zwischen den Ansichten

- Die Leiste meldet ein Ziehen außerhalb ihrer selbst an `MainWindow`
  (`dragOutside`); dort entscheidet sich das Ziel (Leiste der anderen
  Ansicht mit Einfügemarke, `ShowExternalDropMark`, oder deren Fläche bei
  leerer Ansicht). Ohne Ziel bleibt es beim bisherigen Umsortieren.
- Ctrl dupliziert (Cursor Pfeil mit "+", selbst gebaut per
  `CreateIconIndirect`), ESC bricht ab.
- **Ablage auf die ganze Ansicht** (Nachbesserung nach der Prüfung von
  Hand): außer auf der Reiterleiste (Einfügemarke) auch irgendwo auf der
  Fläche der anderen Ansicht; der Reiter kommt dann ans Ende, die Marke
  steht am Ende der Leiste, der Rahmen der Zielansicht wird in halber
  Stärke der Fokusfarbe gezeichnet.
- **Geisterbild:** ein halb durchsichtiges, klickdurchlässiges Popup
  (`WS_EX_LAYERED | WS_EX_TRANSPARENT`, auch Windows 7) mit dem Bild des
  Reiters folgt der Maus am Griffpunkt; beim Duplizieren mit "+". Die
  Einfügemarke allein war als Rückmeldung zu unauffällig.
- **Cursor mit "+":** Der erste Versuch (Farb- und Maskenbitmap per
  `CreateCompatibleBitmap`) zeigte das "+" nicht: `DrawIconEx` schreibt
  beim Systempfeil Alphawerte ins 32-Bit-Farbbild, Windows behandelt den
  Zeiger dann als Alpha-Zeiger und das Kästchen (Alpha 0) blieb
  unsichtbar. Jetzt wird der Pfeil auf Schwarz und auf Weiß gezeichnet und
  die Deckkraft je Pixel aus dem Unterschied bestimmt; das Kästchen hat
  Alpha 255.
- Beim Ablegen gilt die letzte Mausposition des Ziehens (nicht
  `GetCursorPos`) - so wirkt der Drop auch bei verzögerter Verarbeitung an
  der richtigen Stelle.

### Nachbesserungen nach der Prüfung von Hand

- **Trenner ohne Flackern:** Beim Ziehen wird nur neu gezeichnet, was das
  Verschieben ungültig gemacht hat (vorher: alles mit Löschen). Das
  Hauptfenster füllt seinen Hintergrund im doppelt gepufferten `WM_PAINT`
  (kein `WM_ERASEBKGND`), und eine Ansicht gibt nur dem sichtbaren Tab
  die neue Größe - die übrigen bekommen sie beim Aktivieren.
- **Gemeinsame senkrechte Leiste:** ein grauer Balken in der (auf 12 px
  vergrößerten) Lücke zwischen den beiden Hälften.
- **Aktiver Reiter deutlicher:** Rand an den Seiten, Akzentleiste
  eineinhalbfach. Abgeschwächt (Ansicht ohne Fokus): Füllung nur leicht
  heller als die Leiste, graue Schrift, schmale graue Akzentleiste - vorher
  glich die Füllung der Hover-Hervorhebung.
- **Duplikat mit Filteransicht:** übernimmt auch, ob die Filteransicht
  ausgeklappt ist, und den Anteil ihres Trenners
  (`FileTab::PresetFilterLayout`).

**Getestet:** Smoke-Tests für die Kommandozeile (Präfixe, ohne Präfix,
Wildcards mit Präfix, ungültige Präfixe, Laufwerksbuchstabe nach dem
Präfix, nach `--`), Fast Open (Zielansicht je Eintrag, dieselbe Datei in
beiden Ansichten keine Dublette) und Export/Import der Option. In der GUI
(x64, per PostMessage): Start mit `2:datei`, Fokuswechsel, Duplizieren
(Filter nicht gestartet), Verschieben, Ausblenden der leeren Ansicht,
"Close All and Hide View", "Move All to Other View and Hide". Nicht
geprüft (siehe `docs/ToDo.md`): Trenner, Drag & Drop, Darstellung der
Leisten-Anordnungen, Duplikat mit pausiertem Folgen und Filtereingabe -
danach von Hand geprüft (2026-11-29), die Rückmeldungen sind oben unter
"Nachbesserungen" umgesetzt. Per PostMessage nachgeprüft: Duplikat mit
ausgeklappter Filteransicht und gleichem Trenner, Ablage auf die
Inhaltsfläche (Ende der Leiste, Zielrahmen), Geisterbild während des
Ziehens, Trenner der gemeinsamen Leiste. Offen von Hand: Cursor mit "+",
Flackern des Trenners, Aussehen der Reiter.

## 49. Textexport der Filteransicht ([18])

Anforderung `requirements/[18] Textexport der Filteransicht.md`: Ctrl+A
("Select All") für Haupt- und Trefferansicht, Speichern der Ergebnisliste
in eine Datei (Phase 1), laufendes Mitschreiben ("Spool", Phase 2).

### Select All (Ctrl+A)

- **Ein Bereich statt vieler Zeilen:** `FileTab::SelectAll()` setzt in der
  Hauptansicht den laufenden Bereich von Offset 0 bis zum Anfang der
  letzten Zeile (`LastLineOffset()`, der Folge-Puffer reicht immer bis zum
  Dateiende), in der Trefferansicht vom ersten bis zum letzten Treffer
  (Marker an den Enden übersprungen). Das kostet nichts, auch bei großen
  Dateien; Copy liest wie bisher aus der Datei bzw. der Liste und fragt
  oberhalb von `copyConfirmBytes`.
- **Ohne Mitführen:** Select All in der Trefferansicht ruft den
  Markierungs-Callback nicht auf – die Hauptansicht bliebe sonst am letzten
  Treffer stehen und das Folgen endete. Es setzt nur die Zielansicht
  (`selectionView_`).
- **Edit-Modus und Eingabefelder:** Im Edit-Modus markiert der Befehl alle
  Zeichen der Zeile (`TextViewBase::SelectAllEditText()`, dieselbe Funktion
  wie das bisherige Ctrl+A dort). In `Edit`-Feldern (Symbolleiste, Suchfeld
  der Filteransicht) lässt `PreTranslateMessage` Ctrl+A wie Ctrl+C durch.

### Export: Bedienung

- **Ein Menüpunkt, Format über den Dateityp:** "File → Save Filter
  Results..." (Ctrl+S, auch im Kontextmenü der Trefferansicht) öffnet den
  Speichern-Dialog von Windows (`IFileSaveDialog`) mit
  `IFileDialogCustomize`: Dateityp = Format (Text only, All columns TAB,
  JSON Lines, All files = Text), Combobox Encoding, Checkbox "Append if
  file exists". Mit dem Projektverantwortlichen so entschieden – ein
  Dialog statt dreier Menüpunkte.
- **JSON Lines statt JSON-Dokument:** ein Objekt je Zeile, immer UTF-8
  (`EffectiveExportEncoding`, die Combobox ist dann gesperrt). Anhängen und
  Spoolen gehen ohne Umschreiben der Datei, und jq/PowerShell/Python lesen
  zeilenweise. Escaping selbst geschrieben (`JsonEscape`): Steuerzeichen,
  Anführungszeichen, Backslash; ein vollständiges Surrogatpaar bleibt, ein
  einzelnes Surrogat wird als `\uXXXX` geschrieben (sonst würde es beim
  Kodieren zu U+FFFD).
- **Append ohne Überschreib-Rückfrage:** `OnOverwrite` antwortet bei
  gesetzter Checkbox mit `FDEOR_ACCEPT`, sonst fragt der Dialog wie üblich.
  Passt das gewählte Encoding nicht zum BOM der bestehenden Datei
  (`AppendEncodingMatches`), warnt eine Rückfrage ("Append Anyway"). Ein
  BOM kommt nur in eine neue bzw. leere Datei.
- **Gemerkte Wahl nur für die Sitzung** (`MainWindow::filterExportMemory_`,
  wie `gotoMemory_`): Ordner, Typ, Encoding, Append. Ohne gemerkten Ordner
  ist der Ordner der überwachten Datei die Vorgabe (`SetDefaultFolder` –
  Windows' eigener zuletzt benutzter Ordner hat Vorrang). Dauerhaft merken
  wäre ein Eingriff in beide Speicher (Registry und State-Datei) – in
  `docs/ToDo.md` vorgemerkt.

### Export: Inhalt und Ablauf

- **Momentaufnahme der ganzen Liste**, nicht nur des geladenen Fensters:
  `ExportFilterResults()` (`src/Common/FilterExport.cpp`) hält beim Start
  den letzten Eintrag fest; was danach eintrifft, gehört nicht dazu.
- **Iteration nach Datei-Offset, nicht nach Index:** Positionen
  verschieben sich bei Verdrängung am Anfang und wenn CF-Treffer vor
  T-Treffern einsortiert werden. Weiter geht es jeweils mit
  `LowerBound(letzter Offset)`; Einträge mit genau diesem Offset (ein
  Marker kann ihn mit einem Treffer teilen) werden gezählt und
  übersprungen.
- **Andere Liste = Abbruch:** `HitWindow` trägt jetzt `generation`,
  `clearCount` und `evictedHitCount` der Engine (aus demselben Lock). Ändert
  sich Generation oder Clear-Zähler (Rollover, Neustart, Clear), bricht der
  Export mit Hinweis ab; das Geschriebene bleibt. Hat die Verdrängung den
  Export überholt, schreibt JSON Lines eine Lückenmarke.
- **Alle Spalten des Laufs**, unabhängig von der Sichtbarkeit: Zeile, Zeit
  (immer mit Datum; mit Zehnteln beim Zählschritt 100 ms), Gruppenspalten,
  Text. Die Zelltexte kommen aus `FilterCellFormat` (aus
  `FilterResultColumns.cpp` herausgelöst, Anzeige und Export teilen sie).
  JSON: `line` als Zahl (`lineRelative`/`lineOverflow` als eigene Felder),
  `time` ISO 8601 in Ortszeit mit Abstand zu UTC, `filter` 1-basiert wie im
  Gutter, `groups` nur mit Werten. Marker nur in JSON Lines
  (`evicted`/`missing`/`stopped`/`gap`).
- **Eigener Thread mit Fortschritt:** Der Export liest mit eigenem
  `FilterLineReader` und eigenem `FilterGroupExtractor` (beide nicht
  thread-sicher) und einer Kopie der `DecoderConfig`; die Engine ist
  thread-sicher. `RunWithProgress()` (aus `RunSearchWithProgress()`
  verallgemeinert) zeigt nach einer Sekunde den Dialog mit Abbrechen und
  sperrt das Hauptfenster – der Tab kann währenddessen nicht geschlossen
  werden, Tail und Filter laufen weiter.
- **Schreiben:** `FilterExportWriter` puffert bis 1 MiB, öffnet mit
  `FILE_SHARE_READ` (die Datei bleibt lesbar, auch für AVTail selbst),
  CRLF je Zeile.

**Getestet:** Smoke-Tests (`RunFilterExportSmokeTest`): JSON-Escaping,
Zeilen aller drei Formate, ISO-Zeit gegen die Anzeige, Kodierungen und
BOM, Prüfung beim Anhängen, Writer (neu, anhängen mit nur einer
Kopfzeile, überschreiben), Export einer CF-Liste mit Gruppenspalte als
JSON Lines, Abbrechen. In der GUI (x64, PostMessage und Fenstermeldungen
an den Dialog): Select All + Copy in der Trefferansicht (1000 Treffer),
Export als Text, Anhängen, Überschreiben mit Rückfrage. Den Wechsel von
Dateityp bzw. Encoding im Dialog übernimmt der Dialog nur bei echter
Bedienung – das bleibt für die Prüfung von Hand (`docs/ToDo.md`).

### Spool ([18] Phase 2)

- **Treffer direkt von der Engine, mit Text:** `FilterHitSink`
  (`LineFilterEngine::SetHitSink()`) bekommt neue T-Einträge samt
  dekodiertem Text, dazu Start und Rollover – unter dem Lock der Engine, in
  der Reihenfolge, in der sie in die Liste kommen. Die erste Idee (wie der
  Export aus der Liste nachlesen) scheiterte am Rollover: die Offsets
  zeigen dann auf eine andere Datei, und noch nicht geschriebene Treffer
  wären verloren. So spielen auch die Grenze der Ergebnisliste und die
  Verdrängung keine Rolle.
- **Eigener Thread, kurze Sink-Aufrufe:** `FilterSpool`
  (`src/Common/FilterSpool.*`) puffert im Sink nur in eine Warteschlange;
  ein Thread schreibt mit dem `FilterExportWriter` aus Phase 1 und
  leert den Puffer nach jedem Block (die Datei ist mitlesbar). Kommt er
  nicht mit (mehr als `kMaxQueuedEntries` wartend), werden Treffer
  verworfen und als Lücke vermerkt.
- **Nur Treffer, die neu eintreffen (T):** nach dem Start, nach einem
  Kriterienwechsel und nach einem Rollover. Ein Kriterienwechsel sucht die
  vorhandene Datei für den Spool nicht noch einmal ab (sonst stünde sie
  bei jedem Wechsel erneut darin); was CF dabei findet, steht nur in der
  Ergebnisliste. "Write current results first" schreibt beim Start einmal
  die Liste wie der Export; Treffer, die schon darin standen, werden
  danach übersprungen (Offset ≤ letzter Eintrag der Momentaufnahme).
- **Abschnittsmarken statt Neustart** (mit dem Projektverantwortlichen so
  entschieden): Start (Datei, Ausdrücke), Kriterienwechsel, Rollover bzw.
  Kürzen, Encoding-Wechsel (nach dem Neudekodieren, mit der tatsächlich
  erkannten Kodierung), verlorene Treffer, Ende mit Grund. Text/Spalten:
  `--- AVTail <ISO-Zeit>: <Ereignis> ---` (englisch, wie die Oberfläche);
  JSON Lines: `{"type":"section","event":...}`, verlorene Treffer als
  `{"type":"marker","kind":"gap","lost":N}`. Spalten schreiben nach einem
  Kriterienwechsel eine neue Kopfzeile – die Gruppenspalten können sich
  ändern.
- **Sicherungen:** Größe nach jedem Schreiben, Dauer jede Sekunde, freier
  Platz alle fünf Sekunden und vor dem Start (zu wenig: kein Start). Ein
  Schreibfehler beendet ohne Abschlussmarke. Abgelehnt werden ein Spool in
  die eigene Datei des Tabs und zwei Spools in dieselbe Datei (Vergleich
  der vollen Pfade ohne Groß-/Kleinschreibung).
- **Sichtbarkeit:** roter Punkt mit "Spool: Name (Größe)" rechts im Kopf der
  Filteransicht, roter Punkt rechts am Reiter, vertikal mittig neben der
  Aktivitätsanzeige – der Reiter wird dafür breiter, solange der Spool
  läuft (zuerst über der Ecke ohne eigenen Platz: dort verdeckte ihn die
  Akzentleiste des aktiven Reiters), Menütext "Stop Spooling (Name)", Hinweis beim
  selbständigen Stopp; "Spool stopped: Grund" bleibt im Kopf, bis ein Klick
  quittiert. Stoppt der Benutzer, bleibt nichts zu quittieren.
- **Lebensdauer:** Der Spool gehört dem Tab; `FileTab::Close()` beendet ihn
  vor der Engine (Abschlussmarke "tab closed"). Clear der Ergebnisliste
  wirkt nicht auf ihn.

**Getestet:** Smoke-Tests (`RunFilterSpoolSmokeTest`): Marken in allen
Formaten, Ablauf ohne Engine (Treffer, Rollover, Kriterienwechsel,
Encoding, Stopp, danach Verworfenes), Kopfzeilen der Spalten,
Größengrenze, kein Start bei zu wenig Platz, und mit echter Engine:
Momentaufnahme, neue T-Treffer genau einmal, Kürzen der Datei. In der GUI
(x64, PostMessage/Fenstermeldungen): Start über den Dialog mit "Write
current results first", Menütext, neue Treffer, Kürzen, Kriterienwechsel,
Stopp, keine doppelten Treffer, Ablehnung der eigenen Datei. Release-Build
mit der Spuren-Prüfung sauber.

## 50. Filtergruppen und Scoped groups ([20])

Anforderung `requirements/[20] Filtergruppen.md`: zwei Arten von
Filtergruppen – "List of expressions" (wie bisher) und "Scoped group"
(Trigger, allgemeine Elemente, optionaler Terminator) –, ein
Bearbeitungsdialog, Symbole je Rolle im Gutter und die Markierung der
Treffer in der Hauptansicht.

### Datenmodell und Persistenz

- **`FilterProgram`** (`src/Common/FilterProgram.h`) ist das, was die
  Engine bekommt: Ausdrücke, Typ, Terminator-Kennzeichen, max. Zeilen,
  "nur eine offene Gruppe", max. offene Gruppen und die Makro-Zeit.
  `FilterGroup::ToProgram()` erzeugt es; 0 als max. Zeilen heißt
  "Vorgabe der Programmkonfiguration".
- **Rolle aus der Position:** erstes Element = Trigger, letztes =
  Terminator, falls gekennzeichnet (`ScopedRoleOf()`). `FilterHit` bleibt
  bei 16 Bytes, `filterIndex` bei 8 Bit (höchstens 127 Elemente); die Rolle
  wird beim Anzeigen aus der Form des Laufs (`GroupShape`) abgeleitet.
- **Registry/TOML:** neue Werte `Kind`, `Terminator`, `MaxLines`,
  `SingleOpen` bzw. `kind = "scoped"`, `terminator`, `maxLines`,
  `singleOpen`; ein Import prüft die Gruppe mit `CheckFilterProgram()` und
  warnt.

### Auswertung

- **`ScopedGroupEvaluator`** (`src/Common/ScopedGroup.*`): reine Logik,
  zeilenweise gefüttert. Jede Trigger-Zeile eröffnet eine Gruppe mit ihren
  eigenen Trigger-Werten; Elemente mit `{x:TRIGGER:...}` bzw. `{x:T:...}`
  werden je Gruppe kompiliert, die übrigen einmal.
- **Vorrang:** je Zeile ein Eintrag – allgemeines Element (kleinste Nummer)
  vor Terminator vor Trigger. Die Terminator-Zeile schließt die Gruppe und
  wird für sie nicht mehr gegen die allgemeinen Elemente geprüft.
- **Zurückhalten:** Ein Trigger-Fund ist erst ein Treffer, wenn ein
  allgemeines Element seiner Gruppe getroffen hat. Bis dahin hält eine
  Warteschlange ihn und alle späteren Einträge zurück – die Ergebnisliste
  bleibt nach Offset sortiert und wird nur angehängt (Page-Modell [11]
  unverändert). Nur Trigger-Einträge sind "offen"; alles dahinter ist
  entschieden und wartet nur auf die Reihenfolge.
- **Failsafes:** max. Zeilen je offener Gruppe (Abbruch sobald erreicht)
  und max. offene Gruppen (die älteste weicht). Abbrüche gehen als
  `FilterEvent::scopedGroupsAborted` gesammelt an die GUI: ein Toast je
  Event-Takt (abschaltbar), INFO im Log.
- **CF+T:** Bei einer Scoped group gibt es keine parallele T-Auswertung.
  Bis CF das Dateiende erreicht, puffert T die neuen Zeilen (höchstens
  16 MiB; was darüber hinausgeht, liest CF ohnehin). CF liest bis zum Ende,
  dann übernimmt T den Evaluator samt offener Gruppen an der Naht
  (`HandOffScopedToTail()`); zurückgehaltene CF-Einträge vor der Naht
  bleiben im CF-Bereich. Rollover/Kürzen verwirft alle offenen Gruppen;
  eine Pause mit verpassten Zeilen startet die Auswertung neu.
- **Makros** werden einmal beim Filterstart expandiert (`macroTime`); die
  Anzeige (Spalten, Export, Spool) bekommt mit `DisplayExpressions()`
  dieselben Werte, Trigger-Bezüge dort als `(?:.*?)` bzw. leer.

### Dialog

- **`FilterGroupDialog`** (modal, eigene Fensterklasse wie
  `AddReferencesDialog`): Typ per Radiobuttons, Elementliste
  (`GroupElementListView`, abgeleitet von `CheckListView`), Eingabe wie im
  Favoriten-Editor, Makrohilfe wie in Fast Open (#44) mit den Gruppen des
  Triggers über einer Trennlinie. Die Trennlinie ist ein normaler Eintrag,
  den die Auswahl in Bewegungsrichtung überspringt.
- **Zielposition der Eingabe:** Zeigt die Eingabe den Text des aktuellen
  Elements, gilt sie für dieses (Update), sonst für die Stelle, an der Add
  einfügt. Danach richten sich die Syntaxprüfung (Bezüge nur nach dem
  Trigger) und die Sperre von "Invert match" (Trigger, Terminator).
- **Terminator umschalten:** Klick auf das Rollensymbol des letzten
  Elements, Kontextmenü der Liste oder **Alt+K**. Die Anforderung schlug
  Alt+M vor; das ist im Dialog bereits die Mnemonic von "Name" (wie im
  Favoriten-Dialog), deshalb K.
- **Aufrufwege:** Ctrl+E bzw. Stift der Filteransicht (`FileTab::
  EditGroup()`: OK übernimmt die Gruppe in Eingabezeile und Verlauf, wie
  aus der Liste gewählt; optional "Save as favorite" bzw. "Update
  favorite" bei einem eigenen Favoriten – eine Referenz wird nicht
  geändert, dann bietet der Dialog "Save as favorite") und "Edit group..."
  im `FavoritesEditor` (Favoriten-Dialog und Seite Favorites der
  Konfigurationssätze; OK lädt das Ergebnis in die Eingabe und führt
  Update bzw. Add aus – mit deren Rückfragen).

### Gutter

- **`GutterSymbols`** zeichnet alle Symbole: Zeilenstartkreis (nur
  Hauptansicht), Kreis, Nummernkästchen, Dreieck, Quadrat – mit der
  Umrissfarbe der Marker als Haarlinie, Füllfarben aus den neuen Optionen.
- **Konstante Breite:** Das Verbreitern nach der Ziffernzahl ([16]) ist
  entfallen. Standard: Breite 17 px, Symbolhöhe 11 px. Die Nummer ist fett,
  ihre Ziffernhöhe füllt das Kästchen; zentriert wird nach der Ziffernhöhe
  (`tmInternalLeading`..`tmAscent`), nicht nach der Zeichenzelle;
  abgeschnitten am Kästchen.
- **Hauptansicht:** `TextViewControl::SetHitSymbolProvider()`; `FileTab`
  fragt `LineFilterEngine::HitFilterIndexAt()` (Binärsuche unter dem Lock
  der Liste). Verdrängte oder zurückgehaltene Treffer bleiben unmarkiert;
  jede Änderung der Ergebnisliste zeichnet den Gutter neu.

### Nachtrag: Dialog, Verlauf, Anzeige

- **Nicht modal aus der Filteransicht:** `FilterGroupDialog::Show()` –
  höchstens ein Dialog (statische Instanz), an seinen Tab gebunden, mit dem
  Hauptfenster als Owner (bleibt darüber, das Hauptfenster bleibt
  bedienbar, Text lässt sich dort nachschlagen und kopieren). Der Titel
  nennt die Datei. Ctrl+E bzw. Stift holt einen offenen Dialog nur nach
  vorn (auch aus einem anderen Tab); das Schließen des Tabs schließt ihn
  ohne Übernahme (`CloseFor`). Die Tastatur läuft über
  `MainWindow::PreTranslateMessage` (`Owns`/`PreTranslateMessage`). Aus
  dem `FavoritesEditor` bleibt er modal (`Run`), weil der Editor selbst
  modal mit seinem Ergebnis weiterarbeitet. Der Favorit des Ausgangsstands
  wird erst bei der Übernahme über seine Id bestimmt – die Favoriten
  können sich geändert haben, während der Dialog offen war.
- **Identität im Verlauf:** Gruppen mit gleichem Namen (getrimmt, ohne
  Groß-/Kleinschreibung) sind derselbe Eintrag; gleicher Inhalt verdrängt
  nur unbenannte Einträge – ein benannter Eintrag ist über seinen Namen
  eine eigene Gruppe. OK ersetzt den Ausgangsstand
  (`FilterHistory::Replace`: benannt über den Namen, unbenannt über den
  Inhalt) statt einen weiteren Eintrag anzulegen; das Ausprobieren einer
  Scoped group füllt den Verlauf damit nicht mehr.
- **Neue Gruppen** entstehen nur über "New" (setzt alles auf die Vorgaben
  zurück, Typ List; Rückfrage bei Inhalt) und "Save as new" (vergebener
  Name in Favoriten oder Verlauf erhält still einen Zähler,
  `UniqueGroupName`: "Jobs (2)", ein vorhandener Zähler wird fortgesetzt).
- **Umbenennen** einer benannten Gruppe fragt nach der Absicht: "Rename
  group" oder "Save as new group". Trägt eine andere Gruppe den Namen
  schon: "Replace" (nur wenn sie kein Favorit ist; sie fällt aus dem
  Verlauf) oder "Use "Name (n)"" bzw. Cancel.
- **Zeilenstartmarker der Hauptansicht** mit eigener Größe
  (`LineMarkerDiameterPx`, Standard 6 px wie vor [20]); `MarkerDiameterPx`
  gilt nur noch für die Treffersymbole.
- **Symbol in der Eingabezeile:** Links in der Eingabezeile steht das
  Symbol der Gruppe (mehrere Ausdrücke bzw. Scoped group), solange die
  Eingabe für eine solche Gruppe steht – gewählt (Eingabe gesperrt) oder
  als Vervollständigung. Nach ESC verschwindet es, bis eine
  Vervollständigung wieder eine solche Gruppe trifft.

**Getestet:** Smoke-Tests `[ScopedGroup]` (Rollen, Makros, Prüfung,
Evaluator: Vorrang, Zurückhalten, Failsafes, Terminator optional; Engine:
CF, CF+T mit Naht, T mit Abbrüchen; Gruppentext für die Makrohilfe),
Export/Import einer Scoped group, Tooltips. In der GUI (x64, eigene
Konfigurationsdatei, nur Fenstermeldungen): Dialog über den Stift,
Scoped group mit Bezügen und Terminator (Alt+K), Treffer in Filter- und
Hauptansicht (unbestätigte Gruppe verworfen), Wechsel zur Liste mit
Hinweis, Liste mit drei Ausdrücken (Nummern im Gutter). Nachtrag:
Smoke-Tests zu Namensidentität, `Replace` und `UniqueGroupName`; GUI:
Hauptfenster bei offenem Dialog bedienbar, nur ein Dialog, OK ersetzt,
Umbenennen mit Rückfrage, "Save as new" mit Zähler, vergebener Name mit
Rückfrage "Replace", "New" mit Rückfrage, Cancel ändert nichts.

## 51. Optimierung der Filterengine ([21])

Anlass und Messungen: requirements/[21] Optimierung Filterengine.md. Rund
75 % der Zeit einer CF-Suche gingen in Zeilenkopien und neue UTF-16-Strings
je Zeile, nicht in die Suche. Grundsatz: dieselben Ergebnisse wie vorher
(Zeilengrenzen, Treffer, Zeilennummern, Marker).

### Ansatz 1: Ansicht statt Kopie

- **`StreamingTextDecoder::ScanLines()`** liefert dieselben Zeilen wie
  `Feed()` (gleicher Zustand danach: angefangene Zeile, unbestätigter
  Anfang, Zerteilung überlanger Zeilen, `MaxObservedLineBytes`), aber als
  `TextLineView` direkt auf den Block. Zwischengespeichert wird nur die
  angefangene Zeile am Blockende; im nächsten Aufruf wird an sie nur das
  Stück bis zu ihrem Zeilenende angehängt (bei CR/LF samt der Einheit
  danach, damit ein CR am Ende nicht als halbes CR/LF gilt). Der erste
  Block nach `Reset()` bzw. einer Lücke geht wie bei `Feed()` ganz über den
  Zwischenspeicher (Ausrichtung, BOM). `Feed()` bleibt für Hauptansicht und
  Tail unverändert.
- **Eine Grenzfindung:** `FindLineBoundaries` ist ein Kern mit Rückruf
  (`ScanLineBoundaries`), den `Feed()`, `ScanLines()`,
  `DecodeWindowedLines()` und `FindLineStarts()` teilen. Bei Byte-Kodierungen
  springt er per `memchr` von Zeilenende zu Zeilenende (zwischengemerkte
  nächste CR- und LF-Position) und trifft dieselben Entscheidungen wie die
  allgemeine Schleife.
- **`DecodeBytesToWide(data, length, config, out)`** füllt einen Puffer des
  Aufrufers; die Dekodierer schreiben direkt hinein (höchstens so viele
  UTF-16-Einheiten wie Bytes bzw. zwei je UTF-32-Einheit, danach gekürzt).
  UTF-8 übernimmt ASCII in Achterblöcken. ANSI: eine reine ASCII-Zeile wird
  ohne `MultiByteToWideChar` übernommen, wenn die Codepage 0x00–0x7F
  nachweislich auf dieselben Werte abbildet (einmal je Thread und Codepage
  geprüft); sonst ein Aufruf mit Puffer in Bytelänge, notfalls wie bisher
  mit Größenabfrage.
- **`CompiledMatcher::HasMatch(text, length, ...)`** ohne `MatchSpan`-Vektor
  und ohne Kopie der Zeile: Regex ein `pcre2_match` ab 0 (wie der erste
  Aufruf in `RunRegex`), Text über `wstring_view::find` mit derselben Folge
  nicht überlappender Fundstellen (wichtig für "ganzes Wort"); bei Ignore
  case wird mit `CharUpperBuffW` in einen Puffer des Matchers gefaltet –
  dieselbe Faltung wie `FoldUpper`.
- **Engine:** CF und Zähldurchlauf lesen über `ScanLines()`; CF dekodiert in
  einen Puffer von `CurrentFileScan`, T und die Übergabe einer Scoped group
  in einen Puffer je Event. `DecodeForMatching` dekodiert nur die Bytes
  (keine Markierung bei `isLeftover`/`isTruncated`, wie vorher).

**Getestet:** Smoke-Test `Filter equality` (bleibt dauerhaft): Referenzkopien
der bisherigen Dekodierer und der allgemeinen Zeilentrennung gegen den neuen
Weg (alle Kodierungen, Zeilenende-Modi, ANSI 0/1252/437/932/65001/ungültig),
`ScanLines()` gegen `Feed()` mit zufälligen Blöcken, Überlappungen, Lücken,
BOM, unbestätigtem Anfang und kleinen `maxLineBytes`, `HasMatch()` gegen
`FindMatches()`, und die CF-Suche der Engine gegen den bisherigen Weg
Eintrag für Eintrag (UTF-8, UTF-16 LE, ANSI 1252; CR am Blockende,
überlange Zeile über eine Blockgrenze, angefangene letzte Zeile).
Messung (`--bench-line-count`, 350 MiB, warm, x64 Release): CF-Suche
3,5 s → 0,53 s, Zähldurchlauf 1,27 s → 0,22 s.

### Ansatz 2: Byte-Vorfilter

- **Prinzip:** Ein Literal, das jeder Treffer eines Ausdrucks enthalten muss,
  wird in den Bytes des Blocks gesucht (`BytePrefilter`). Eine Zeile ohne
  eines der Literale trifft sicher nicht; sie wird nur gezählt, nicht
  dekodiert und nicht geprüft. Bei "Invert match" trifft sie sicher: Ergebnis
  ist der erste invertierte Ausdruck. Alle anderen Zeilen entscheidet der
  Matcher wie bisher. Zeilengrenzen und -nummern kommen unverändert aus
  `ScanLines()`.
- **Nur wo sicher:** CF-Suche einer List of expressions (keine Scoped group,
  kein T), Kodierung UTF-8 oder ANSI mit Ein-Byte-Codepage. Jeder Ausdruck
  braucht ein Literal; ein ungültiger oder leerer Ausdruck schaltet den
  Vorfilter ab. UTF-8: beliebige Zeichen außer U+FFFD und Ersatzhälften
  (unser Dekodierer liefert jedes andere Zeichen nur aus seiner kanonischen
  Folge). ANSI: nur ASCII-Zeichen, die in der Codepage ausschließlich aus
  ihrem eigenen Byte entstehen (Tabelle über `MultiByteToWideChar`).
- **Literal:** Text – der Suchtext (auch bei "ganzes Wort"). Regex – das
  längste Stück der obersten Verkettung, das jeder Treffer enthält;
  konservativ: `|` auf oberster Ebene, Inline-Optionen (`(?i)`), `\Q`,
  Kommentare, Verben und unbekannte Escapes ergeben kein Literal, Gruppen,
  Klassen und Anker beenden ein Stück, `?`, `*` und `{` nehmen das Zeichen
  davor heraus.
- **Ignore case:** nur ASCII-Zeichen, bei denen die Faltung der Suche kein
  anderes Zeichen mit ihnen zusammenfallen lässt
  (`CaseInsensitiveAsciiIsClosed`, zur Laufzeit je Zeichen geprüft: Text über
  `CharUpperBuffW`, Regex über `PCRE2_CASELESS`). So bekommt z.B. ein Regex
  mit "k" oder "s" und Ignore case keinen Vorfilter (Kelvin-Zeichen, langes
  s); die Prüfung folgt auch dem Gebietsschema des Systems.
- **Suche:** Horspool ab drei Bytes, darunter `memchr` auf das erste Byte
  (bei Ignore case auf beide Schreibweisen); die nächste Fundstelle je
  Literal wird gemerkt, je Zeile bleibt ein Vergleich.
- **Rückfallregel:** Ist in einem Block mehr als jede zweite Zeile ein
  Kandidat, laufen die nächsten Blöcke ohne Vorfilter (1, 2, 4 … höchstens
  16, solange es dicht bleibt; ein dünner Block setzt das zurück). Gemessen:
  bis 47 % Kandidaten ist der Vorfilter schneller, bei 75 % und 100 %
  langsamer.

**Getestet:** Smoke-Test `Filter equality` erweitert: Literale der
Regex-Analyse, Byte-Suche gegen eine naive Suche je Zeile (mit und ohne
Ignore case, Literale von 1 bis 5 Bytes), Faltungsprüfung (k/s im Regex),
CF-Suche der Engine gegen den bisherigen Weg für sieben Ausdruckslisten
(mit und ohne Vorfilter, invertiert, Ignore case, Nicht-ASCII, dichter
Block mit Rückfallregel) in UTF-8, UTF-16 LE und ANSI 1252.
Messung (`--bench-line-count`, 350 MiB, warm, x64 Release): kein Treffer
0,55 s → 0,30 s, Regex `ERROR` 0,94 s → 0,43 s, Text `error` mit Ignore
case 1,46 s → 0,64 s, Regex `\d{2}:\d{2}\.\d{3}\s+ERROR` 3,0 s → 0,45 s.

### Ansatz 3: PCRE2-JIT

- **Wann:** Ein Regex-`CompiledMatcher` wird JIT-kompiliert
  (`pcre2_jit_compile(..., PCRE2_JIT_COMPLETE)`), sobald er mehr als 256
  Suchaufrufe hinter sich hat (`HasMatch`, `FindMatches`,
  `FirstMatchGroups`; `kDefaultRegexJitThreshold`). Nicht schon beim
  Kompilieren: viele Matcher sehen nur wenige Zeilen (Scoped groups
  kompilieren einen je geöffneter Gruppe) oder werden nur nach ihren Gruppen
  gefragt (Gruppendialog, Spaltenbelegung); die laufen weiter interpretiert
  und zahlen die JIT-Kompilierung nicht. `pcre2_match` nutzt den JIT-Code
  danach von selbst, es gibt keinen zweiten Suchweg.
- **Rückfall:** Schlägt die JIT-Kompilierung fehl (z.B. kein ausführbarer
  Speicher), bleibt es beim Interpreter; einmal je Prozess als Info
  protokolliert. Liefert eine Suche `PCRE2_ERROR_JIT_STACKLIMIT` (der
  Standard-JIT-Stack von 32 KiB reicht für die Zeile nicht), wird dieselbe
  Suche mit `PCRE2_NO_JIT` wiederholt – Ergebnis wie ohne JIT. Ein eigener,
  größerer JIT-Stack je Matcher ist damit nicht nötig.
- **Grenze:** Bei pathologischen Ausdrücken, die das Match-Limit von PCRE2
  erreichen (`PCRE2_ERROR_MATCHLIMIT`, zählt als "kein Treffer"), zählen
  JIT und Interpreter verschieden; dort kann das Ergebnis abweichen. Das
  betrifft nur Ausdrücke mit katastrophalem Backtracking.
- **Nicht JIT-kompiliert:** die Hilfsmuster von `WordBoundaryClassifier` und
  der Faltungsprüfung des Vorfilters (einzelne Zeichen).
- **Windows 7 (x86):** PCRE2 holt den ausführbaren Speicher per
  `VirtualAlloc`; schlägt das fehl, greift der Rückfall oben.

**Getestet:** Smoke-Test `Filter equality`: 30 Ausdrücke (Wildcards,
Alternativen, Gruppen, Rückverweis, Lookaround, Ignore case, Nicht-ASCII)
mit JIT gegen den Interpreter auf Zufallszeilen (`HasMatch`, alle
Fundstellen, Gruppen des ersten Treffers); Schwelle (JIT erst beim
richtigen Aufruf); `(a|b)*c` auf 200.000 Zeichen reißt nachweislich den
JIT-Stack und liefert über den Rückfall das Ergebnis des Interpreters.
Messung (`--bench-line-count`, 350 MiB, warm, x64 Release, mit Vorfilter):
`connection.{0,40}socket` 0,65 s → 0,47 s, `error.*session` mit Ignore case
1,03 s → 0,73 s, `\b\w{11,}\b` 13,1 s → 4,1 s; Ausdrücke aus festen Wörtern
unverändert. Programmgröße x64 +208 KiB, x86 +160 KiB.

## 52. Find Text ([22])

Vorgabe: requirements/[22] Find Text.md. Code: `src/Common/FindText.*`
(Suche, Cache), `FindDialog`, `FindActivity` (Aktivitätsanzeige),
Einbindung in `FileTab`/`MainWindow`.

- **Ein Ausdruck, wie ein Filter:** Der Dialog nutzt die Eingabezeile der
  Filteransicht (`SearchInput`) samt Optionen und Makros; die Prüfung ist
  dieselbe wie beim Filter (`CheckFilterProgram`). Die Liste bietet aus
  Favoriten und Verlauf nur Einträge mit genau einem Ausdruck an – auch
  Favoriten, nicht nur den Verlauf. Eine Suche landet im gemeinsamen
  Filterverlauf.
- **Zielansicht:** wie bei Copy/Goto Line die Ansicht mit dem Fokus bzw. die
  zuletzt fokussierte. Jede Ansicht eines Tabs
  hat ihre eigene letzte Suche und ihren eigenen Cache; F3/Shift+F3 ohne
  vorherige Suche in dieser Ansicht öffnen den Dialog, vorbelegt mit der
  zuletzt im Programm verwendeten Suche und der Richtung der Taste.
- **Hauptansicht = die Datei:** gesucht wird in der Datei selbst (Thread,
  `FileLineScanner`), nicht im geladenen Fenster. Vorwärts bis zur Dateigröße
  beim Start der Suche; rückwärts in Abschnitten von 4096 Zeilen
  (`SeekLines` zurück, dann vorwärts lesen, letzter Treffer des Abschnitts).
  Die Zeilennummer ist bekannt, wenn die Suche am Dateianfang oder an einer
  Zeile mit bekannter Nummer beginnt (Cache, Treffer der Filterengine);
  sonst zeigt die Aktivitätsanzeige eine relative Zahl (+x / -x).
- **Filteransicht = die Ergebnisliste:** gesucht wird in den Treffern der
  Filterengine (in Stücken von 512 unter deren Sperre kopiert); Marker
  werden übersprungen. Ein Treffer führt die Hauptansicht mit (#35).
- **Anzeige des Treffers:** wie in [22] beschrieben; in der Hauptansicht hält
  ein Treffer "Follow Tail" an.
- **Fundstellen in der Trefferzeile** (Ergänzung bei der Umsetzung): In der
  markierten Trefferzeile erhalten alle Fundstellen des Suchausdrucks einen
  eigenen Hintergrund (Option `FindMatchBackground`, Standard helles Orange
  `#FFC87A`) mit der normalen Textfarbe – unterscheidbar von der
  Markierungsfarbe und von der Hervorhebung des markierten Texts. Die
  Ansicht wendet dazu beim Zeichnen den Suchausdruck noch einmal auf die eine
  Zeile an (`TextViewBase::SetFindMark`, eigener `FindMatcher` im
  UI-Thread); die Suche selbst liefert keine Positionen. Bei einem Treffer
  der Trefferansicht auch in der mitgeführten Zeile der Hauptansicht. Bei
  "Invert match" gibt es nichts hervorzuheben. Endet, sobald eine andere
  Zeile die aktuelle wird oder der Edit-Modus beginnt, sowie bei neuer
  Suche, Abbruch und Neuladen; F3/Shift+F3 setzen sie auf den nächsten
  Treffer.
- **Cache:** je Ansicht eine Kette aufeinanderfolgender Treffer (Größe:
  Option `FindCacheSize`, Standard 100, 0 = aus). F3/Shift+F3 von einem
  Glied der Kette zum Nachbarn springen ohne Suche; eine Suche von einer
  Stelle außerhalb der Kette beginnt eine neue. Verworfen bei neuer Suche,
  ESC/Cancel sowie bei Neuladen, Rotation, Kürzen oder Löschen der Datei;
  der Cache der Filteransicht auch bei einem neuen Filterlauf.
- **Aktivitätsanzeige:** kleines Kindfenster oben rechts über der
  durchsuchten Ansicht (Spinner, Text alle 300 ms, "Cancel"), erst nach
  200 ms sichtbar, damit kurze Suchen nicht flackern. Es nimmt nie den
  Fokus; ESC bricht über das Hauptfenster ab. Die Ansichten haben dafür
  `WS_CLIPSIBLINGS`.
- **Tasten:** Ctrl+F / F3 / Shift+F3 sind Windows-Standard. Dafür wanderten
  die Tasten der Filteransicht: F8 (bisher F4), Shift+F8 (bisher F3),
  Ctrl+Shift+F9 (bisher Ctrl+F8); F4 zusätzlich per Option
  `FilterViewKeyF4` (Standard aus). Begründung in [22], Abschnitt
  "Tastenbelegung".

### Hervorhebung des markierten Texts

Im Edit-Modus (#32) erhalten alle anderen Stellen der Ansicht mit genau dem
markierten Text einen eigenen Hintergrund (Option
`SelectionMatchBackground`, Standard helles Grüngelb `#E2F5A3`).

- **Bewertung:** günstig. Jede Änderung der Zeichenmarkierung und das Ende
  des Edit-Modus zeichnen die Ansicht ohnehin ganz neu; die Hervorhebung ist
  nur eine Überlagerung beim Zeichnen (`TextViewBase::SelectionMatchSegments`):
  Suche der Fundstellen in den sichtbaren Zeilen, Läufe des Highlightings an
  den Grenzen geteilt, Schrift und Vordergrund bleiben. Kein Cache, keine
  Änderung an Zeilenhöhen oder Umbruch (nur der Hintergrund).
- **Regeln:** nur bei genau einem markierten Bereich, nicht bei reinem
  Leerraum (Leerzeichen/Tabs); Groß-/Kleinschreibung zählt; Fundstellen
  überlappen nicht. Markierte Zeilen (Systemfarben) bleiben ohne. Nur in der
  Ansicht mit dem Edit-Modus, nicht in der anderen.

## 53. Hilfe und Cheat-Sheets ([23])

Vorgabe: requirements/[23] Hilfe und Cheat-Sheets.md. Code:
`src/Common/HelpDocument.*` (Parser, Themenbaum, RTF/HTML/Markdown/Text,
Suche, Prüfung; ohne Win32-Oberfläche), `HelpContent` (Ressource laden,
generierte Teile), `HelpTextView` (RichEdit-Anzeige), `HelpPictures`
(Laufzeitbilder), `HelpActions` (Druck, Export, Kopieren),
`HelpWindow` (Hilfefenster und Cheat-Sheet-Fenster), `ContextHelp` und
`HelpContextTable.h` (F1, Hilfemodus, Zuordnung). Inhalte:
`docs/help/en/*.md`, Cheat-Sheets in `docs/help/en/cheatsheets/`.

- **RichEdit für Hilfetext (Abgrenzung zu #1):** #1 schließt RichEdit für die
  Log-Ansicht aus (Größe, Geschwindigkeit, Kontrolle über das Zeichnen). Für
  Hilfetext zählt das nicht; RichEdit bringt Formatierung, Tabellen, Links,
  Markieren und Kopieren mit Formatierung sowie seitenweisen Druck
  (`EM_FORMATRANGE`) mit und ist in jedem Windows vorhanden.
- **Msftedit.dll verzögert und nur aus System32:** geladen beim ersten
  Öffnen eines Hilfefensters mit `LoadLibraryExW(...,
  LOAD_LIBRARY_SEARCH_SYSTEM32)`; kennt Windows 7 ohne KB2533623 das Flag
  nicht (`ERROR_INVALID_PARAMETER`), mit vollem Pfad aus
  `GetSystemDirectoryW`. Schlägt das fehl: Eintrag im Diagnose-Log und
  Klartext in einem EDIT; Baum, Suche und Export bleiben.
- **OLE für Bilder:** RichEdit legt `\pict` als statisches OLE-Objekt an und
  verwirft es ohne `IRichEditOleCallback::GetNewStorage` stillschweigend;
  die Hilfe setzt deshalb einen minimalen Callback (Speicher in
  `CreateILockBytesOnHGlobal`) und ruft beim ersten Laden `OleInitialize`
  (main.cpp initialisiert nur COM). Bilder gehen als EMF (`\emfblip`) hinein;
  `\dibitmap` zeigt RichEdit nicht an.
- **Markdown-Teilmenge als Quelle:** eine Datei je Kapitel, beim Build
  (`cmake/GenerateHelpContent.cmake`) zu einer Datei je Sprache
  zusammengefügt und als RCDATA `IDR_HELP_CONTENT` eingebettet;
  Dateigrenzen als Kommentarzeile `<!-- @file ... -->`. Zur Laufzeit wird
  der Text einmal geparst; RTF, HTML und Markdown entstehen aus demselben
  Modell. Rohes HTML außer `<kbd>` ist nicht erlaubt (die Prüfung meldet
  es).
- **Marken im RTF:** Links und Blockanfänge kommen als Zeichen aus dem
  privaten Bereich (U+E000–U+E002) im Text an; nach dem Laden sucht die
  Ansicht sie mit `EM_FINDTEXTEXW` (Zeichenpositionen – der Text aus
  `EM_GETTEXTRANGE` lässt die Strukturzeichen der Tabellen weg), merkt sich
  die Positionen und entfernt sie. Links werden so zu `CFE_LINK`, die
  Blockanfänge bilden eine Markierung auf die Markdown-Blöcke ab ("Copy as
  Markdown"). Die Blockmarke einer Tabelle steht in einem winzigen Absatz
  davor, nicht in der ersten Zelle (ihr Entfernen störte dort die Tabelle).
- **Laufzeitbilder statt Bilddateien:** `![alt](avtail:name)` wird mit dem
  Zeichencode der Oberfläche gemalt (Gutter-Symbole, Anzeigen, Glyphen der
  Eingabezeile, Kopfknöpfe); die Cheat-Sheets zeigen so die echten Symbole
  und bleiben aktuell. Unbekannte Namen meldet die Prüfung.
- **Kein Mermaid, PDF über den Druckertreiber:** Mermaid bräuchte einen
  Browser bzw. eine JavaScript-Engine (WebView2 nicht unter Windows 7).
  Diagramme sind Text-Boxdiagramme in Codeblöcken. PDF entsteht über
  "Microsoft Print to PDF" oder den HTML-Export; ein eigener PDF-Writer
  wäre unverhältnismäßig.
- **Mehrsprachigkeit:** Themen-IDs (`{#id}`) sind sprachunabhängig, die
  Kontexthilfe bezieht sich nur auf sie. Je Sprache eine Ressource; die
  Auswahl folgt der UI-Sprache mit Rückfall auf Englisch (#24). Bisher gibt
  es nur Englisch.
- **Kontexthilfe über einen Nachrichten-Hook:** F1/Shift+F1 fängt ein
  `WH_GETMESSAGE`-Hook des UI-Threads ab, nicht die Beschleuniger-Tabelle;
  so wirkt F1 auch in modalen Dialogen (eigene Nachrichtenschleife) und in
  Steuerelementen, die Tasten selbst verarbeiten. Bei offenem Menü kommt
  `WM_HELP` bzw. das zuletzt per `WM_MENUSELECT` markierte Element. Das
  Thema eines Fensters: entlang der Eltern- bzw. Owner-Kette je Fenster
  erst ein direkt gesetztes Thema (`SetHelpTopic`, Fenstereigenschaft),
  dann die Fensterklasse; sonst "overview". Menübefehle, Knöpfe und
  Toolbar-Einträge über ihre Befehls-ID (Tabellen in
  `HelpContextTable.h`). Der Hilfemodus nimmt die Maus mit einem
  unsichtbaren Hilfsfenster (Capture) und ermittelt das Element unter dem
  Klick.
- **Abdeckung erzwungen:** der Smoke-Test `[HelpContent]` liest die
  `MENUITEM`-Zeilen aus `AVTail.rc` und prüft, dass jeder Menübefehl, jeder
  Toolbar-Eintrag, jede Fensterklasse und jedes direkt gesetzte Thema auf
  ein existierendes Thema zeigt, dass alle internen Links und Bildnamen
  auflösbar sind und dass die sechs Cheat-Sheets existieren. Ein neuer
  Befehl ohne Hilfethema lässt den Test scheitern.
- **Fenster:** beide nicht modal, Owner = Hauptfenster. Die Hilfe hat eine
  Instanz, die Cheat-Sheets je Sheet eine. Kein `IsDialogMessage`: jedes
  Steuerelement ist unterklassiert und leitet Tasten an das Fenster
  (`DLGC_WANTALLKEYS`); `MainWindow::PreTranslateMessage` lässt
  Nachrichten dieser Fenster durch, damit die Beschleuniger des
  Hauptfensters dort nicht greifen. Das Cheat-Sheet-Fenster steckt mit in
  `HelpWindow.cpp` (gemeinsame Basis `HelpFrame`), nicht in einer eigenen
  Datei.
- **Position nur für die Sitzung (Abweichung von [23] "Persistenz"):**
  Position, Größe, Splitter, Zoom und letztes Thema merken sich die Fenster
  bis zum Programmende, nicht in Registry/TOML. Dauerhaft sind nur die
  Optionen `HelpZoomPercent`, `CheatSheetsOnTop` und `HelpEscCloses`
  (General). Kandidat in docs/ToDo.md.
- **Hilfe-Knopf der Symbolleiste zurückgestellt:** F1, Shift+F1 und das
  Menü genügen vorerst; Kandidat in docs/ToDo.md.

## 54. Anzeige von Steuerzeichen ([24])

**Entscheidung:** Steuerzeichen (C0 ohne Tab, DEL, C1) und unsichtbare
Unicode-Zeichen werden beim Zeichnen ersetzt, nicht im Text. Modi
`ControlChars` = Off / Replacement / Abbreviation (Standard); Kürzel als
Kästchen mit abgerundeten Ecken in kleinerer Schrift.

- **Text unverändert, nur Messen und Zeichnen:** wie beim Tab (1.2.0).
  `TextViewBase::PieceWidth()`/`DrawPiece()` ersetzen die Tab-Funktionen;
  ohne Sonderzeichen bleibt es bei einem `GetTextExtentPoint32W()` bzw.
  `ExtTextOutW()`. `MeasureCharWidths()` setzt die Breite jedes
  Sonderzeichens auf die seines Kästchens (zweite Hälfte eines Ersatzpaars:
  0) – Cursor, Markierung, Umbruch und Rollbalken brauchen keine
  Sonderfälle. Kopieren, Suche, Filter und Highlighting sehen die
  Originalzeichen.
- **Klassifizierung ohne ICU:** feste Tabelle in `src/Common/SpecialChars.*`
  (Smoke-Test `[SpecialChars]`), läuft ab Windows 7. Variation Selectors
  und besondere Leerzeichen bewusst nicht erfasst.
- **Keine Unicode "Control Pictures"** (U+2400 ff.): fehlen in vielen
  Schriften und sind klein kaum lesbar.
- **Invertierte Kästchen:** Kästchen in der Textfarbe, Kürzel in der
  Hintergrundfarbe des Laufs – lesbar in hervorgehobenen Läufen und auf
  dunklem Hintergrund; feste Farben optional (Advanced). In Markierung und
  Fundstellen immer deren Farben (`selectionColors`).
- **Bidi neutralisiert:** als Kästchen gezeichnete Bidi-Steuerzeichen wirken
  nicht mehr; die Zeile erscheint in logischer Reihenfolge.
- **ETO_OPAQUE einmal:** enthält ein Stück Sonderzeichen, füllt
  `DrawPiece()` das Rechteck einmal und zeichnet die Teilstücke danach ohne
  `ETO_OPAQUE` (sonst würden sie sich gegenseitig übermalen).
- **Wirksamer Wert je Tab:** Wahl im View-Menü (je Tab, nicht gespeichert),
  sonst Konfigurationssatz, sonst Programmoption
  (`FileTab::EffectiveSpecialChars()`). "Reset Display" verwirft auch die
  Wahl des Tabs. Toolbar-Knopf "Special Characters" mit gezeichnetem Symbol
  (keine weitere Fugue-Datei).
- **Je Konfigurationssatz (Phase 2):** `DisplayDefaults` hat fünf weitere
  optionale Felder (`controlChars`, `controlCharReplacement`,
  `showUnicodeFormatChars`, `showTabArrows`, `showLineEnds`); Registry-Werte
  `ControlChars` ("Off"/"Replacement"/"Abbreviation"),
  `ControlCharReplacement` und die Flags, im TOML-Export dieselben Namen in
  camelCase (`controlChars` klein geschrieben). Ein ungültiges Ersatzzeichen
  wird beim Lesen verworfen (Import: Warnung). Die Editor-Seite Display zeigt
  ungesetzt den Wert der Optionen ausgegraut, Wahrheitswerte als Auswahl
  "Shown"/"Hidden". `MainWindow::ApplyDisplayDefaults()` reicht die Werte an
  `FileTab::SetSpecialCharDefaults()` weiter; die Wahl des Tabs im View-Menü
  bleibt davor.
- **Zeilenende-Marker (Phase 3):** Der Zeilenscanner
  (`ScanLineBoundaries()`) kennt das Zeilenende ohnehin und meldet jetzt
  dessen Art (`LineEnd`: None/Lf/Cr/CrLf) an `TextLine` und `TextLineView`
  (Smoke-Test je Kodierung, Modus und Weg: Fenster, `Feed()`, `ScanLines()`).
  `DisplayLine::lineEnd` trägt sie zur Ansicht; der Marker gehört nicht zum
  Text (nicht markier- oder kopierbar) und wird hinter dem letzten Zeichen
  der letzten Teilzeile in der Grundschrift gezeichnet, immer als Kästchen
  (auch im Modus "Replacement"). Breite: in `MeasureMaxTextWidth()`; beim
  Umbruch zählt sie zum letzten Zeichen, damit der Marker nie allein in eine
  Teilzeile rutscht. Im Edit-Modus einer Zeile erscheint kein Marker.
- **Zeilenenden in der Filteransicht (Phase 4):** Die Trefferliste speichert
  nur Offset und Länge (gepackter `FilterResultEntry`), ein Feld je Treffer
  würde jeden Treffer größer machen. Stattdessen liest `FilterLineReader`
  beim Laden der Texte bis zu 8 Bytes hinter jeder Zeile mit (zwei
  UTF-32-Einheiten; im selben Lesevorgang), `DetectLineEnd()` bestimmt daraus
  die Art nach denselben Regeln wie der Scanner. Nebenbei: eine leere
  Trefferzeile erscheint jetzt leer statt als "[Zeile nicht lesbar]".
- **Spaltenzellen (Phase 5):** Die Zellen der Spaltenansicht ([16])
  zeichnen mit `PieceWidth()`/`DrawPiece()` (dafür in `TextViewBase`
  geschützt statt privat) statt `DrawTextW()`; Breitenanpassung und
  Tooltip-Erkennung messen ebenso. Das Auslassungszeichen setzt die Zelle
  selbst (Text-Spalten: binäre Suche nach dem längsten Anfang; Zeit-Spalte:
  Start-Ellipse wie bisher), ohne ein Ersatzpaar zu zerteilen. Zeilenende-
  Marker gibt es in Zellen nicht.
- **Echte Tabstopps (Phase 6, nachträglich ergänzt):** Option `TabMode`
  (`TabStops` Standard, `FixedWidth` wie bis 1.7.0). Raster in Pixeln =
  `TabWidth` × Leerzeichenbreite der Grundschrift (in `TextViewBase`
  gecacht, neu bei Schrift- oder Breitenwechsel), damit Spalten auch mit
  hervorgehobenen oder proportionalen Schriften bündig bleiben. Bezugspunkt
  ist der Anfang des Zeilentexts, auch über Teilzeilen hinweg: so hängen die
  Zeichenbreiten nicht vom Umbruch ab und `textwrap::ComputeBreaks()`
  bleibt unverändert. Ein Tab genau auf einem Stopp reicht bis zum nächsten
  (`specialchars::TabStopWidth()`, Smoke-Test). `PieceWidth()`/`DrawPiece()`
  bekommen den Startpunkt des Teilstücks im Zeilentext; der Anfang jeder
  Folge-Teilzeile wird mit den Umbrüchen berechnet
  (`DisplayLine::wrapOrigins`), `MeasureCharWidths()` setzt die Tab-Breiten
  in einem zweiten Durchlauf über alle Läufe. Zellen der Spaltenansicht
  haben eigene Stopps ab ihrem linken Rand.

## 55. Symbolleiste und Filter-Kopfzeile: neue Buttons, Beschriftung je Button

**Anforderung (Version 1.9.0, ohne eigene Anforderungsdatei):** Pilcrow
kräftiger und mittig, "+"/"−" statt Dreieck bei der Schriftgröße, "Word Wrap"
und "Special Characters" standardmäßig in der Symbolleiste, Beschriftung der
Kopfzeilen-Buttons einzeln wählbar, Umbruch der Trefferansicht als Button.

- **Pilcrow als Form** (`DrawGlyphPilcrow()`, mit `RenderGlyphSmooth()`)
  statt aus der Schrift: dort reicht das Zeichen unter die Grundlinie, und
  die Zentrierung der Schriftzelle setzt es zu tief. Strichstärke
  anderthalb Pixel (bei 16 Pixeln): zwei Pixel wirkten zu wuchtig, das
  Schriftzeichen zu fein.
- **Pilcrow ausgegraut:** Die Toolbar entsättigt Bilder nur; aus dem dunklen
  Blau wurde ein fast ebenso dunkles Grau. Ohne Tab zeigt der Button deshalb
  ein eigenes hellgraues Bild (`specialDisabledImage_`).
- **Trefferansicht, 1 Pixel Abstand oben** (`kTopPaddingPx`): als Streifen
  außerhalb des Client-Bereichs (`WM_NCCALCSIZE`), damit Rollen, Treffertest
  und Caret unverändert bei y = 0 beginnen.
- **Schriftgröße:** `tools/make_toolbar_icons.py` schneidet das Dreieck von
  `edit-size-up/-down` ab und legt dieselben Overlays darüber wie beim
  Zeilenabstand (grünes Plus, rotes Minus).
- **Standardbelegung:** "Word Wrap" (bisher Symbol und Text neben "Filter")
  und "Special Characters" stehen nur mit Symbol links der Schriftgröße. Wer
  eine eigene Belegung gespeichert hat, behält sie.
- **Je Button eine Option** (`FilterButtonStart`, `-Pause`, `-Stop`,
  `-Clear`, `-Tail`, `-Follow`, `-WordWrap`) statt eines eigenen Editors: so
  gelten Suche, Reset, Infotext und Export ohne Sonderfall.
- **Übernahme von `FilterHeaderLabels`:** `OptionDef::legacyKey` bzw.
  `OptionSpec::legacyKey` – der alte Wert gilt, solange der eigene fehlt
  (Registry, Konfigurationsdatei, Import). Beim ersten Speichern löscht
  `SaveSettingsValues()` den alten Registry-Wert; sonst lebte er wieder auf,
  sobald ein Button auf den Standard zurückgesetzt (= gelöscht) wird.
- **"Nur Text" ohne Symbol:** `SyncTailButtons()` setzte bei "Filter Tail"
  und "Follow" bisher auch bei "nur Text" ein Symbol. Jetzt nicht mehr; den
  Modus von "Follow" nennt dann der Tooltip.
- **Platz des Umbruch-Buttons:** rechts von "Follow", nach einem Trenner;
  das Dreieck zum Ein-/Ausklappen bleibt rechtsbündig. Zuerst war der Button
  rechtsbündig neben dem Dreieck umgesetzt – als mögliche Variante in
  `docs/ToDo.md` vermerkt. "Favorites"/"Add" gehören zur Eingabezeile und
  behalten ihre gemeinsame Option.
