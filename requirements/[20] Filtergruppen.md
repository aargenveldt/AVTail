# AVTail - Filtergruppen

Dieses Dokument beschreibt das Feature "Filtergruppen" sowie den Aufbau des zugehörigen Bearbeitungsdialogs. Ein Button zum Aufruf ist bereits vorgesehen (Stift rechts der Auswahl-/Eingabebox der Filteransicht, Ctrl+E). Er zeigt derzeit nur einen Hinweisdialog.

Bezug: [00] Prämissen, [11] Zeilen Filterung, [12] GUI (Phase 9 Filteransicht, Phase 11 Favoriten-Dialog), [13] Fast Open (Makros), [14] Konfigurationsmöglichkeiten, [15] Export und Import, [16] Filteransicht - Spalten, Zeilennummer, Zeitstempel und Regex-Gruppen, [18] Textexport der Filteransicht, [A1] Konfigurationen für angezeigte Dateien

**Hinweis zur Umsetzung:** Die Scoped group (siehe unten) erfordert einen Umbau der Filterung. Bisher wird jede Zeile für sich bewertet, ohne Zustand. Künftig führt die Filterung über Zeilen hinweg einen Zustand mit (offene Gruppen und ihre Trigger-Werte). Ob ein Fund ein Treffer ist, entscheidet sich zum Teil erst nachträglich. Die Abschnitte "Ablauf je Zeile", "Zurückhalten bis zur Entscheidung" und "Current File + Tail" beschreiben die Folgen.



## Begriffe

| Begriff | Bedeutung |
|---|---|
| Filtergruppe | Oberbegriff: ein oder mehrere Suchtexte/-ausdrücke (Elemente), die gemeinsam zur Filterung dienen |
| Element | ein Suchtext/-ausdruck einer Filtergruppe mit seinen Optionen (Regex/Text, Ignore case, Whole word, Invert match) und einer optionalen Beschreibung |
| List of expressions | Filtergruppe als einfache Liste: erstes zutreffendes Element gewinnt |
| Scoped group | Filtergruppe, die mit einem Trigger einen Bereich eröffnet, in dem gesucht wird, und ihn wieder schließt (bisher "algorithmische Suchgruppe") |
| Trigger | erstes Element einer Scoped group; eröffnet eine Gruppe |
| Terminator | optionales letztes Element einer Scoped group; schließt eine offene Gruppe (bisher "Suchabschluss") |
| allgemeine Elemente | die übrigen Elemente einer Scoped group; sie werden innerhalb einer offenen Gruppe gesucht |
| offene Gruppe | eine durch einen Trigger-Fund eröffnete Instanz einer Scoped group mit ihren eigenen Trigger-Werten |

Im UI werden die englischen Begriffe verwendet ("List of expressions", "Scoped group", "Trigger", "Terminator").



## Definition "Filtergruppe"

Eine "beliebige Anzahl Suchtexte/-ausdrücke" ist technisch auf 127 beschränkt (`filterIndex` mit 8 Bit, [16]).

Eine Filtergruppe fasst mehrere Elemente zusammen, die gemeinsam oder in Abhängigkeit voneinander zur Filterung herangezogen werden. Es gibt zwei Typen:

* List of expressions

  * Einzelner Suchtext/-ausdruck: Das ist die heutige Variante, wenn der Benutzer einen einzelnen Suchtext/-ausdruck in der Filteransicht eingibt oder auswählt und ausführt. Er ist der Spezialfall einer Liste mit nur einem Element und wird nicht gesondert angegeben.

  * Liste mit zwei oder mehr Elementen: Auf jede Zeile der Textdatei kommen die Elemente in Listenreihenfolge zur Anwendung, bis zum ersten Treffer (dann Abbruch der Suche) oder bis alle Elemente abgearbeitet sind (= kein Treffer). Die laufende Nummer des Elements, das den Treffer geliefert hat, wird im Ergebnis vermerkt und in der Ergebnisansicht angezeigt ([16]).

  In der Engine ist das bereits umgesetzt. Dem Benutzer fehlt bisher nur der Bearbeitungsdialog, um eine Liste anzulegen.

* Scoped group

  Siehe den folgenden Abschnitt.



### Festlegung: kein Multithreading innerhalb einer Zeile

Die Elemente einer Zeile werden nicht parallel ausgewertet. Begründung:

* Ein Abgleich auf einer typischen Logzeile dauert grob 0,1 - 2 µs. Die Übergabe an einen anderen Thread (Wecken, Kontextwechsel, Synchronisation) kostet mehrere µs. Pro Zeile wäre die Auswertung langsamer.
* "Erster Treffer gewinnt" ist sequentiell: Trifft ein späteres Element zuerst, muss trotzdem auf die früheren gewartet werden. Treffen frühe Elemente, war die Arbeit der übrigen umsonst.
* Filtergruppen haben meist nur 1 - 3 Elemente. PCRE2 braucht je Thread eigene Match-Daten (heute schon eine `CompiledFilterList` je Thread).
* Bei "Current File" liegt der Engpass eher beim Lesen und bei der Umwandlung nach UTF-16 als beim Abgleich.

