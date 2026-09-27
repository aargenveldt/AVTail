# AVTail - Zeilen Filterung

Globale Rahmenbedingungen und Prämissen, die für das gesamte Projekt gelten, sind in [00] Prämissen.md zusammengefasst und werden hier nicht wiederholt. Das Feature bezieht seine Daten über die FileView-Managementebene ([04] FileView-Managementebene.md). Die Eigenschaften des Custom Controls zur Textanzeige sind in "[05] Textanzeige-Steuerelement.md" beschrieben. Das Highlighting bei der Ausgabe ist in "[10] AVTail - Text Highlighting.md" beschrieben.

## Beschreibung

Die Zeilen Filterung ist ein weiteres Hauptfeature der AVTail Anwendung. Bei der Zeilen Filterung werden Zeilen an Hand von Suchtexten (ohne Muster) oder regulären Ausdrücken als Treffer gewertet und in eine Ergebnismenge aufgenommen, die dann in einer gesonderten Ansicht zur Anzeige kommen sollen.

Diese gesonderte Ansicht verhält sich analog zur Hauptansicht, was dem automatischen Folgen bei eingehen weiterer Treffer bzw. der manuellen Anzeige eines abweichenden Bereichs in der Trefferliste angeht. Nur eben, dass diese Anzeige sich auf die Teilmenge der Filter Treffer bezieht anstatt auf das ursprgl. Textdokument als Ganzes.

Analog zum Highlighting kann der Filterung eine beliebig lange Liste von Suchtexten bzw. regulären Ausdrücken zugrunde liegen. Anders als beim Highlighting muss für einen Treffer bei der Filterung immer nur die erste Fundstelle (sowohl bezogen auf die Liste der Filterausdrücke als auch der möglichen Fundstellen innerhalb einer Zeile) berücksichtigt werden.

Liefert keiner der Filterausdrücke einen Treffer, dann ist die untersuchte Zeile nicht Bestandteil der Ergebnismenge.

Ist die Liste der Filterausdrücke leer, erfolgt keine Filterung.

Eine Filterung muss immer vom Client initiiert werden. Der Client kann die Filterung steuern (siehe unten).

Die Implementierung erfolgt in zwei Phasen:

1. Die Filterengine (mit der Verwaltung der Ergebnisliste)
2. Das Steuerelement für die Anzeige

## Filtermodi

Wenn der Benutzer die Zeilen Filterung startet, kann dies in den folgenden Modi geschehen:

* Current File

  Die aktuelle Datei wird vom Start bis zum aktuellen Ende eingelesen und zeilenweise bewertet. Bei einem Treffer an Hand der Filterliste geht die entsprechende Zeile in die Ergebnismenge ein.

  Das aktuelle Ende der Datei ist ein bewegliches Ziel: Es handelt sich nicht um das Dateiende bei Start des Filtervorgangs, sondern um das Dateiende bei dessen Abschluss. Relevant, wenn während der Filterung weitere Zeilen an die Textdatei angefügt werden.

* Tail

  Die Filterung bezieht sich nur auf Zeilen, die dem Textdokument ab dem Start des Filtervorgangs neu hinzugefügt werden. Bei einem Rollover (per rename oder in-place) dann ab Start der Datei. Die Filterung kann an Hand des Verfolgungspuffers erfolgen, der sowieso beständig dem Dateiende folgt.

* Hybrid: Current File + Tail

  Die Kombination der beiden zuvor genannten Modi. Dabei soll die Tail-Filterung sofort aktiv werden und Treffer liefern, während die "Current File" Suche parallel läuft.



## Bewertung der Filterausdrücke

Die Liste der Filterausdrücke kann beliebig lang sein - wird im Regelfall aber nur einen oder wenige Elemente umfassen. Die Bewertung folgt dem Listenindex. Nach dem ersten Fund wird die Bewertung abgebrochen.

## Verwaltung der Ergebnismenge

Für jeden Treffer sollen die folgenden Werte gespeichert werden:

* Offset der Zeile mit der Fundstelle 
* Länge der Zeile
* Indexnummer des Filterlisteneintrags, der den Treffer geliefert hat



Die Ergebnismenge soll nicht beliebig groß werden können. Formuliert der Benutzer ungeschickt und landet z.B. Treffer für jede Zeile im Quelldokument, kann der Speicherverbrauch bei sehr großen Textdateien enorm sein.

Deshalb soll die Maximalgröße der Ergebnismenge gedeckelt werden. Dies ist ein Konfigurationswert. Standardwert ist 8MiB.

