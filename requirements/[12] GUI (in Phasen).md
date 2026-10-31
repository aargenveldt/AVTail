# AVTail GUI

Globale Rahmenbedingungen und Prämissen, die für das gesamte Projekt gelten, sind in [00] Prämissen.md zusammengefasst und werden hier nicht wiederholt. Designentscheidungen sind in .\docs\Decisions.md dokumentiert.

Dieses Dokument beschreibt die Gestaltung der GUI und wird in Phasen aufgebaut, die jeweils einzeln implementiert werden.

Ausgangssituation ist, dass die Hauptanzeige der Textdatei inkl. Verfolgeransicht (Tail), die Filterung und deren Anzeige in einer eigenen Ansaicht sowie das Highlighting der abgezeigten Texte und Textzeilen implementiert ist.

## Phase 1 - Titelzeile, Hauptmenü und Anzeige in Tabs

In AVTail sollen auch mehrere Dateien simultan angezeigt und verfolgt werden können. Zur Anzeige einer Datei gehört jeweils die Hauptansicht mit der Darstellung des Textinhalts (und ggf. der Verfolgeransicht (Tail)) sowie die zugehörige Filteransicht.

Für jede Datei wird ein eigener Satz Filterbedingungen verwaltet. Ggf. kommen unterschiedliche Sätze von Regeln für das Highlighting zum Zuge (letzteres ist Bestandteil einer späteren Phase).

Die Anzeige der einzelnen Dateien erfolgt in Tabs. Der Benutzer kann frei zwischen den Tabs wechseln. Der jeweils vom Benutzer angewählte Tab ist der "aktive Tab". In allen Tabs werden bei aktivierter Verfolgeransicht (Tail) die Puffer aktuelle gehalten. Ebenso die Filterergebnisse, falls dort der Tail (T-) Modus aktiv ist. Ein laufender Filtervorgang im Current File (CF-) Modus wird ggf. ebenfalls im Hintergrund fortgesetzt bis zum Abschluss..

### Titelzeile

In der Titelzeile des Fensters wird das Icon der Anwendung, der Name "AVTail" und der Dateiname (ohne Pfadangabe) der Datei im jeweils aktiven Tab sowie deren aktuelle Größe angezeigt.

#### Inhalt der Titelzeile

```
[Icon] AVTail - TheNameOfTheFileInActiveTab.txt (80.3 MiB)
```

Die Angabe der Dateigröße wird live aktualisiert.

Die Dateigröße wird in der passenden Einheit (KiB, MiB, GiB) mit einer Nachkommastelle angezeigt.

#### Icon

Ein (vorläufiges) Icon für die Anwendung muss generiert werden: Das Icon zeigt ein stilisiertes Textdokument. Das Dokument weist oben eine Abrisskante auf. Ein oder zwei der stilisiert angezeigten Textzeilen sind farbig hervorgehoben. Vor der unteren Hälfte des Textdokuments wird ein nach unten weisender, blauer Pfeil angezeigt.

Das Textdokument ist freigestellt - die Pixel darum herum sind transparent.

### Hauptmenü

Das Hauptmenü der Anwendung wird klassisch unter der Titelzeile angezeigt. Es erhält zunächst zwei Menüpunkte.

#### File

Hier sind die Datei- und Programmoperationen zusammengefasst:

```
Open...
Open Recent Files >
---
Close
Close other
Close right
Close left
Close all
---
Exit
```

##### Open...

"Open..." zeigt einen Datei öffnen Dialog. Vorgebene Filter sind

```
*.txt|Textfiles
*.log|Logfiles
*.*|All Files
```

Der Filter "All Files" ist voreingestellt.

Der Open Dialog enthält eine Checkbox als Option: [X] Follow Tail.

Wenn angewählt, dann startet die Ansicht im Tail Modus. Wenn abgewählt, dann wird der Anfang der Datei angezeigt. Der Tail Modus startet nur, wenn die Datei so klein ist, dass sie auf der ersten Seite angezeigt werden kann.

Welche Option standardmäßig aktiv ist, ist eine Konfigurationseinstellung (bitte entsprechend vermerken). Wir starten mit "Follow Tail" ist standardmäßig aktiv.

Der Dialog ist modal - aber der Inhalt des Hauptfensters aktualisiert sich weiter.

##### Open Recent Files >

Bei Betätigung wird in einem Untermenü die Liste der letzten n geöffneten Dateien angeboten. Die zuletzt gelöffnete Datei an erster Stelle, die zuvor geöffnete Datei an zweiter usw.

Es werden nur Dateien angezeigt, die noch existieren.

Der Menüpunkt wird ausgegraut, wenn keine "Recent Files" in der Liste sind.

Die Anzahl n ist ein Konfigurationswert (entsprechend vermerken). Standardwert ist 15.

Dateien, die bereits in einem Tab angezeigt werden, erhalten links einen Haken. Die ersten zehn Einträge sind von 0-9 nummeriert und können durch Betätigung der korrespondierenden Zifferntaste (oder der entsprechenden Taste auf dem Nummerntastenblock) direkt angewählt werden.

Die Anzeige erfolgt mit vollständigem Pfad. Ist die Pfadangabe größer als x Zeichen, dann wird gekürzt:

* Der Anfang des Pfads soll sichtbar bleiben (mindesten die Laufwerksangabe oder die ersten fünf Zeichen eines Netzwerkpfads a la ```\\Hos...```).
* Der Dateiname soll möglichst vollständig lesbar bleiben
  * falls das nicht möglich ist, dann die ersten 10 Zeichen des Dateinamens und dann 10 Zeichen vor der Extension - dazwischen "..."
  * Die Pfadangabe vorher entsprechend kürzen - ggf. taucht dann 2x "..." im Pfad auf

x ist ein Konfigurationswert. Standardwert ist 50 Zeichen.

```
   0 LastOpenedFile.txt
 ✓ 1 SecondLastOpenedFile.txt
   2 PreviouslyOpenedFile.log
```

Die Datei "SecondLastOpenedFile.txt" ist aktuell noch in einem Tab geöffnet.

