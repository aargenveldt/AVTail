# AVTail - Optimierung der Filterengine

Dieses Dokument hält die Messungen zur Geschwindigkeit der Zeilenfilterung fest, die Schlüsse daraus und die Ansätze zur Optimierung. Anlass: Eine Suche über eine Logdatei mit 1,7 GiB dauerte im Release-Build ca. 39 s; ein anderes Tool (BareTail) hat dieselbe Suche in ca. 15 s abgeschlossen.

Bezug: [00] Prämissen, [03] Text-Dekodierung, [07] Robustheit bei Extremfällen und Ressourcengrenzen, [10] Text Highlighting, [11] Zeilen Filterung, [16] Filteransicht - Spalten, Zeilennummer, Zeitstempel und Regex-Gruppen, [20] Filtergruppen

**Grundsatz:** Die Optimierung ändert keine Ergebnisse. Jede Zeile, jeder Treffer, jede Zeilennummer und jeder Marker bleibt exakt so, wie ihn die heutige Engine liefert. Das gilt besonders für die Zeilengrenzen ([16]: "gleiche Zeilen wie die Hauptansicht"). Wo ein schneller Weg das nicht sicher garantieren kann, wird der heutige Weg genommen.



## Ausgangslage

### Vorbemerkung: Debug- und Release-Build

Eine erste Beobachtung ("Faktor 100 langsamer seit [20], wird mit fortschreitender Suche langsamer") ging auf einen Vergleich Debug- gegen Release-Build zurück. Messungen zur Geschwindigkeit werden deshalb nur mit Release-Builds gemacht.

| Build | master (vor [20]) | feature/20-filter-groups |
|---|---|---|
| Release | 4,16 s | 4,10 s |
| Debug | 23,3 s | 23,9 s |

Datei und Ausdruck wie im Abschnitt "Testdatei" unten, Modus Current File, gemessen über das Log ("Filter started" bis "Current-file search finished"). [20] hat die Geschwindigkeit bei einzelnen Ausdrücken nicht verändert. Im Modus Current File + Tail ergab sich 4,39 s. Ein Nachlassen mit fortschreitender Suche war bei keinem Lauf zu sehen. Der Debug-Build ist rund 5,7-mal langsamer.

### Heutiger Ablauf der CF-Suche je Block

Der CF-Worker (`LineFilterEngine::ProcessCurrentFileChunk`, Thread-Priorität "below normal") arbeitet je Block von 1 MiB (`kCurrentFileChunkBytes`):

1. `FileWindow::SetWindow` liest den Block synchron (`ReadFile`).
2. `StreamingTextDecoder::Feed` trennt die Zeilen und liefert `std::vector<TextLine>`. Jede `TextLine` besitzt eine eigene Kopie ihrer Bytes (`std::vector<std::byte>`).
3. Je Zeile erzeugt `DecodeForMatching` bzw. `DecodeLineText` einen neuen `std::wstring` (UTF-16).
4. `CompiledFilterList::FirstMatch` prüft die Ausdrücke in Listenreihenfolge (`CompiledMatcher::HasMatch`). Das läuft über `FindMatches`, das einen `std::vector<MatchSpan>` liefert.
5. Treffer werden als `FilterResultEntry` gesammelt (Offset, Länge, Elementindex, Zeilennummer) und unter dem Lock in die Ergebnisliste eingetragen.

Je Zeile gibt es also mindestens zwei Heap-Allokationen und zwei Kopien, unabhängig davon, ob die Zeile trifft.



## Messungen

### Methode

* Eigener Benchmark (temporär, nicht im Repository). Er verwendet die Klassen der Engine (`FileWindow`, `StreamingTextDecoder`, `DecodeLineText`, `CompiledMatcher`, `WordBoundaryClassifier`) mit denselben Blockgrößen wie die Engine. Die Zeit jedes Schritts wird einzeln gemessen.
* x64 Release-Build, Windows 11. Die Testdatei liegt im Dateicache (warme Messung). Das Lesen von der Platte ist also nicht enthalten; siehe den Abschnitt "Offene Messungen".
* Die Werte schwanken von Lauf zu Lauf um etwa ±15 %. Für die Schlüsse zählen die Größenordnungen.
* Der Benchmark erreicht für den heutigen Weg dieselbe Zeit wie die Engine selbst (4,0 - 4,8 s gegen 4,1 s im Log). Der Aufwand für Ergebnisliste, Events und Anzeige ist bei der CF-Suche also vernachlässigbar.