Ausblick (docs/ToDo.md): Eine gröbere Aufteilung kann sich lohnen. Jeder Thread prüft ein Element über einen ganzen Leseblock (1 MiB, tausende Zeilen), danach wird je Zeile der kleinste Elementindex genommen. Das geht nur bei einer List of expressions (nicht bei einer Scoped group) und lohnt sich erst bei vielen oder teuren Ausdrücken. Vor einer Umsetzung wird gemessen.



## Scoped group

Eine Scoped group besteht aus Elementen mit verschiedenen Rollen:

* Trigger

  Ohne offene Gruppe wird nur nach dem Trigger gesucht. Erst ein Treffer eröffnet eine Gruppe. Innerhalb der offenen Gruppe wird dann nach den allgemeinen Elementen und dem Terminator gesucht.

  Ist der Trigger ein regulärer Ausdruck, kann er Gruppen definieren, deren Inhalte in den anderen Elementen verwendet werden (siehe "Werte aus dem Trigger in anderen Elementen").

* allgemeine Elemente

  Sie funktionieren innerhalb einer offenen Gruppe wie eine List of expressions. Für jede Zeile nach dem Trigger-Fund kommen sie in Listenreihenfolge zur Ausführung, bis ein Treffer erfolgt oder alle abgearbeitet sind (dann ist die Zeile für diese offene Gruppe kein Treffer).

* Terminator (optional)

  Trifft der Terminator, wird die offene Gruppe geschlossen. Danach wird für sie weder nach den allgemeinen Elementen noch nach dem Terminator gesucht.

  Der Terminator ist optional, weil sich nicht immer ein sinnvoller Terminator definieren lässt. Ohne Terminator endet eine offene Gruppe nur über die Höchstzahl an Zeilen (siehe "Failsafes"). Die Gruppe wirkt dann wie ein Fenster von n Zeilen nach dem Trigger.



### Aufbau und Rollen

* Die Rolle eines Elements ergibt sich aus seiner Position in der Liste:

  * das erste Element ist der Trigger
  * das letzte Element ist entweder der Terminator oder ein allgemeines Element (umschaltbar, siehe "Bearbeitungsdialog")
  * alle übrigen Elemente sind allgemeine Elemente

* Die Kennzeichnung "letztes Element ist Terminator" haftet an der Position, nicht am Element: Wird die Reihenfolge geändert, ist das Element Terminator, das danach zuletzt steht.

* Mindestform: Trigger + mindestens ein allgemeines Element (+ optional Terminator). Höchstzahl 127 Elemente insgesamt.

* "Invert match" ist für Trigger und Terminator nicht zulässig. Ein invertierter Trigger würde in fast jeder Zeile eine Gruppe eröffnen, ein invertierter Terminator sie sofort schließen. Für allgemeine Elemente bleibt "Invert match" erlaubt.

* Die Rolle ist aus `filterIndex` zusammen mit der Kennzeichnung "Terminator vorhanden" der Gruppe ableitbar: 0 = Trigger, letzter Index = Terminator (falls gekennzeichnet), dazwischen die allgemeinen Elemente. Das Format der Ergebnisliste ([16], `FilterHit` mit 16 Bytes) bleibt unverändert.

* Die laufende Nummer eines allgemeinen Elements ist 1-basiert und bezieht sich auf die Unterliste der allgemeinen Elemente (`filterIndex` - 1).



### Mehrere offene Gruppen

* Standardmäßig kann es gleichzeitig mehrere offene Gruppen geben. Der Trigger wird auch bei offenen Gruppen für jede Zeile weiter ausgeführt. Jeder weitere Treffer eröffnet eine weitere Gruppe mit eigenen Trigger-Werten.

  Zweck: z.B. mehrere gleichzeitig laufende Operationen, die je eine eigene ID oder Thread-ID tragen.

* Option "Only one open group at a time" (je Scoped group, Standard aus): Es gibt dann zu jedem Zeitpunkt keine oder genau eine offene Gruppe. Nach neuen Triggern wird erst wieder gesucht, wenn die offene Gruppe geschlossen oder abgebrochen wurde.



### Failsafes