Die Liste der zuletzt geöffneten Dateien muss gespeichert werden. Der Speicherort wird eine Konfigurationsoption. Wir starten mit der Registry (CurrentMachine Schlüssel). Einen geeigneten Schlüssel dafür vorsehen. Firma/Entwickler ist "Aargenveldt", Applikationsname ist "AVTail". Schlüsselname offensichtlich "RecentFiles".

##### Close Operationen

Close schließt den aktuellen Tab. Der Tab rechts davon wird zum aktuellen Tab. Ist kein rechter Tab vorhanden, dann der Tab links. Wurde der letzte Tab geschlossen, dann gibt es offensichtlich keinen aktuellen Tab mehr

Close other schließt alle Tabs außer dem aktuellen.

Close right schließt alle Tabs rechts vom aktuellen.

Close left analog dazu alle Tabs links vom aktuellen.

Close all schließt alle Tabs.

##### Exit

Exit beendet das Programm.


#### Help

Hier sind die Online Hilfeoptionen zusammengefasst:

```
About
```

Zeigt einen modalen About Dialog an.

Inhalt des Dialogs:

* Icon

* Name der Anwendung "AVTail"

* Autorenschaft "Aargenveldt"

  * Nennung deiner Mitwirkung bei der Entwicklung

* Versionsnummer

  Die Versionsnummer ist aktuell 1.0.0 - und bleibt es bis zum Abschluss der Basisentwicklung

* Liste der verwendeten Module und Bibliotheken mit deren Versionsnummern und einem klickbaren Hyperlink auf die Website, falls verfügbar - sowie eine Nennung der Lizenzart (MIT, Apache, Freeware - whatever).

  Anzeige in einem scrollbaren Listencontrol.

* zentrierter OK Button unten zum Beenden des Dialogs.

* Schließ Symbol in der Titelzeile des Dialogs, der den Dialog ebenfalls schließt.



### Anzeige in Tabs

Jede  geöffnet Datei wird in einem eigenen Tab angezeigt. Die Anzeige umfasst:

* die Haupt-Textanzeige der Datei
* die Filteranzeige zur Datei

Der vom Benutzer gewählte Tab ist der "aktive Tab". Der aktive Tab bestimmt, was in der Titelzeile der Anwendung angezeigt wird (s.o.). Einträge im Hauptmenü - oder Funktionen einer später einzuführenden Symbolleiste -, die sich auf eine Datei oder die Anzeige einer Datei beziehen, wirken in der Regel auf die Anzeige im aktiven Tab.

Auf dem Tab-Reiter werden die folgenden Elemente angezeigt:

* linksbündig: Dateiname der Datei

  Ist der Dateiname länger als n Zeichen, dann wird er gekürzt. n ist eine Konfigurationsoption. Standardwert ist 30 (Minimalwert ist 20). Die gekürzte Anzeige ist wie folgt: Die Extension der Datei und links davon 10 Zeichen. Links davor das Auslassungzeichen "..." - und links davon soviele Zeichen vom Beginn des Dateinamens, wie sich durch n ergibt.

* kleiner Abstand (Platzbedarf für einen Großbuchstaben "W").

* Rechtsbündig bis zu zwei Symbole:

  * ganz rechts eine Aktivitätsanzeige

    Die Aktivitätsanzeige speist sich aus der Aktivität der letzten 3s.

    Es werden vertikal fünf waagerechte, farbige Rechtecke bzw. Linien angezeigt. Folgende Farben und Bedeutungen

    ```
    [rot] > 100 Zeilen/s
    [orange] <=100 Zeilen/s
    [gelb] <=50 Zeilen/s
    [grün] <=20 Zeilen/s
    [blau] <=10 Zeilen/s
    ```

    Die Grenzwerte sind eine Konfigurationsoption; die obigen Angaben sind die Standardwerte.

    Die Anzeige erfolgt in dunklen Farben. Alle Rechtecke der aktuell erreichten Durchsätze und darunter werden hell angezeigt. Hat sich >10s keine Änderung an der Datei ergeben, wird die Aktivitätsanzeige durchgehend grau angezeigt.

  * links neben der Aktivitätsanzeige eine Statusanzeige für eine Tail Filteroperation

    Ist ein Filter im Tail Modus aktiv dann wird dort ein nach unten weisendes Dreieck angezeigt.

    Ist Aktivitätsanzeige ausgegraut, dann ist es auch die Anzeige für den Tail-Modus - ansonsten ist das Dreieck leuchtend grün.

  * Läuft eine Filteroperation auf der gesamten Datei und der Suchdurchgang ist noch aktiv, dann

    * Filter Tail Modus ist aktiv: nach unten weisendes Dreieck mit zwei darüber liegenden Querstrichen. Der untere doppelt so stark wie der obere. Farbe Grün.
    * Filter Tail Modus ist inaktiv:  nach unten weisendes Dreieck mit zwei darüber liegenden Querstrichen wie oben. Farbe Magenta.

## Phase 2 - Hover Info und Kontextmenü der Tabs

Bei einem Hover des Mauszeigers über einem Tabreiter soll der komplette Pfad angezeigt werden.

Bei Rechtsklick auf einen Tabreiter folgendes Kontextmenü bereitstellen:

```
Close
Close other
Close right
Close left
---
Copy to Clipboard >
	Filename only
	Folder only
	Full Path
Open Location
Open Console
Open Terminal
```

Die Close Funktionen entsprechen ihren Pendants aus dem Hauptmenü.

### Copy to Clipboard

Hat ein Untermenü

* "Filename only" stellt nur den Dateinamen der Datei, die im Tab angezeigt wird, in die Zwischenablage
* "Folder only" analog dazu nur den Verzeichnispfad
* "Full Path" analog dazu den gesamten Pfad zur Datei

### Open...

* "Open Location" öffnet eine Windows Explorer Fenster im Verzeichnis der Datei im Tab. Die angezeigte Datei ist dort vorausgewählt (markiert).
* "Open Console" öffnet ein CMD.EXE Konsolenfenster mit dem Verzeichnis der im Tab angezeigten Datei als aktuellem Verzeichnis.
* "Open Terminal" öffnet ein Windows Terminalfenster - ist Windows Terminal nicht verfügbar, dann erscheint der Menüpunkt nicht.



## Phase 3 - Sehr viele offene Tabs

