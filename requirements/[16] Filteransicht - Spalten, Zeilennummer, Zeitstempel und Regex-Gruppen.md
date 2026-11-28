# AVTail - Filteransicht: Spalten, Zeilennummer, Zeitstempel und Regex-Gruppen

Die Filteransicht (Trefferansicht) zeigt zu jedem Treffer neben dem Fundtext optional weitere Informationen in Spalten an:

* die Zeilennummer des Treffers in der Datei
* den Zeitpunkt, zu dem "Filter Tail" den Treffer erkannt hat
* die Inhalte der Gruppen eines regulären Ausdrucks

Außerdem zeigt die linke Randspalte (Gutter) der Filteransicht die Nummer des Ausdrucks, der den Treffer geliefert hat.

Bezug: [11] Zeilen Filterung, [12] GUI (Phase 9 Filteransicht), [14] Konfigurationsmöglichkeiten, [15] Export und Import.



## Spalten

### Aufbau

* Die Filteransicht erhält einen Spaltenkopf.

* Reihenfolge der Spalten, von links nach rechts:

  | Spalte | optional | Inhalt |
  |---|---|---|
  | Zeile | ja | Zeilennummer des Treffers (siehe "Zeilennummer") |
  | Zeit | ja | Erkennungszeitpunkt bei "Filter Tail" (siehe "Zeitstempel") |
  | Gruppen | ja | je Gruppe eine Spalte (siehe "Regex-Gruppen") |
  | Fundtext | nein | die Trefferzeile wie bisher |

* Die Gruppen stehen bewusst vor dem Fundtext: Der Fundtext ist variabel und oft sehr lang. Spalten rechts davon wären nur über horizontales Scrollen erreichbar.

* Der Fundtext ist immer die letzte Spalte und darf beliebig lang sein. Horizontales Scrollen wirkt wie bisher. Der Spaltenkopf scrollt mit.

* Alle Spalten außer dem Fundtext sind in der Breite änderbar (Ziehen des Trenners im Spaltenkopf). Inhalte, die nicht in die Spalte passen, enden mit einer Ellipse (Ausnahme der Zeitstempel: Er wird rechtsbündig angezeigt und erhält eine Start-Ellipse). Ein Tooltip zeigt den vollständigen Inhalt.

  * Ein Doppelklick auf den Spaltentrenner bringt die Spalte auf optimal Breite - oder minimiert sie

    Optimal heißt: Der Inhalt kann gerade komplett angezeigt werden.

    Minimal heißt: Breite wie 3x Großbuchstabe W + Raum für eine End Ellipse

    * Ist die Spaltenbreite kleiner als optimal, wird sie auf die optimal Breite vergrößert
    * Ist die Spaltenbreite größer als optimal + 3 Pixel, verkleinert sich die Spalte auf optimal Breite.

    * Ist die Spaltenbreite optimal (bis optimal + 3 Pixel), wird die Spalte minimiert

* Breiten von Gruppenspalten werden über den Schlüssel der Spalte zugeordnet (Gruppenname bzw. "Nr.Gruppe"), nicht über ihre Position.

* Marker-Einträge (↑, ↓, Lücke) belegen weiterhin die ganze Zeile.



### Kontextmenü des Spaltenkopfs

* Rechtsklick auf den Spaltenkopf öffnet ein Kontextmenü:

  * je optionaler Spalte (Zeile, Zeit, Gruppen) ein Eintrag mit Haken zum Ein-/Ausblenden
  * "Nur Fundtext" als Toggle

* "Nur Fundtext" blendet alle optionalen Spalten aus, ohne die Spaltenauswahl zu verändern. Wird der Toggle wieder ausgeschaltet, erscheint die vorherige Auswahl. Damit lässt sich schnell zwischen beiden Ansichten wechseln.

* Bei aktivem "Nur Fundtext" sind die Einträge der einzelnen Spalten weiter sichtbar und änderbar. Die Änderung wirkt, sobald "Nur Fundtext" ausgeschaltet wird.

* "Nur Fundtext" erhält eine Taste. Vorschlag: Ctrl+L (derzeit frei). Wirksam bei Fokus in der Filteransicht bzw. im Kopf-/Eingabebereich.

* "Spalte Optimal" oder "Spalte minimiert" - abhängig von der aktuellen Breite (siehe Beschreibung zur Änderung der Spaltenbreite per Doppelklick im vorherigen Abschnitt).

* "Alle Spalten optimal"

  Bringt alle angezeigten optionalen Spalten auf optimale Breite.

* "Alle Spalten minimiert"

  Bringt alle angezeigten optionalen Spalten auf minimierte Breite.



### Kopieren

