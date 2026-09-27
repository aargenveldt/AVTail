# TestDataGenerator Text-Länge und Encoding

### Zusammenfassung für Weiterverwendung

**Kontext:** Projekt `D:\dev\AVTail`, Tool `src/TestDataGenerator/` (C++ CLI-Testdatengenerator für AVTail). Repo ist ein Git-Repo, Branch `master`, User-Git-Handle `aargenveldt`.

**Ausgangspunkt des Gesprächs:** Zwei Anliegen des Nutzers (auf Deutsch formuliert):

1. **Vermuteter Bug:** `{text:10000-30000}` im `--pattern`-Parameter soll angeblich keine Zeilen mit Mindestlänge 10000 erzeugen (deutlich kürzere Zeilen).
2. **Neuer Parameter:** `-e`/`--encoding` zur Steuerung der Kodierung der erzeugten Textdatei (utf8, utf16le/be, utf32le/be, numerische Codepage, optionales `+bom`-Suffix, case-insensitive, Default = System-Codepage bzw. Windows-1252 als Fallback, Kodierung soll auf der Konsole ausgegeben werden).

**Bug-Untersuchung – Ergebnis:** Nicht reproduzierbar. Ausführlich getestet (Rebuild via VS-Dev-Shell + ninja, mehrere Pattern-Varianten, mit/ohne `--size`, an der Zielgrößen-Grenze, mit zwei `{text}`-Segmenten) — alle erzeugten Zeilenlängen lagen korrekt im angegebenen Bereich. `TextFormat::minLen/maxLen` in `Pattern.h` sind bereits `size_t`, keine Truncation gefunden. Dem Nutzer mitgeteilt, dass der Bug nicht nachvollzogen werden konnte, mit der Vermutung, dass evtl. ein Editor mit Zeilenlängen-Anzeige-Limit die Ursache für den Eindruck war. Nutzer hat dazu keine weitere Rückmeldung gegeben — offener Punkt, falls er später erneut aufkommt.

**Feature-Implementierung – abgeschlossen und committed:**

Geänderte Dateien (alle in `src/TestDataGenerator/`):

- `FileEncoding.h`/`.cpp`: `FileEncodingSpec` um `bool bom`-Feld erweitert; neue Funktionen `ParseOutputEncoding()` (parst `-e`-Wert inkl. `+bom`-Suffix, wirft `CommandLineError` bei ungültigem Wert oder `+bom` mit numerischer Codepage), `DefaultOutputEncoding()` (GetACP(), Fallback 1252), `DescribeEncoding()` (Anzeige-String), `BomBytes()`, `EncodeText()` (wide→Ziel-Encoding via WideCharToMultiByte/UTF-16/UTF-32-Encoder), `BytesPerCharForSizing()` (1/2/4 Bytes je nach Encoding, für `--size`-Zielgrößen-Berechnung).
- `Options.h`: neues Feld `std::optional<FileEncodingSpec> encoding`.
- `ParamDispatch.h`/`.cpp`: neuer `ParamKind::Encoding`, Kurzform `-e`, Langform `--encoding`.
- `main.cpp`: Encoding wird früh aufgelöst und auf Konsole ausgegeben (`Encoding: ...`); `GenerateToTargetSize()` schreibt BOM nur bei Neuerzeugung, rechnet `--size`-Ziel jetzt korrekt in Bytes je nach Encoding-Multiplikator; `AppendLoop()` und der "leading line break before append"-Pfad kodieren ebenfalls über `EncodeText()` statt roher `ofstream <<`-Ausgabe. Kein BOM beim Append.
- `Console.cpp`: Hilfetext um `-e, --encoding`-Abschnitt ergänzt, Banner-Beschreibung angepasst ("configurable encoding" statt fest "ANSI (Windows-1252)").

**Build-Besonderheit (wichtig für Folgesitzungen):** `cmake`/`ninja` sind nicht direkt im PATH. Build funktioniert nur über:

```
cmd /c '"C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build build\default --target TestDataGenerator'
```

(über PowerShell-Tool, nicht Bash). Build-Ausgabe liegt in build/default/bin/TestDataGenerator.exe. Es gibt außerdem `build/release`, `build/x86-win7`, `build/x86-win7-release`.

**Verifikation:** Nach Implementierung erfolgreich gebaut und manuell getestet (Bash-Tool, `scratch/`-Verzeichnis als Scratch, danach aufgeräumt): Default-Encoding (Codepage 1252), UTF8+BOM, UTF16LE+BOM, UTF32BE — jeweils per `xxd` verifiziert (korrekte BOM-Bytes, korrekte Endianness, korrekte CRLF-Kodierung). Fehlerfälle getestet: `1252+bom` (abgelehnt), unbekannter Encoding-Name (abgelehnt). Regressionstest mit ursprünglichem `{text:10000-30000}`-Pattern nach den Änderungen erneut erfolgreich (keine Regression). Append-Modus wurde bewusst nicht automatisiert getestet (blockierende Warteschleife, hätte Terminal blockieren können) — Korrektheit dort nur per Code-Review sichergestellt (BOM wird nachweislich nur in `GenerateToTargetSize` geschrieben, nie in `AppendLoop`).

**Git-Status:** Änderungen committed auf `master` als Commit `ddd1efe` ("Add -e/--encoding output-encoding parameter to TestDataGenerator"), inkl. Co-Authored-By-Zeile für Claude Sonnet 5. Nur die 7 relevanten Quelldateien gestaged/committed (keine Build-Artefakte, kein Scratch). Kein Push durchgeführt (nicht angefragt).

**Offene Punkte / mögliche nächste Schritte:**

- Bug-Report zu `{text:10000-30000}` bleibt ungeklärt, falls Nutzer erneut darauf zurückkommt (evtl. genaue Repro-Kommandozeile und Anzeige-Tool erfragen).
- Kein Push zum Remote vorgenommen.
- docs/ToDo.md/docs/Decisions.md wurden bewusst NICHT für dieses Feature ergänzt (dort geht es um AVTail-Hauptanwendungs-Parameter, nicht um TestDataGenerator, dessen CLI selbst die Konfigurationsschicht ist — analog zum vorherigen `@`-Command-File-Feature, das ebenfalls nicht dort eingetragen wurde).
- Nutzer-Memory-Regel vorhanden: "Config-worthy parameters go in docs/ToDo.md" — für dieses Tool als nicht einschlägig bewertet (s.o.), sollte bei ähnlichen künftigen Anfragen wieder geprüft werden.