Für den Falls, dass so viele Dateien geöffnet sind, dass die Tabs nicht alle im sichtbaren Bereich des Fensters Platz finden, muss eine Rollfunktion für Tabs bereitgestellt werden. Dafür rechtsbündig zu den Tabs drei Buttons anordnen. 

* Der links hat ein linksweisendes Dreieck als Symbol. 
* Der mittlere einen Bullet Point.
* Der rechte ein rechtsweisendes Dreieck.

Bei Betätigung der Buttons mit den Dreiecken werden die Tab Reiter nach links bzw. nach rechts gerollt, so dass sie im sichtbaren Bereich der Anzeige dargestellt und dort vom Benutzer angewählt werden können. Beim Rollen wird das aktive Tab nicht geändert.

Der mittlere bringt das aktive Tab wieder in die Anzeige, wenn der aktuell nicht sichtbar ist. Der Tab wird dann mittig im sichtbaren Bereich der Anzeige platziert. Ist der aktive Tab bereits sichtbar, dann ist der mittlere Button ohne Funktion (und wird ausgegraut dargestellt).

Der linke Dreiecksbutton wir ausgegraut, wenn keine nach links aus dem sichtbaren Bereich herausgerollten Tabreiter vorhanden sind. Analog dazu der rechte Dreiecksbutton, wenn rechts keine nach rechts aus dem sichtbaren Bereich herausgerollten Tabreiter vorhanden sind.

## Phase 4 - Symbol-/Toolleiste

Unterhalb des Hauptmenüs und oberhalb der Tab Reiter wird eine Symbol-/Toolleiste dargestellt.

Folgende Funktionen (von links nach rechts):

* Button "Open" (mit linksbündigem Symbol/Icon)

  Zeigt den Öffnen Dialog (wie File|Open).

* Button "Close" (mit linksbündigem Symbol/Icon)

  Schließt den aktiven Tab (wie File|Close)

* Trennelement

* Checkbox "Follow Tail"

  Schaltet manuell zwischen dem Folgemodus (Tail) und statischer Anzeige um.

* Toggle Button "Filter"

  Blendet die Filteranzeige unten ein/aus

* Button "Highlighting" (mit linksbündigem Symbol/Icon)

  Ruft den Dialog für die Defintion des Highlightings auf.

  Der Dialog selber wird in einer späteren Phase definiert. - Deshalb zunächst eine modale Messagebox als Info anzeigen.

* Trennelement

* Combobox zur Auswahl des Encodings

  Die Combobox enthält die folgenden Einträge:

  * Auto = das Encoding, das beim Öffnen der Datei ermittelt wurde
  * Default = das Encoding, das der Benutzer in der Konfiguration als Standard ausgewählt hat (es sei denn, der Benutzer hat Auto gewählt, dann entfällt dieser Eintrag)
  * ASCII = 7-Bit ASCII Encoding
  * ANSI = Aktuelle Codepage des Betriebssystems
  * UTF8
  * Unicode = UTF16 LittleEndian
  * Unicode BigEndian

  In der Textbox kann zudem die Nummer einer Codepage direkt angegeben werden.

* Combobox zur Schriftauswahl

  Angeboten werden alle verfügbaren Schriften im System. In der Liste der Combobox erscheint an oberster Position immer die gewählte Standardschrift (sie wird entweder beim Start automatisch gewählt - siehe Dokumentation bzgl. des Ablaufs - oder vom Benutzer in der Konfiguration vorgegeben). Ist diese Schriftart nicht Consolas, dann erscheint Consolas an zweiter Position in der Liste, falls verfügbar. Danach eine Trennzeile, dann die übrigen verfügbaren Schriften alphabetisch aufsteigend. Der jeweilige Listeneintrag wird in der betreffenden Schriftart dargestellt.

  Im Textfeld der Combobox kann per Texteingabe ein Listeneintrag gewählt werden. Die Eingabe bietet Autovervollständigen.

  Die Darstellung ändert sich bei Auswahl einer Schrift aus der Liste direkt. Bei Handeingabe, sobald die Combobox verlassen wird.

* Combobox zur Auswahl der Schriftgröße.

  Die Liste umfasst die Einträge 8,9,10,11,12,14,16,18,20,22,24,26,28,36,48,72.

  Die freie Eingabe erlaubt Größenangaben im Bereich 4..99.

  Die Darstellung ändert sich bei Listenauswahl direkt. Bei Handeingabe, sobald die Combobox verlassen wird.

* Button zur Vergrößerung der Schriftgröße um jeweils 1 Punkt (max. 99) - nur Symbol

* Button zur Verkleinerung der Schriftgröße um jeweils 1 Punkt (min. 4) - nur Symbol

* Button zur Vergrößerung des Zeilenabstands um jeweils ein Pixel - nur Symbol.

  Maximalwert liegt bei einer Zeilenhöhe der gewählten Schriftart und -größe.

* Button zur Verringerung des Zeilenabstands um jeweils ein Pixel - nur Symbol.

  Minimalwert liegt bei 0.

* Button zum Reset von Encoding, Schriftauswahl und Schriftgröße sowie Zeilenabstand auf die Standardvorgaben - nur Symbol

* Trennelement

* Textbox über die gesamte Restbreite bis zum rechten Fensterrand - Anzeige des vollen Pfads der Datei des aktiven Tabs (in Klammern dahinter die aktuelle Größe der Datei wie in der Titelleiste - ebenso laufend aktualisiert)

Alle Funktionen der Symbolleiste (außer Open) wirken ausschließlich auf den aktiven Tab.

Änderungen des Encodings, der Schriftart und Schriftgröße wirken sowohl auf die Hauptanzeige als auch die Filteranzeige.

## Phase 5 - Rearrange für Tabs und Tab-Positionen

* Tabs sollen per Drag & Drop neu angeordnet werden können

  Ziehen mit gedrückter linker Maustaste. Eine Einfügemarke zeigt den aktuellen Einfügeort. Am Rand der Tab-Leiste wird automatisch gerollt. Der gezogene Tab wird der aktive Tab. Die Taste ESC bricht die Operation ab.

  Die Tab-Reihenfolge wird nicht gespeichert.