Das führt dazu, dass die Ergebnismenge unvollständig sein kann - oder neue Einträge die frühesten Einträge verdrängen. Die Verwaltung des Speichers der Ergebnismenge soll deshalb in Pages erfolgen, so dass nicht bei Verdrängen eines einzelnen Eintrags Block-Copy Operationen über den gesamten Speicherberiech notwendig werden. Stattdessen: Ist die Maximalgröße erreicht und am Ende der Datei gibt es neue Treffer, dann wird die erste Page verworfen und am Ende eine neue Page angehängt, die dann mit den neuen Treffern befüllt wird. Die Größe einer Page ist eine Konfigurationsoption. Standardwert ist 100KiB.

Die Filteroperation verzeichnet in ihren Ergebnisdaten (zusätzlich zur Trefferliste), ob Alteinträge vom Anfang der Liste verdrängt wurden (in der Ergebnisliste fehlen Treffer vom Anfang der Datei) und/oder ob Treffer vom Ende der Datei fehlen könnten, weil die Maximalgröße des Ergebnispuffers erreicht ist.

Folgendes Regelwerk kommt zur Anwendung:

* Ist eine Tail Option aktiv (Modus Tail oder Modus Current File+Tail), dann erfolgt die Verdrängung immer am Anfang der Ergebnisliste.

  Im Modus Current File+Tail kann das dazu führen, das die Verdrängung bereits erfolgt, wenn der Filterprozess für die bestehende Datei noch läuft (und das aktuelle Ende noch nicht erreicht ist). In diesem Szenario darf eine Page über die Maximalgröße der Ergebnisliste hinaus genutzt werden - zumindest solange der "Current File" der Filteroperation noch läuft (beachte den folgenden Diskussionspunkt). Hier beachten, dass der "Current File" Teil der Suche bereits beim Erreichen des Endes der Datei bei Beginn der Filterung enden kann, weil die weiteren möglichenTreffer bereits durch die Tail Filterung erfasst wurden.

* Ist nur "Current File" gewählt, dann endet die Filteroperation bei der ersten Fundstelle, nachdem der maximale Speicherplatz für die Ergebnisliste ausgenutzt wurde. Wird dieser Treffer noch gelandet, dann wird im Ergebnis vermerkt, dass Treffer am Ende fehlen. Gibt es keinen weiteren Treffer mehr bis zum aktuellen Ende der Datei, dann wurden zufällig alle vorhandenen Treffer gefunden und in die Ergebnismenge aufgenommen und der Vermerk unterbleibt.



### Diskussion: Page Verwaltung bei Current File+Tail an der Nahtstelle

Im Modus Current File+Tail (CF+T) werden während der CF Suchlauf im Gange ist parallel immer zwei Pages mit Suchergebnissen befüllt:

1. Eine Page mit den Ergebnissen der T Suche.

   Neue Pages für die T Suche werden an die jeweils letzte Page der T Suche angehängt.

2. Eine Page mit den jeweils aktuellen Fundstellen der CF Suche.

   Neue Pages für die CF Suche werden an die jeweils letzte Page der CF Suche angehängt - und erscheinen immer vor der ersten Page der T Suche.

Dabei muss als Sonderfall beachtet werden: Die Maximalgröße kann bereits erreicht werden, wenn der CF Filtervorgang noch läuft. Es werden dann CF Pages vom Anfang verdrängt (und der Merker hierfür wird gesetzt). In der Tat kann die Verdrängung auch erfolgen, weil der T Teil der Filterung fortgesetzt Treffer liefert. Im Extremfall liefert der T Teil der Filterung so viele Treffer, dass die Maximalgröße damit erreicht wird. In dem Fall kann eine laufende CF Filterung abgebrochen werden (es können keine Treffer hieraus mehr aufgezeichnet werden). Auf jeden Fall darf in diesem Szenario auf jeden Fall dann, wenn die CF Filterung noch läuft eine Page über die Maximalgröße hinaus belegt werden.



Wird das Ende der CF Suche erreicht, kann die letzte Page der CF Suche auch nur zum Teil gefüllt sein.

Zwei mögliche Ansätze:

1. Die Pages der T-Suche umkopieren, so dass keine Lücken entstehen

2. Die letzte CF Page teilgefüllt belassen

   * Es muss dann pro Page die Anzahl belegter Einträge erfasst werden

   oder

   * Leereinträge in einer Page müssen erkennbar sein und bei der Ausgabe ignoriert werden

     Vorschlag: Statt der (0-basierten) Indexnummer des Filterlisteneintrags, der den Treffer geliefert hat, wird die laufende (1-basierte) Nummer des Listeneintrags erfasst. Eine 0 bedeutet dann, dass dies kein gültiger Ergebniseintrag ist. Nicht benötigter Platz in einer Page kann dann durch Auffüllen mit 0-Bytes markiert werden.

Ich tendiere zu Option 2 - und würde in dem Fall die dauerhafte Nutzung einer Page über die Maximalgröße hinaus zulassen.



## Events während der Suche