* Höchstzahl Zeilen je offener Gruppe

  Werden nach einem Trigger so viele Zeilen für eine offene Gruppe bearbeitet, ohne dass sie geschlossen wurde, wird sie zwangsweise geschlossen (abgebrochen). Das verhindert, dass eröffnete Gruppen wegen eines Formulierungsfehlers nie geschlossen werden, die Zahl offener Gruppen immer weiter wächst und die Suche alle Systemressourcen belegt.

  Der Wert wird je Scoped group im Bearbeitungsdialog angegeben. Vorbelegung ist der Wert aus der Programmkonfiguration (Standard 1000).

* Höchstzahl gleichzeitig offener Gruppen

  Standard 20, Konfigurationsoption (programmweit). Wird darüber hinaus eine neue Gruppe eröffnet, wird die älteste offene Gruppe abgebrochen.

* Ein Abbruch erzeugt keinen Treffer (bereits bestätigte Funde der Gruppe bleiben Treffer, siehe "Wann ist ein Fund ein Treffer?").

* Ein Abbruch wird als Toast gemeldet (Konfigurationsoption, Standard "Ja") und auf INFO-Level geloggt.

  Damit es keine Toast-Flut gibt (z.B. bei "Current File" über eine große Datei), werden Abbrüche innerhalb des Event-Takts der Filterung ([11], derzeit 100 ms) zu einem Toast zusammengefasst: "n scoped groups aborted (max. lines / max. open groups reached)". Das Log enthält je Abbruch einen Eintrag mit Grund und Zeilenposition des Triggers.



### Ablauf je Zeile

Für jede Zeile werden alle offenen Gruppen ausgewertet. Der Zustand jeder Gruppe wird korrekt fortgeschrieben, auch wenn die Zeile für eine andere Gruppe schon ein Fund ist.

1. Für jede offene Gruppe (in der Reihenfolge ihrer Eröffnung):

   1. Terminator ausführen (falls vorhanden). Bei Treffer: Fund "Terminator" für diese Gruppe, Gruppe wird geschlossen. Weiter mit der nächsten offenen Gruppe.
   2. Prüfen, ob die Höchstzahl Zeilen erreicht ist. Wenn ja: Gruppe abbrechen. Weiter mit der nächsten offenen Gruppe.
   3. Allgemeine Elemente in Listenreihenfolge ausführen. Beim ersten Treffer: Fund "allgemeines Element n" für diese Gruppe, die Gruppe ist bestätigt (siehe unten).

2. Trigger ausführen, es sei denn, "Only one open group at a time" ist gewählt und es gibt eine offene Gruppe (nach Schritt 1). Bei Treffer: Fund "Trigger", eine neue Gruppe wird eröffnet. Sie wird für diese Zeile nicht mehr ausgewertet. Gegebenenfalls wird die älteste offene Gruppe abgebrochen (Höchstzahl offener Gruppen).

Abweichung zur ersten Fassung: Terminator und Höchstzahl werden vor dem Trigger geprüft. Damit wird bei "Only one open group at a time" ein Trigger in der Zeile erkannt, die die vorherige Gruppe schließt. Bei mehreren offenen Gruppen ändert die Reihenfolge nichts.

Die Terminator-Zeile wird für die geschlossene Gruppe nicht gegen die allgemeinen Elemente geprüft.



### Ein Fund je Zeile: Vorrang

Eine Zeile kann nur einen Eintrag in der Ergebnisliste erzeugen. Ist eine Zeile für mehrere offene Gruppen ein Fund (z.B. Terminator für Gruppe A, allgemeiner Treffer für Gruppe B und Trigger einer neuen Gruppe C), wird genau ein Fund gespeichert und angezeigt, nach Vorrang:

1. allgemeines Element (bei mehreren: das mit der kleinsten Nummer)
2. Terminator
3. Trigger

Für den Zustand der Gruppen zählen alle Funde. Wird z.B. die Gruppe C später bestätigt, erscheint ihre Trigger-Zeile nicht erneut. Sie steht bereits als Treffer von B in der Liste. Eine Zeile erscheint nie doppelt.



### Wann ist ein Fund ein Treffer?

* Eine offene Gruppe ist bestätigt, sobald mindestens eines ihrer allgemeinen Elemente einen Fund geliefert hat.
* Nur Funde bestätigter Gruppen sind Treffer: Trigger-Fund, alle Funde allgemeiner Elemente und der Terminator-Fund.
* Gruppen, die geschlossen oder abgebrochen werden, ohne bestätigt zu sein, liefern keinen Treffer. Ihr Trigger-Fund und ggf. ihr Terminator-Fund werden verworfen.
* Wird eine bestätigte Gruppe abgebrochen, bleiben ihre bisherigen Treffer erhalten. Es gibt dann keinen Terminator-Treffer.



### Zurückhalten bis zur Entscheidung

Ein Trigger-Fund wird erst nachträglich zum Treffer. Die Ergebnisliste ist nach Dateioffset sortiert und wird nur am Ende ergänzt (Page-Modell aus [11]). Deshalb gilt:

* Funde werden erst in die Ergebnisliste übernommen, wenn alle offenen Gruppen mit einem Trigger vor dieser Zeile entschieden sind (bestätigt, oder geschlossen bzw. abgebrochen ohne Bestätigung).

  Bestätigte Gruppen halten nicht zurück: Ihre weiteren Funde sind sofort Treffer. Es hält nur die älteste unentschiedene Gruppe zurück.

* Die Ergebnisliste bleibt sortiert und wird nur angehängt. Das Page-Modell, die Verdrängung und der 16-Byte-Record bleiben unverändert.

* Folge: In der Tail-Anzeige erscheinen Treffer ggf. verzögert, höchstens um die Höchstzahl Zeilen einer Gruppe. Dasselbe gilt für Spool und Textexport ([18]), die aus der Ergebnisliste gespeist werden.

* Der Zeitstempel ([16]) eines Treffers ist der Zeitpunkt der Erkennung der Zeile, nicht der Zeitpunkt der Übernahme in die Ergebnisliste.

* Der Rückhaltepuffer ist durch die Failsafes begrenzt (höchstens Höchstzahl offener Gruppen × Höchstzahl Zeilen Funde).

* Bei "Stop", "Clear" und Rollover werden zurückgehaltene Funde unentschiedener Gruppen verworfen.



### Current File + Tail

Der Gruppenzustand entsteht lückenlos in Dateireihenfolge. Heute laufen CF (eigener Worker) und Tail (Thread der FileView-Managementebene) parallel und überlappen an der Startposition S ([11]). Für Scoped groups gilt deshalb:

* Im Modus CF+T gibt es keine parallele Tail-Auswertung. CF arbeitet bis zum aktuellen Dateiende und geht dann nahtlos in die Tail-Filterung über (gleicher Zustand, gleiche offenen Gruppen).
* Tail-Treffer erscheinen dadurch erst, wenn CF aufgeholt hat.
* Zeilennummern ([16]): Durch den lückenlosen Lauf ist die Zeilennummer aller Treffer absolut. Ein Zähldurchlauf ist nicht nötig.
* Rollover und Verkürzung der Datei verwerfen alle offenen Gruppen samt zurückgehaltener Funde.
* "Pause" hält den Zustand an. "Fortsetzen" im reinen Tail-Modus setzt am aktuellen Dateiende fort ([11]): Dabei werden alle offenen Gruppen verworfen, weil die Zeilen der Pause fehlen.
* Für eine List of expressions bleibt das bisherige Verhalten (parallel) unverändert.



### Werte aus dem Trigger in anderen Elementen

Ist der Trigger ein regulärer Ausdruck, können dort Gruppen definiert werden. Auf ihren Inhalt können die allgemeinen Elemente und der Terminator Bezug nehmen.

* Syntax: die Makro-Syntax aus [13]

  * `{x:TRIGGER:n}` - Inhalt der n-ten Gruppe des Trigger-Ausdrucks
  * `{x:TRIGGER:name}` - Inhalt der benannten Gruppe `name`
  * `{x:T:...}` ist ein gleichwertiger Kurzname

  Beispiel:

  Trigger: ```Some (text|content) .* ID=(?<id>\d+)```

  Triggert z.B. auf ```"Some text foobar ID=123456 baz qux"```

  Allgemeines Element (Regex): ```{x:T:1} with ID={x:T:id}\b```

  Trifft dann auf ```"some prefix text with ID=123456 and some suffix text"```

  aber nicht auf ```"some prefix content with ID=123456 and some suffix text"``` oder ```"some prefix text with ID=99 and some suffix text"```

* Die eingesetzten Werte werden immer als Literal behandelt: In regulären Ausdrücken werden sie maskiert, in Suchtexten wörtlich eingesetzt. Wiederverwendung der Makroexpansion aus [13] (`PathMacros::Expand` mit Ziel Regex bzw. Plain).

* War eine referenzierte Gruppe im Trigger-Treffer nicht beteiligt, wird ein leerer Text eingesetzt.

* Verarbeitung: Beim Eröffnen einer Gruppe werden die referenzierenden Elemente mit den Werten dieser Gruppe expandiert und kompiliert. Sie gehören zu dieser offenen Gruppe. Elemente ohne Bezug werden einmal beim Filterstart kompiliert und von allen Gruppen geteilt. Der Aufwand ist durch die Höchstzahl offener Gruppen begrenzt.

* Prüfung beim Bearbeiten und vor dem Filterstart: Ein Bezug auf eine Gruppennummer oder einen Gruppennamen, den der Trigger nicht definiert, ist ein Fehler mit Position (wie unbekannte Makros in [13]). `{x:TRIGGER:...}` ist nur in allgemeinen Elementen und im Terminator einer Scoped group zulässig.

