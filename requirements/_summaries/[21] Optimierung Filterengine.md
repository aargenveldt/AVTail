# Optimierung der Filterengine ([21])

## Session Summary — AVTail (D:\dev\AVTail)

**Datum:** 06.12.2026. Eine Sitzung, einmal durch eine Kontext-Zusammenfassung fortgesetzt.

**Ausgangspunkt:** `requirements/[21] Optimierung Filterengine.md` enthielt die Analyse aus [20]:
- Rund 75 % der Zeit einer CF-Suche gingen in Zeilenkopien und neue UTF-16-Strings je Zeile, nicht in die Suche selbst.
- Vorgeschlagen waren fünf Ansätze: (1) keine Allokation und keine Kopie je Zeile, (2) Byte-Vorfilter, (3) PCRE2-JIT, (4) Lesen und Auswerten überlappen, (5) parallele Auswertung (Ausblick).

Grundsatz für alle Ansätze: dieselben Ergebnisse wie vorher (Zeilengrenzen, Treffer, Zeilennummern, Marker).

### Vorgehen

1. **Ansätze 1 und 2** auf dem Branch `feature/21-filter-engine-optimization`, je ein Commit. Der erste Commit enthielt auch `docs/ToDo.md` und das Dokument [21]. `[22] Find Text` blieb bewusst außen vor.
2. **Frage zum Cache:** Der Projektverantwortliche sah auf seiner 1,7-GiB-Datei, dass der erste Filterlauf etwa so schnell war wie ein vergleichbares Tool und jeder weitere Lauf 3- bis 5-mal schneller. Antwort: Das ist der Dateicache des Windows-Kernels (Cache Manager, Standby-Liste), nicht das Dateisystem. Kalt ist die Suche durch den Datenträger begrenzt (hier ca. 110–120 MiB/s), warm läuft sie mit ca. 1 GiB/s. Ansatz 4 hat deshalb wenig Potenzial.
3. **Frage zu Ansatz 3:** Wann hilft JIT, und lohnt es sich für typische Ausdrücke der Form „Text, x Zeichen überspringen, Text“? Erst wurde gemessen (vorübergehender Umbau, danach zurückgenommen), dann auf Wunsch umgesetzt.
4. **Merge** nach master.

### Umgesetzt

1. **Ansatz 1 – Ansicht statt Kopie** (`5db939d`):
   - `StreamingTextDecoder::ScanLines()` liefert Zeilen als Ansicht direkt auf den Block; zwischengespeichert wird nur die angefangene Zeile am Blockende.
   - Ein gemeinsamer Kern für die Zeilengrenzen (`ScanLineBoundaries`), bei Byte-Kodierungen per `memchr`.
   - `DecodeBytesToWide(..., out)` dekodiert in einen wiederverwendeten Puffer; ASCII-Abkürzungen für UTF-8 und ANSI.
   - `CompiledMatcher::HasMatch(text, length, ...)` sucht ohne Kopie und ohne Ergebnisvektor.
2. **Ansatz 2 – Byte-Vorfilter** (`b190bf9`):
   - `BytePrefilter`: Ein Literal, das jeder Treffer enthalten muss, wird in den Bytes des Blocks gesucht (Horspool ab drei Bytes, sonst `memchr`). Zeilen ohne Literal werden nur gezählt.
   - Nur wo sicher: CF-Suche einer List of expressions, UTF-8 oder ANSI mit Ein-Byte-Codepage, jeder Ausdruck mit Literal. Regex-Literale werden konservativ ermittelt.
   - Ignore case nur für ASCII-Zeichen, bei denen die Faltung kein anderes Zeichen einschließt (`CaseInsensitiveAsciiIsClosed`; z.B. „k“ und „s“ im Regex wegen Kelvin-Zeichen und langem s).
   - Rückfallregel gemessen: Ist mehr als jede zweite Zeile eines Blocks ein Kandidat, pausiert der Vorfilter 1, 2, 4 … höchstens 16 Blöcke.
3. **Ansatz 3 – PCRE2-JIT** (`e11bbdc`):
   - Ein Regex-Matcher wird nach 256 Suchaufrufen JIT-kompiliert (`kDefaultRegexJitThreshold`), nicht schon beim Kompilieren. Matcher, die nur wenige Zeilen sehen (je geöffnete Scoped group) oder nur nach ihren Gruppen gefragt werden, zahlen das JIT-Kompilieren nicht.
   - Rückfall: JIT-Kompilierung fehlgeschlagen → Interpreter (einmal als Info protokolliert); `PCRE2_ERROR_JIT_STACKLIMIT` → dieselbe Suche mit `PCRE2_NO_JIT`.
   - Programmgröße: x64 +208 KiB, x86 +160 KiB.