* Während eine CF Suche folgt, soll der Fortschritt per Event gemeldet werden (analog zu den bisherigen Events der Management Ebene). Dabei soll der prozentuale Fortschritt angegeben werden (der 100% Bezug ändert sich dabei, wenn der Textdatei weitere Zeilen hinzugefügt werden).
* Das Ende einer CF Suche soll gesondert signalisiert werden
* Sobald Daten aus der Ergebnismenge verdrängt werden, soll ein Event erfolgt, so dass der Client eine Statusanzeige vorsehen kann.



## Steuerungsmöglichkeiten

* Der Client soll (nach Benutzervorgabe) einen CF Filtervorgang

  * starten

    Die Suche beginnt bei Position 0 (wie oben beschrieben)

  * pausieren

    Der CF Filtervorgang wird an der erreichten Position angehalten und kann dort fortgesetzt werden. Bei einem Rollover wird die aktuell erreichte Position auf 0 zurückgesetzt.

  * fortsetzen

    nur bei pausiertem Filtervorgang an der aktuell erreichten Position.

  * stoppen

    Der CF Filtervorgang wird angehalten - aber die Ergebnisliste wird nicht verworfen.

    Der Status muss vermerkt werden (z.B. als Sondereintrag in der Ergebnisliste [Nr. des Filterausdrucks, der den Treffer geliefert hat = -1]), damit eine Anzeige erfolgen kann.

    Der CF Filtervorgang kann nicht fortgesetzt - aber neu gestartet werden.

  können.

* Der Client soll (nach Benutzervorgabe) einen T Filtervorgang

  * starten

    Die Filterung beginnt ab dem aktuellen Ende der Datei.

  * pausieren

    Der t Filtervorgang wird ausgesetzt. 

  * fortsetzen

    nur bei pausiertem Filtervorgang an der aktuell Endposition wieder aufnehmen. Die Filterung erfasst den Datenbereich, der mglw. während der Pause geschrieben wurde, nicht neu. Die möglichen Filtertreffer während einer Pause gehen verloren.

  können

* Der Client soll (nach Benutzervorgabe) die Ergebnisliste ablöschen können

  Die komplette Ergebnisliste wird verworfen. 

  * Bei laufender T Filterung werden neue Fundstellen wieder am Ende einer neuen Ergebnisliste angefügt.
  * Bei laufender CF Filterung wird die Filterung ab der erreichten Position fortgesetzt (und bis zu ihrem Ende geführt) - aber es wird vermerkt, dass Einträge am Anfang der Liste fehlen.

  

Bei einem Start wird eine vorhandene Ergebnisliste verworfen.



## Anzeige

Die Anzeige der Filter Ergebnismenge soll in einem eigenständigen Control erfolgen. Dies kann eine Instanz des bisher verwendeten Anzeige Controls sein. Es soll hier insbesondere auch das Highlighting während der Ausgabe erfolgen.

Textquelle für die Anzeige ist aber keiner der bestehenden Puffer (für die Verfolgung des Dateiendes bzw. die manuelle Anzeige), sondern ein eigenständiger Puffer. Dieser speist sich aus der Ergebnisliste der Filterung. Zur Befüllung müssen die Textdaten an Hand der Angaben von Offsets und Zeilenlängen aus der Quelldatei gelesen werden (Optimierungspunkt: Direkt aufeinander folgende Zeilen in der Ergebnismenge in einem Vorgang einlesen).

Ist ein Tail-Modus für die Filterung aktiv, dann soll auch für die Ergebnisanzeige gewählt werden können, ob dem Ende [der Ergebnisliste] gefolgt wird oder nicht. Zudem soll der Benutzer wie in der Hauptansicht auch die Möglichkeit haben, nach Belieben in der Anzeige der Ergebnismenge zu navigieren (&rarr; doppelte Pufferhaltung während der manuellen Navigation).

Wird der Start der Ergebnisliste in der Anzeige erreicht und im Filterergebnis ist der Merker gesetzt, dass dort Daten verdrängt wurden, dann soll eine Anzeige erfolgen: Eine Zeile mit 20 Zeichen "Pfeil nach oben" Unicode Zeichen.

Analog dazu am Ende der Ergebnisliste, wenn das Filterergebnis signalisiert, dass nicht alle möglichen Filtertreffer in der Liste sind: Eine Zeile mit 20 Zeichen "Pfeil nach unten" Unicode Zeichen.

Wurde eine CF Filterung abgebrochen (gestoppt), dann wird bei dem entsprechenden Eintrag in der Ergebnisliste eine entsprechende Zeile in der Anzeige ausgegeben: 20 Zeichen "Pfeil nach oben" Unicode Zeichen.

### Diskussion: Eigenes Steuerelement für die Anzeige der Filterergebnisse (per Vererbung) - oder Ausbau des vorhandenen Custom Controls?

Ich tendiere zu einem eigenständigen Steuerelement, das von dem bisherigen Custom Control zur Textanzeige erbt...