### Testdatei

* 367.335.290 Bytes (350 MiB), 3.000.000 Zeilen, im Mittel 122 Bytes je Zeile.
* UTF-8 (nur ASCII-Zeichen), Zeilenende CR/LF.
* Aufbau je Zeile: Zeitstempel, Level (jede 10. Zeile "ERROR", sonst "INFO"), Thread-Kennung, 12 zufällige Wörter, `id=<laufende Nummer>`.

### Stufen

| Stufe | Inhalt |
|---|---|
| S1 | Lesen + Zeilen trennen (`StreamingTextDecoder::Feed`, Kopie je Zeile) |
| S2 | S1 + UTF-16 je Zeile (`DecodeLineText`, neuer String je Zeile) |
| S3 | S2 + Suche (`CompiledMatcher::HasMatch`) - **der heutige Weg** |
| S4 | Untergrenze: Bytesuche (`memchr`/`memcmp`) über den ganzen Block, ohne Zeilen, ohne Dekodierung |
| S5 | Prototyp Ansatz 1: Zeilen per `memchr` als Ansicht auf den Block (ohne Kopie), Dekodierung in einen wiederverwendeten Puffer, dieselbe Suche wie S3 |
| S6 | Prototyp Ansätze 1 + 2: Byte-Vorfilter auf das Literal (Groß-/Kleinschreibung beachtet), Zeilen nur zählen; nur Kandidaten-Zeilen werden abgegrenzt, dekodiert und mit derselben Suche wie S3 geprüft |

### Ergebnisse (Zeiten in ms)

Aufteilung des heutigen Wegs (S3), Ausdruck `ERROR` als Regex, 300.000 Treffer:

| Schritt | Zeit | Anteil |
|---|---|---|
| Lesen (Datei im Cache) | 80 | 2 % |
| Zeilen trennen, Kopie je Zeile | 1.030 - 1.430 | 27 - 30 % |
| UTF-16 je Zeile | 1.820 - 2.240 | 46 - 49 % |
| Suche (PCRE2) | 590 - 720 | 15 - 16 % |
| **Summe** | **3.770 - 4.790** | |

Vergleich der Stufen über mehrere Ausdrücke:

| Ausdruck | Treffer | S3 heute | S4 Untergrenze | S5 Ansatz 1 | S6 Ansätze 1+2 |
|---|---|---|---|---|---|
| `ERROR` (Regex) | 300.000 | 4.788 | 81 | 973 | 330 |
| `ERROR` (Text) | 300.000 | 4.337 | 81 | 848 | 312 |
| `NOTFOUND` (Regex, kein Treffer) | 0 | 4.752 | 118 | 938 | 247 |
| `id=` (Regex, jede Zeile) | 3.000.000 | 5.250 | 313 | 1.917 | 2.167 |
| `error` (Regex, Ignore case) | 300.000 | 4.279 | - | 1.187 | - |
| `error` (Text, Ignore case) | 300.000 | 4.817 | - | 1.818 | - |

S6 kennt im Prototyp keine Groß-/Kleinschreibungs-Faltung; die Zeilen mit Ignore case sind dort nicht aussagekräftig ("-").

### PCRE2-JIT

Die PCRE2-Bibliothek aus vcpkg enthält den JIT-Compiler (Feature `jit`). AVTail ruft `pcre2_jit_compile` aber nie auf, deshalb landet nur ein kleiner Rest davon im Programm (docs/ToDo.md, "Programmgröße": "JIT nur ein 1,6-KB-Stummel"). Messung mit JIT (`pcre2_jit_compile(..., PCRE2_JIT_COMPLETE)` nach dem Kompilieren), Anteil "Suche" aus S3 in ms:

| Ausdruck | Treffer | ohne JIT | mit JIT |
|---|---|---|---|
| `ERROR` | 300.000 | 610 | 613 |
| `error` (Ignore case) | 300.000 | 818 | 620 |
| `\d{2}:\d{2}\.\d{3}\s+ERROR` | 300.000 | 785 | 515 |
| `(?:alpha\|beta).*kappa\s+id=\d*7$` | 24.312 | 4.125 | 1.010 |