* Weitere Makros aus [13] (DATE, TIMESTAMP, TIMESTAMPUTC) sind in allen Filterausdrücken zulässig (auch in einer List of expressions). Sie werden einmal beim Start des Filters expandiert und gelten für den ganzen Lauf. Bei einem lang laufenden Tail über Mitternacht bleibt also das Datum des Starts. Das wird dokumentiert.



### Zweck

Nicht immer kann ein Suchtreffer allein anhand der Angaben in einer Textzeile ermittelt werden.

Mit Bezügen auf den Trigger-Fund können zugehörige Treffer eine Bedingung erfüllen müssen. Zum Beispiel gehören sie zur selben Operation, die durch einen Schlüsselwert in Logausgaben identifiziert wird. Oder sie wurden im selben Thread bearbeitet (bei Ausgabe einer Thread-ID in einem Log).



### Regex-Gruppenspalten ([16])

Gruppeninhalte werden bei der Anzeige durch erneutes Matching ermittelt ([16]). Die Trigger-Werte einer Gruppe werden nicht gespeichert. Deshalb gilt für Elemente mit `{x:TRIGGER:...}`:

* Für das erneute Matching bei der Anzeige wird jeder Bezug durch die nicht erfassende Wildcard `(?:.*?)` ersetzt. Die eigenen Gruppen des Elements werden so geliefert. Die Zeile ist als Treffer bereits gesichert.
* Die Gruppen des Triggers erscheinen nur in Trigger-Zeilen.
* Die Spalten werden wie in [16] über alle Elemente der Scoped group bestimmt. Die Option "nur der Hauptausdruck" bezieht sich auf den Trigger.



## Bearbeitungsdialog für Filtergruppen

Der Dialog orientiert sich am Favoriten-Dialog ([12] Phase 11):

* Oben die Typauswahl als Radiobuttons: "List of expressions" | "Scoped group".

  Ein Wechsel behält die Elemente. Die Rollen ergeben sich aus der Position. Beim Wechsel zu "List of expressions" wird bei Elementen mit `{x:TRIGGER:...}` oder einem Trigger/Terminator mit "Invert match" ein Hinweis angezeigt. Diese Angaben sind dort ungültig und müssen korrigiert werden.

* Darunter Name und Beschreibung: Sie beziehen sich auf die Filtergruppe insgesamt.

* Darunter die Elemente in einem Listenfeld, mit den Optionen des Elements in einer Spalte vor dem Suchtext/-ausdruck (wie in der Favoritenliste) und einer eigenen Beschreibung je Element.

* Darunter die Buttons zur Bearbeitung der Liste (Add, Update, Delete, Clear, Move up, Move down).

* Darunter die Steuerelemente zur Bearbeitung eines Elements: Eingabezeile mit Verlauf, Optionsauswahl, Beschreibung, Statuszeile der Syntaxprüfung (wie im Favoriten-Dialog), Makro-Eingabehilfe (siehe unten).

* Unten OK und Cancel.



### Zusätzlich bei einer Scoped group

* Pro Element erscheint die Rolle als Symbol (links in der Liste):

  * Trigger (erstes Element): grünes, nach unten weisendes Dreieck
  * Terminator (letztes Element, falls gekennzeichnet): rotes Quadrat
  * allgemeine Elemente: bei einem einzelnen allgemeinen Element ein blauer Kreis. Bei mehreren die 1-basierte laufende Nummer (bezogen auf die allgemeinen Elemente) in einem Rechteck mit blauem Hintergrund und abgerundeten Ecken.
  * Alle Symbole haben eine schwarze Haarlinie als Umriss. Farben wie im Gutter (Konfigurationsoptionen, siehe unten).

* Die allgemeinen Elemente erscheinen in der Liste nach rechts eingerückt.