* Die Position der Tab-Leiste soll frei wählbar sein:

  * oben (das ist die aktuelle Implementierung)

  * unten

    Anzeige erfolgt gespiegelt zur Anordnung oben. Die Akzentleiste zur Kennzeichnung des aktiven Tabs also an der Unterkante.

  * links

  * rechts

  Anordnung links/recht: Die Tabs erscheinen horizontal in einer vertikalen Listenanordnung (also für den Benutzer lesbar) - nicht um 90° gedreht. Die Breite der Anzeige richtet sich nach dem breitesten Tab. Begrenzung des Texts/Titels wie ursprgl. beschrieben + Platz für die Symbole/Ikonen. Das Control für das Rollen, wenn die Tab-Leiste überfüllt ist, wird adaptiert und zeigt dann nach oben bzw. unten weisende Dreiecke (statt links-/rechtsweisende). Das Control wird im Bedarfsfall unten angezeigt.

  Die Position der Tab-Leiste ist eine Konfigurationsoption für den Benutzer.

  Die Standardeinstellung ist "oben". Das ist auch die Einstellung, falls beim Programmstart keine Konfigurationsvorgaben gefunden werden.

  Die Position der Tab-Leiste kann über das Hauptmenü gewählt werden. Neuer Menüpunkt "View", Untermnüpunkt "Tab Position" - dort die vier möglichen Positionierungen: Top, Bottom, Left, Right. Die aktuelle Einstellung wird gekennzeichnet.



## Phase 6 - Textanzeige mit Zeilenumbruch am Fensterrand

Aktuell erfolgt die Textanzeige ohne Zeilenumbruch. Optional soll der Benutzer eine Anzeige mit Zeilenumbruch am rechten Fensterrand aktivieren können, so dass überlange Textzeilen in mehreren Zeilen dargestellt werden. Der horizontale Rollbalken kann dann entfallen. Zwischen den Darstellungen ohne und mit Zeilenumbruch soll jederzeit umgeschaltet werden können. Die Anzeige ohne Zeilenumbruch ist die Standardeinstellung. Die Standardeinstellung ist eine Konfigurationsoption für den Benutzer.

Die Umschaltung erfolgt getrennt für Haupt- und Trefferansicht. Die Trefferansicht erhält in einer späteren Phase eine eigene Kopfzeile, in der ein Toggle-Button platziert werden wird. Für die Hauptanzeige einen Toggle-Button in der Symbolleiste neben "Follow Tail". Im Hauptmenü (unter "View") für Haupt- und Trefferansicht eine Umschaltoption bereitstellen.

Am linken Fensterrand wird permanent eine vertikale Leiste angezeigt, in der eine Markierung beim Start einer neuen Zeile erfolgt. Der Inhalt der Leiste muss beim Rollen der Anzeige also entsprechend aktualisiert werden. Die Hintergrundfarbe der Leiste ist standardmäßig Dunkelgrau. Rechts weist sie eine schwarze Linie als Abgrenzung zur Textanzeige auf. Das Symbol für die Anzeige einer Zeile ist ein kleiner Kreis mit schwarzem Rand und hellgrauer Füllung (die Farbe der Füllung wird später zur Signalisierung weiterer Zustände dienen). Der Kreis wird horizontal in der Leiste zentriert. Vertikal ist er auf die Textzeile (bei Darstellung ohne Umbruch) oder die erste Zeile in der Darstellung (bei Darstellung mit Umbruch) zentriert. Der Durchmesser des Kreises beträgt standardmäßig 6 Pixel. Die Breite der Leiste 12 Pixel (ohne den rechten Rahmen bzw. die rechte Linie).

Die Farben sind später eine Konfigurationsoption. Dito die Breite der Spalte und die Größe des Anzeigesymbols.

Die Textdarstellung erfolgt mit einem linksseitigem Padding, so dass ein Abstand zur vertikalen Leiste entsteht. Der Standardwert ist 3 Pixel. Der Wert kann 0 sein - aber nie negativ. Auch dieser Wert ist eine Konfigurationsoption.

Beim Umbrechen einer Zeile am rechten Fensterrand sollen die Folgezeilen leicht eingerückt dargestellt werden. Standardmäßig um die Breite die 2x dem Großbuchstaben W der ausgewählten Schriftart und Schriftgröße entspricht. Auch die Einrückung ist eine Konfigurationsoption. Die Einrückung kann auch 0 sein - aber nie negativ. 

Beispiel für Darstellung:

```
 o |kurze Zeile
 o |kurze Zeile
 o |überlange Zeile....
   |  ...Fortsetzung der überlangen Zeile...
   |  ...Ende der überlangen Zeile
 o |kurze Zeile
```

Die Angabe von "..." in obigem Beispiel deutet die Fortsetzung an - sie sollen der Textanzeige nicht hinzugefügt werden.

## Phase 7 - Zeile(n) markieren

Definition: Aktuelle Zeile

Die aktuelle Zeile ist die aktuell in der Ansicht ausgewählte Zeile (siehe unten). Hat der Benutzer keine Zeile ausgewählt, dann ist die aktuelle Zeile die jeweils letzte Zeile der Hauptansicht.



Im Hauptmenü einen neuen Menüpunkt "Edit" vorsehen (rechts neben dem File Menüpunkt).



Unabhängig von der Zeilenmarkierung:

* einen "Goto Line" Dialog bereitstellen

  Der Dialog bietet eine Eingabezeile, in der positive oder negative Ganzzahlwerte eingegeben werden können. Die Anzeige springt dann von der aktuellen Zeile relativ zur angegebenen Zeile: Bei positiven Werten Richtung Dateiende - bei negativen Werten Richtung Dateianfang. Natürlich maximal bis zur letzten bzw. ersten Zeile. Bei Eingabe von 0 wird zur aktuellen Zeile gesprungen (die kann außerhalb des aktuell sichtbaren Bereichs liegen).

  Liegt das Ziel außerhalb des aktuell sichtbaren Bereichs, dann die Anzeige so positionieren, dass die Zielzeile möglichst vertikal mittig erscheint - bei Zeilenumbruch soll die erste ausgegebene Zeile möglichst mittig angezeigt werden.

  Das Springen in der Hauptansicht ist nicht trivial, wenn die angegebene Differenz den aktuellen Puffer überschreitet. Dann muss entsprechend sukzessiv nachgeladen werden - so als ob der Benutzer beim manuellen Rollen an die Puffergrenze gelangt wäre. Während dieser Zeit die Aktualisierung der Darstellung aussetzen. Erste wenn das Sprungziel erreicht ist die Anzeige einmalig aktualisieren.

  Der "Goto Line" Dialog erhält außerdem eine Checkbox "Select range". Wenn aktiviert, dann wird der Bereich von der aktuellen Zeile bis zum Sprungziel (jeweils inkl. der jeweiligen Zeile) markiert (siehe auch unten für Details zur Markierung).

  Für den "Goto Line" Dialog eine Menüpunkt im "Edit" Menü erzeugen.

  Der "Goto Line" Dialog bezieht sich auf die Ansicht, in der als letztes eine Markierung stattgefunden hat (also in der Haupt- oder Suchansicht). Er wird dann jeweils zentriert in der jeweiligen Ansicht angezeigt.

  Der "Goto Line" Dialog bekommt außerdem "OK" und "Cancel" Button. Der Cancel Button bricht ab, ohne dass die Position verändert wird. Dito bei Schließen des Dialogs über das Schließen Symbol in der Titelleiste des Dialogs - oder Betätigung von ESC. Nur bei OK erfolgt die Positionierung. OK wird auch angenommen, wenn der Benutzer die ENTER Taste betätigt.



Sowohl in der Hauptansicht als auch in der Suchanzeige kann der Benutzer eine oder mehrere Zeilen markieren. Die Markierung ist wie folgt möglich:

* Markierung einer Zeile per Linksklick an beliebigem Ort in der Darstellung der Zeile

  (dies ist insbesondere relevant bei umbrochen dargestellten Zeilen)

* Markierung erweitern nach oben/unten durch ziehen mit der Maus bei gedrückt gehaltener linker Maustaste

  Automatisches Rollen bei Erreichen des oberen/unteren Fensterrandes. Dabei beachten, dass die oberste/unterste Zeile markiert werden kann, ohne dass unabsichtlich ein Rollen ausgelöst wird.

  Rollgeschwindigkeit steigern, wenn die Maus über den Rand hinaus gezogen wird.

  * alternativ: Der Benutzer markiert eine Zeile, positioniert dann manuell und klickt eine weitere Zeile mit gehaltener Shift-Taste und Linksklick an.

    Der gesamte Bereich zwischen erste und zweiter angeklickter Zeile (inkl. der Zeilen) gilt als ausgewählt.

  * alternativ: Der Benutzer markiert eine Zeile und wählt weitere Zeilen per Tastatur aus.

    Mit gehaltener Shift-Taste und Cursor hoch/runter, um die Markierung zeilenweise zu erweitern (oder mindern) - Seite hoch/runter für seitenweise Erweiterung.

  * alternativ: Der Benutzer kann einen "Goto Line" Dialog aufrufen

* Markierung um unzusammenhängende Bereiche erweitern, indem weitere Zeilen bei gehaltener Ctrl-Taste ausgewählt werden.

  Einzelzeilen durch Linksklick hinzufügen.
  Ausgehend von der letzten ausgewählten Zeile stehen die oben beschriebenen Möglichkeiten zur Erweiterung zur Verfügung - solange die Ctrl-Taste gedrückt bleibt. Für den "Goto Line" Dialog gilt: Bei Beenidung mit OK (oder Enter) muss die CTRL Taste gedrückt werden, damit die Auswahl erweitert wird.

  Bei Überscheidungen zweier unzusammenhängend ausgewählter Bereiche werden diese verschmolzen.

Es gilt:

* Der Benutzer kann die Ansicht manuell über die Rollbalken verschieben. Dabei bleibt die bisherige Markierung erhalten. Erst wenn er eine Zeile ohne Shift/Ctrl anklickt wird diese als einzige Zeile markiert (vorherige Markierungen werden dann verworfen).

* Es können beliebig viele Zeilen/Bereiche markiert werden. Hierfür eine Liste zur Verwaltung vorsehen, die bei Bedarf wachsen kann.

  Es ist nicht damit zu rechnen, dass der Benutzer nennenswert Einzelzeilen auswählen wird...

* markierte Bereiche, die aneinander grenzen oder sich überschneiden immer verschmelzen



Der Inhalt aller markierten Zeilen kann in die Zwischenablage kopiert werden. Dafür im "Edit" Menü einen Menüpunkt "Copy" vorsehen - mit den üblichen Hotkeys (CTRL+C, CTRL+INSERT). Der Text wird gemäß der aktuellen Kodierung in die Zwischenablage gestellt. Der Text wird immer in der korrekten Reihenfolge (von der ersten zur letzten Zeile) in die Zwischenablage gestellt - egal  in welcher Richtung zuvor die Markierung erfolgt ist - oder in welcher Reihenfolge unzusammenhängende Bereiche markiert wurden.
Eine umbrochene Darstellung hat keine Auswirkung auf das Kopieren des Texts in die Zwischenablage (dort immer ohne zusätzliche Zeilenumbrüche - der Text so, wie er in der Quelle erscheint).

Optional auch das Highlighting mit Kopieren (eigener Menüpunkt "Copy with Highlighting" und Hotkey STRG+Shift+C).

Details zum Kopieren mit Highlighting:

* Die Zwischenablage nimmt denselben Inhalt in mehreren Formaten gleichzeitig auf. Das Zielprogramm wählt beim Einfügen das reichste Format, das es versteht.

  * "Copy" (CTRL+C, CTRL+INSERT) stellt nur reinen Text bereit (Format CF_UNICODETEXT).
  * "Copy with Highlighting" (CTRL+Shift+C) stellt denselben reinen Text bereit und zusätzlich eine HTML-Fassung (Format "HTML Format"). Diese verstehen u.a. Word, Outlook, Teams, OneNote und Browser-basierte Anwendungen (z.B. Confluence, Jira). Programme ohne HTML-Unterstützung (Texteditoren, Konsole) erhalten weiterhin den reinen Text.
  * RTF ("Rich Text Format") wird vorerst nicht bereitgestellt - erst, falls sich ein relevantes Zielprogramm findet, das kein HTML versteht.