Bei S5 (Ansatz 1) fällt der letzte Ausdruck mit JIT von 4.544 auf 1.389 ms gesamt.

### Hochrechnung auf die gemeldete Datei

1,7 GiB sind etwa das 5-Fache der Testdatei. Nach S3 wären das warm rund 20 - 24 s; gemeldet wurden 39 s. Die Differenz liegt vermutlich beim Lesen von der Platte (synchron, ohne Überlappung mit der Auswertung) und an einer anderen Zeilenlänge (kürzere Zeilen bedeuten mehr Zeilen je MiB und damit mehr Aufwand je Byte). Das ist noch zu messen.



## Schlüsse

1. **Die Suche selbst ist nicht der Engpass.** Bei einfachen Ausdrücken entfallen nur 15 % der Zeit auf PCRE2. Rund 75 % kosten das Zerlegen in einzeln allokierte Zeilenkopien und die Umwandlung jeder Zeile nach UTF-16, auch bei Zeilen, die nicht treffen.
2. **Ansatz 1 (Allokationen vermeiden) bringt allein etwa Faktor 4 - 5**, ohne jede Änderung der Semantik (S3 → S5: 4,8 s → 1,0 s).
3. **Der Vorfilter (Ansatz 2) bringt bei seltenen Treffern weitere Faktor 3 - 4** (S5 → S6: 1,0 s → 0,25 - 0,33 s), insgesamt also etwa Faktor 15 - 19 gegenüber heute.
4. **Bei sehr vielen Treffern lohnt der Vorfilter nicht.** Trifft jede Zeile, ist S6 langsamer als S5. Der Vorfilter braucht deshalb eine Rückfallregel (siehe Ansatz 2).
5. **JIT lohnt sich für nicht triviale Regex.** Bei reinen Literalen bringt er nichts, weil PCRE2 diese ohnehin mit einer schnellen Suche nach dem ersten Zeichen abarbeitet. Bei Klassen, Quantoren und Alternativen ist er 1,5- bis 4-mal schneller. Nach Ansatz 1 wird die Suche zum größten Anteil, der Effekt von JIT wird also relativ größer.
6. **Text mit Ignore case ist teurer als Regex mit Ignore case** (Suche 1,4 s gegen 0,8 s). Ursache: `CompiledMatcher::FindMatches` faltet bei Ignore case jede Zeile komplett in einen neuen String (`FoldUpper(line)`). Ohne Ignore case wird die Zeile ebenfalls kopiert (`const std::wstring haystack = ... : line`).
7. **Das Lesen ist synchron.** `FileWindow::SetWindow` liest mit `ReadFile`, danach wird ausgewertet, danach wird der nächste Block gelesen. Bei kaltem Cache addieren sich Lese- und Rechenzeit, statt sich zu überlappen.



## Optimierungsansätze

### Ansatz 1: Keine Allokation und keine Kopie je Zeile

Ziel: Die Zeilen eines Blocks werden als Ansicht auf den Block verarbeitet. Dekodiert wird in einen Puffer, der über alle Zeilen hinweg wiederverwendet wird.

