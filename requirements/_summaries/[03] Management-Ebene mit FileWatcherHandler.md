# Management-Ebene mit FileWatcherHandler

### Zusammenfassung dieser Unterhaltung (für Weiterverwendung in neuem Chat)

**Projekt:** AVTail – C++/Win32-Tail-Tool für Textdateien (siehe docs/Decisions.md für die volle Architektur-Historie). Vor dieser Unterhaltung existierten bereits `FileWindow` (gleitendes Byte-Fenster), `FileWatchHandler` (Hintergrund-Thread-Polling darüber) und `avtail::log` (Diagnose-Logging).

#### Aufgabe

Implementierung der "Management-Ebene" oberhalb von `FileWatchHandler` – der Schicht, die für Clients (v.a. die künftige GUI) Infrastruktur bereitstellt: Rohbytes→Text, später Suche (Streaming) und Filterung (Gesamtdatei + ab Aktivierung fortlaufend).

#### Design-Diskussion (Punkt für Punkt, vor der Umsetzung)

Auf Wunsch des Nutzers zunächst nur **Rohdaten→Textdaten**, Suche/Filterung bewusst zurückgestellt. Geklärt wurden u.a.:

1. **BOM-Erkennung unabhängig vom Follow-Fenster** – eigener, synchroner Sondierungs-Read der ersten ~4 KB ab Datei-Offset 0 (da `FileWatchHandler`s Follow-Fenster bei großen Bestandsdateien nicht am Dateianfang beginnt).
2. **Überlappende/lückenhafte Rohdatenpuffer** – Offset-Buchführung statt naiver Konkatenation; bei manueller Positionierung werden führendes Fragment *und* Leftover-Rest verworfen (nur der gesicherte Teil dazwischen wird angezeigt); Sonderfall Dateianfang (`windowStart==0`) wird nie verworfen.
3. **CRLF-Sonderbehandlung:** `\r` vor auslösendem `\n` wird **immer** gestrippt, unabhängig vom Modus (Variante a, bestätigt).
4. **"Automodus" bei Zeilenenden** = Alias für "CR und LF triggern beide" (`CrAndLf`), keine echte Heuristik. CRLF-Paar erzeugt weder Leftover-`\r` noch Leerzeile (Tippfehler-Korrektur des Nutzers berücksichtigt).
5. **Interne Repräsentation:** immer `std::wstring` (UTF-16), **on-demand** dekodiert (nicht eager pro Zeile) – löst nebenbei das Problem, dass PCRE2-Byte-Offsets und UTF-16-Codeunit-Positionen nicht 1:1 identisch sind (Surrogatpaare). Byte↔UTF16-Mapping fürs Highlighting wird erst mit dem Such-Feature gebaut.
6. **Echte UTF-16/UTF-32-Unterstützung** (nicht nur erkennen-und-fallbacken) – bewusste Entscheidung des Nutzers. Folge: Zeilenende-Scan muss codeunit-bewusst sein (nicht byteweise), BOM-Präfix-Kollision (UTF-16LE-BOM ist Präfix der UTF-32LE-BOM) muss längste-Muster-zuerst geprüft werden.
7. **Reset-Verhalten:** `Rotated` **und** `TruncatedInPlace` lösen beide eine BOM-Neuerkennung aus (In-Place-Truncate wird wie Rotation behandelt, da manche Logger so rotieren), ohne BOM wird die vorherige Kodierung beibehalten (keine erneute Heuristik).
8. **Architektur:** `TextDecoder` (reine Rohbytes→Text-Logik, wiederverwendbar für einen künftigen Gesamtdatei-Scanner) getrennt von `FileViewManager` (dünne Verdrahtungsschicht `FileWatchHandler`+`TextDecoder`) – "Manager delegiert".
9. **Rotation-Folgen-Policy (vom Nutzer entschieden):** AVTail folgt einer Rotation standardmäßig automatisch, im Automatikmodus zwingend; nur bei aktiver manueller Inspektion soll dem Nutzer angeboten werden, die alte Datei stattdessen in einem neuen Tab zu öffnen (UI-Teil noch offen, in docs/Decisions.md §6 vermerkt).

#### Umsetzung