4. **Benchmark:** `AVTailSmokeTests --bench-line-count <Datei>` misst den Zähldurchlauf und die CF-Suche mit acht Ausdrücken.
5. **Doku:** `docs/Decisions.md` #51 (je Ansatz ein Abschnitt), Messtabellen in [21] unter „Umsetzung und Messungen danach“, Diagnose- und Feinabstimmungs-Kandidaten in `docs/ToDo.md`.

### Ergebnisse

350-MiB-Datei, warm, x64 Release, CF-Suche:

| Ausdruck | vorher | nach Ansatz 1 | nach Ansatz 2 | nach Ansatz 3 |
|---|---|---|---|---|
| Zähldurchlauf | 1,27 s | 0,22 s | 0,22 s | 0,22 s |
| Text, kein Treffer | 3,48 s | 0,55 s | 0,30 s | 0,32 s |
| Regex `ERROR` | – | 0,94 s | 0,43 s | 0,44 s |
| Text `error` (Ignore case) | – | 1,46 s | 0,64 s | 0,66 s |
| Regex `\d{2}:\d{2}\.\d{3}\s+ERROR` | – | 3,0 s | 0,45 s | 0,43 s |
| Regex `connection.{0,40}socket` | – | – | 0,65 s | 0,47 s |
| Regex `error.*session` (Ignore case) | – | – | 1,03 s | 0,71 s |
| Regex `\b\w{11,}\b` (kein Literal) | – | – | 13,1 s | 4,3 s |

Einschätzung zu JIT: Bei Ausdrücken aus festen Wörtern erledigt der Vorfilter fast alles, JIT bringt dort nichts. Es hilft bei Wildcards und Ignore case (1,2–1,4×), ohne Literal oder ohne Vorfilter deutlich (1,7–3,2×).

### Stolpersteine

- **Gesperrte EXE:** Lief AVTail beim Bauen, scheiterte der Link (LNK1104/LNK1168). Ausweg: nur `--target AVTailSmokeTests` bauen.
- **Backslashes und Escapes:** Python in Heredocs halbierte Backslashes und machte aus `\n` echte Zeilenumbrüche; das Write-Tool setzte `\u00e9` in echte Zeichen um. Testquellen bleiben ASCII (`Ch(code)`), Einfügungen über Dateien aus dem Scratchpad.
- **Leere Testdatei:** Ein fehlgeschlagenes ASCII-Encode nach dem Öffnen zum Schreiben hat eine Quelldatei auf 0 Bytes gekürzt; neu geschrieben.
- **Falsche Testerwartung:** „I“ mit Ignore case ist im Textmodus geschlossen (CharUpperBuffW bildet ı nicht auf I ab); ersetzt durch „k“ im Regex.
- **Messungen** nur mit Release-Builds (Debug ca. 5,7-mal langsamer). Läufe mit vielen Treffern enden, wenn die Ergebnisliste voll ist (518.400 Einträge).

### Geprüft

- **Smoke-Tests** auf x64 Release, x64 Debug und x86-win7-release: `ALL SMOKE TESTS PASSED`. Neu ist der dauerhafte Test `Filter equality`:
  - Referenzkopien der bisherigen Dekodierer und Zeilentrennung gegen den neuen Weg, `ScanLines()` gegen `Feed()`, `HasMatch()` gegen `FindMatches()`;
  - Regex-Literale, Byte-Suche gegen naive Suche, Faltungsprüfung;
  - CF-Suche der Engine gegen den bisherigen Weg für sieben Ausdruckslisten in UTF-8, UTF-16 LE und ANSI 1252;
  - JIT gegen Interpreter (30 Ausdrücke), Schwelle, Rückfall bei vollem JIT-Stack.
- **Von Hand** (Projektverantwortlicher, nach Ansatz 1 und 2): 1,7-GiB-Datei deutlich schneller, warm 3- bis 5-mal schneller als kalt.

### Offen / Folgearbeiten

- **Windows 7:** JIT auf einem echten Windows 7 (x86) noch nicht getestet; bei Problemen greift der Rückfall auf den Interpreter.
- **Ansatz 4** (Lesen und Auswerten überlappen) und **Ansatz 5** (parallele Auswertung): nicht umgesetzt; nach der Cache-Analyse wenig Potenzial bzw. erst nach Messung.
- **Kalt-Messung** mit leerem Dateicache steht noch aus.
- **Einstellungen** (nur Diagnose bzw. Feinabstimmung, `docs/ToDo.md`): Vorfilter an/aus, JIT an/aus und Schwelle, Blockgröße, Rückfallregel des Vorfilters.