* **Zeilen als Ansicht:** Ein eigener Weg für die CF-Suche, etwa `StreamingTextDecoder::ScanLines(offset, data, length, visitor)`. Er ruft je vollständige Zeile einen Visitor mit Offset und Bytebereich auf (Zeiger + Länge in den Block). Nur die angefangene Zeile am Blockende wird wie heute zwischengespeichert. Die Logik der Zeilengrenzen (Zeilenende-Modi CR/LF, LF, CR; `contentStartOffset`; Ausrichtung bei UTF-16/32; `maxLineBytes` mit `isTruncated` [07]; CR am Blockende im Modus CR/LF) wird nicht neu geschrieben. Sie wird so aufgeteilt, dass `Feed` und `ScanLines` dieselbe Grenzfindung nutzen (`FindLineBoundaries`). Für Hauptansicht und Tail bleibt `Feed` mit `TextLine` unverändert.
* **Dekodieren in einen Puffer:** `DecodeBytesToWide(data, length, config, std::wstring& out)` als Überladung, die den Puffer des Aufrufers füllt (`resize` ohne neue Allokation, solange die Kapazität reicht). Für UTF-8 und ANSI kommt ein ASCII-Schnellweg hinzu: Bytes < 0x80 werden direkt übernommen. Ungültige Sequenzen werden wie heute behandelt (gleiche Ersatzzeichen); `MultiByteToWideChar` wird dafür nur genommen, wenn sein Ergebnis nachweislich gleich ist.
* **Suche ohne Rückgabe-Vektor:** `CompiledMatcher::HasMatch(const wchar_t* text, std::size_t length, ...)` ohne `std::vector<MatchSpan>`. Bei Text-Suche wird die Zeile nicht kopiert. Bei Ignore case wird zeichenweise gefaltet verglichen (bzw. in einen wiederverwendeten Puffer gefaltet), statt die ganze Zeile in einen neuen String zu falten. Alternativ wird ein Text-Ausdruck mit Ignore case intern als maskierter Regex mit `PCRE2_CASELESS` gesucht; die Faltung muss dann exakt der heutigen entsprechen (`FoldUpper`), sonst bleibt es beim eigenen Vergleich.
* **Gleiches Ergebnis wie heute:** `DecodeForMatching` hängt heute bei `isLeftover`/`isTruncated` keine Markierung an (Kopie ohne Flags). Der neue Weg dekodiert immer nur die Bytes.
* Erwartung nach Prototyp S5: Faktor 4 - 5 bei der CF-Suche.

Betroffen sind auch die Scoped group ([20], `ScopedGroupEvaluator::Feed` erhält heute einen `std::wstring`) und T. Bei T kommen die Zeilen schon als `TextLine` vom FileViewManager, dort entfällt nur die Dekodierung in einen neuen String. Die Datenmenge bei T ist klein, der Nutzen gering, aber der Weg wird derselbe.

### Ansatz 2: Byte-Vorfilter

Ziel: Bei ASCII-kompatiblen Kodierungen wird nicht jede Zeile dekodiert und geprüft. Ein Literal, das jeder Treffer enthalten muss, wird direkt in den Bytes des Blocks gesucht. Nur Zeilen mit einem Kandidaten werden abgegrenzt, dekodiert und mit dem unveränderten Matcher bestätigt. Der Matcher entscheidet also weiterhin; der Vorfilter schließt nur Zeilen aus, die sicher nicht treffen.

* **Kodierungen:** UTF-8 und ANSI (Codepage mit ASCII-Untermenge; das Literal wird in die Codepage kodiert und muss verlustfrei zurückkodierbar sein). Bei UTF-16 ist dasselbe Prinzip auf 16-Bit-Einheiten möglich (später; ohne Dekodierung, weil die Datei schon UTF-16 ist). UTF-32 und Big Endian: kein Vorfilter.
* **Literal bestimmen:**
  * Text ohne Ignore case: der Suchtext selbst (UTF-8- bzw. Codepage-kodiert). Whole word: dasselbe Literal; die Wortgrenze prüft der Matcher.
  * Text mit Ignore case: nur bei einem reinen ASCII-Suchtext; Suche ohne Beachtung der Groß-/Kleinschreibung auf Byte-Ebene (z.B. `memchr` auf beide Formen des seltensten Zeichens, danach Vergleich). Nicht-ASCII-Suchtext mit Ignore case: kein Vorfilter.
  * Regex: konservative Extraktion eines Pflicht-Literals aus der obersten Verkettung des Musters (keine Alternative auf oberster Ebene, kein Quantor mit Minimum 0 auf dem Literal, keine Inline-Optionen wie `(?i)`, keine Escapes mit Klassenbedeutung). Im Zweifel kein Vorfilter. Mit `PCRE2_CASELESS` gilt dieselbe Regel wie bei Text mit Ignore case. Gewählt wird das längste Pflicht-Literal.
