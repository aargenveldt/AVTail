# AVTail - Anzeige von Steuerzeichen

Dieses Dokument beschreibt, wie AVTail Steuerzeichen und unsichtbare Unicode-Zeichen im angezeigten Text sichtbar macht. Dazu kommen zwei zuschaltbare Markierungen: ein Pfeil für Tabs und Marker für Zeilenenden.

Bezug: [03] Text-Dekodierung, [05] Textanzeige-Steuerelement, [10] Text Highlighting, [11] Zeilen-Filterung, [12] GUI, [14] Konfigurationsdialog, [15] Export und Import von Konfigurationen, [16] Filteransicht - Spalten, [22] Find Text, [23] Hilfe, [A1] Konfigurationen für angezeigte Dateien

**Ausgangslage:** Logs enthalten mitunter Steuerzeichen, z.B. wenn Kommunikationsinhalte protokolliert werden und die Steuerzeichen Teil des Protokolls sind (STX/ETX, ESC-Sequenzen, NUL). Heute hängt es von der Schrift und dem gewählten Zeichensatz ab, was dafür angezeigt wird: ein Kästchen, ein Ersatzglyph oder nichts. Für eine Loganalyse ist das unbrauchbar.

**Vorbild:** Notepad++ zeigt Steuerzeichen als Kürzel (CR, LF, ESC, STX …) in heller Schrift auf einem dunklen Rechteck mit abgerundeten Ecken. Tabs bekommen einen Pfeil in ihrer Breite, Zeilenenden können als "CR LF" angezeigt und trotzdem ausgeführt werden.



## Begriffe

* **Steuerzeichen:** C0 (U+0000–U+001F), DEL (U+007F) und C1 (U+0080–U+009F). Der Tab (U+0009) wird gesondert behandelt (siehe "Tabs").
* **Unsichtbare Unicode-Zeichen:** Formatzeichen ohne eigenes Schriftbild, die die Darstellung beeinflussen oder Text unbemerkt verändern können, z.B. Bidi-Steuerzeichen, Zero-Width-Zeichen und ein BOM mitten im Text (vollständige Liste siehe unten).
* **Sonderzeichen:** Oberbegriff für Steuerzeichen und unsichtbare Unicode-Zeichen.
* **Kürzel:** der übliche Kurzname eines Sonderzeichens, z.B. `ESC`, `STX`, `NUL`, `RLO`, `ZWSP`.
* **Kürzel-Kästchen:** das Kürzel in kleinerer Schrift auf einem Rechteck mit abgerundeten Ecken, das anstelle des Zeichens gezeichnet wird.
* **Zeilenende-Marker:** Kürzel-Kästchen hinter dem letzten Zeichen einer Zeile, das zeigt, womit die Zeile in der Datei endete (`CR`, `LF` oder `CR LF`).



## Grundsatzentscheidungen

### Der Text bleibt unverändert

Wie beim Tab seit 1.2.0 ändert sich nur das **Messen und Zeichnen**, nicht der Zeilentext:

* Ein Sonderzeichen bleibt ein Zeichen im Text (bei Zeichen außerhalb der BMP: ein Ersatzpaar). Es erhält beim Messen die Breite seines Kästchens bzw. Ersatzzeichens und wird beim Zeichnen durch dieses ersetzt.
* Cursor, Markierung, Umbruch, Wortgrenzen und Rollbalken arbeiten damit ohne Sonderfälle weiter.
* Kopieren, Export ([18]), Find Text ([22]), Filter ([11]) und Highlighting-Regeln ([10]) sehen weiterhin die Originalzeichen. Eine Regel wie `\x1B\[[0-9;]*m` trifft also wie bisher, und ihr Format gilt auch für das Kästchen.
* Zeilenende-Marker sind kein Teil des Textes. Sie werden nur hinter der Zeile gezeichnet.

### Kein Rückgriff auf Unicode "Control Pictures"

Die Symbole U+2400–U+2421 (␀ ␁ ␂ …) werden nicht verwendet. Sie fehlen in vielen Schriften (auch in Konsolenschriften) und sind in normaler Textgröße kaum lesbar. Die Kürzel-Kästchen werden selbst gezeichnet und funktionieren mit jeder Schrift.

### Sonderzeichen werden neutralisiert