* Terminator umschalten: Das Rollensymbol des letzten Elements (ab zwei Elementen) ist ein Umschalter zwischen "allgemeines Element" und "Terminator". Gleiche Funktion über das Kontextmenü der Liste und eine Taste (umgesetzt als Alt+K, da Alt+M bereits das Mnemonic von "Name" ist; docs/Decisions.md #50). Tooltip: "Last element: Terminator / general expression (click to toggle)".

  Die Kennzeichnung haftet an der Position (siehe "Aufbau und Rollen").

* Eingabe "Max. lines per open group": Vorbelegung mit dem Wert aus der Programmkonfiguration bzw. dem Standardwert 1000.

* Checkbox "Only one open group at a time" (Standard aus).

* Bei Trigger und Terminator ist "Invert match" gesperrt.

* Prüfung beim Verlassen mit OK: mindestens Trigger und ein allgemeines Element, höchstens 127 Elemente, alle Ausdrücke gültig, alle `{x:TRIGGER:...}`-Bezüge auflösbar. Bei einem Fehler bleibt der Dialog offen, das fehlerhafte Element wird ausgewählt und die Statuszeile zeigt den Grund.



### Makro-Eingabehilfe

Wie die Makrohilfe im Fast-Open-Dialog ([13], docs/Decisions.md §44): Combobox, Info-Button ("i" im Kreis, Tooltip und nicht modales Infofenster) und Insert-Button. Insert fügt an der Cursorposition der Eingabezeile ein.

Die Liste der Combobox ist zweigeteilt:

* oben (nur bei einer Scoped group und nur bei einem Element, das nicht der Trigger ist): je Gruppe des aktuellen Trigger-Ausdrucks ein Eintrag, der den Bezug einfügt. Benannte Gruppen als `{x:T:name}`, unbenannte als `{x:T:n}`. Anzeige z.B. "Trigger group 'id'" bzw. "Trigger group 2". Die Liste folgt dem aktuellen Stand des Triggers. Hat der Trigger keine Gruppen (oder ist er kein Regex), entfällt dieser Teil.
* nach einer Trennlinie: die übrigen Makros (DATE, TIMESTAMP, TIMESTAMPUTC) wie in Fast Open.

Tooltip bzw. Infofenster zeigen bei Trigger-Gruppen den Gruppenausdruck und, falls ermittelbar, ein Beispiel.



### Aufruf und Übernahme

* Filteransicht: Stift rechts der Auswahl-/Eingabebox bzw. Ctrl+E. Die aktuelle Auswahl bzw. Eingabe bestimmt den Inhalt des Dialogs: eine gewählte Filtergruppe, sonst der eingegebene Suchtext/-ausdruck als List of expressions mit einem Element.

  * OK übernimmt die Filtergruppe in die Eingabezeile. Sie wirkt beim nächsten Start des Filters und wird wie ein Einzelausdruck in den Verlauf aufgenommen, damit sie wieder auswählbar ist. Der Verlauf muss dafür Filtergruppen aufnehmen können (Persistenz und Export/Import [15]).
  * Checkbox "Save as favorite": legt zusätzlich einen Favoriten im aktuellen Konfigurationssatz an. Wurde der Dialog auf einem Favoriten geöffnet, heißt sie "Update favorite" und ändert den Favoriten. Bei einer Referenz ([12] Phase 14) gelten die dort beschriebenen Rückfragen.
  * Es gibt keinen Zwang, für jede Filtergruppe einen Favoriten anzulegen.

* Favoriten-Dialog und Seite "Favorites" des Dialogs für Konfigurationssätze: Beide verwenden dasselbe Steuerelement (`FavoritesEditor`). Ein Button "Edit group..." (Vorschlag mit Stiftsymbol, neben Update) öffnet den Dialog für den aktuellen Eintrag. OK übernimmt das Ergebnis in den Eintrag der Liste (wirksam mit OK/Apply des umgebenden Dialogs).

* Diese Anforderung löst die Festlegung aus [12] Phase 11 ab, nach der eine Gruppe im Favoriten-Dialog nur lesbar ist ("[x] " + erster Ausdruck, Ausdruck grau). Name und Beschreibung bleiben dort direkt editierbar, die Elemente werden über "Edit group..." bearbeitet.



## Anzeige von Filtergruppen

Gilt für die Favoritenliste und für die Auswahlliste der Eingabezeile in der Filteransicht (inkl. Verlauf):

* Eine Filtergruppe mit nur einem Element erscheint wie bisher mit ihrem Suchtext/-ausdruck und den Optionssymbolen.
* Eine List of expressions mit mehreren Elementen erhält das Gruppensymbol und wird mit Name und Beschreibung angezeigt, ohne Namen mit dem Suchtext/-ausdruck des ersten Elements.
* Eine Scoped group erhält ein Gruppensymbol mit Zusatz (Zahnrad) und wird ebenso angezeigt.
* Der Tooltip listet die Elemente mit Rolle und Optionen auf.
* Der Typ geht in die Erkennung doppelter Favoriten ein ([12] Phase 11: gleiche Elemente mit gleichen Optionen, künftig zusätzlich gleicher Typ, gleiche Terminator-Kennzeichnung und gleiche Gruppeneinstellungen).



## Darstellung von Suchtreffern im Gutter

Die Darstellung der Suchtreffer im Gutter der Filteransicht bleibt im Prinzip erhalten ([16]). Neu sind die Symbole je Rolle und eine konstante Gutterbreite.

* Alle Symbole im Gutter erhalten eine schwarze Haarlinie als Umriss.

* Treffer einer Filtergruppe mit nur einem Element: gefüllter Kreis in Blau (dasselbe Blau wie bei den allgemeinen Elementen einer Scoped group). Die Farbe ist eine Konfigurationsoption.

* Treffer einer List of expressions mit mehreren Elementen und Treffer allgemeiner Elemente einer Scoped group: 1-basierte laufende Nummer des Elements in einem liegenden Rechteck mit abgerundeten Ecken und blauer Füllung (Farbe wie oben). Bei einer Scoped group mit nur einem allgemeinen Element: blauer Kreis.

* Treffer durch den Trigger einer Scoped group: nach unten weisendes, grünes Dreieck. Die Farbe ist eine Konfigurationsoption.

* Treffer durch den Terminator einer Scoped group: rotes Quadrat. Die Farbe ist eine Konfigurationsoption.

* Trigger- und Terminator-Funde erscheinen nur als Treffer, wenn die Gruppe bestätigt wurde (siehe "Wann ist ein Fund ein Treffer?").

* Die Symbole werden immer am Start einer Zeile angezeigt (wie heute der Kreis; relevant bei Zeilenumbruch). Folgezeilen eines Umbruchs bleiben leer.

* Tooltip auf dem Symbol: Rolle und vollständiger Ausdruck des Elements (wie [16]).



### Konstante Breite und Höhe

Ziel ist eine ruhige Ansicht ohne seitliches Springen:

* Breite und Höhe des Gutters bzw. der Symbole sind konstant. Die Schriftgröße der Nummer ist es ebenfalls. Die Verbreiterung nach der Ziffernzahl der höchsten Elementnummer ([16]) entfällt.
* Die Nummer wird horizontal und vertikal zentriert ausgegeben. Reichen Breite oder Höhe nicht, wird sie abgeschnitten.
* Zweistellige Nummern sind ein Grenzfall. Wer sie braucht, stellt Breite und Höhe in der Konfiguration größer ein.



### Konfiguration des Gutters

Der Benutzer kann die Breite des Gutters und den Durchmesser des Zeilenstartkreises bereits konfigurieren. Künftig:

* Breite: Standardwert so, dass eine einstellige Nummer Platz hat, plus standardmäßig 3 Pixel Abstand links und rechts.

  Im Bezeichner das Wort "Gutter" statt "Bar at the left edge" verwenden. "Bar at the left edge" im Beschreibungstext nennen (als Erklärung für "Gutter"). Im Beschreibungstext erklären, warum die Standardbreite so gewählt ist.

* "Line start marker: diameter" gibt künftig die Höhe aller Symbole im Gutter an (neuer Bezeichner z.B. "Gutter: symbol height"). Standardwert so, dass die Nummer eines Treffers lesbar ist. Hinweis dazu im Beschreibungstext.

* "Line start marker: fill" wirkt nur noch in der Hauptansicht für Zeilen, die kein Treffer sind.

* Neue Farboptionen: Treffer/allgemeine Elemente (blau), Trigger (grün), Terminator (rot).

* Die Schrift der Nummer folgt der UI-Schrift, verkleinert passend zur Symbolhöhe.



### Hauptansicht (eigene Phase)

* In der Hauptansicht wird für eine Zeile, die Treffer des Filters dieses Tabs ist, das entsprechende Symbol angezeigt. Für alle anderen Zeilen bleibt es beim Zeilenstartsymbol (Kreis mit hellgrauer Füllung).
* Ermittlung per Binärsuche in der nach Dateioffset sortierten Ergebnisliste (vgl. Ausblick in [16]). Verdrängte, noch zurückgehaltene oder (bei pausiertem bzw. gestopptem Filter) fehlende Treffer sind nicht bekannt und bleiben unmarkiert.
* Ohne laufenden oder vorhandenen Filter ändert sich nichts.
* Gleiche Symbole, Farben und konstante Breite wie in der Filteransicht.



## Persistenz, Export und Import

* Je Filtergruppe zusätzlich: Typ (List of expressions / Scoped group), Kennzeichnung "letztes Element ist Terminator", Höchstzahl Zeilen je offener Gruppe, "Only one open group at a time".
* Gilt für Favoriten (Registry bzw. TOML-Konfigurationsdatei, je Konfigurationssatz), für den Verlauf (künftig mit Filtergruppen) und für Export/Import ([15]).
* Fehlen die neuen Werte (ältere Daten), gilt: List of expressions. Ein Import prüft die Regeln einer Scoped group (Mindestform, kein "Invert match" bei Trigger/Terminator, auflösbare Bezüge, höchstens 127 Elemente) und meldet Verstöße verständlich.



## Umsetzungsphasen (Vorschlag)

1. Datenmodell, Persistenz, Export/Import: neue Werte der Filtergruppe (`FilterGroup`), Verlauf mit Filtergruppen.
2. Umbau der Filterengine: zustandsbehaftete Auswertung (offene Gruppen, Vorrang, Bestätigung), Zurückhalten, CF+T nahtlos bei Scoped groups, Makros (`{x:TRIGGER:...}` und DATE etc.), Failsafes, Toast und Log, Gruppenspalten mit Platzhalter.
3. Bearbeitungsdialog inkl. Makro-Eingabehilfe und Aufrufwegen (Stift/Ctrl+E, "Edit group..." im `FavoritesEditor`).
4. Anzeige: Symbole in Auswahl- und Favoritenliste, Gutter der Filteransicht mit konstanter Breite, neue Konfigurationsoptionen.
5. Gutter der Hauptansicht.



## Konfiguration

Neue bzw. geänderte Optionen für den Konfigurationsdialog ([14]) und Export/Import ([15]):

* Höchstzahl Zeilen je offener Gruppe (Vorbelegung im Dialog, Standard 1000)
* Höchstzahl gleichzeitig offener Gruppen (Standard 20)
* Toast bei Abbruch einer offenen Gruppe (Standard "Ja")
* Farben der Gutter-Symbole: Treffer/allgemeine Elemente (blau), Trigger (grün), Terminator (rot)
* Gutter-Breite (neuer Standard, neuer Bezeichner) und Symbolhöhe (bisher Durchmesser des Zeilenstartkreises, neuer Standard)

Die Optionen werden in docs/ToDo.md (Konfigurierbare Parameter) geführt.



## Dokumentation und Tests

* docs/Tastenbelegung.md: Ctrl+E (Bearbeitungsdialog), Tasten im Bearbeitungsdialog (u.a. Umschalten Terminator).
* docs/GUI-Baseline.md: Bearbeitungsdialog, Gutter-Symbole.
* docs/Decisions.md: Vorrangregel, Zurückhalten bis zur Entscheidung, CF+T bei Scoped groups, Kompilieren je offener Gruppe, konstante Gutterbreite.
* Smoke-Tests:

  * List of expressions: erster Treffer gewinnt, Nummer im Ergebnis (wie bisher).
  * Scoped group: Bestätigung, Verwerfen unbestätigter Gruppen, Terminator optional, Terminator-Zeile ohne Prüfung der allgemeinen Elemente, "Only one open group at a time".
  * Mehrere offene Gruppen: Vorrangregel, keine doppelten Zeilen, Zustand aller Gruppen fortgeschrieben.
  * Zurückhalten: Ergebnisliste bleibt sortiert und wird nur angehängt.
  * Failsafes: Höchstzahl Zeilen, Höchstzahl offener Gruppen (älteste wird abgebrochen), zusammengefasster Toast.
  * Makros: Maskierung der Trigger-Werte (Regex-Sonderzeichen, Text), nicht beteiligte Gruppe, unbekannte Gruppe als Fehler, DATE beim Filterstart.
  * CF+T: nahtloser Übergang, Rollover und Verkürzung verwerfen offene Gruppen.
  * Gruppenspalten mit Platzhalter für Bezüge.
  * Persistenz und Import: neue Werte, ältere Daten ohne Typ, Regelverstöße beim Import.

## Nachtrag nach der Umsetzung

Rückmeldungen aus der Erprobung, umgesetzt (docs/Decisions.md #50, "Nachtrag"):

* Zeilenstartmarker der Hauptansicht: eigene Größe `LineMarkerDiameterPx`, Standard wieder 6 px; die Größe der Treffersymbole bleibt davon getrennt.
* Bearbeitungsdialog:

  * aus der Filteransicht nicht modal, höchstens einer, an seinen Tab gebunden (Titel mit dem Dateinamen), über dem Hauptfenster; Ctrl+E holt ihn nur nach vorn; das Schließen des Tabs schließt ihn ohne Übernahme. Aus dem Favoriten-Editor bleibt er modal.
  * OK ersetzt den Ausgangsstand im Verlauf; Gruppen gleichen Namens (ohne Groß-/Kleinschreibung) sind im Verlauf dieselbe Gruppe.
  * "New" (Ctrl+N): leert Name, Beschreibung und Elemente, setzt alle Einstellungen zurück (Typ List); Rückfrage, wenn der Dialog Inhalt hat.
  * "Save as new" (Alt+V): legt die Gruppe zusätzlich ab; ein vergebener Name erhält still einen Zähler ("Jobs (2)").
  * Umbenennen einer benannten Gruppe: Rückfrage "Rename group" / "Save as new group" / Cancel. Ist der neue Name vergeben: "Replace" (nicht bei Favoriten) / "Use "Name (n)"" / Cancel.

* Eingabezeile: Steht sie für eine Gruppe mit mehreren Ausdrücken bzw. eine Scoped group (gewählt oder als Vervollständigung), zeigt sie links deren Symbol; nach ESC verschwindet es, bis eine Vervollständigung wieder eine solche Gruppe trifft.