* Copy (Ctrl+C) aus der Filteransicht kopiert die sichtbaren Spalten, TAB-getrennt, je Treffer eine Zeile: z.B. "12345<TAB>2026-11-28 14:03:12<TAB>ERROR<TAB>Zeilentext".

  * Bei aktivem "Nur Fundtext" wird nur der Zeilentext kopiert (wie bisher).

  * Das Kontextmenü bekommt bei Anzeige optionaler Spalten die Zusatzoption "Nur Fundtext kopieren"

* Zusätzlich gibt es die Konfigurationsoption "Nur Zeilentext kopieren": Spalten werden angezeigt, kopiert wird aber nur der Zeilentext.

  Hintergrund: Mit den Gruppenspalten wird die Ansicht breiter, ohne dass jeder Benutzer die Spalten in der Zwischenablage haben will.

* Leere Zellen werden als leerer Wert kopiert, die TAB-Trenner bleiben erhalten, damit die Spalten in einer Tabellenkalkulation untereinander stehen.

* Eine noch relative Zeilennummer wird so kopiert, wie sie angezeigt wird ("+123").

* Copy with Highlighting (Ctrl+Shift+C) verhält sich entsprechend und gibt im HTML-Teil eine Tabelle aus.



## Zeilennummer

### Anzeige

* Die Zeilennummer ist 1-basiert, wie in der Hauptansicht (Goto Line).

* Überlange Zeilen, die an der Grenze `maxLineBytes` zerteilt werden, zählen als mehrere Zeilen - wie in der Anzeige. Eine Abweichung zur Zeilenzählung anderer Programme ist in diesem Fall hinzunehmen und wird dokumentiert.

* Ist die absolute Nummer bekannt, wird sie angezeigt. Ist nur der Abstand zur Startposition von "Filter Tail" bekannt, wird er mit "+" angezeigt (z.B. "+123"). Ist keine Nummer verfügbar, bleibt die Zelle leer.

* Die Zählung reicht bis 2^32 - 1 Zeilen. Darüber zeigt die Zelle ">4G" statt eines übergelaufenen Werts.



### Ermittlung

* Wird die Datei ab dem Anfang gefiltert (CF), ist die Zeilennummer jedes CF-Treffers bekannt.

* "Filter Tail" (T) beginnt an der Position S (Dateiende beim Start). T-Treffer werden mit ihrem Zeilenabstand zu S gespeichert.

* Der Store hält für den T-Bereich einen einzigen Basiswert (Zeilennummer bei S), der zunächst unbekannt ist. Sobald er bekannt ist, rechnet die Anzeige "Basis + Abstand". Gespeicherte Einträge werden dafür nicht umgeschrieben.

* Die Basis wird bekannt:

  * im Modus CF+T, sobald CF die Position S erreicht
  * durch den Zähldurchlauf (siehe unten)
  * nach einem Rollover: Die neue Datei beginnt bei Zeile 1, die Nummern sind ab dort sofort absolut.

* Wird die Datei verkürzt oder überschrieben (Größe schrumpft), ist die bisherige Basis ungültig. Das wird wie ein Rollover behandelt.

* Wird CF gestoppt oder abgebrochen (Marker -1, Ergebnisliste voll), bleibt die Basis ohne Zähldurchlauf unbekannt, und die T-Treffer behalten die relative Anzeige.



### Zähldurchlauf

* Ein eigener Durchlauf zählt nur die Zeilenenden von Dateianfang bis S, ohne zu filtern (keine Umwandlung nach UTF-16, kein Matching). Er liefert die Basis für den T-Bereich.

* Er wird gestartet, wenn die Basis nicht anderweitig bekannt wird: im reinen T-Modus und nach einem Stopp bzw. Abbruch von CF.

* Die Zeilenerkennung entspricht exakt der der Hauptansicht (Zeilenende-Modus, Kodierung, Zerteilung überlanger Zeilen).

* Der Durchlauf läuft im Hintergrund und ist abbrechbar. Er endet mit dem Filter, mit "Clear" und mit dem Schließen des Tabs.

* Konfigurationsoption: Zähldurchlauf ein/aus. Über den Standardwert wird nach einer Performance-Messung entschieden (große Datei, x64 und x86). Das Ergebnis der Messung wird in docs/Decisions.md festgehalten.



## Zeitstempel

* Der Zeitstempel ist der Zeitpunkt, zu dem "Filter Tail" den Treffer erkannt hat - nicht der Zeitpunkt, zu dem die Zeile geschrieben wurde. Seine Genauigkeit hängt am Überwachungs- bzw. Ereignistakt. 

  Auflösung: Zwei konfigurierbare Optionen

  * Auflösung in Sekunden
  * Auflösung in 100ms

  Hat Auswirkungen auf die Anzahl Ankereinträge (s.u.)

* CF-Treffer haben keinen Zeitstempel (leere Zelle).