Ein als Kästchen gezeichnetes Bidi-Steuerzeichen wirkt nicht mehr auf die Darstellung. Die Zeile erscheint in logischer Reihenfolge. Das ist gewollt: Bidi-Zeichen können den angezeigten Text gegenüber dem tatsächlichen Inhalt verfälschen ("Trojan Source").



## Darstellungsmodi

Option `ControlChars`, Standard **Kürzel**:

| Modus | Darstellung |
|---|---|
| **Aus** | wie bisher, das Ergebnis hängt von Schrift und Zeichensatz ab |
| **Ersatzzeichen** | jedes Sonderzeichen erscheint als ein festes Zeichen in der Schrift seines Laufs, Standard `¿` |
| **Kürzel** (Standard) | jedes Sonderzeichen erscheint als Kürzel-Kästchen |

Der Tab-Pfeil und die Zeilenende-Marker sind davon **unabhängige, eigene Schalter** und standardmäßig **aus** (siehe unten). Sie werden auch im Modus "Aus" oder "Ersatzzeichen" als Pfeil bzw. Kürzel-Kästchen gezeichnet.

### Ersatzzeichen

* Option `ControlCharReplacement`, Standard `¿` (U+00BF, in allen gängigen Schriften vorhanden; U+FFFD fehlt in manchen).
* Genau ein Zeichen (ein Codepunkt). Nicht erlaubt: Steuerzeichen, unsichtbare Unicode-Zeichen, Leerzeichen. Die Prüfung erfolgt im Konfigurationsdialog und beim Import ([15]). Ein ungültiger Wert fällt auf den Standard zurück (mit Eintrag im Diagnose-Log [08]).
* Das Ersatzzeichen wird in Farbe und Schrift des Laufs gezeichnet, wie normaler Text.

### Kürzel-Kästchen

* **Form:** Rechteck mit abgerundeten Ecken (Radius etwa ein Viertel der Kästchenhöhe), links und rechts ein kleiner Innenabstand, zwischen zwei Kästchen ein Abstand von 1 px, damit aufeinanderfolgende Zeichen (`CR` `LF`) unterscheidbar bleiben.
* **Schrift:** die Schrift des Laufs in kleinerer Größe, Standard 75 % (Option `ControlBoxFontPercent`, Advanced, 50–100 %). Das Kästchen ist vertikal in der Zeile zentriert und nie höher als die Zeile. Die Schriften werden wie die Highlight-Schriften zwischengespeichert.
* **Farben:** Standard ist **invertiert**: Kästchenfarbe = Textfarbe des Laufs, Kürzel in der Hintergrundfarbe des Laufs. Damit bleibt das Kästchen in hervorgehobenen Läufen, in Markierungen und bei dunklem Hintergrund lesbar. Optional feste Farben (Advanced, siehe "Konfiguration").
* **Markierung, Fundstellen:** In einer markierten Zeile bzw. einem markierten Bereich gelten die Markierungsfarben, bei Fundstellen von Find Text ([22]) die Fundstellen-Farben, jeweils invertiert.
* **Auszeichnung:** Fett/kursiv des Laufs wird übernommen. Unterstreichen, Durchstreichen und Doppelt-Durchstreichen werden über das Kästchen hinweg gezogen, damit eine ausgezeichnete Strecke nicht unterbrochen wirkt. "Gesperrt" wirkt nicht im Kästchen.
* **Unbekannte Zeichen:** Ein Zeichen aus den Listen unten ohne eigenes Kürzel erscheint als `U+XXXX` (bzw. `U+XXXXX`).



## Erfasste Zeichen

### Steuerzeichen (immer erfasst, wenn der Modus nicht "Aus" ist)

| Bereich | Kürzel |
|---|---|
| U+0000–U+001F | NUL SOH STX ETX EOT ENQ ACK BEL BS *(HT: siehe Tabs)* LF VT FF CR SO SI DLE DC1 DC2 DC3 DC4 NAK SYN ETB CAN EM SUB ESC FS GS RS US |
| U+007F | DEL |
| U+0080–U+009F | PAD HOP BPH NBH IND NEL SSA ESA HTS HTJ VTS PLD PLU RI SS2 SS3 DCS PU1 PU2 STS CCH MW SPA EPA SOS SGCI SCI CSI ST OSC PM APC |

Hinweise:

* `CR` bzw. `LF` **im Zeileninhalt** treten auf, wenn der `LineEndingMode` sie nicht als Zeilenende wertet (z.B. ein einzelnes CR im Modus `Lf`, ein LF im Modus `Cr`). Sie werden wie jedes andere Steuerzeichen dargestellt, unabhängig vom Schalter für Zeilenende-Marker.
* C1-Zeichen entstehen nur bei Unicode-Kodierungen und Latin-1. In CP1252 sind die Bytes 0x80–0x9F druckbare Zeichen (€, „, … ) und bleiben unverändert.

### Unsichtbare Unicode-Zeichen (Schalter `ShowUnicodeFormatChars`, Standard an)

| Gruppe | Zeichen und Kürzel |
|---|---|
| Bidi | U+061C ALM, U+200E LRM, U+200F RLM, U+202A LRE, U+202B RLE, U+202C PDF, U+202D LRO, U+202E RLO, U+2066 LRI, U+2067 RLI, U+2068 FSI, U+2069 PDI |
| Zero Width | U+200B ZWSP, U+200C ZWNJ, U+200D ZWJ, U+2060 WJ, U+FEFF BOM (BOM mitten im Text; ein BOM am Dateianfang wird schon von der Dekodierung [03] entfernt) |
| Weitere Formatzeichen | U+00AD SHY, U+180E MVS, U+2061–U+2064 (`U+2061` … unsichtbare Rechenzeichen), U+FFF9–U+FFFB (Interlinear Annotation, `U+FFF9` …) |
| Trenner | U+2028 LS, U+2029 PS (AVTail trennt Zeilen nur an CR/LF, siehe [03]) |
| Tag-Zeichen | U+E0000–U+E007F, Kürzel `TAG` + das entsprechende ASCII-Zeichen, z.B. `TAG A`; U+E007F `TAG END` (können Text unsichtbar in andere Texte schmuggeln) |

Bewusst **nicht** erfasst:

* Variation Selectors (U+FE00–U+FE0F, U+E0100–U+E01EF): sie gehören zu sichtbaren Zeichen (z.B. Emoji) und würden diese zerreißen.
* Geschützte und besondere Leerzeichen (U+00A0, U+2000–U+200A, U+202F, U+205F, U+3000): sie sind als Leerraum sichtbar. Ihre Markierung ist ein Kandidat für später (docs/ToDo.md).
* Nicht zugewiesene Codepunkte und Private Use.

Die Zuordnung Zeichen → Kürzel steht in einer festen Tabelle im Code (keine Abhängigkeit von ICU oder `icu.dll`, damit es ab Windows 7 läuft).



## Tabs

* Die Breite bleibt wie bisher `TabWidth` Leerzeichen der Laufschrift (0–24, Standard 4, seit 1.2.0).
* **Tab-Pfeil** (Schalter `ShowTabArrows`, Standard **aus**): In der Breite des Tabs wird ein waagerechter Pfeil (→) gezeichnet, mit kleinem Abstand zu beiden Seiten, vertikal in der Mitte der Zeile, Linienstärke passend zur Schriftgröße.
* Farbe: Standard Orange (`TabArrowColor`, Advanced). In markierten Bereichen in der Markierungs-Textfarbe.
* Bei `TabWidth` = 0 wird kein Pfeil gezeichnet (der Tab ist dann unsichtbar wie bisher).
* Der Tab-Pfeil ist vom Modus `ControlChars` unabhängig. Im Modus "Ersatzzeichen" wird ein Tab **nicht** durch das Ersatzzeichen ersetzt.

### Echte Tabstopps (Phase 6, ergänzt am 2026-12-19)

Bis 1.7.0 ist ein Tab immer genau `TabWidth` Leerzeichen breit, egal wo er steht – tabgetrennte Spalten werden so nicht bündig. Neu kommt die Option `TabMode` hinzu:

| Wert | Wirkung |
|---|---|
| **Tabstopps** (`TabStops`, **Standard**) | Ein Tab reicht bis zum nächsten Tabstopp. Die Stopps liegen alle `TabWidth` × Leerzeichenbreite der Grundschrift (in Pixeln). |
| **Feste Breite** (`FixedWidth`) | wie bis 1.7.0: jeder Tab ist `TabWidth` Leerzeichen breit |

Festlegungen:

* **Bezugspunkt** ist der Anfang des Zeilentexts (hinter Gutter bzw. den Spalten der Filteransicht), auch beim Umbruch: Die Stopps laufen über Teilzeilen hinweg weiter, eine Folgezeile beginnt nicht mit neuen Stopps. So bleiben die Zeichenbreiten unabhängig vom Umbruch.
* **Raster in Pixeln** aus der Leerzeichenbreite der Grundschrift – auch in hervorgehobenen Läufen mit anderer Schrift und bei proportionalen Schriften bleiben die Spalten bündig.
* Steht ein Tab **genau auf einem Stopp**, reicht er bis zum nächsten (nie Breite 0).
* Bei `TabWidth` = 0 sind Tabs in beiden Modi unsichtbar (Breite 0).
* Die Zellen der Spaltenansicht ([16]) haben je Zelle eigene Stopps ab ihrem linken Rand.
* `TabMode` gilt programmweit (Seite "Display"), nicht je Konfigurationssatz oder Tab – wie `TabWidth`.



## Zeilenende-Marker

* Schalter `ShowLineEnds`, Standard **aus**.
* Hinter dem letzten Zeichen der Zeile erscheinen Kürzel-Kästchen für das Zeilenende, mit dem die Zeile **in der Datei** endete: `LF`, `CR` oder `CR` `LF` (zwei Kästchen). Der Zeilenumbruch selbst findet wie bisher statt.
* Darstellung als Kürzel-Kästchen in Schrift und Farben der Grundschrift der Zeile, unabhängig vom Modus `ControlChars` und vom Highlighting der Zeile. Eine G-Regel mit Ganzzeilen-Hintergrund ([10]) färbt auch den Bereich hinter den Markern.
* Keine Marker bekommen:

  * die noch wachsende letzte Zeile (Leftover, sie hat noch kein Zeilenende; sie zeigt weiterhin ihre Auslassungspunkte),
  * eine wegen `maxLineBytes` abgeschnittene Zeile ([07]),
  * Marker-Zeilen der Filteransicht (Lücke, fehlend).

* Die Marker sind **nicht markierbar und nicht kopierbar**. Der Cursor kann nicht hinter sie gesetzt werden. "Markieren bis Zeilenende" endet vor dem ersten Marker.
* Für die Breite der Zeile (waagerechter Rollbalken, längste Zeile) und den Umbruch zählen sie mit. Bei Umbruch können die Marker in eine Folge-Teilzeile wandern, ein Marker wird nie geteilt.
* Kodierungen mit mehreren Bytes je Codeunit (UTF-16 LE/BE, UTF-32) werden wie bisher erkannt ([03]); maßgeblich ist das erkannte Zeilenende, nicht die Bytefolge.

### Technische Voraussetzung

Heute schneidet der Zeilen-Scanner ([03], `TextDecoder.cpp`) das Zeilenende ab, `TextLine` enthält nur Offset und Inhalt. Neu:

* `TextLine` (und `TextLineView`) erhalten die **Art des Zeilenendes**: keins, LF, CR, CRLF. Der Scanner kennt sie an der Stelle, an der er die Zeile abschließt; der Aufwand ist ein Byte je Zeile.
* `TextViewBase::DisplayLine` übernimmt die Art in einem eigenen Feld.
* **Filteransicht:** Die Trefferliste speichert je Treffer nur Offset und Länge (gepackter `FilterHit`, [16]/Decisions #47). Für die Marker muss das Zeilenende beim Laden der Zeilen ermittelt werden, entweder durch Nachlesen von 1–2 Codeunits hinter der Zeile oder über zwei freie Bits im Record. Die Entscheidung fällt in Phase 3 (siehe "Umsetzungsphasen").



## Konfiguration

### Programmweit (Konfigurationsdialog [14], Seite "Display")

| Option | Control | Standard | Bereich | Wirkung |
|---|---|---|---|---|
| `ControlChars`: Darstellung von Steuerzeichen | Combobox | Kürzel | Aus / Ersatzzeichen / Kürzel | sofort |
| `ControlCharReplacement`: Ersatzzeichen | Textbox (1 Zeichen) | `¿` | siehe "Ersatzzeichen" | sofort |
| `ShowUnicodeFormatChars`: unsichtbare Unicode-Zeichen anzeigen | Checkbox | an | – | sofort |
| `ShowTabArrows`: Tabs mit Pfeil markieren | Checkbox | aus | – | sofort |
| `ShowLineEnds`: Zeilenenden anzeigen | Checkbox | aus | – | sofort (Filteransicht ab Phase 3) |
| `TabMode`: Tabs bis zum nächsten Tabstopp oder feste Breite (Phase 6) | Combobox | Tabstopps | Tabstopps / feste Breite | sofort |

`ControlCharReplacement` ist nur aktiv, wenn der Modus "Ersatzzeichen" gewählt ist. `ShowUnicodeFormatChars` ist im Modus "Aus" ausgegraut.

### Advanced (Seite "Advanced: Colors & Markers")

| Option | Standard | Bereich |
|---|---|---|
| `ControlBoxFontPercent`: Schriftgröße im Kürzel-Kästchen | 75 % | 50–100 % |
| `ControlBoxBackground`: Farbe des Kästchens | leer = Textfarbe des Laufs | Farbe |
| `ControlBoxForeground`: Farbe des Kürzels | leer = Hintergrundfarbe des Laufs | Farbe |
| `TabArrowColor`: Farbe des Tab-Pfeils | Orange (#FF8C00) | Farbe |

### Je Konfigurationssatz ([A1], Dialog der Konfigurationssätze, Seite "Display")

Analog zu Schrift, Größe, Farben und Kodierung kann ein Konfigurationssatz abweichend festlegen (je Einstellung eine Checkbox und das Steuerelement; nicht aktiviert = ausgegraut mit dem programmweiten Wert):

* Darstellung von Steuerzeichen (Modus)
* Ersatzzeichen
* unsichtbare Unicode-Zeichen anzeigen
* Tabs mit Pfeil markieren
* Zeilenenden anzeigen

Beim `[default]` Satz ist alles gesperrt, wie bei den übrigen Display-Einstellungen. `DisplayDefaults` (`ConfigSet.h`) erhält die neuen optionalen Felder; Export/Import ([15]), Zusammenführen (`ConfigMerge`) und die TOML-Datei werden entsprechend erweitert. Die Advanced-Optionen bleiben programmweit.

**Wirkung:** wie die übrigen Display-Einstellungen eines Satzes (beim Öffnen, beim Wechsel des Satzes und bei "Reset"), Änderungen an den programmweiten Werten sofort in allen Tabs, deren Satz den Wert nicht festlegt.

### Je Tab (Menü)

Im Menü **View** ein Untermenü **Special Characters** für den aktuellen Tab (Haupt- und Filteransicht gemeinsam):

* Optionsgruppe: **Off** / **Replacement Character** / **Abbreviations**
* Häkchen: **Unicode Format Characters**, **Tab Arrows**, **Line Endings**
* **Reset to Configuration** (übernimmt wieder die Werte aus Satz bzw. Programm)

Die Einstellung je Tab wird nicht gespeichert; ein neu geöffneter Tab startet mit den Werten aus Satz bzw. Programm. Für die Symbolleiste steht im Pool ([14] "Toolbar") ein Knopf **Special Characters** bereit, der zwischen "Abbreviations" und "Off" umschaltet (standardmäßig nicht in der Symbolleiste). Ein Standard-Tastenkürzel gibt es nicht.



## Leistung

* **Schneller Weg bleibt:** Eine Zeile ohne Sonderzeichen wird wie bisher in einem Stück gemessen und gezeichnet. Die Prüfung ist ein einzelner Durchlauf über die Zeichen (Vergleich auf < U+0020, U+007F–U+009F und die wenigen Unicode-Bereiche), das Ergebnis wird je `DisplayLine` zwischengespeichert wie Segmente und Höhe.
* Zeilen mit Sonderzeichen werden an diesen aufgeteilt; normale Stücke zeichnet weiterhin `ExtTextOutW`, Kästchen werden mit `RoundRect` und Text gezeichnet.
* Sehr lange Zeilen mit vielen Sonderzeichen (z.B. Binärdaten) dürfen das Zeichnen nicht spürbar verlangsamen: gezeichnet und gemessen wird nur der sichtbare Ausschnitt, wie bisher in Stücken (Decisions #17).



## Umsetzungsphasen

1. **Sonderzeichen und Tab-Pfeil (Haupt- und Filteransicht):**

  * Klassifizierung und Kürzel-Tabelle als reine Logik ohne Win32 (`src/Common/SpecialChars.*`), mit Smoke-Tests
  * Verallgemeinerung von `TabbedTextOut()`/`TabbedTextWidth()` in `TextViewBase` zu einem Weg für alle Sonderzeichen (Messen je Zeichen, Zeichnen in Stücken, Kästchen, Ersatzzeichen, Pfeil)
  * Optionen programmweit und Advanced, Menü "View › Special Characters", Toolbar-Knopf
  * Hilfe (en/de), docs

2. **Konfigurationssatz:** die optionalen Felder in `DisplayDefaults`, Seite "Display" der Konfigurationssätze, Export/Import, Merge, Smoke-Tests

3. **Zeilenende-Marker in der Hauptansicht:**

  * Art des Zeilenendes in `TextLine`/`TextLineView` (Scanner, alle Kodierungen und `LineEndingMode`s) mit Smoke-Tests
  * Übernahme in `DisplayLine`, Zeichnen hinter der Zeile, Breite, Umbruch, Cursor und Markierung

4. **Zeilenende-Marker in der Filteransicht:** Ermittlung des Zeilenendes für Treffer (Nachlesen oder Bits im Record, Entscheidung mit Messung), Anzeige wie in Phase 3

5. **Spaltenzellen der Filteransicht ([16]):** Steuerzeichen in den Zellen der Spaltenansicht (heute `DrawTextW` mit Auslassungspunkten) in derselben Darstellung; Zeilenende-Marker gibt es in Zellen nicht

6. **Echte Tabstopps (ergänzt):** Option `TabMode` (siehe "Echte Tabstopps"); Messen und Zeichnen mit dem Startpunkt eines Teilstücks innerhalb der Zeile (`PieceWidth()`/`DrawPiece()`, `MeasureCharWidths()`, alle Zeichenwege, Teilzeilen, Fundstellen, Zeilenende-Marker, Spaltenzellen); Smoke-Test für die Stopp-Rechnung

Die Version steigt mit jeder abgeschlossenen Phase (neue Funktion: Minor), beginnend mit 1.3.0.



## Nicht Teil dieser Anforderung

* Markierung normaler Leerzeichen (Punkte) und besonderer Leerzeichen (siehe Kandidaten)
* Hex-Ansicht oder Anzeige von Bytes, die nicht dekodiert werden konnten (sie bleiben U+FFFD aus der Dekodierung [03])
* Eingabe von Steuerzeichen in Such- und Filterfeldern (dafür gibt es Regex-Escapes wie `\x1B`)
* Kopieren mit Kürzeln statt Originalzeichen
* Änderungen an Export ([18]) und Kopieren: es bleiben die Originalzeichen. Bekannte Einschränkung: Ein NUL im kopierten Text beendet den Text in vielen Zielanwendungen (`CF_UNICODETEXT`); das wird hier nicht geändert (Kandidat in docs/ToDo.md).



## Dokumentation und Tests

* docs/Decisions.md, neuer Eintrag: Text bleibt unverändert, nur Messen und Zeichnen; keine Control Pictures; Kürzel-Tabelle ohne ICU; invertierte Kästchenfarben; Art des Zeilenendes in `TextLine`; Neutralisierung von Bidi-Zeichen
* docs/Konfigurationsgruppen.md und docs/ToDo.md: neue Optionen; Kandidaten: Markierung besonderer Leerzeichen, Leerzeichen als Punkte, NUL beim Kopieren, Kopieren mit Kürzeln, `TabWidth` je Konfigurationssatz
* docs/Tastenbelegung.md: Menü "View › Special Characters" (ohne Taste) unter "Wo eingehängt"
* Hilfe (en/de, [23]): Thema zu Sonderzeichen in den Ansichten, Optionen auf "Display" und "Advanced", Konfigurationssätze, Kontexthilfe für Menü und Toolbar-Knopf; Laufzeitbild ([23]) eines Kürzel-Kästchens und des Tab-Pfeils mit dem Originalzeichencode
* Smoke-Tests:

  * Klassifizierung: jedes Zeichen der Tabellen, Grenzen der Bereiche, Ersatzpaare (Tag-Zeichen), Zeichen ohne Kürzel (`U+XXXX`), nicht erfasste Zeichen (Variation Selectors, NBSP)
  * Ersatzzeichen: Prüfung gültiger und ungültiger Werte
  * Scanner: Art des Zeilenendes für LF, CR, CRLF, Leftover und abgeschnittene Zeilen, in allen Kodierungen und `LineEndingMode`s, auch über Puffergrenzen hinweg (CR am Ende eines Puffers)
  * Konfiguration: Lesen, Schreiben, Export/Import und Merge der neuen Felder je Satz
  * Testdaten: der Testdatengenerator ([09]) bekommt eine Option für Zeilen mit Steuerzeichen, Bidi- und Zero-Width-Zeichen

* Manuelle Prüfungen:

  * alle drei Modi in Haupt- und Filteransicht, mit und ohne Umbruch
  * Kästchen in hervorgehobenen Läufen, in markierten Bereichen (mit und ohne Fokus), bei Fundstellen von Find Text, auf dunklem Hintergrund
  * Cursor- und Markierungsbewegung über Kästchen, Kopieren liefert Originalzeichen
  * Bidi-Zeilen (`RLO`) erscheinen in logischer Reihenfolge
  * Zeilenende-Marker mit CRLF-, LF- und CR-Dateien, gemischten Dateien und wachsender letzter Zeile
  * Abweichende Einstellungen eines Konfigurationssatzes, Wechsel des Satzes, Export/Import
  * Leistung mit einer großen Datei mit vielen Steuerzeichen je Zeile



## Nachtrag nach der Umsetzung

Umgesetzt in fünf Phasen auf dem Branch `feature/24-control-chars`, je Phase
ein Commit (Version 1.3.0 bis 1.7.0). Details in docs/Decisions.md §54.

**Wie geplant:**

* Modi Aus / Ersatzzeichen / Kürzel (Standard Kürzel), Unicode-Formatzeichen,
  Tab-Pfeil und Zeilenende-Marker als eigene Schalter; Advanced-Optionen für
  Schriftgröße und Farben der Kästchen sowie die Farbe des Tab-Pfeils.
* Text bleibt unverändert: Markieren, Kopieren, Suchen, Filtern und
  Highlighting sehen die Originalzeichen.
* Je Konfigurationssatz (Seite Display) und je Tab (View › Special
  Characters, Symbolleisten-Knopf "Special Characters", nicht in der
  Standardbelegung).

**Abweichungen und Ergänzungen:**

* **Keine abhängige Ausgrauung im Optionsdialog:** Der Dialog kennt keine
  Abhängigkeiten zwischen Optionen; "Ersatzzeichen" bleibt auch im Modus
  "Kürzel" bedienbar (wirkt dann nicht). Im View-Menü ist "Unicode Format
  Characters" im Modus "Off" ausgegraut.
* **Kein Zwischenspeicher je Zeile für die Sonderzeichen-Suche:** Statt
  zwischengespeicherter Positionen sucht eine schnelle Vorprüfung
  (`specialchars::FindFirst()`, bei Tab-only `wmemchr`) je Zeichnen bzw.
  Messen; Zeilen ohne Sonderzeichen bleiben bei einem einzigen
  GDI-Aufruf.
* **Zeilenende-Marker immer als Kästchen,** auch im Modus "Ersatzzeichen" –
  ein Ersatzzeichen sagte nichts über CR oder LF.
* **Im Edit-Modus einer Zeile** (Zeichen markieren) gibt es keinen
  Zeilenende-Marker.
* **Zeilenenden in der Filteransicht** ohne zusätzliches Feld je Treffer:
  `FilterLineReader` liest bis zu 8 Bytes hinter jeder Trefferzeile mit.
  Dabei behoben: eine leere Trefferzeile erschien als "[Zeile nicht
  lesbar]".
* **Quelltext bleibt ASCII:** Sonderzeichen in Literalen als `\u`-Escapes
  (MSVC liest die Quellen ohne `/utf-8`).

**Offen (manuell zu prüfen):**

* Leistung mit einer großen Datei mit vielen Steuerzeichen je Zeile
  (Scrollen, Umbruch, Filterlauf) – die Smoke-Tests decken nur Logik ab.
* Hochkontrast-Farbschema und dunkler Hintergrund eines
  Konfigurationssatzes.

**Phase 6 (echte Tabstopps, nachträglich ergänzt, 1.8.0):** wie unter
"Echte Tabstopps" festgelegt umgesetzt. Bei kleinem `TabWidth` (Standard 4)
werden nur Spalten bündig, deren Inhalte kürzer als der Stopp-Abstand sind –
wie in jedem Editor; für breite Spalten `TabWidth` erhöhen. Im
Edit-Modus einer Zeile gelten dieselben Stopps (Breiten aus
`MeasureCharWidths()`).
