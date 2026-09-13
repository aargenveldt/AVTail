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

## 6. Datei-Zugriff: Memory-Mapped Files mit gleitendem Fenster (geplant)

**Entscheidung (noch nicht implementiert, aber architektonisch gesetzt):**
Zugriff auf die überwachten Textdateien über `CreateFileMapping`/
`MapViewOfFile` mit einem gleitenden Fenster um die aktuell sichtbare
Position, statt die Datei vollständig in den Speicher zu laden. Für die
Volltext-Filterung wird ein separater, im Hintergrund-Thread aufgebauter
Zeilen-Offset-Index verwendet.

**Warum:** Kernanforderung ist ein Speicherverbrauch, der "unwesentlich mehr
als der Anzeigepuffer pro Datei" beträgt – bei potenziell sehr großen
Log-Dateien verbietet das ein vollständiges Laden in den Speicher. Diese
Entscheidung ist die Grundlage dafür, warum "keine Mikro-Optimierung nötig,
um Performance/Speicherverbrauch zu erreichen" gilt: Das Ressourcenziel wird
durch dieses Architektur-Design erreicht, nicht durch getrickten Code (siehe
Coding-Leitlinien).

**Verbindliche Regel – Datei-Offsets sind immer 64-Bit, unabhängig von der
Zielarchitektur:** Zu überwachende Dateien können >2GB bzw. >4GB groß werden.
Die Win32-API unterstützt große Dateien bereits seit Langem unabhängig von
der Prozessbreite (`SetFilePointerEx`, `GetFileSizeEx`,
`CreateFileMapping`/`MapViewOfFile` arbeiten intern mit 64-Bit-Offsets, auch
im 32-Bit-Prozess) – das Datei-Fenster-Design selbst ist also nicht das
Problem. Das Risiko liegt in eigenem Code: `size_t` ist auf x86 nur 32 Bit,
und `long`/`DWORD` sind unter Windows *auf beiden Architekturen* nur 32 Bit
(LLP64-Modell) – jede dieser Typen würde einen Offset >4GB stillschweigend
kappen, ohne Compile-Fehler, und sich erst als falsch positionierter
Suchtreffer bemerkbar machen. Deshalb: **jeder Datei-Offset, jeder
Zeilen-Index-Eintrag und jede Suchtreffer-Position wird als `std::int64_t`
geführt**, nie als `size_t`, `long` oder `DWORD` – konsequent auf x86 und
x64 gleichermaßen.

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

**Bewusst zurückgestellte Folge-Entscheidung:** Windows 7 unterstützt nur
"System DPI Aware" (ein globaler Skalierungsfaktor pro Sitzung, kein
Per-Monitor-DPI wie ab Windows 8.1/10). Sobald das Anwendungs-Manifest
(Common-Controls-v6 + DPI-Awareness) und das eigentliche Text-Rendering
implementiert werden, ist zu entscheiden: entweder einheitlich "System DPI
Aware" für beide Architekturen (einfacherer, einheitlicher Code-Pfad – ein
Skalierungsfaktor, keine `WM_DPICHANGED`-Behandlung) oder Per-Monitor-V2 nur
für den x64-Build mit einem zweiten Code-Pfad für x86. Tendenz: einheitlich
"System DPI Aware", um keine zwei DPI-Code-Pfade pflegen zu müssen (siehe
Coding-Leitlinien: Wartbarkeit vor Performance/Komfort-Feature) – noch nicht
final entschieden.