* Für den Inhalt gelten dieselben Regeln wie für den reinen Text: alle markierten Zeilen in der Reihenfolge der Quelle, umbrochene Zeilen ohne zusätzliche Zeilenumbrüche, Text gemäß der aktuellen Kodierung.

* Das Highlighting wird so übernommen, wie es in der Ansicht erscheint (Ergebnis der Prioritäts- und Layering-Regeln aus [10]):

  * Vordergrund- und Hintergrundfarbe
  * Schriftart und Schriftgröße
  * fett, kursiv, unterstrichen, durchgestrichen
  * doppelt durchgestrichen (HTML: doppelte Durchstreichung)
  * gesperrt (HTML: Zeichenabstand)
  * Regeln für die ganze Zeile: ihre Formatierung gilt für die gesamte Zeile (Hintergrund über die volle Zeile, nicht nur hinter dem Text).

* Grundschrift ist die im Tab eingestellte Schriftart und Schriftgröße der jeweiligen Ansicht (Monospace), damit Spalten im Ziel ausgerichtet bleiben. Leerzeichen und Tabulatoren bleiben erhalten.

* Nicht übernommen werden: die Markierungsfarbe der Auswahl, die Leiste mit den Zeilenanfangs-Markierungen und der Einzug umbrochener Zeilen.

* In der Trefferansicht werden die Marker-Zeilen (Lücken- bzw. Fehlt-Markierungen) weder als Text noch als HTML kopiert.

* Größenbegrenzung: Die HTML-Fassung ist ein Vielfaches größer als der Text. Übersteigt der markierte Text eine Grenze (Standard 10 MB Text - später eine Konfigurationsoption), dann wird nur der reine Text kopiert und der Benutzer per Hinweis darüber informiert.

Ergänzungen und Festlegungen (Rückfragen zu Phase 7):

* Aktuelle Zeile:

  * Ohne Auswahl ist die aktuelle Zeile die letzte Zeile der jeweiligen Ansicht (Haupt- bzw. Suchansicht).
  * Bei einem markierten Bereich ist die aktuelle Zeile dessen zuletzt bewegtes Ende (die zuletzt angeklickte Zeile, das Ziel eines Shift-Klicks bzw. das Ende nach Shift+Cursor).

* Tastatur:

  * Cursor hoch/runter und Seite hoch/runter ohne Shift rollen die Ansicht wie bisher und verändern die Markierung nicht.
  * Shift+Cursor bzw. Shift+Seite bewegen die aktuelle Zeile (und damit das Ende des Bereichs) und halten sie sichtbar.
  * Mit zusätzlich gehaltener Ctrl-Taste wird der zuletzt hinzugefügte Bereich erweitert.

* Zweimal ESC hintereinander (ohne andere Taste dazwischen, innerhalb einer Sekunde) in einer Ansicht verwirft deren Markierung - insbesondere beim Bewegen/Rollen mit der Tastatur gibt es sonst keine Möglichkeit dazu.

* Beim Ziehen über den Fensterrand hinaus wächst die Rollgeschwindigkeit überproportional mit dem Abstand der Maus zum Rand.

* Ctrl+Linksklick auf eine bereits markierte Zeile hebt deren Markierung auf (wie im Windows Explorer). Ein Bereich zerfällt dabei ggf. in zwei Bereiche.

* Markieren in der Hauptansicht hält das Folgen ("Follow Tail") an - wie das Abwählen von "Follow Tail" in der Symbolleiste. Ctrl+Ende oder "Follow Tail" nehmen das Folgen wieder auf.

* Darstellung der Markierung: Systemfarben für die Markierung (Hintergrund und Text), jeweils über die volle Zeile inkl. umbrochener Folgezeilen; das Highlighting tritt in markierten Zeilen zurück. Hat die Ansicht nicht den Fokus, wird die Markierung grau dargestellt. Die Kreise in der linken Leiste bleiben unverändert.

* Die Markierung bleibt beim Rollen, beim Nachladen des Anzeigepuffers und beim Umschalten des Zeilenumbruchs erhalten. In der Hauptansicht wird sie verworfen, wenn die Datei rotiert bzw. gekürzt wird; in der Suchansicht bei einem Neustart der Filterung.

* "Goto Line" Dialog:

  * Hotkey CTRL+G.
  * Es sind nur Ganzzahlen zulässig; bei ungültiger Eingabe ertönt ein Warnton.
  * Bei einem erneuten Aufruf steht die vorherige Eingabe weiter im Eingabefeld - dort aber markiert, so dass eine neue Eingabe sie überschreibt bzw. die Betätigung mit Enter ein Weiterspringen um denselben Wert erlaubt.
  * Ctrl+Enter bzw. OK mit gehaltener Ctrl-Taste erweitert die bestehende Auswahl (statt sie zu ersetzen).
  * Springen über den Anzeigepuffer hinaus: Statt den Puffer sukzessiv nachzuladen, zählt ein Hintergrund-Thread die Zeilen ab der aktuellen Zeile direkt in der Datei (blockweise, mit demselben Dekodierer wie die Anzeige, also gemäß der aktuellen Kodierung). Erst wenn das Ziel gefunden ist, wird einmalig dorthin gesprungen und die Anzeige aktualisiert. Bis dahin bleibt die Anzeige unverändert. Bei langen Sprüngen erscheint der Wartecursor; ESC bricht den Sprung ab.

* Kopieren in die Zwischenablage:

  * Die Zeilen werden mit CRLF verbunden - nach der letzten Zeile folgt kein CRLF. Unzusammenhängende Bereiche folgen ohne Trennzeichen direkt aufeinander.
  * Die noch nicht abgeschlossene letzte Zeile der Datei ist markierbar und wird mit ihrem bisherigen Inhalt kopiert - ohne das in der Anzeige angehängte "...".
  * Was außerhalb des aktuellen Anzeigepuffers liegt, wird aus der Datei gelesen.
  * Bis 100 MB Text wird direkt kopiert (mit Wartecursor), darüber erst nach einer Rückfrage an den Benutzer. Die Grenze wird später eine Konfigurationsoption.

