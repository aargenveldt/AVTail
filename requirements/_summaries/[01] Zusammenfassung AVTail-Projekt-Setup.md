# Zusammenfassung: AVTail-Projekt-Setup

## Projekt

**AVTail** ("Aargenveldt's Visual Tail") – neues, von CoReFiFe unabhängiges Windows-Desktop-Tool zum ressourcenschonenden Verfolgen/Filtern von Textdateien (Tail-Viewer). Repo: `D:\dev\AVTail`, eigenes Git-Repository.

**Kernfunktionen (Zielbild):** Tabs mit mehreren Dateien, Automatik-/Manuell-Modus fürs Tailen, Highlighting per Suchtext/Regex mit Profilen, Split-Filteransicht mit Merkliste/Historie, Volltext- vs. Nur-neue-Zeilen-Filterung, Vorwärts-/Rückwärtssuche, Änderungserkennung (Neuanlage/Kürzung). Komplexe mehrzeilige Filterbeziehungen sind explizit auf v2 verschoben.

**Nicht-funktionale Ziele:** minimaler Speicherverbrauch (nur Anzeigepuffer pro Datei), geringe CPU-Last, einzelne kleine EXE ohne separat zu installierende Laufzeitumgebung, GUI möglichst ohne Zusatz-Framework.

## Tech-Stack-Entscheidung (nach Diskussion, siehe `docs/Decisions.md`)

- **C++ mit rohem Win32-API** (kein C, kein Rust, kein GUI-Framework) – Rust/windows-rs wurde ernsthaft geprüft, aber verworfen (Erstsprache-Bedenken, dünnere Win32-Referenzdokumentation)
- **PCRE2** (statisch, Target `PCRE2::8BIT`) für Regex – wegen geplanter Backreferences/Lookaround in v2-Filtern
- **CMake** (nicht .vcxproj), geöffnet via Visual Studios native CMake-Unterstützung
- **vcpkg Manifest-Modus**, mit der VS-2022-gebündelten vcpkg-Instanz (kein `.git`, `builtin-baseline` kommt aus `vcpkg-bundle.json`s `embeddedsha`-Feld)
- **Statisches Linken** (`x64-windows-static`/`x86-windows-static` Triplets) – EXE hängt nachweislich nur von `KERNEL32.dll`/`USER32.dll` ab
- **Zwei Zielplattformen:** x64 (moderne Baseline) und **x86 mit explizitem Windows-7-SP1-Support** (echter Bedarf) – dafür `AVTAIL_MIN_WINDOWS_VERSION` (`_WIN32_WINNT`/`WINVER`) als Preset-Variable, plus `/SUBSYSTEM:WINDOWS,6.01` für den x86-Build

## Verbindliche Architektur-Regeln (noch nicht implementiert, aber festgelegt)

- **Datei-Offsets immer `std::int64_t`**, nie `size_t`/`long`/`DWORD` (Dateien >4GB, LLP64-Falle)
- **Lange Pfade:** zentrale Hilfsfunktion, die via `GetFullPathNameW` auflöst und dann `\\?\`- bzw. `\\?\UNC\`-präfigiert (nicht das neuere `longPathAware`-Manifest-Opt-in, da Win7-inkompatibel)
- **Datei-Zugriff:** Memory-Mapped Files mit gleitendem Fenster (geplant, noch nicht umgesetzt)

## Manifest/DPI-Saga (viel Aufwand, siehe `docs/Decisions.md` §9)

- Eingebettetes Manifest (`resources/app.manifest` + `resources/AVTail.rc`, Ressourcen-ID 1/RT_MANIFEST): Common-Controls-v6 + gestaffelte DPI-Awareness (PerMonitorV2 mit Fallback auf System-DPI-Aware für Win7/8/8.1) – bewusst **entgegen** der ursprünglichen "ein Code-Pfad"-Tendenz gewählt, weil AVTail hauptsächlich auf modernen Multi-Monitor-Systemen läuft und unscharfer Text bei der "Textarbeit" inakzeptabel ist
- Zwei Build-Stolpersteine gefunden und behoben: `/MANIFEST:NO` nötig (CMakes `vs_link_exe`-Wrapper erzeugt sonst kollidierendes Duplikat-Manifest), `OBJECT_DEPENDS` nötig (Ninja kennt sonst die `.rc`→`.manifest`-Abhängigkeit nicht, Änderungen bleiben sonst stumm unwirksam)
- **Ungeklärt bis heute:** Warum das Manifest allein die DPI-Awareness nicht bewirkte (Task-Manager zeigte "Nicht bekannt" trotz nachweislich korrektem, Byte-identischem Manifest-Inhalt). Gelöst wurde es letztlich durch einen **redundanten Laufzeit-Fallback** (`EnablePerMonitorV2DpiAwareness` in `main.cpp`, `SetProcessDpiAwarenessContext` dynamisch per `GetProcAddress` geladen, da SDK-Deklaration hinter `_WIN32_WINNT`-Guard für Win7 versteckt) – **dieser Fallback war es, der tatsächlich griff** ("Pro Monitor (v2)" im Task-Manager bestätigt). Root Cause bleibt offen; echter Mehr-Monitor-Test mit gemischter DPI steht noch aus (aktuelle Testmaschine hat nur einen Monitor).

## Arbeitsweise/Leitlinien für dieses Projekt (siehe Gedächtnis-Dateien)

- **Coding:** klar, lesbar, keine Präprozessor-/Kung-Fu-Tricks. Performance ist wichtig, aber nie auf Kosten der Lesbarkeit – Architektur statt Mikro-Optimierung, Compiler machen lassen.
- **Dokumentation:** ausführlich, aber nur das *Warum* und *Warum-so-und-nicht-anders* – das *Was* zeigt der Code. Landet in `docs/Decisions.md` (ADR-Stil, wird bei Revidierung aktualisiert, nicht nur ergänzt).
- **Zusammenarbeit:** bei Unklarheit nachfragen statt raten; kritisch sein und bei fragwürdigen Vorschlägen begründet gegensteuern.
- Commits nur auf explizite Aufforderung.

## Aktueller Stand

- Zwei Commits: `5145c50` (CMake/vcpkg-Grundgerüst, C++/Win32/PCRE2) und `38c36f1` (Manifest + DPI-Fallback)
- Beide Zielarchitekturen bauen und laufen; x64 Release ~330KB, x86/Win7 Release ~305KB
- **Nächster offener Punkt war noch nicht festgelegt** – die letzte Frage "Was ist der nächste Punkt?" wurde vom Nutzer noch nicht beantwortet, bevor die Zusammenfassung angefordert wurde.

## Hinweis zu Gedächtnisdateien

Die projektspezifischen Erinnerungen liegen unter dem AVTail-Projektpfad (`C:\Users\<name>\.claude\projects\D--dev-AVTail\memory\`), nicht mehr unter dem alten CoReFiFe-Pfad – das Arbeitsverzeichnis hat während der Session gewechselt. Eine neue Regel kam von dort dazu: **Konfigurierbare Parameter gehören in `docs/ToDo.md`**, nicht nur ins Chat-Gespräch (siehe `feedback_config_todo_list.md`) – das war noch nicht Teil dieser Session, sollte aber ab jetzt beachtet werden.