* Gespeichert wird UTC, angezeigt wird Ortszeit. Damit bleiben lang laufende Filter über einen Wechsel der Sommerzeit korrekt.

* Anzeigeformat: Datum und Uhrzeit (z.B. "2026-11-28 14:03:12"). Konfigurationskandidat: Format (z.B. nur Uhrzeit).



## Speicherung im Ergebnisrecord

### Rahmen

* Ein Eintrag der Ergebnisliste (`FilterHit`) bleibt bei genau 16 Bytes. Die Umrechnung Maximalgröße → Trefferzahl ([11], Standard 8 MiB ≙ 524288 Treffer) bleibt damit unverändert gültig.

* Die neuen Werte werden durch engeres Packen der bisherigen Felder untergebracht:

  | Feld | bisher (Bit) | neu (Bit) | Grenze |
  |---|---|---|---|
  | fileOffset | 64 | 48 | 256 TiB |
  | lineLength | 32 | 24 | 16 MiB |
  | filterIndex | 16 | 8 | 127 Ausdrücke (0..126), negative Werte für Marker |
  | Zeilennummer (relativ zum Bereich) | - | 32 | 2^32 - 1 |
  | Zeit-Delta | - | 16 | siehe Anker-Marker |

* Folgen der Grenzen:

  * `maxLineBytes` (Standard 8 MiB) darf höchstens 16 MiB betragen. Die Konfiguration ([14]) und der Import ([15]) begrenzen den Wert entsprechend.

  * Eine Filtergruppe darf höchstens 127 Ausdrücke enthalten. Der Bearbeitungsdialog der Gruppe verhindert weitere Einträge. Der Import ([15]) prüft die Grenze und meldet eine Überschreitung verständlich. Ob die Gruppe dann abgelehnt oder gekürzt wird, wird bei der Umsetzung festgelegt.



### Anker-Marker für den Zeitstempel

* Das Zeit-Delta ist der Abstand entweder in Sekunden oder 100ms Schritten (je nach gewählter Konfigurationsoption; s.o.) zum letzten Anker (16 Bit: gut 18 Stunden bzw. 1,8h).

* Ein Anker ist ein neuer, nicht sichtbarer Marker-Typ (z.B. filterIndex = -3). Er trägt die volle Zeit (FILETIME, UTC) in den 64 Bit, die sonst Offset und Länge belegen.

* Ein Anker wird geschrieben:

  * vor dem ersten T-Treffer einer Page
  * wenn das Delta nicht mehr in 16 Bit passt

* Kosten: Ein zusätzlicher Eintrag (16 Bytes) je Page und je 18 (bzw. 1,8) Stunden ohne Treffer.

* Anker sind unsichtbar: Sie zählen nicht in der Trefferzahl, belegen keine Zeile der Ansicht und dürfen Indizes, `CopyWindow` und die Navigation nicht verschieben. Bei der Verdrängung einer Page verschwinden ihre Anker mit.



## Regex-Gruppen

### Ermittlung

* Gruppeninhalte werden nicht gespeichert. Bei der Anzeige führt der Ausdruck, der den Treffer geliefert hat (`filterIndex`), für die sichtbaren Zeilen das Matching erneut aus und liefert die Gruppen. Der Zeilentext liegt dafür ohnehin vor (`FilterLineReader`). Die Ergebnisliste braucht dafür keinen Speicher.

* Ausgewertet wird der erste Treffer des Ausdrucks in der Zeile - derselbe, der für die Filterung zählte.

* Nur erfassende Gruppen werden angezeigt. Nicht erfassende Gruppen (`(?:...)`), Lookarounds, atomare Gruppen und Optionsgruppen erhalten von PCRE2 keine Nummer und erscheinen nicht.

* Branch-Reset-Gruppen (`(?|...)`) teilen sich Nummern - eine Nummer ergibt eine Spalte.

* Suchtext-Ausdrücke (kein Regex) liefern keine Gruppen. Bei "Invert match" gibt es keinen Treffer des Ausdrucks und damit keine Gruppen.



### Spalten

* Spaltenkopf:

  * benannte Gruppe: der Name der Gruppe
  * unbenannte Gruppe: "Nr.Gruppe", 1-basiert, z.B. "2.1" = Ausdruck 2, Gruppe 1

* Tooltip am Spaltenkopf: Ausdruck(e) und Gruppe.

* Gleichnamige Gruppen verschiedener Ausdrücke teilen sich eine Spalte. So kann der Benutzer die Ausdrücke einer Gruppe bewusst aufeinander abstimmen (z.B. "(?<level>...)" in mehreren Ausdrücken).

  * Da je Treffer genau ein Ausdruck zuständig ist (der erste zutreffende in Listenreihenfolge, [11]), gibt es in einer Zeile keine konkurrierenden Werte.
  * Doppelte Namen innerhalb eines Ausdrucks (`(?J)`): Es zählt die erste beteiligte Gruppe.