* **Mehrere Ausdrücke (List of expressions):** Ein Vorfilter ist nur möglich, wenn jeder nicht invertierte Ausdruck ein Literal hat. Kandidat ist eine Zeile, in der eines der Literale vorkommt; bestätigt wird mit `FirstMatch` in Listenreihenfolge.
* **Invert match:** Zeilen ohne Kandidat treffen sicher. Sie brauchen weder Dekodierung noch Matcher, wohl aber Offset, Länge und Zeilennummer; die Zeilen werden also schnell abgegrenzt. Zeilen mit Kandidat bestätigt der Matcher.
* **Zeilennummern:** Für die Nummern ([16]) werden die Zeilenenden zwischen zwei Kandidaten nur gezählt. Das Zählen muss dieselben Zeilengrenzen ergeben wie die vollständige Zerlegung: Zeilenende-Modus, ein einzelnes CR im Modus CR/LF, überlange Zeilen (`maxLineBytes`). Wo das nicht billig garantiert ist (z.B. Modus "CR" oder eine überlange Zeile im Block), wird der Block vollständig zerlegt.
* **Rückfallregel:** Der Vorfilter wird je Block abgeschaltet, wenn die Kandidaten dicht liegen (Messung: trifft jede Zeile, ist er langsamer als Ansatz 1). Vorschlag: Liegt im vorigen Block mehr als jede 4. Zeile unter den Kandidaten, wird der nächste Block nach Ansatz 1 verarbeitet; danach wird erneut probiert. Den Schwellwert legt eine Messung fest.
* **Scoped group ([20]):** Zunächst kein Vorfilter. Jede Zeile zählt dort für "Max. lines per open group", und die Bezüge auf Trigger-Werte ändern die Ausdrücke je offener Gruppe. Eine spätere Erweiterung ist möglich: Zeilen ohne Kandidat für irgendein Element werden nur gezählt.
* Erwartung nach Prototyp S6: bei seltenen Treffern weitere Faktor 3 - 4 gegenüber Ansatz 1.

### Ansatz 3: PCRE2-JIT

* Nach `pcre2_compile` wird `pcre2_jit_compile(code, PCRE2_JIT_COMPLETE)` aufgerufen; `pcre2_match` nutzt den JIT-Code dann von selbst.
* Rückfall: Schlägt die JIT-Kompilierung fehl, wird interpretiert wie heute (einmal protokolliert). Liefert `pcre2_match` `PCRE2_ERROR_JIT_STACKLIMIT`, wird die Zeile ohne JIT erneut geprüft (`PCRE2_NO_JIT`); ggf. bekommt jeder Matcher einen eigenen, größeren JIT-Stack (`pcre2_jit_stack_create`).
* Kosten: Programmgröße (der JIT-Teil von PCRE2 wird dann gelinkt; zu messen, für x64 und x86) und etwas Speicher je kompiliertem Ausdruck. Zu prüfen bleibt die Kompatibilität mit dem Windows-7-Ziel (x86-win7); JIT braucht ausführbaren Speicher.
* Nutzen: 1,5- bis 4-mal schnellere Suche bei nicht trivialen Regex (Messung oben). Davon profitieren auch das Highlighting ([10]) und die Regex-Gruppenspalten ([16]), die denselben `CompiledMatcher` nutzen.

### Ansatz 4: Lesen und Auswerten überlappen

* Heute wird ein Block gelesen, dann ausgewertet, dann der nächste gelesen. Bei kaltem Cache stehen Platte und CPU abwechselnd still.
* Vorschlag: Doppelpuffer. Während Block n ausgewertet wird, liest ein asynchroner `ReadFile` (Overlapped) oder ein eigener Lese-Thread Block n+1. Dazu `FILE_FLAG_SEQUENTIAL_SCAN` für das CF-Handle und ggf. größere Blöcke (z.B. 4 MiB). Die Pause- und Stopp-Reaktionszeit bleibt dabei unter einem Block.
* Vorher messen: Anteil der Lesezeit bei kaltem Cache an einer großen Datei (siehe "Offene Messungen"). Lohnt sich vor allem, wenn nach den Ansätzen 1 und 2 die CPU schneller ist als die Platte. Dann ist die Plattengeschwindigkeit die erreichbare Grenze.

### Ansatz 5: Blockweise parallele Auswertung (Ausblick)