* "Copy", "Copy with Highlighting" und "Goto Line" stehen außer im "Edit" Menü auch im Kontextmenü (rechte Maustaste) der Haupt- und der Suchansicht zur Verfügung.

## Phase 8 - Edit Modus für eine Zeile

Durch einen Doppelklick (sowohl schnell als auch langsam) kann eine Zeile in der aktuellen Ansicht (Hauptansicht oder Suchansicht) in den Edit Modus versetzt werden. Alternativ wird der Edit Modus für die aktive Zeile auch per F2 aktiviert. Bei Markierung ist die aktive Zeile wie gehabt die zuletzt angewählte Zeile. Der Editmodus bezieht sich immer auf genau eine Zeile. Bei Aktivierung des Editmodus wird eine bestehende Markierung über die aktuelle Zeile hinaus verworfen.

Der Editmodus erlaubt keine Änderung am Inhalt der Zeile. Aber er zeigt ein Caret an, mit dem in der Zeile per Tastatur navigiert werden kann. Der initiale Doppelklick positioniert das Caret direkt an der geklickten Stelle.

* Es kann nicht über die Zeilengrenzen hinaus navigiert werden - also nicht in die vorhergehende oder nachfolgende Zeile hinein.

* Cursor rechts/links bewegt das Caret um ein Zeichen in die jeweilige Richtung.

  Bei einzeiliger Darstellung wird am Fensterrand automatisch in die entsprechende Richtung gerollt.

  Bei mehrzeiliger Darstellung wird am Ende einer dargestellten Zeile an den Anfang der Folgezeile gewechselt. Am Anfang einer dargestellten Zeile entsprechend ans Ende der vorhergehende Zeile in der Darstellung. Wird dabei der obere oder untere Fensterrand erreicht, dann wird automatisch gerollt.

* Cursor hoch/runter nur bei mehrzeiliger Darstellung der Textzeile in die darunter darunter bzw. darüber gestellte Zeile an gleicher horizontaler Position.

* Pos1 an den Anfang der Zeile

* End an das Ende der Zeile

* CTRL+Cursor rechts/links springt wortweise in die Richtung (Trennzeichen wie in [10] bzgl. Suche nach ganzem Wort - dieselbe konfigurierbare Quelle verwenden)

* Shift+Bewegungstaste (Cursor rechts/links - mit zusätzlich CTRL wortweise -, Pos1, End) markiert den Text

  * Copy und Copy with Highlighting wie in Phase 7; ebenso als Kontextmenü

* Alternativ: Mit Maus

  * Bewegung des Carets per linkem Mausklick
  * Markieren durch Linksklick+Ziehen
    * oder LinksKlick bei gehaltenem SHIFT für Bereich

  Mit der Maus können per gehaltener CTRL Taste auch unabhängige Bereiche markiert werden. - Dies ist per Tastatur nicht möglich.

Bei unabhängig markierten Bereichen innerhalb der Zeile werden die bei einer Copy Operation durch CRLF getrennt als jeweils eigene Zeile in die Zwischenablage gestellt.

Ergänzungen und Festlegungen (Rückfragen zu Phase 8):

* Edit Modus verlassen:

  * ESC (einmal) beendet den Edit Modus; die Zeile bleibt danach als Zeile markiert. Ein anschließendes zweifaches ESC verwirft wie in Phase 7 die Markierung.
  * Ein Klick auf eine andere Zeile beendet den Edit Modus und wirkt wie in Phase 7 (auch mit Shift/Ctrl).
  * "Goto Line" beendet den Edit Modus.
  * Rollen (Rollbalken, Mausrad, Seite hoch/runter) lässt den Edit Modus bestehen - das Caret ist dann ggf. nicht sichtbar.

* Doppelklick "schnell" ist der normale Doppelklick. "Langsam" ist ein zweiter, einzelner Klick auf die bereits als einzige markierte Zeile nach Ablauf der Doppelklick-Zeit (wie das Umbenennen im Windows Explorer) - nur ohne Ziehen und ohne Shift/Ctrl.

* Darstellung: Die Zeile im Edit Modus erscheint mit ihrem Highlighting (nicht in Markierungsfarbe), umgeben von einem dünnen Rahmen in Markierungsfarbe über alle ihre dargestellten Zeilen. Markierte Zeichen erscheinen in den Markierungsfarben, ohne Fokus grau. Das Caret ist das normale blinkende Caret von Windows.

* Der Edit Modus in der Hauptansicht hält das Folgen an (wie das Markieren in Phase 7). Auch die noch nicht abgeschlossene letzte Zeile kann im Edit Modus angezeigt werden; kommt Text hinzu, bleibt das Caret an seiner Position.

* Kopieren im Edit Modus:

  * Ohne markierte Zeichen wird nichts kopiert.
  * Mehrere markierte Bereiche werden in der Reihenfolge ihrer Position in der Zeile kopiert (nicht in der Reihenfolge der Markierung), jeweils als eigene Zeile, durch CRLF getrennt - nach dem letzten Bereich kein CRLF. Überlappende oder aneinandergrenzende Bereiche werden verschmolzen.

* Maus im Edit Modus:

  * Klick ohne Shift/Ctrl verwirft alle markierten Bereiche und setzt das Caret.
  * Shift+Klick markiert vom Anker bis zur Klickposition.
  * Ctrl+Ziehen fügt einen weiteren unabhängigen Bereich hinzu; ein Ctrl+Klick ohne Ziehen setzt nur das Caret.
  * Ein Klick hinter das Textende einer dargestellten Zeile setzt das Caret an deren Ende (bzw. das Ende der Zeile).