* Zellen bleiben leer, wenn ein anderer Ausdruck den Treffer geliefert hat oder die Gruppe nicht beteiligt war.

* Die Spalten werden beim Start des Filters aus den kompilierten Ausdrücken bestimmt und gelten für diesen Lauf. Ändert der Benutzer die Ausdrücke, ergibt der neue Lauf neue Spalten.

* Reihenfolge: in der Reihenfolge der Ausdrücke, innerhalb eines Ausdrucks nach Gruppennummer. Eine gemeinsame Spalte steht an der Position ihres ersten Auftretens.



### Umfang und Grenzen

* Konfigurationsoption Umfang:

  * alle Ausdrücke der Filtergruppe (Standard)
  * nur der Hauptausdruck (der erste Ausdruck der Gruppe)

* Höchstzahl der Gruppenspalten: konfigurierbar, Standard 6. Weitere Gruppen werden nicht angezeigt. Der Tooltip des Spaltenkopfs weist darauf hin, dass Gruppen ausgelassen wurden.

* Zählschritt zur Zeitbasis: 1s oder 100ms.



## Nummer des Ausdrucks im Gutter

* Die linke Randspalte der Filteransicht zeigt an Stelle des Kreises, der den Zeilenanfang markiert, die Nummer des Ausdrucks, der den Treffer geliefert hat (1-basiert).
  * Nummer in Boxrahmen mit abgerundeten Ecken.

  * Der Boxrahmen hat konstante Breite (siehe Bemerkung zu "Breite der Randspalte" weiter unten)

* Enthält der laufende Filter nur einen Ausdruck, bleibt es beim Kreis.

* Folgezeilen eines Umbruchs bleiben wie bisher leer - die Bedeutung "Zeilenanfang" bleibt erhalten.

* Die Breite der Randspalte richtet sich in der Filteransicht nach der Ziffernzahl der höchsten Ausdrucksnummer des laufenden Filters, mindestens aber `GutterWidthPx`.

* Die Nummer wird in der Farbe der Marker gezeichnet, in einer passend verkleinerten UI-Schrift, zentriert in der Box.

* Tooltip auf der Nummer: der vollständige Ausdruck.

* Ausblick (nicht Teil dieser Anforderung): Die Randspalte der Hauptansicht soll Zeilen markieren, die einen Filtertreffer erzeugt haben. Die nach Dateioffset sortierte Ergebnisliste erlaubt das per Binärsuche. Verdrängte oder fehlende Treffer sind dabei nicht bekannt und bleiben unmarkiert.



## Konfiguration

Neue Optionen für den Konfigurationsdialog ([14]) und den Export/Import ([15]):

* Spalte Zeile ein/aus, Spalte Zeit ein/aus, Gruppenspalten ein/aus
* Nur Fundtext (Toggle)
* Nur Zeilentext kopieren
* Zähldurchlauf ein/aus (Standard nach Messung)
* Gruppenspalten: Umfang (alle Ausdrücke / nur Hauptausdruck)
* Höchstzahl der Gruppenspalten (Standard 6)
* Zeitformat
* Spaltenbreiten zu Beginn: Minimal, Optimal oder Startwert in Pixel.
* Zählschritt zur Zeitbasis: 1s oder 100ms.

Die Optionen werden in docs/ToDo.md (Konfigurierbare Parameter) geführt.



## Dokumentation und Tests

* docs/Tastenbelegung.md: Taste für "Nur Fundtext", Kontextmenü des Spaltenkopfs, Ziehen der Spaltentrenner.

* docs/GUI-Baseline.md: Aufbau der Filteransicht mit Spaltenkopf und Randspalte.

* docs/Decisions.md: Packen des Ergebnisrecords und Anker-Marker, Ermittlung der Zeilennummer, Messung des Zähldurchlaufs.

* Smoke-Tests:

  * `FilterHit` packt und entpackt alle Felder an ihren Grenzen; `sizeof(FilterHit) == 16` bleibt.
  * Anker-Marker: unsichtbar für Trefferzahl, Indizes und `CopyWindow`; Delta-Überlauf erzeugt einen neuen Anker.
  * Zeilennummer: CF absolut; T relativ, nach Erreichen von S absolut; Rollover; zerteilte überlange Zeilen.
  * Zähldurchlauf liefert dieselbe Zeilenzahl wie die Hauptansicht (alle Zeilenende-Modi und Kodierungen).
  * Gruppen: benannte und unbenannte, gemeinsame Namen, `(?:...)`, `(?|...)`, Höchstzahl.