* Steht schon als Ausblick in [20] und docs/ToDo.md. Mehrere Threads werten je einen Block aus; die Ergebnisse werden in Dateireihenfolge zusammengeführt. Die Zeilennummern ergeben sich aus der Zeilenzahl je Block (Präfixsumme).
* Schwierig: Zeilen über Blockgrenzen, Reihenfolge beim Eintragen in die Ergebnisliste, Pause/Stopp mit exakter Position, Speicherbedarf. Für Scoped groups nicht möglich (Zustand über Zeilen).
* Erst sinnvoll, wenn nach den Ansätzen 1 - 4 die CPU der Engpass bleibt. Nach den Messungen ist dann eher die Platte die Grenze.



## Offene Messungen

* **Kalter Cache:** Die 1,7-GiB-Datei bzw. eine vergleichbar große Testdatei nach einem Neustart (oder mit einer Datei, die größer als der freie Arbeitsspeicher ist) heute und nach jedem Ansatz messen. Zum Vergleich die reine Lesezeit (z.B. Kopieren nach NUL) und BareTail mit derselben Suche.
* **Zeilenlänge:** Dateien mit kurzen (ca. 40 Bytes) und langen (ca. 1 KB) Zeilen, weil der Aufwand je Zeile dominiert.
* **Kodierungen:** UTF-16LE und ANSI zusätzlich zu UTF-8.
* **x86-Build:** Die Messungen oben sind x64. Der x86-Build (Windows-7-Ziel) wird zusätzlich gemessen, besonders mit JIT.
* **Programmgröße mit JIT** für x64 und x86.



## Umsetzungsphasen (Vorschlag)

1. **Benchmark und Gleichheitstests.**
   * Ein Benchmark-Werkzeug im Repository, als eigenes Konsolenprogramm oder als Option der Smoke-Tests. Es misst die Stufen wie oben an einer Datei aus dem TestDataGenerator ([09]).
   * Ein Gleichheitstest vergleicht für viele Dateien und Ausdrücke die Ergebnisliste des neuen Wegs Eintrag für Eintrag (Offset, Länge, Elementindex, Zeilennummer) mit dem heutigen Weg. Die Testfälle: Zeilenende-Modi, CR/LF über eine Blockgrenze, BOM bzw. `contentStartOffset`, überlange Zeilen, ungültiges UTF-8, eine angefangene letzte Zeile, leere Zeilen, Invert, Whole word, Ignore case, mehrere Ausdrücke, Nahtstelle CF+T.
   * Basiswerte (warm/kalt) festhalten.
2. **Ansatz 1** (Zeilen als Ansicht, Dekodierpuffer, Suche ohne Kopie) für CF, Scoped group und T.
3. **Ansatz 3** (JIT) mit Rückfall; Programmgröße und Windows 7 prüfen.
4. **Ansatz 2** (Vorfilter) mit Rückfallregel, zuerst für Text und Literal-Regex in UTF-8/ANSI.
5. **Ansatz 4** (Lesen überlappen), wenn die Messung bei kaltem Cache es rechtfertigt.
6. **Ansatz 5** nur nach erneuter Messung.

Nach jeder Phase werden die Messungen wiederholt und hier nachgetragen.



## Umsetzung und Messungen danach

Benchmark: `AVTailSmokeTests --bench-line-count <Datei>` misst den
Zähldurchlauf und die CF-Suche der Engine mit mehreren Ausdrücken. Datei:
367.001.662 Bytes (350 MiB), UTF-8, CR/LF, erzeugt mit dem
TestDataGenerator (`{timestamp} {llevel:E10,I90} [{thread:5}] {text:70-110} id={line}`).
x64 Release, warm, Zeiten in ms (Mittel aus drei Läufen).

| Ausdruck | Treffer | vorher | nach Ansatz 1 | nach Ansatz 2 |
|---|---|---|---|---|
| Zähldurchlauf | - | 1.270 | 215 | 220 |
| `no such text in the file` (Text, kein Treffer) | 0 | 3.480 | 545 | 300 |
| `ERROR` (Regex) | 25.308 | - | 940 | 427 |
| `error` (Text, Ignore case) | 282.232 | - | 1.455 | 645 |
| `\d{2}:\d{2}\.\d{3}\s+ERROR` (Regex) | 25.308 | - | 3.015 | 451 |