* Tastatur im Edit Modus:

  * CTRL+Cursor rechts springt an den Anfang des nächsten Worts, CTRL+Cursor links an den Anfang des aktuellen bzw. vorherigen Worts (wie in Windows-Eingabefeldern). Trennzeichen gemäß [10] (Suche nach ganzem Wort).
  * Cursor hoch/runter ohne Zeilenumbruch bzw. in der ersten/letzten dargestellten Zeile bewirken nichts - die Zeile wird nie verlassen.
  * Shift+Cursor hoch/runter markiert bei Zeilenumbruch zeilenweise (in der Darstellung) mit.
  * CTRL+A markiert die gesamte Zeile.
  * Pos1/End und CTRL+Pos1/CTRL+End (Nachtrag nach der Prüfung - ein Wechsel an Anfang/Ende der Datei war im Edit Modus für den Benutzer zu unerwartet):

    * Bei einzeiliger Darstellung haben CTRL+Pos1 und CTRL+End dieselbe Funktion wie Pos1 und End: das Caret an den Anfang bzw. das Ende der Zeile.
    * Bei mehrzeiliger Darstellung (Zeilenumbruch) bringen Pos1 und End das Caret an den Anfang bzw. das Ende der dargestellten Zeile, in der es sich befindet; CTRL+Pos1 und CTRL+End an den Anfang bzw. das Ende der Textzeile insgesamt.
    * Zusammen mit Shift wird jeweils entsprechend markiert.



## Phase Z - Umbauten...

### Symbolleiste

* Alle Einträge, für die ein Symbol erscheint (mit oder ohne Text - nicht die Auswahlboxen) erhalten eine Konfigurationsoption, ob sie mit oder ohne Text dargestellt werden sollen. Die Konfiguration kann für jedes Element einzeln erfolgen.

* Alle Einträge in der Symbolleiste erhalten ein Tooltip.

* Die Symbolleiste kann vom Benutzer konfiguriert werden.

  Der Benutzer erhält einen Pool aller verfügbaren Elemente (Open, Close, Follow Tail, Highlighting usw. bis zur Textbox mit der Pfad- und Längenanzeige [mit Spring Darstellung zum Füllen des verfügbaren Platzes] - dies kann dann dazu führen, dass in der Symbolleiste Elemente rechtsbündig darzustellen sind, wenn sie rechts von der Textbox platziert werden). Er können dann aus diesem Pool diejenigen Optionen auswählen, die angezeigt werden sollen (dabei die oben beschriebene Konfigurationsoption für Darstellung von Symbolen mit/ohne Text berücksichtigen). Außerdem kann der Benutzer vertikale Trennelemente beliebig platzieren.

  * Dialog für die Konfiguration der Symbolleiste:

    Zwei Listboxen: Links der Pool verfügbarer Elemente - das Trennelement erhält einen fixen Eintrag an erster Position in dieser Listbox. Die anderen Elemente erscheinen entweder in der Standardreihenfolge - oder alphabetisch aufsteigend sortiert. Der Benutzer kann per Button zwischen den Ansichten umschalten.

    Rechts die für die Darstellung ausgewählten Elemente. Das oberste Element wird ganz links in der Symbolleiste dargestellt - die folgenden dann rechts davon in der Reihenfolge.

    Wird ein Element für die Darstellung ausgewählt, dann verschwindet es aus der linken Listbox (keine Mehrfachauswahl eines Elements).

    In beinen Listen kann ein Element sowohl mit Maus als auch Tastatur ausgewählt werden.

    Zwischen den Listboxen können Elemente per Maus und Drag & Drop verschoben werden. In der rechten Listbox werden sie an der markierten Einfügeposition platziert. Links erscheinen sie an der Stelle, die die oben beschriebene Darstellungsweise vorgibt.

    Alternativ können Elemente mit Tastatur verschoben werden. Auswahl mit Cursortasten hoch runter - verschieben mit Enter von der einen in die andere Listbox. Einfügepositionen links gemäß der ausgewähjlten Darstellungsoption rechts wie unten für die Verschiebbuttons beschrieben.

    Zwischen den Listboxen vier Buttons:

    * Pfeil rechts - verschiebt das markierte Element von der linken in die rechten Liste, rechts wird es unter dem markierten Element eingefügt. Ist dort kein Element markiert, dann am Ende. Links wird das folgende Element als nächstes markiert. Gibt es kein folgendes Element mehr, dann das davor.

    * Pfeil links

      Verschiebt das markierte Element von der rechten in die linke Listbox. Eiinsortierung dort gemäß der oben beschriebenen Darstellungsweise.

    * Doppelpfeil rechts

      Alle Elemente von links nach rechts - Reihenfolge entsprechend der ausgewählten Darstellungsweise. Befinden sich rechts bereits Einträge, dann hinter dem markierten Eintrag einfügen - bzw. wenn kein Eintrag markiert, dann am Ende.

    * Doppelpfeil links

      Alle Elemente von rechts nach links verschieben. Einordnung links entsprechend der ausgewählten Darstellungsweise.

    Das Verschieben von links nach rechts entfernt links den Eintrag - mit Ausnahme des fixen Eintrags für Trennelemente am Anfang der Liste.

    In der rechten Listbox können die Elemente beliebig umsortiert werden:

    * per Drag & Drop
    * über zwei Buttons (Pfeil  hoch, Pfeil runter), die das markierte Element eine Position nach oben bzw. unten verschiebt (bis an den Anfang bzw. Ende der Liste). Das markierte Element bleibt auch nach dem Verschieben um eine Position das markierte  Element.
    * Per Tastatur: Das Element wird mit SPACE markiert und mit Cursor hoch/runter verschoben.

* Das Auswahlelement für die Schriftart wird standardmäßig nicht mehr in der Symbolleiste angezeigt

  Der Benutzer kann es wie oben beschrieben optional für die Anzeige auswählen.

  Im View Menü des Hauptmenüs einen Menüpunkt vorsehen, der einen Konfgurationsdialog für die Schriftart anzeigt. Die Listung der Schriftarten erfolgt wie bei dem Steuerlement in der Symbolleiste - aber als Combobox mit permanent angezeigtem Listenelement. Durch Eingabe in die Textbox der Combobox kann die Anzeige der Listbox gefiltert bzw. ein Eintrag direkt ausgewählt werden.

  Ansonsten erlaubt der Dialog nur noch die Auswahl der Schriftgröße (im Bereich 4 bis 99).

* Das Auswahlelement für die Schriftgröße (mit Auswahl 8,9,10...) wird standardmäßig nicht mehr in der Symbolleiste angezeigt (die Symbole für Schrift vergrößern/verkleinern verbleiben dort)

  Im "View" Menüpunkt des Hauptmenüs ein Untermenü bereitstellen, über das die Schriftgröße entsprechend gewählt werden kann.