- **src/TextDecoder.h/.cpp** (neu): `Encoding`, `EncodingConfig` (Auto/Static, Fallback, Ansi-Codepage), `DetectEncoding()`/`RedetectEncodingOnRotation()`, `LineEndingMode`, `DecoderConfig`, `TextLine`, `DecodeLineText()` (Ersatzzeichen U+FFFD bei Fehlern), `DecodeWindowedLines()` (zustandslos, für manuelles Fenster), `StreamingTextDecoder` (zustandsbehaftet, `Feed()`/`PendingLeftover()`/`Reset()`, zweistufiges Leftover: Zeile + Codeunit, Overlap-/Gap-Rekonziliation).
- **src/FileViewManager.h/.cpp** (komplett neu gefasst): `LineChangeEvent` (inkrementell: nur neue Zeilen seit letztem Event + `pendingLeftover`, keine gehaltene Historie – passt zum künftigen Streaming-Suchmodell), `FileViewManager` mit `Start()/Stop()`, `DisplayLines()`, `RequestDisplayWindow()`/`ReleaseManualWindow()`, `SetEncodingOverride()`/`SetEncodingAuto()`/`CurrentEncoding()`. Laufzeit-Kodierungswechsel wird asynchron über eine Pending-Request-Queue auf `FileWatchHandler`s Hintergrund-Thread angewendet (Thread-Kontrakt: Callback feuert **immer** auf demselben Thread).
- **`CMakeLists.txt`**: beide neuen Dateien in `AVTail`- und `AVTailSmokeTests`-Targets aufgenommen.
- **Smoke-Tests** (src/SmokeTests.h/.cpp, src/SmokeTestMain.cpp, src/main.cpp): `RunTextDecoderSmokeTest`/`RunFileViewManagerSmokeTest`, 60+ Prüfungen (BOM-Erkennung inkl. Präfix-Kollision, Heuristik, alle Zeilenende-Modi, Nahtstellen über mehrere `Feed()`-Aufrufe inkl. UTF-16-Codeunit-Split, Overlap/Gap, Ersatzzeichen, End-zu-Ende inkl. Rotation mit neuer BOM). Ein Timing-Flake im Test wurde durch eine neue `WaitForKind()`-Hilfsfunktion behoben. Nur Logging verdrahtet, nichts in der echten App aktiviert (wie bei den Vorgänger-Schichten).
- **docs/Decisions.md**: neuer Abschnitt 12 mit vollständiger Begründung; §6/§11 "Noch offen"-Listen aktualisiert.
- **Build/Test-Verifikation:** erfolgreich gebaut und alle Smoke-Tests grün auf **beiden** Zielarchitekturen (`build/default` x64, `build/x86-win7-release` x86/Win7), mehrfach wiederholt ohne Flakiness.
- **Commit:** `c97caf3` "Add TextDecoder/FileViewManager: Rohbytes-zu-Text-Management-Ebene".

#### Offener Punkt (vom Assistenten eigenständig entschieden, nicht explizit vom Nutzer bestätigt)

Im Follow-Strom (Live-Tail) wird die allererste Zeile nach einem Reset **nicht** verworfen, selbst wenn sie ein Fragment sein könnte – anders als beim Display-Fenster. Falls der Nutzer das anders will: lokal begrenzte Änderung in `StreamingTextDecoder::Feed()`.

#### Danach: Git-Remote/Token

- Nutzer bat, ein GitHub-PAT im Git Credential Manager zu hinterlegen. **Abgelehnt** (Grundsatz: keine Credentials/API-Tokens selbst eintragen/speichern, auch nicht auf ausdrücklichen Wunsch).
- Stattdessen: `git remote add origin https://github.com/aargenveldt/AVTail.git` gesetzt (ohne Token in der URL). Nutzer wurde gebeten, `git push -u origin master` selbst auszuführen und sich dabei über den Credential-Manager-Prompt zu authentifizieren.
- Hinweis gegeben: Da das Token im Klartext im Chat gepostet wurde, sollte es sicherheitshalber nach Einrichtung rotiert/widerrufen werden.
- **Stand zu Sitzungsende:** Working Tree clean, `origin`-Remote gesetzt, Push noch nicht durchgeführt (lag beim Nutzer).

#### Wichtiger Hinweis für den neuen Chat

docs/ToDo.md enthält bereits Einträge bis "Abschnitt 17" (u.a. `ManualWindowPlanner`, `TextViewControl`, Zeilenlängen-Obergrenze, Speicherbedarf) – das sind Ergänzungen aus **späteren, hier nicht sichtbaren Sitzungen** nach dem in dieser Zusammenfassung beschriebenen Stand (Abschnitt 12). Der aktuelle Code-/Doku-Stand im Repo liegt also weiter vorn als das, was in dieser Unterhaltung besprochen wurde – vor Weiterarbeit lohnt ein Blick in docs/Decisions.md/docs/ToDo.md, um nicht auf einem veralteten Stand aufzusetzen.