"-": mit dem alten Benchmark nicht gemessen. Nach Ansatz 1 bestimmte bei den
letzten drei Zeilen die Suche selbst die Zeit (Regex ohne JIT, Faltung bei
Ignore case); der Vorfilter erspart sie für die meisten Zeilen.

Schwellwert der Rückfallregel (Ansatz 2), Text-Ausdrücke unterschiedlicher
Dichte, Vorfilter immer an gegen aus (die dichten Läufe enden, wenn die
Ergebnisliste voll ist, bei denselben Zeilen):

| Ausdruck | Kandidatenzeilen | ohne Vorfilter | mit Vorfilter |
|---|---|---|---|
| ` INFO ` | 8,6 % | 590 | 465 |
| ` DEBUG ` | 14 % | 590 | 455 |
| ` TRACE ` | 29 % | 395 | 335 |
| ` VERBOSE ` | 47 % | 240 | 205 |
| ` TRACE ` und ` VERBOSE ` | 76 % | 187 | 223 |
| `id=` | 100 % | 124 | 200 |

Daraus: Rückfall, sobald mehr als jede zweite Zeile eines Blocks ein
Kandidat ist (statt der vorgeschlagenen jeden vierten); bleibt es dicht,
wird die Pause länger (bis 16 Blöcke).

Gleichheit: Smoke-Test `Filter equality` (siehe docs/Decisions.md #51).

Ansatz 3 (PCRE2-JIT), Regex-Ausdrücke, ohne JIT gegen mit JIT (Mittel aus
zwei Läufen; "mit Vorfilter" ist der Stand nach Ansatz 2, "ohne Vorfilter"
entspricht Wegen, in denen der Vorfilter nicht greift):

| Ausdruck | Treffer | mit Vorfilter, ohne JIT | mit Vorfilter, mit JIT | ohne Vorfilter, ohne JIT | ohne Vorfilter, mit JIT |
|---|---|---|---|---|---|
| `ERROR` | 25.308 | 428 | 438 | 975 | 912 |
| `ERROR.*session` | 2.467 | 484 | 476 | 1.095 | 930 |
| `\d{2}:\d{2}\.\d{3}\s+ERROR` | 25.308 | 454 | 440 | 2.880 | 1.096 |
| `connection.{0,40}socket` | 8.815 | 647 | 474 | 1.648 | 912 |
| `region \w+ socket` | 1.822 | 640 | 541 | 1.731 | 1.014 |
| `error.*session` (Ignore case) | 14.505 | 1.030 | 725 | 2.530 | 1.131 |
| `socket\|session` (kein Literal) | 488.743 | 1.490 | 1.190 | 1.498 | 1.076 |
| `\b\w{11,}\b` (kein Literal) | 470.760 | 13.130 | 4.080 | 12.940 | 4.130 |

Mit Vorfilter bringt JIT bei Ausdrücken aus festen Wörtern nichts (die
Suche läuft nur noch auf wenigen Zeilen), bei Wildcards und Ignore case
1,2- bis 1,4-mal, ohne Literal bis 3,2-mal. Programmgröße: x64 +208 KiB
(3.426.304 → 3.639.808 Bytes), x86 +160 KiB (3.096.576 → 3.260.928 Bytes).



## Konfiguration

Keine neuen Optionen für den Benutzer. Kandidaten nur für Diagnose bzw. Feinabstimmung (docs/ToDo.md):

* Vorfilter an/aus (zur Fehlersuche, falls ein Ergebnis abweicht).
* JIT an/aus (zur Fehlersuche bzw. bei Problemen mit ausführbarem Speicher).
* Blockgröße der CF-Suche (heute fest 1 MiB).



## Dokumentation und Tests

* docs/Decisions.md: neuer Abschnitt zu Ansicht statt Kopie, Vorfilter samt Rückfallregel und JIT samt Rückfall.
* README bzw. Build-Hinweise: Messungen nur mit dem Release-Build.
* Smoke-Tests: der Gleichheitstest aus Phase 1 bleibt dauerhaft Teil der Smoke-Tests (mit kleinen Dateien). Der Benchmark läuft nicht in den Smoke-Tests.
