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

  Geändert in Phase 9 (einheitliche Formensprache): ein Umschalt-Button "Follow Tail" mit Symbol und Text; Symbol wie "Follow" der Filteransicht (Dreieck nach unten auf einem Strich, blau).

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

## Phase 9 - Suchansicht

Für alle Buttons gilt: Es ist eine Konfigurationsoption, ob die Buttons mit Symbol, Text (englisch) oder beidem angezeigt werden. Standardmäßig nur mit Symbol. Das Symbol aus Fugue-Icons wählen.

Für alle Elemente im Kopf- und dem darunter liegenden Eingabebereich gilt: Sie erhalten einen Tooltip, der den Bezeichner nennt und die Funktion kurz beschreibt.

### Kopfbereich der Filteransicht

Die Filteransicht erhält ebenfalls einen Kopfbereich. 

Er beinhaltet folgende Elemente von links nach rechts:

* Eine Statusanzeige für eine laufende Filteroperation

  Analog zur Anzeige im Tab - allerdings die Symbole 30% größer:

  Ist nur ein Filter im Tail Modus aktiv dann wird dort ein nach unten weisendes Dreieck angezeigt. Das Dreieck ist leuchtend grün.

  Läuft eine Filteroperation auf der gesamten Datei und der Suchdurchgang ist noch aktiv, dann

  * Filter Tail Modus ist aktiv: nach unten weisendes Dreieck mit zwei darüber liegenden Querstrichen. Der untere doppelt so stark wie der obere. Farbe Grün.
  * Filter Tail Modus ist inaktiv:  nach unten weisendes Dreieck mit zwei darüber liegenden Querstrichen wie oben. Farbe Magenta.

  Läuft keine Filteroperation (weder auf die gesamte Datei noch ein Tail Filter), dann wird ein grauer Kreis angezeigt.

* Aktivitätsanzeige

  Analog zur Aktivitätsanzeige im Tab - aber 30% größer und bezogen auf den Durchsatz bei den Filtertreffern. Die Aktivitätsanzeige speist sich aus der Aktivität der letzten 3s.

  Es werden vertikal fünf waagerechte, farbige Rechtecke bzw. Linien angezeigt. Folgende Farben und Bedeutungen

  ```
  [rot] > 100 Zeilen/s
  [orange] <=100 Zeilen/s
  [gelb] <=50 Zeilen/s
  [grün] <=20 Zeilen/s
  [blau] <=10 Zeilen/s
  ```

  Die Grenzwerte sind eine Konfigurationsoption (unabhängig von der Aktivitätsanzeige im Tab); die obigen Angaben sind die Standardwerte.

  Die Anzeige erfolgt in dunklen Farben. Alle Rechtecke der aktuell erreichten Durchsätze und darunter werden hell angezeigt. Hat sich >10s keine Änderung an der Datei ergeben, wird die Aktivitätsanzeige durchgehend grau angezeigt.

* drei Buttons für die Steuerung der Filteroperation:

  1. Start

  2. Pause/Fortsetzen

  3. Stopp

  Hinweis: Suchtext/-ausdruck ändern wird weiter unten beschrieben

  Für die Buttons gilt:

  | Zustand                             | Button 1 (Start)  | Button 2 (Pause/Fortsetzen)       |
  | ----------------------------------- | ----------------- | --------------------------------- |
  | Bereit (noch nie gelaufen / fertig) | **▶ Start**       | ⏸ Pause, deaktiviert              |
  | Läuft                               | **⟳ Neu starten** | **⏸ Pause**                       |
  | Pausiert                            | **⟳ Neu starten** | **▶ Fortsetzen**, Toggle gedrückt |

  Die Buttons 1 und 2 wechseln je nach Zustand (Suche läuft nicht, läuft, ist pausiert) Symbol und Beschriftung. 

  1. **Button 1 tut immer dasselbe**, nämlich „mit der aktuellen Konfiguration von vorn beginnen“. Nur die Beschriftung wechselt zwischen *Start* und *Neu starten*, sobald ein Lauf existiert. So sieht der Benutzer, dass ein Klick den bestehenden Lauf ersetzt.
  2. **Button 2 bezieht sich immer auf den laufenden Vorgang**, nie auf die aktuellen Angaben für Suchtext/-ausdruck, die der Benutzer ggf. bereits geändert hat. Ohne Lauf ist er deaktiviert.
  3. **Unterschiedliche Symbole verwenden**: Wenn „Fortsetzen“ ein ▶ zeigt, sollte „Neu starten“ ein anderes Symbol bekommen (⟳ / ↻ bzw. Fugue `arrow-circle`). 
  4. **Start/Neu starten ohne Rückfrage** - verwirft immer das aktuelle Suchergebnis

  **Suchtext/-ausdruck geändert, während pausiert ist.** Dann passt der pausierte Lauf nicht mehr zur Anzeige. Zwei Optionen per Konfiguration auswählbar:

  - „Neu starten“ hervorheben (fett, Akzentfarbe) und als Tooltip „Konfiguration geändert – Fortsetzen nutzt noch die alte“ anzeigen.
  - „Fortsetzen“ in diesem Fall deaktivieren. 

  Die zweite Option ist der Standard.

  Der **Stopp Button** ist vom Aussehen her statisch. Der Stopp Button beendet eine laufende Suche (sowohl aktive als auch pausiert). Die Suche kann dann nicht mehr fortgesetzt werden. Das - bisherige - Suchergebnis wird erhalten. Er wird deaktiviert, wenn keine Suche läuft.

* Clear Button

  Der Clear Button verwirft bei Betätigung alle aktuellen Filterergebnisse. Ein ggf. laufende Suche über die gesamte Datei wird nicht abgebrochen. Ein Tail Filter wird ebenso nicht abgebrochen.

* Button "Filter Tail" (umschaltend)

  Aktiviert oder deaktiviert das Tail Filtering. Symbol: nach unten weisendes Dreieck wie in der Statusanzeige - grün, wenn aktiv, sonst grau (geändert nach der Prüfung: Button statt Checkbox, für eine einheitliche Formensprache).

* Button "Follow Filter Tail" (drei Zustände, siehe "Trefferansicht" unter den Rückfragen zu Phase 9)

  Symbol: nach unten weisendes Dreieck auf einem waagerechten Strich ("ans Ende und dort bleiben"), blau. Automatik: mit kleinem "A"; immer: Button gedrückt; nie: grau mit rotem Querstrich.

* Label zur Statusanzeige

  Das Label hat Spring-Charakteristik und füllt den verbleibenden Raum zum rechten Fensterrand, so dass alle folgenden Elemente rechtsbündig dargestellt werden.

  Die Statusanzeige zeigt je nach Operationszustand verschiedene Inhalte:

  * Eine Filteroperation über die gesamte Datei läuft aktuell (kein Tail Filter):

    ```[xx%] Found n matching lines...```

    Die prozentuale Fortschrittsanzeige und die Anzahl der gefundenen Zeilen wird laufend aktualisiert. Die Anzahl gefundener Zeilen ist die wahre Gesamtanzahl - nicht nur die Anzahl der Filtertreffer im internen Puffer. 

  * Die Filteroperation über die gesamte Datei ist abgeschlossen (kein Tail Filter):

    ```Found n matching lines```

  * Tail Filter ist aktiv

    * Eine Filteroperation über die gesamte Datei läuft aktuell:

      ```[xx%] Found n matching lines so far...```

    * Es läuft keine Filteroperation über die gesamte Datei [mehr]:

      ```Found n matching lines so far...```

   Werden Filtertreffer aus dem Puffer verdrängt, dann wird der Statusanzeige
  
   ```(Search results were evicted)```
  
    angefügt.
  
  * ist die Suche pausiert oder gestoppt, dann wird "(paused)" bzw. "(stopped)" angefügt
  
  * Bei einem Rollover (oder der Inhalt der Textdatei wurde gelöscht) wird die Filteransicht gelöscht - es erscheint dann:
  
    ```
    File rolled over or is deleted - filter results are discarded
    ```
  
    Sobald bei laufendem Tail Filter wieder eine Anzeige für Suchergebnisse erscheint, wird "(rolled over or deleted)" angefügt.
  
  * Wenn der Benutzer einen Filterausdruck eingegeben hat (siehe weiter unten) und dieser ist fehlerhaft, dann erscheint in der Statusanzeige ein Fehlertext dazu:
  
    ```Error in filter expression: "..."```
  
    "..." ist eine spezifische Fehlermeldung, welcher Fehler im Ausdruck vorliegt (und möglichst auch, wo er im Ausdruck zu finden ist). Die Anzeige erscheint in roter Schrift. Sie ist solange sichtbar, bis der Benutzer den Fehler behebt. Liegen weitere/andere Fehler vor, wird die Anzeige bzgl. des Fehlertexts aktualisiert. Erst, wenn alle Fehler behoben sind (oder der Filterausdruck gelöscht oder in einen Filtertext konvertiert wird), erfolgt wieder die Statusanzeige gemäß laufender Suchoperationen.
  
  * Ist keine Suchoperation aktiv und es liegen keine Fehler im eingegebenen Suchausdruck vor, dann wird im Statusfeld nichts angezeigt.
  
  * Das Statusfeld erhält einen Tooltip, der den aktuellen Text anzeigt.
  
  * Das Statusfeld erhält ein Kontextmenü, mit dem der aktuelle Inhalt in die Zwischenablage gestellt werden kann.
  
* Button zum Ein-/Ausklappen der Filteranzeige

  Der Button zeigt im eingeklappten Zustand ein schwarzes, nach oben weisendes Dreieck. Bei Betätigung klappt der Filterbereich auf die zuvor verwendete Höhe aus.

  Im ausgeklappte Zustand Zustand zeigt der Button ein schwarze, nach unten weisendes Dreieck. Bei Betätigung kollabiert die Filteranzeige (klappe ein).

Es ist eine Konfigurationsoption, ob beim Einklappen (collapse) der Filteranzeige die Statuszeile sichtbar bleiben soll oder nicht.  Soll sie sichtbar bleiben, dann bleibt sie beim Einklappen der Filteranzeige am unteren Bildschirmrand sichtbar.

Soll sie nicht sichtbar bleiben, dann verschwindet auch die Statuszeile der Filteranzeige aus der Anzeige. Der Button zum Ausklappen kann dann nicht mehr betätigt werden. Stattdessen erscheint am unteren Bildschirmrand horizontal mittig zentriert ein halbtransparenter Anfasser, mit dem die Filteranzeige wieder "hochgezogen" werden kann.

Alternativ kann mit F4 die Filteransicht ein-/ausgeklappt werden (je nach vorherigem Zustand).

Standard ist: "Kopfbereich bleibt sichtbar".

Für alle anderen Funktionen, die über Aktionselemente in der Statuszeile ausgelöst werden können, ebenfalls Hotkeys vorsehen und dokumentieren.

### Eingabebereich

Direkt unter dem Kopfbereich der Filteranzeige ist ein Eingabebereich platziert (ohne Zwischenraum). Bei einem Einklappen (collapse) der Filteranzeige verschwindet dieser Eingabebereich aus der Anzeige.

Hier kann der Benutzer schnell einen einzelnen Filter-Suchtext oder -ausdruck eingeben - oder aus einer Liste der letzten n verwendeten Filterausdrücke oder aus der Liste der Favoriten im aktuellen Konfigurationssatz auswählen (bzgl. Konfigurationssatz und Favoriten siehe das Dokument "[A1] Konfigurationen für angezeigte Dateien.md").

Die Liste der letzten n verwendeten Filterausdrücke wird programmweit geführt (ist also in allen Tabs mit gleichem Inhalt verfügbar). Die Anzahl n ist eine Konfigurationsoption. Standardwert ist 50. Die Liste ist in der Reihenfolge der letzten Verwendung absteigend sortiert. Identische Einträge werden nicht mehrfach in die Liste aufgenommen - sie wechseln ggf. ihren Listenplatz von der aktuellen Position zum Kopf der Liste.

Für alle Optionen Hotkeys vorsehen. Für die Optionen rechts der Eingabezeile so, dass sie bei laufenden Eingaben in die Eingabezeile an-/abgewählt werden können, ohne dass die Eingabezeile verlassen wird.

#### Elemente im Eingabebereich

Wenn im folgenden die "Favoritenliste" genannt wird, dann handelt es sich immer um die entsprechende Favoritenliste des Konfigurationssatzes, der aktuell vom Benutzer ausgewählt worden ist - bzw. um diejenige, die automatisch aktiv geworden ist (im Zweifel um den "[default]" Satz).

Von rechts nach links:

* Ein Button zum Aufruf eines Dialogs zur Verwaltung der Favoritenliste von Suchtexten/-ausdrücken (bzw. der Gruppen von Suchtexten/-ausdrücken).

  Symbol ist ein Stern, Beschriftung ist "Favorites...".

  Dieser Dialog wird in einer späteren Phase erstellt. Zunächst bei Betätigung des Buttons eine Messagebox mit einem Hinweistext und einem OK-Button anzeigen.

* Ein Button, der den aktuellen Suchtext-/ausdruck der Liste der Favoriten hinzufügt.

  Symbol ist eine großes Plus, Beschriftung ist "Add"

  Ist in der folgenden Eingabezeile kein Suchtext/-ausdruck angegeben, dann ist der Button inaktiv.

  Handelt es sich bei der Eingabe um einen Suchausdruck (also einen regulären Ausdruck), dann erfolgt eine Prüfung auf syntaktische Korrektheit. Der Ausdruck wird nur dann in die Favoritenliste übernommen, wenn die Prüfung erfolgreich war. Bei einem Misserfolg wird die Statusanzeige wie oben beschrieben ausgelöst und die nebenliegende Eingabezeile blinkt 3x auf.

  Ist ein exakt gleicher Eintrag bereits in der Favoritenliste enthalten, dann wird der Suchtext/-ausdruck nicht nochmals dort aufgenommen.

  Wird der Suchtext/-ausdruck in der Favoritenliste aufgenommen, dann bleiben die Bezeichnung und der Beschreibungstext zunächst leer.

* Eingabezeile für Suchtexte/-ausdrücke

  Die Eingabezeile hat Spring-Verhalten - füllt also nach rechts immer den verfügbaren Platz. Alle Elemente rechts davon sind rechtsbündig.

  Aussehen und Verhalten der Eingabezeile werden weiter unten beschrieben.

* Gruppe aus zwei Radiobuttons für die Auswahl Regex oder Suchtext

  Die Radiobuttons werden als Toggle Button angezeigt. Zwischen den Buttons keine Lücke.

  Standardoption ist "Regex".

  * Option: Regex

    Symbol ".*" (ohne die Anführungszeichen), Beschriftung "Regex"

  * Option: Suchtext

    Symbol "Aaa" (ohne die Anführungszeichen), Beschriftung "Textsearch"

* Toggle Button für "Groß-/Kleinschreibung ignorieren"

  Standardoption ist "Nicht ignorieren" (der Button ist also nicht betätigt).

  Symbol: "Ab" (ohne die Anführungszeichen); Beschriftung "Ignore Case".

* Toggle Button für "Ganzes Wort suchen"

  Standardoption ist abgewählt (der Button ist also nicht betätigt).

  Der Button ist nur bedienbar, wenn die Option "Suchtext" gewählt ist - ansonsten ausgegraut/inaktiv.

  Symbol: "ab" (ohne die Anführungszeichen) mit darunter liegender eckiger Klammer, die die beiden Buchstaben umfasst; Beschriftung "Whole word".

* Toggle Button für "Suchergebnis umkehren"

  Standardoption ist abgewählt (der Button ist also nicht betätigt).

  Symbol: "!" (ohne die Anführungszeichen); Beschriftung "Invert match".

  

#### Eingabezeile für Suchtexte/-ausdrücke

Es handelt sich um eine Eingabezeile, in der der Benutzer schnell einen einzelnen Suchtext-/ausdruck eingeben - oder eine Suchgruppe wählen kann. Über eine Konfigurationsoption kann eine Schriftauswahl erfolgen. Standardmäßig ist sie monospaced gemäß der für die Anwendung festgelegten automatischen Wahl.

Wird die Suchansicht ausgeklappt (per Maus oder Hotkey), dann ist diese Eingabezeile das aktive Steuerelement. Die Eingabezeile selber hat einen eigenen globalen Hotkey (Fx - z.B. F2). Bei Betätigung wird die Suchansicht ausgeklappt, falls sie eingeklappt/ausgeblendet war - auf jeden Fall wird die Eingabezeile das aktive Steuerelement.

Ähnlich einer Combobox wird eine Liste bestehend aus den definierten Favoriten [im aktuellen Konfigurationssatz] und den letzten n Eingaben angeboten. Die Liste kann (per Maus oder Hotkey) ein- und ausgeklappt werden. Auf Basis dieser Liste wird beim Tippen in der Eingabezeile Autovervollständigung angeboten.

Für das Ein-/Ausklappen der Liste wird rechtsbündig in der Eingabezeile (oder direkt rechts daneben) ein Button mit Symbol "nach unten weisendes Dreieck" (nie ein Beschriftungstext) angeboten.

Der Benutzer soll hier schnell einen einzelnen Suchtext/-ausdruck angeben können. Gemäß der Beschreibung handelt es sich immer um "Gruppen von Suchtexten/-ausdrücken". Aber wenn der Benutzer hier eine direkte Eingabe macht, resultiert dies in einer Gruppe mit einem Element.

Weiteres folgt weiter unten.

Links neben dem Dreieck Symbol ist ein weiteres Symbol angeordnet: Ein Stiftsymbol (nie ein Text). Bei Betätigung wird ein Bearbeitungsdialog für eine Gruppe von Suchtexten/-ausdrücken aufgerufen, in dem die aktuell gewählte Gruppe bearbeitet werden kann - oder eine neue Gruppe mit einem Eintrag der bisherigen Eingabe. 

Dieser Dialog wird zu einem späteren Zeitpunkt implementiert. Bei Betätigung dieses Symbols deshalb zunächst eine Messagebox mit Hinweistext und OK-Button anzeigen.

**Somit kann der Benutzer zunächst nur einfache Suchtexte/-ausdrücke eingeben.**



#### Liste der Suchtexte/-ausdrücke

Die Liste umfasst die Favoriten von Suchtexten-/ausdrücken [des aktuellen Konfigurationssatzes] sowie die letzten n verwendeten Suchtexte/-ausdrücke (programmweit). Der Listeninhalt ist wie folgt aufgebaut:

```
Kopfzeile für Favoriten
Listeneinträge für Favoriten
Trennzeile
Listeneinträge der letzten n Suchtexte/-asudrücke
```

Die Kopfzeile der Favoriten hat folgenden Aufbau:

```
„★ Favorites (x) ▾“
```

(x) ist die Anzahl der definierten Favoriten.

Über den Button "▾" kann die Liste der Favoriten kollabiert oder ausgeklappt werden. Im kollabierten Zustand wird nur die Kopfzeile der Favoriten angezeigt (und die Trennzeile entfällt). Dieser Zustand wird programmweit für die laufende Sitzung der Anwendung persistiert, so dass sie in jedem Tab gleichartig Anwendung findet. Das Kollabieren/Ausklappen kann per Hotkey gesteuert werden.

Sind im aktuellen Konfigurationssatz keine Favoriten definiert, dann entfallen die Kopfzeile der Favoriten und die Trennzeile in der Anzeige.



Die Trennzeile ist ein einfacher durchgehender Strich.



Ein Listeneintrag umfasst mehrere Spalten mit folgenden Aufbau:

* links vier Symbole mit Informationen zum Sucheintrag und den gewählten Optionen

  Die Symbole sind stellungsgebunden - entfällt eine Darstellung, weil die Option irrelevant oder abgewählt ist, dann wird stattdessen Leerraum angezeigt. Die Symbole rechts davon rücken nicht nach links auf.

  * Regex oder Suchtext, falls Gruppe mit einem Eintrag  - ansonsten Gruppe

    Symbol ".*", falls ein Suchausdruck

    Symbol "Aaa", falls Suchtext

    Symbol "{☰", falls Gruppe mit mehr als einem Eintrag

  * Symbol "Ab", falls Groß-/Kleinschreibung ignoriert wird

  * Symbol "Aa" (mit unterliegender eckiger Klammer), falls Suche nach ganzem Wort aktiv ist

  * Symbol "!", falls invertierte Suchtreffer angewählt sind

* Bezeichner einer Gruppe (leer, falls Schnelleintrag oder nicht angegeben)

* Suchtext/-ausdruck

  Mit Ellipse "..." abgeschlossen, falls die Breite der Liste nicht für die vollständige Darstellung reicht.

  Bei einer Gruppe mit mehr als einem Eintrag erscheint hier "[x] ...". x ist die Anzahl der Einträge in der Gruppe und ... ist der Suchtext/-ausdruck des ersten Eintrags in der Gruppe.



Die Liste kann über einen Anfasse unten rechts in der Größe geändert werden.



#### Eingabeverhalten

Beim Tippen in der Eingabezeile erfolgt eine Autovervollständigung auf Basis der Suchtext-/ausdruck Favoriten und letzten verwendeten Einträge. Bei benannten Einträgen geht auch der Bezeichner ein.

Ist die Eingabezeile leer und die Liste wird ausgeklappt, dann filtern Eingaben die Liste. Treffer werden an beliebigen Orten (nicht nur am Anfang) von Bezeichner und Suchtext-/ausdruck gefunden und hervorgehoben dargestellt. Durch Druck auf ESC wird die Filterung aufgehoben - bei weiteren Eingaben dann wieder aufgenommen.

Ist die Eingabezeile nicht leer, wenn die Liste ausgeklappt wird, erfolgt keine Filterung.

Durch die Listenauswahl stehen auch Einträge zur Verfügung, die eine Gruppe von Suchtexten-/ausdrücken mit mehr als einem Eintrag repräsentieren. Die werden über ihren Bezeichner adressiert - falls keiner verfügbar ist, dann über den Inhalt des ersten Eintrags in der Gruppe. Ist eine solche Gruppe (mit mehr als einem Element) gewählt, dann kann die nicht über die Eingabezeile direkt editiert werden. Die Eingabezeile bekommt dann einen grauen Hintergrund und schaltet in den "Nur lesen" Modus. Der "nur Lesen" Modus kann per ESC verlassen werden - der Text in der Eingabezeile wird dann als Suchtext/-ausdruck angesehen (nicht mehr als Auswahl eines vorhandenen Suchgruppen Favoriten gleichen Namens oder ersten Eintrags).

Wird ein Listenelement gewählt und es handelt sich um einen Eintrag aus der Favoritenliste, dann wird links ein gelbes Sternsymbol angezeigt.

Wird ein Listenelement ausgewählt, dann werden auch die Steuerelement für die Optionen auf der rechten Seite entsprechend aktualisiert.

Eine Eingabe wird zur Filterung verwendet wenn

* Die Eingabe mit RETURN/ENTER abgeschlossen wird
* Der Start Button in der Kopfzeile betätigt wird
* Der Start-Filterung Hotkey betätigt wird

All diese Aktionen bei leerer Filtereingabe haben keine Auswirkung und werden ignoriert.

Handelt es sich um einen Suchausdruck (regulären Ausdruck), dann wird vor Aktivierung der Filterung die Syntax geprüft. Tritt ein Fehler auf, wird die Filterung nicht gestartet und die Statusanzeige im Kopfbereich wechselt in den Modus der Fehleranzeige (wie dort beschrieben).

Eingaben bei einer laufenden Filterung haben keine direkte Auswirkung auf diese.

Die Zeile bietet alle Editiermöglichkeiten eines Editors - z.B.

- navigieren in der Zeile (Cursortasten, Pos1, End usw.)
- markieren mit Tastatur oder Maus, wortweise markieren per Doppelklick, alles markieren per Ctrl-A oder dreifach Klick
- Nutzung der Zwischenablage: kopieren, ausschneiden, einfügen
- Rückgängig über alle Schritte bis zum Beginn der aktuellen Editiersitzung (aber max. 50 Schritte)
- Restaurieren des Zustands wie er bei Beginn der aktuellen Editiersession bestand (Inhalt der Textzeile und gewählte Optionen) durch 3x ESC (schnell).

Auch ein entsprechendes Kontextmenü bereitstellen.

Ergänzungen und Festlegungen (Rückfragen zu Phase 9):

* Start und "Filter Tail": Start (bzw. Neu starten) filtert über die gesamte Datei, bei gesetztem Haken "Filter Tail" zusätzlich das Tail. Standard: kein Tail (Haken nicht gesetzt).

  Geändert nach der Prüfung: Der Haken wirkt sofort - auch während einer laufenden Suche über die Datei und nach deren Ende. Anwählen schaltet das Tail-Filtern zu (ohne Lücke und ohne doppelte Treffer; ist die Suche über die Datei schon fertig, werden die seitdem angehängten Zeilen nachgeholt), Abwählen beendet es; Statussymbol und Statustext folgen. Wird der Haken danach wieder angewählt, markiert die Liste die Lücke. Nach Stopp bzw. ohne Lauf: siehe unten ("Filter Tail" ohne aktive Suche).

* Pause/Fortsetzen und Stopp wirken auf den gesamten Lauf (Suche über die Datei und Tail gemeinsam).

* Hotkeys (global für den aktiven Tab):

  | Taste | Funktion |
  | ----- | -------- |
  | F6 | Eingabezeile aktivieren (klappt die Filteransicht bei Bedarf aus) |
  | F4 | Filteransicht ein-/ausklappen |
  | F9 bzw. ENTER in der Eingabezeile | Start / Neu starten |
  | Ctrl+F9 | Pause / Fortsetzen |
  | Shift+F9 | Stopp |
  | F7 | "Filter Tail" umschalten |
  | Shift+F7 | "Follow Filter Tail" durchschalten (Automatik -> immer -> nie -> Automatik) |
  | Ctrl+F8 | Clear (bewusst nicht F8 allein - "zu gefährlich") |
  | Alt+R / Alt+T | Regex / Textsearch - auch während der Eingabe, ohne die Eingabezeile zu verlassen |
  | Alt+C / Alt+W / Alt+I | Ignore Case / Whole word / Invert match - ebenso |
  | Alt+Cursor runter | Liste ein-/ausklappen; in der offenen Liste klappt Ctrl+Leertaste den Favoritenbereich ein/aus |
  | Ctrl+D | aktuellen Suchtext/-ausdruck den Favoriten hinzufügen |
  | Ctrl+Shift+D | Favoriten-Dialog |
  | Ctrl+E | Gruppe bearbeiten (Stiftsymbol) |

  F5 ist für eine manuelle Aktualisierung der aktuellen Ansicht reserviert (spätere Phase) und wird nicht anderweitig belegt. Das bisherige Provisorium F5-F9 und die fest eingebaute Beispiel-Filterliste entfallen.

* Speicherung: Der Verlauf der letzten n Filterausdrücke wird immer global geführt und persistiert - über alle Konfigurationssätze hinweg. Die Favoriten gehören zum Konfigurationssatz; solange es nur den Satz "[default]" gibt, werden sie für diesen gespeichert. Bis zur Konfigurationsschicht liegen beide in der Registry (HKCU, wie die Liste der zuletzt geöffneten Dateien). Der eingeklappte Zustand des Favoritenbereichs der Liste und die Größe der Liste gelten für die laufende Sitzung.

* Die Filteransicht ist immer vorhanden und startet eingeklappt (Kopfbereich unten sichtbar bzw. nur der Anfasser). Der Symbolleisten-Button "Filter" klappt sie wie F4 ein/aus.

* Statussymbol: pausiert erscheint das jeweilige Symbol in Grau; gestoppt bzw. fertig (ohne Tail) der graue Kreis.

* Aktivitätsanzeige: grau, solange keine Filteroperation läuft. Während der Suche über die Datei zeigt sie den Treffer-Durchsatz; filtert nur noch das Tail, ist sie grau nach 10 s ohne Änderung der Datei (geändert nach der Prüfung - bei der Suche über die Datei blieb sie grau).

* Statusanzeige: Statussymbol und Aktivitätsanzeige stehen in einem gemeinsamen Rahmen mit gerundeten Ecken (nach der Prüfung).

* Trefferansicht: Ohne Tail-Filterung bleibt sie am Beginn der Suchergebnisse stehen und folgt nicht. Mit Tail bestimmt der Button "Follow Filter Tail" (rechts neben "Filter Tail", drei Zustände, Klick bzw. Hotkey Shift+F7 schalten Automatik -> immer -> nie -> Automatik) das Folgen:

  * immer (gedrückt): Ist "Filter Tail" aktiv, springt die Anzeige an das Ende (falls es nicht schon sichtbar ist) und folgt - neue Treffer holen sie immer wieder ans Ende.
  * nie (Querstrich): Die Anzeige folgt nie, auch nicht, wenn der Benutzer zum Ende rollt.
  * Automatik ("A", Standard): wie die Hauptansicht - Rollen zum Ende nimmt das Folgen auf, Rollen von dort nach oben oder der Edit-Modus beenden es. Aktiviert der Benutzer "Filter Tail", springt die Anzeige an das Ende und folgt.

* Beschriftung der Buttons: in der Kopfzeile Standard "Symbol und Text" wie in der Symbolleiste der Anwendung (geändert nach der Prüfung - einheitliche Formensprache, spart zunächst keinen Platz); im Eingabebereich Standard "nur Symbol". Beides ist je Bereich eine Konfigurationsoption.

* Buttons, die ihre Beschriftung wechseln (Start/Neu starten, Pause/Fortsetzen), haben eine feste Breite nach der längeren Beschriftung - die Kopfzeile springt nicht.

* "Filter Tail" ohne aktive Suche: Anwählen wechselt direkt in den Tail-Modus und filtert neu angehängte Zeilen - mit unveränderter Eingabe als Fortsetzung des bisherigen Laufs (die Liste bleibt; lief das Tail schon, markiert sie die Lücke), sonst als neuer Lauf nur mit Tail. Das gilt auch für an -> aus -> an.

* "Whole word" ist ausgegraut, solange nicht die Textsuche gewählt ist (ein gesetzter Haken wird dabei abgenommen und bei der Rückkehr zur Textsuche wiederhergestellt). Zwischen Regex|Textsearch und den übrigen Options-Buttons steht ein kleiner Abstand.

* Editiersitzung der Eingabezeile (Bezug für Rückgängig und 3x ESC): beginnt, wenn die Eingabezeile den Fokus erhält; endet mit Fokusverlust oder dem Start einer Filterung. 3x ESC gilt innerhalb von 1,5 s ohne andere Taste dazwischen.

* Gruppen mit mehr als einem Suchtext/-ausdruck können erst mit dem späteren Gruppen-Dialog angelegt werden; Datenmodell, Listendarstellung und der "Nur lesen" Modus werden aber bereits umgesetzt.

* Symbole: aus Fugue-Icons (Start, Pause, Stopp, Neu starten, Clear, Stern mit Stift für den Favoriten-Dialog, Stern mit Plus für "Add", einfacher Stern als Kennzeichen eines gewählten Favoriten, Stift); die Text-Symbole (".*", "Aaa", "Ab", "ab" mit Klammer, "!") und die Dreiecke werden von der Anwendung gezeichnet.

* Anordnung der Eingabezeile: die Optionen (Regex|Textsearch, Ignore Case, Whole word, Invert match) stehen rechts der Eingabezeile, Favorites... und Add links davon.



## Phase 10 - Bearbeitungsdialog Highlighting

Der Dialog dient der Definition von Highlighting Regeln. Er wird beim Aufruf bestückt mit den Highlighting Regeln des aktiven Konfigurationssatzes (und das ist bis auf weiteres immer "[default]"). Die Regeln, die im Dialog definiert werden, sollen in der aktiven Anzeige bereits on the fly angewendet werden (als eine Art Livevorschau). Sie sollen aber erst nach Beendigung des Dialogs mit OK endgültig in den Konfigurationssatz übernommen werden. Wird der Dialog abgebrochen (oder einfach geschlossen), dann sollen alle Änderungen am Regelsatz des Highlighting verworfen werden. Wurden zwei oder mehr Regeln verändert, hinzugefügt oder gelöscht dann mit einer Warnmeldung, die darauf hinweist und die Rückkehr zum Dialog ermöglicht.

Der Dialog wird bezogen auf AVTail immer im Vordergrund angezeigt - ist aber nicht modal.

Das funktionale Innenleben des Dialogs als eigenständiges Control umsetzen - wir brauchen es nochmal im Bearbeitungsdialog für die Konfigurationssätze.

Das Dialogfenster kann in der Größe verändert werden. Eine Minimalgröße, die sich durch die Minimalgröße des Controls zur Bearbeitung des Regelsatzes ergibt, kann nicht unterschritten werden. Die Größenänderung wird nicht persistiert - bei erneutem Aufruf des Dialogs erscheint der wieder in seiner Standardgröße.

Im Dialog erscheint oben das Control für die Definition der Highlighting Regeln. Darunter mittig zentriert Buttons für OK und Cancel.

### Aufbau des Controls zur Definition der Highlighting Regeln

Das Control ist vertikal in drei Bereiche gegliedert - von oben nach unten:

* Hauptelement ist eine Liste der Highlighting Regeln

  Der Aufbau ist im nächsten Abschnitt beschrieben.

  Die Liste wächst/schrumpft bei Größenänderung vertikal und horizontal.

  In der Liste kann per Mausklick ein Eintrag angewählt werden - dies ist dann der aktuelle Eintrag. Die Einstellungen des aktuellen Eintrags werden in die Steuerelemente zur Bearbeitung im unteren Bereich übernommen.

* eine Buttonleiste

  Die Buttons haben alle dieselbe Breite und sind insgesamt horizontal mittig unter der Liste angeordnet. Zwischen den Buttons liegt standardmäßig eine schmale Lücke von 8 Pixeln. Die Buttonleiste in der Standarkonfiguration bestimmt die horizontale Mindestgröße des Controls.

  Wird die Breite des Controls vergrößert, wachsen die Abstände zwischen den Buttons bis auf maximal eine halbe Buttonbreite.

  * "Add"

    Der Liste einen neuen Eintrag hinzufügen mit den aktuellen Einstellungen aus den Bearbeitungscontrols (siehe unten). Ist die Liste leer, dann ist dies der erste Eintrag. War ein Eintrag in der Liste markiert, dann wird der neue Eintrag hinter diesem Eintrag ein- oder angefügt. War kein Eintrag in der Liste markiert, dann wird der neue Eintrag am Ende der Liste angefügt.

    Der neue Eintrag wird zum aktuellen Eintrag.

    Add kann nicht ausgeführt werden, wenn die Eingabezeile für den Suchtext/-ausdruck keinen Inhalt aufweist.

  * "Update"

    Den aktuellen Bearbeitungsstand aus den Steuerelementen zur Bearbeitung im unteren Bereich in den aktuellen Eintrag der Liste übernehmen (damit werden sie für die "on-the-fly" Anzeige verfügbar).

    Ist kein Eintrag in der Liste ausgewählt, dann ist Update nicht möglich.

    Update kann nicht ausgeführt werden, wenn die Eingabezeile für den Suchtext/-ausdruck keinen Inhalt aufweist.

  * "Delete"

    Den aktuellen Eintrag in der Liste löschen. Der folgende Eintrag wird zum neuen aktuellen Eintrag. Existiert kein folgender Eintrag dann der Eintrag davor.

    Delete kann nicht ausgeführt werden, wenn kein aktueller Eintrag ausgewählt ist.

  * "Clear"

    Alle Highlighting Regeln aus der Liste löschen. Sicherheitsabfrage vorsehen.

    Clear kann nicht ausgeführt werden, wenn die Liste leer ist.

  * "Move up"

    Den aktuellen Eintrag in der Liste eine Position nach oben verschieben. Der Eintrag bleibt der aktive Eintrag.

    Move up ist nicht möglich, wenn die Liste leer ist, kein Eintrag gewählt wurde oder der Eintrag bereits das erste Element der Liste ist.

  * "Move down"

    Analog zu "Move up" für Verschiebung des aktuellen Eintrags Richtung Ende der Liste.

* Bearbeitungsbereich

  Hier sind die Steuerelemente angeordnet, mit denen eine Highlighting Regel bearbeitet werden kann.

  * Farbauswahl für Vordergrund (Schriftfarbe) und Hintergrund

    Jedes Element besteht aus einer Combobox mit einer ausklappbaren Liste für die Farbauswahl. Die Combobox erlaubt keine Texteingaben. Die Listenelemente sind wie folgt:

    Default, Custom, Black, White, Red, Green, Blue, Yellow, Cyan, Magenta, Dark Red, Dark Green, Dark Blue, Dark Yellow, Dark Cyan, Dark Magenta  und Gray1 bis Gray7 für Graustufen. Jeder Listeneintrag zeigt links ein schwarzumrandetes Kästchen mit der Farbe und rechts den Namen der Farbe bzw. des Listenelements.

    "Default" ist der vom Benutzer konfigurierte Standardwert - oder der Standardwert der Anwendung (schwarz für Vordergrund/Schrift, weiß für Hintergrund), falls der Benutzer keine Konfiguration vorgenommen hat.

    "Custom" ist die zuletzt für die aktuelle Regel vom Benutzer explizit definierte Farbe. Hat der Benutzer keine Farbe definiert, dann ist das "Default". Der Benutzer kann explizit eine Farbe über einen Standard Farbauswahldialog definieren. Dafür befindet sich rechts neben der Combobox ein Button mit einem Farbkreis- (oder Torten-) Symbol.

    Die Standardbreite der Combobox wird so festgelegt, dass bei horizontaler Minimalgröße des Gesamtcontrols beide Farbauswahlgruppen (Combobox + Button für Farbauswahldialog) nebeneinander angeordnet werden können. Die beiden Auswahlgruppen werden insgesamt horizontal zentriert.

    Das Label sind "Foreground Color" bzw. "Background Color" und sind standardmäßig rechtsbündig oberhalb der Comboboxen angeordnet. Wird die Breite des Gesamtcontrols soweit erhöht, dass der Platz ausreichend ist, dann werden die Beschriftungen links der Combobox angeordnet (und geben so vertikalen Raum für die Liste frei).

  * Eingabebereich für den Suchtext/-ausdruck.

    Dieser arbeitet analog zum Eingabebereich für die Filter Suchtexte/-ausdrücke in der Suchansicht (s.o.). Es gibt eine Historie der letzten n (Standard n=50) Suchtexte-/ausdrücke für das Highlighting (global für die Anwendung persistiert). Allerdings gibt es keine Favoriten. Ansonsten verhält sie sich bzgl. der Listenansicht, Autovervollständigung bzw. Filterung der Liste gleich. Auch die Gestaltung ist analog (monospaced Schrift etc.).

    Die Optionen (Radiobuttons für Regex/Text, Optionstoggle für Ignorieren Gro-/Kleinschreibung, ganzes Wort, invertierte Treffer)  werden bei Standardbreite oberhalb der Texteingabezeile rechtsbündig angeordnet (Gestaltung wie im Eingabebereich der Suchansicht). Wird das Gesamtcontrol horizontal vergrößert, wächst die Eingabezeile in der Breite. Wird soweit vergrößert, dass bei Anfangsgröße der Texteingabezeile alle Optionen rechst daneben Platz haben, dann werden sie dort angezeigt (und geben vertikalen Platz für die Liste frei). Danach bleiben die Optionen rechtsbündig und die Eingabezeile wächst wieder in der Breite. Bei Verkleinerung vice versa.

  * Darstellungsoptionen

    Diese sind linksbündig zur Texteingabe angeordnet und so verteilt, dass sie bei Minimalgröße den verfügbaren Bereich ausnutzen. Wird horizontal vergrößert, dann wachsen die Abstände zwischen den Controls moderat auf max. 30 Pixel - danach werden die Controls als Ganzes mittig zentriert.

    * Umschaltung zwischen

      * "match only" (Symbol "\_□\_"), um nur die Suchtreffer innerhalb einer Zeile zu formatieren
      * "whole line" (Symbol: ein liegendes Rechteck so breit wie das Symbol "match only" insgesamt), um die gesamte Zeile mit einem Suchtreffer zu formatieren

      "whole line" ist der Standardwert; Standarddarstellung mit Symbol und Text

    * Checkbox Bold - Standard abgewählt

    * Checkbox Italic - Standard abgewählt

    * Combobox zur Schriftauswahl (kann aus der Symbolleiste übernommen werden) - links davon eine Checkbox, die die Schriftauswahl aktiv schaltet (ist sie abgewählt, wird die Standardeinstellung des Konfigurationssatzes verwendet bzw. der Anwendung; die Darstellung ist dann ausgegraut - zeigt aber den Aktualwert).

    * Combobox zur Auswahl der Schriftgröße (kann prinzipell aus der Symbolleiste übernommen werden hat aber zusätzliche Einträge zur Auswahl +10%, +20%, +30%, -10%, -20%, -30% - siehe "[10] AVTail - Text Highlighting.md")  - links davon eine Checkbox, die die Größenauswahl aktiv schaltet (ist sie abgewählt, wird die Standardeinstellung des Konfigurationssatzes verwendet bzw. der Anwendung; die Darstellung ist dann ausgegraut - zeigt aber den Aktualwert).

    * Ein Button zum Aufruf eines Auswahldialogs für Schriftoptionen

      Zusätzlich für unterstrichen, durchstrichen, doppelt durchstrichen, gesperrt - und zur Auswahl von Schriftart und -größe. Vorgaben sind die aktuellen Einstellungen. Wird eine Schriftart oder Größe explizit gewählt, dann wird das in den Steuerelementen für Schriftauswahl und -größe entsprechend angezeigt - und die Checkboxen werden aktiviert. Werden die Standardoptionen gewählt, dann wird das ebenfalls entsprechend angezeigt aber die Checkboxen werden entsprechend abgewählt.

      Der Dialog braucht eine Option, die Standardwerte einzustellen.

Die vertikale Minimalgröße des Controls ist wie folgt festgelegt: Platzbedarf wie für die Minimalbreite beschrieben - und das Listenelement so hoch, dass zehn Einträge sichtbar sind.

### Aufbau der Liste für Highlighting Regeln

Jeder Listeneintrag ist wie folgt aus drei Abschnitten aufgebaut - von links nach rechts:

* links vier Symbole mit Informationen zur Regel und den gewählten Optionen

  Analog zur Anzeige in der Liste zur Suchansicht.

  Die Symbole sind stellungsgebunden - entfällt eine Darstellung, weil die Option irrelevant oder abgewählt ist, dann wird stattdessen Leerraum angezeigt. Die Symbole rechts davon rücken nicht nach links auf.

  * Regex oder Suchtext, falls Gruppe mit einem Eintrag  - ansonsten Gruppe

    Symbol ".*", falls ein Suchausdruck

    Symbol "Aaa", falls Suchtext

  * Symbol "Ab", falls Groß-/Kleinschreibung ignoriert wird

  * Symbol "Aa" (mit unterliegender eckiger Klammer), falls Suche nach ganzem Wort aktiv ist

  * Symbol "!", falls invertierte Suchtreffer angewählt sind

  * Art der Formatierung

    Symbol "\_□\_" für "match only"

    Symbol: liegendes Rechteck für "whole line"

* Mittig der Suchtext-/ausdruck der Regel

  Der mittlere Abschnitt ist größenveränderlich, wenn die horizontale Größe wächst/schrumpft und nimmt den verfügbaren Raum ein.

  Reicht der Platz nicht aus, den gesamten Text darzustellen, dann erscheint rechts eine Ellipse (...).

* Rechts ein Demotext aus drei Worten

  Wenn "match only", dann wird das mittlere Wort so formatiert als ob die Regel einen Treffer gelandet hätte.

  Wenn "whole line", dann werden alle Worte entsprechend formatiert.

Ergänzungen und Festlegungen (Rückfragen zu Phase 10):

* Farbauswahl "Default" bedeutet "nicht gesetzt": Die Regel legt die Farbe nicht fest; nach dem Layering aus [10] wirkt dann die Farbe einer niedriger priorisierten Regel bzw. die Standardanzeige.
* "HighlightAlways" aus [10] ist im Bearbeitungsbereich bedienbar: Toggle-Button "Always" neben match only/whole line, nur bei "match only" aktiv. In der Regelliste zeigt ein weiteres Symbol (∀) die Option an.
* Ohne gespeicherte Regeln ist die Liste leer (kein Highlighting) - die bisherigen Beispielregeln entfallen.
* Aufruf zusätzlich über View -> "Highlighting Rules..." und Strg+H. Ist der Dialog bereits offen, holt ein Aufruf ihn nur nach vorn. Der Button in der Symbolleiste ist auch ohne geöffnete Datei aktiv.
* OK mit nicht übernommenen Eingaben in den Bearbeitungscontrols: Rückfrage "übernehmen?" mit Ja / Nein / Zurück zum Dialog. Ja führt Apply aus (ohne aktuellen Eintrag Add).
* Für die Warnung bei Cancel zählt jede per "Move up"/"Move down" verschobene Regel als verändert (die Position bestimmt die Priorität) - nicht die dabei übersprungene Nachbarregel. Ist die ursprüngliche Reihenfolge wiederhergestellt, zählt kein Verschieben mehr.
* Demotext: variable Zeilenhöhe - ein Eintrag ist so hoch wie sein Demotext. Die Berechnung der Mindesthöhe legt die Standardhöhe eines Eintrags zugrunde; bei kleinerer Schrift bleibt die Standardhöhe erhalten.
* Enter in der Eingabezeile des Dialogs führt Apply aus (ohne aktuellen Eintrag Add). Hotkeys: Alt+R/T/C/W/I wie in der Suchansicht, Alt+M/H für match only/whole line, Alt+Y für Always; die Buttons und Checkboxen haben Mnemonics.

Ergänzungen und Festlegungen (Prüfung der Phase 10):

* Die Beschriftung der Farbauswahl ist linksbündig, wenn sie oberhalb der Combobox steht.
* "match only" und "whole line" teilen sich eine Position: ein Button, der bei jedem Klick umschaltet (Symbol und Text zeigen den Zustand).
* Bei "Font" und "Size" steht die Checkbox direkt vor der Combobox (zwischen Beschriftung und Combobox) - nur das Kästchen, ohne Text. Dessen Größe gibt Windows vor.
* Die Schriftgröße kann auch eingetippt werden (im Control und im Dialog für die Schriftoptionen): Punktgrößen von 4 bis 99 sowie +10%, +20%, +30%, -10%, -20%, -30%. Eine ungültige Eingabe wird bei Apply/Add bzw. OK gemeldet.
* Beim Ändern der Größe dürfen keine Reste der Steuerelemente stehen bleiben.
* Konfigurationsoption für die Anfangsgröße des Dialogs: "Minimal" (Mindestgröße, Standard) oder "Optimiert" (etwas größer).

## Phase 10A - Ergänzungen zum Highlighting Dialog

* Auch für Comboboxen der Farbauswahl einen Tooltip anzeigen.

* Die Buttons "Delete", "Move Up" und "Move down" können sich auch auf mehrere ausgewählte Einträge beziehen

  * Delete

    Sind mehrere Einträge in der Liste markiert, dann alle markierten Einträge löschen. Der erste verbleibende Eintrag hinter dem ersten markierten Eintrag wird zum neuen aktuellen Eintrag. Existiert kein folgender Eintrag dann der Eintrag davor.

    Sind keine Einträge explizit markiert, dann den aktuellen Eintrag in der Liste löschen. Der folgende Eintrag wird zum neuen aktuellen Eintrag. Existiert kein folgender Eintrag dann der Eintrag davor.

    Delete kann nicht ausgeführt werden, wenn keine Einträge markiert sind und kein aktueller Eintrag ausgewählt ist.

    Sind alle Einträge markiert, dann wirk Delete wie Clear.

    Ist mehr als ein Eintrag markiert, dann erfolgt eine Sicherheitsabfrage, bevor gelöscht wird. Der Text beinhaltet auch die Anzahl der markierten Einträge.

  * "Move up"

    Sind mehrere Einträge markiert, dann alle Einträge um einen Listenplatz nach oben verschieben. Die Einträge bleiben dabei markiert. Sobald der erste Eintrag an den Anfang der Liste gelangt ist, werden nur noch diejenigen markierten Einträge verschoben, vor denen sich noch nicht ausgewählte Einträge der Liste befinden. Die markierten Einträge rücken damit auf - die relative Position der markierten Einträge zueinander ändert sich aber nicht.

    Sind keine Einträge explizit markiert, dann den aktuellen Eintrag in der Liste eine Position nach oben verschieben. Der Eintrag bleibt der aktive Eintrag.

    Move up ist nicht möglich, wenn die Liste leer ist, kein Eintrag gewählt wurde oder der ausgewählte einzelne Eintrag bereits das erste Element der Liste ist bzw. bei mehreren ausgewählten Einträgen diese en bloc am Anfang der Liste liegen.

  * "Move down"

    Analog zu "Move up" für Verschiebung in Richtung Ende der Liste.

* Die Liste der Highlighting Regeln um eine Auswahl Checkbox ergänzen

  Checkbox zur Auswahl von Einträgen

  Über die Checkbox können mehrere Einträge gewählt werden (für Löschen, Verschieben).

  Im Kopfbereich eine Checkbox vorsehen, die alle Einträge markiert oder falls markierte Einträge vorhanden sind, alle Markierungen entfernt. Die Checkbox im Kopfbereich ist markiert, wenn alle Einträge der Liste markiert sind, nicht markiert, wenn alle Einträge in der Liste nicht markiert sind - und zeigt einen Tristate, wenn ein oder mehr Einträge in der Liste markiert sind (aber nicht alle).

* In der Liste der Highlighting Regel Tooltips anzeigen

  Die Tooltips sollen sich auf den jeweiligen Abschnitt, auf den die Maus weist, beziehen:

  * im linken Bereich (Anzeige der Symbole) soll der Tooltip für jedes Symbol den aktuellen Zustand visualisieren (also z.B. "Highlightig whole line" oder "Highlighting matches only" für die Highlighting Option usw.)
  * im mittleren Bereich soll der komplette Suchtext oder -ausdruck angezeigt werden
  * im Demotext Bereich rechts entfällt der Tooltip

* Im Tooltip für die Radio-Option "Whole line"/"Match only" das Symbol mit aufnehmen.

* Der Dialog erhält einen weiteren Button zu dessen Steuerung: Apply

  Über den Apply Button werden die Änderungen an den Highlighting Regeln in den Konfigurationssatz übernommen (so, wie bei Betätigung des OK-Buttons). Allerdings bleibt im Gegensatz zur Betätigung des OK-Buttons der Dialog geöffnet.

* Der Dialog ist aktiv und in der Hauptansicht wird der Konfigurationssatz geändert

  Die Änderung des Konfigurationssatzes kann eine manuelle Operation des Benutzers sein - oder sich durch den Wechsel in einen anderen Tab ergeben.

  Der Inhalt des Dialogs wird entsprechend des neuen Konfigurationssatzes aktualisiert. Liegen Änderungen vor, dann erfolgt ein modaler Dialog, der darauf hinweist und dem Benutzer die Wahl lässt, ob die Änderungen in den vorher aktiven Konfigurationssatz übernommen werden oder verworfen werden sollen. Der Dialogtext nennt den Namen des Konfigurationssatzes und die Anzahl der geänderten Highlighting Regeln.

Ergänzungen und Festlegungen (Rückfragen zu Phase 10A):

* Das Symbol im Tooltip für "Whole line"/"Match only" erscheint als Titel des Tooltips (Symbol und Zustand, z.B. "Highlighting whole line"), darunter der Erklärungstext.
* Der Tooltip der Farbauswahl nennt neben der Erklärung die aktuelle Farbe mit ihrem RGB-Wert (bei "Default" nur "Default").
* Markieren und aktueller Eintrag sind getrennt: Ein Klick auf die Checkbox ändert nur die Markierung, ein Klick in den Rest der Zeile wählt den aktuellen Eintrag. Die Leertaste schaltet die Markierung des aktuellen Eintrags um, Strg+A wirkt wie die Checkbox im Kopfbereich.
* Den Wechsel des Konfigurationssatzes gibt es noch nicht (nur "[default]"). Der Dialog erhält die Schnittstelle samt Abfrage; ausgelöst wird sie mit den Konfigurationssätzen.

Ergänzungen und Festlegungen (Prüfung der Phase 10A):

* Der Button "Apply" der Regelliste heißt "Update" (Alt+P bleibt) - zur Unterscheidung vom Button "Apply" des Dialogs.
* Die Liste der Highlighting Regeln hat einen Kopf, der wie bei einer Listenansicht formatiert ist, mit Überschriften für die Spalten: Checkbox, "Options", "Searchtext/-expression", "Demo".
* Der Kopf ist permanent sichtbar - auch wenn die Liste mehr Einträge enthält als in die Anzeige passen. Der vertikale Rollbalken beginnt unterhalb des Kopfs.
* Die Anzahl der markierten Einträge ("x of y marked") steht nicht im Kopf, sondern im Tooltip der Checkbox im Kopfbereich.

## Phase 11 - Bearbeitungsdialog für Suchtext/-ausdruck Favoriten

Der Dialog dient der Definition und Verwaltung von Favoriten für Suchtexte und -ausdrücke. Er wird beim Aufruf bestückt mit den Favoriten des aktiven Konfigurationssatzes (und das ist bis auf weiteres immer "[default]"). Die Änderungen, die im Dialog erfolgen, werden erst bei Betätigung des Buttons OK oder des Buttons Apply (s.u.) in den Konfigurationssatz übernommen. Wird der Dialog abgebrochen (oder einfach geschlossen), dann sollen alle Änderungen verworfen werden - allerdings erst nach einer einer Warnmeldung, die darauf hinweist und die Rückkehr zum Dialog ermöglicht.

Der Dialog wird bezogen auf AVTail immer im Vordergrund angezeigt - ist aber nicht modal.

Das funktionale Innenleben des Dialogs als eigenständiges Control umsetzen - wir brauchen es nochmal im Bearbeitungsdialog für die Konfigurationssätze.

Das Dialogfenster kann in der Größe verändert werden. Eine Minimalgröße, die sich durch die Minimalgröße des Controls zur Bearbeitung der Suchtext/-ausdruck Favoriten ergibt, kann nicht unterschritten werden. Die Größenänderung wird nicht persistiert - bei erneutem Aufruf des Dialogs erscheint der wieder in seiner Standardgröße.

Im Dialog erscheint oben das Control für die Verwaltung der Favoriten für Suchtexte/-ausdrücke. Darunter mittig zentriert die Buttons für OK, Apply und Cancel.

### Der Dialog ist aktiv und in der Hauptansicht wird der Konfigurationssatz geändert

Die Änderung des Konfigurationssatzes kann eine manuelle Operation des Benutzers sein - oder sich durch den Wechsel in einen anderen Tab ergeben.

Der Inhalt des Dialogs wird entsprechend des neuen Konfigurationssatzes aktualisiert. Liegen Änderungen vor, dann erfolgt ein modaler Dialog, der darauf hinweist und dem Benutzer die Wahl lässt, ob die Änderungen in den vorher aktiven Konfigurationssatz übernommen werden oder verworfen werden sollen. Der Dialogtext nennt den Namen des Konfigurationssatzes und die Anzahl der geänderten (hinzugefügten, gelöschten etc.) Favoriten.

### Aufbau des Controls zur Bearbeitung der Suchtext-/ausdruck Favoriten

Das Control ist vertikal in drei Bereiche gegliedert - von oben nach unten:

* Hauptelement ist eine Liste der Favoriten Einträge

  Der Aufbau ist im nächsten Abschnitt beschrieben.

  Die Liste wächst/schrumpft bei Größenänderung vertikal und horizontal.

  In der Liste kann per Mausklick ein Eintrag angewählt werden - dies ist dann der aktuelle Eintrag. Die Einstellungen des aktuellen Eintrags werden in die Steuerelemente zur Bearbeitung im unteren Bereich übernommen.

* eine Buttonleiste

  Die Buttons haben alle dieselbe Breite und sind insgesamt horizontal mittig unter der Liste angeordnet. Zwischen den Buttons liegt standardmäßig eine schmale Lücke von 8 Pixeln. Die Buttonleiste in der Standarkonfiguration bestimmt die horizontale Mindestgröße des Controls.

  Wird die Breite des Controls vergrößert, wachsen die Abstände zwischen den Buttons bis auf maximal eine halbe Buttonbreite.

  * "Add"

    Der Liste einen neuen Eintrag hinzufügen mit den aktuellen Einstellungen aus den Bearbeitungscontrols (siehe unten). Ist die Liste leer, dann ist dies der erste Eintrag. War ein Eintrag in der Liste markiert, dann wird der neue Eintrag hinter diesem Eintrag ein- oder angefügt. War kein Eintrag in der Liste markiert, dann wird der neue Eintrag am Ende der Liste angefügt.

    Der neue Eintrag wird zum aktuellen Eintrag.

    Add kann nicht ausgeführt werden, wenn die Eingabezeile für den Suchtext/-ausdruck keinen Inhalt aufweist.

  * "Update"

    Den aktuellen Bearbeitungsstand aus den Steuerelementen zur Bearbeitung im unteren Bereich in den aktuellen Eintrag der Liste übernehmen (damit werden sie für die "on-the-fly" Anzeige verfügbar).

    Ist kein Eintrag in der Liste ausgewählt, dann ist Update nicht möglich.

    Update kann nicht ausgeführt werden, wenn die Eingabezeile für den Suchtext/-ausdruck keinen Inhalt aufweist.

  * "Delete"

    Sind mehrere Einträge in der Liste markiert, dann alle markierten Einträge löschen. Der erste verbleibende Eintrag hinter dem ersten markierten Eintrag wird zum neuen aktuellen Eintrag. Existiert kein folgender Eintrag dann der Eintrag davor.

    Sind keine Einträge explizit markiert, dann den aktuellen Eintrag in der Liste löschen. Der folgende Eintrag wird zum neuen aktuellen Eintrag. Existiert kein folgender Eintrag dann der Eintrag davor.

    Delete kann nicht ausgeführt werden, wenn keine Einträge markiert sind und kein aktueller Eintrag ausgewählt ist.

    Sind alle Einträge markiert, dann wirk Delete wie Clear.

    Ist mehr als ein Eintrag markiert, dann erfolgt eine Sicherheitsabfrage, bevor gelöscht wird. Der Text beinhaltet auch die Anzahl der markierten Einträge.

  * "Clear"

    Alle Einträge aus der Liste löschen. Sicherheitsabfrage vorsehen.

    Clear kann nicht ausgeführt werden, wenn die Liste leer ist.

  * "Move up"

    Sind mehrere Einträge markiert, dann alle Einträge um einen Listenplatz nach oben verschieben. Die Einträge bleiben dabei markiert. Sobald der erste Eintrag an den Anfang der Liste gelangt ist, werden nur noch diejenigen markierten Einträge verschoben, vor denen sich noch nicht ausgewählte Einträge der Liste befinden. Die markierten Einträge rücken damit auf - die relative Position der markierten Einträge zueinander ändert sich aber nicht.

    Sind keine Einträge explizit markiert, dann den aktuellen Eintrag in der Liste eine Position nach oben verschieben. Der Eintrag bleibt der aktive Eintrag.

    Move up ist nicht möglich, wenn die Liste leer ist, kein Eintrag gewählt wurde oder der ausgewählte einzelne Eintrag bereits das erste Element der Liste ist bzw. bei mehreren ausgewählten Einträgen diese en bloc am Anfang der Liste liegen.

  * "Move down"

    Analog zu "Move up" für Verschiebung in Richtung Ende der Liste.

* Bearbeitungsbereich

  Hier sind die Steuerelemente angeordnet, mit denen ein Favoriten Eintrag für Suchtext/-ausdruck bearbeitet werden kann.

  * Eingabebereich für den Suchtext/-ausdruck.

    Dieser arbeitet analog zum Eingabebereich für die Filter Suchtexte/-ausdrücke in der Suchansicht (s.o.). Es gibt eine Historie der letzten n (Standard n=50) Suchtexte-/ausdrücke für das Highlighting (global für die Anwendung persistiert). Allerdings gibt es keine Favoriten. Ansonsten verhält sie sich bzgl. der Listenansicht, Autovervollständigung bzw. Filterung der Liste gleich. Auch die Gestaltung ist analog (monospaced Schrift etc.).

    Label oberhalb linksbündig.

    Die Texteingabe nimmt die gesamte verfügbare Breite ein und wächst/schrumpft mit dem Control.

    * Die Optionen (Radiobuttons für Regex/Text, Optionstoggle für Ignorieren Groß-/Kleinschreibung, ganzes Wort, invertierte Treffer)  werden bei Standardbreite oberhalb der Texteingabezeile rechtsbündig angeordnet (Gestaltung wie im Eingabebereich der Suchansicht).

      * Standardeinstellungen sind: Regulärer Ausdruck, Groß-/Kleinschreibung nicht ignorieren, ganzes Wort abgewählt, keine Treffer Invertierung

    * Syntaxprüfung für reguläre Ausdrücke

      Ist die Option "regulärer Ausdruck" gewählt, dann erfolgt bei Eingabe eine fortwährende Syntaxprüfung. Analog zu derjenigen bei Eingabe in der Filteransicht. Für die Status-/Fehleranzeige ein Label unterhalb der Texteingabebox vorsehen. Das Label wächst/schrumpft in der Breite mit der Textbox. Kann der Status-/Fehlertext dort nicht komplett angezeigt werden, wird eine Ellipse am Ende gesetzt - ein Tooltip zeigt immer den kompletten Status-/Fehlertext.

  * Zwei Texteingaben nebeneinander - von links nach rechts:

    * Texteingabe für einen Bezeichner

      Für den Favoriteneintrag kann ein Bezeichner angegeben werden. In der Auswahlbox für Suchtexte im Filterbereich wird dieser als Tooltip angezeigt, wenn der Mauszeiger über dem entsprechenden Eintrag steht. Der Inhalt des Tooltips wird weiter unten beschrieben.

      Die Eingabe ist optional.
  
      Die verwendete Schrift ist eine Proportionalschrift.
  
      Das Textfeld ist initial so breit, dass 20 Großbuchstaben W Platz finden. 
  
      Label oberhalb des Texteingabefelds linksbündig.
  
    * Texteingabe für einen Beschreibungstext.
  
      Für den Favoriteneintrag kann eine Beschreibung angegeben werden. In der Auswahlbox für Suchtexte im Filterbereich wird diese als Tooltip angezeigt, wenn der Mauszeiger über dem entsprechenden Eintrag steht. Der Inhalt des Tooltips wird weiter unten beschrieben.
  
      Die Eingabe ist optional.
  
      Die verwendete Schrift ist eine Proportionalschrift.
  
      Das Textfeld füllt immer den horizontal zur Verfügung stehenden Raum.
  
      Label oberhalb des Texteingabefelds linksbündig.
  
    Bei horizontaler Vergrößerung des Controls wachsen die beiden Texteingaben in der Breite im Verhältnis 1:3.

Die vertikale Minimalgröße des Controls ist wie folgt festgelegt: Platzbedarf wie für die Minimalbreite beschrieben - und das Listenelement so hoch, dass zehn Einträge sichtbar sind.

Im Filterbereich kann im Eingabebereich für die Suchtexte/-ausdrücke eine Liste ausgeklappt werden, die die Favoriten und die letzten n Suchtexte/-ausdrücke zur Auswahl anbietet. In dieser Liste für jeden Eintrag einen Tooltip anzeigen. Bei allen Einträge dort den kompletten Suchtext/-ausdruck anzeigen. - Bei Favoriten: Ist ein Name und/oder eine Beschreibung angegeben, dann einen mehrzeiligen Tooltip. In der ersten Zeile erscheint "Name: Beschreibung" oder "Name" oder "Beschreibung" - ja nach dem, welche Informationen zum Eintrag verfügbar sind. Darunter dann der komplette Suchtext/-ausdruck.

### Aufbau der Liste für Suchtext/-ausdruck Favoriten

Jeder Listeneintrag ist wie folgt aus fünf Abschnitten aufgebaut - von links nach rechts:

* Checkbox zur Auswahl von Einträgen

  Über die Checkbox können mehrere Einträge gewählt werden (für Löschen, Verschieben).

  Im Kopfbereich eine Checkbox vorsehen, die alle Einträge markiert oder falls markierte Einträge vorhanden sind, alle Markierungen entfernt. Die Checkbox im Kopfbereich ist markiert, wenn alle Einträge der Liste markiert sind, nicht markiert, wenn alle Einträge in der Liste nicht markiert sind - und zeigt einen Tristate, wenn ein oder mehr Einträge in der Liste markiert sind (aber nicht alle).

* links vier Symbole mit Informationen zum Favoriten

  Analog zur Anzeige in der Auswahlliste der Suchansicht.

  Über jedem Symbol wird ein Tooltip angezeigt, der die gesetzte Option beschreibt.

* Name zum Eintrag

  Schmale Ausgabe (6x W; Proportionalschrift); Ellipse, wenn Platz nicht ausreicht; Tooltip zeigt vollständigen Namen.

* Mittig der Suchtext-/ausdruck

  Der mittlere Abschnitt ist größenveränderlich, wenn die horizontale Größe wächst/schrumpft und nimmt den verfügbaren Raum ein.

  Reicht der Platz nicht aus, den gesamten Text darzustellen, dann erscheint rechts eine Ellipse (...).

  Ein Tooltip zeigt den kompletten Suchtext/-ausdruck.

* Rechts Anriss der Beschreibung

  Schmale Ausgabe (6x W; Proportionalschrift); Ellipse, wenn Platz nicht ausreicht; Tooltip zeigt vollständige Beschreibung.

### Tooltips für Auswahlliste im Filterbereich

Die Tooltips für die Auswahlliste im Filterbereich wie oben beschrieben adaptieren.

Ergänzungen und Festlegungen (Rückfragen zu Phase 11):

* Die Eingabe des Suchtexts/-ausdrucks bietet den Verlauf der Filter-Eingabe an (global, n=50) - ohne Favoriten.
* Cancel bzw. Schließen fragt schon ab einer geänderten (hinzugefügten, gelöschten, verschobenen) Favoriten nach.
* Favoriten mit mehreren Suchtexten/-ausdrücken (Gruppen) erscheinen in der Liste mit dem Gruppensymbol und "[x] " + dem ersten Ausdruck. Name und Beschreibung sind editierbar, Delete und Move wirken wie gewohnt. Die Eingabe zeigt den ersten Ausdruck grau und nur lesbar; Update übernimmt Name und Beschreibung und behält alle Ausdrücke der Gruppe (Esc macht daraus einen einzelnen, editierbaren Ausdruck).
* Die Statuszeile der Syntaxprüfung zeigt bei einem gültigen regulären Ausdruck grau "Valid regular expression", bei einem Fehler die Fehlermeldung; bei Textsuche bleibt sie leer. Der Tooltip zeigt immer den vollen Text.
* Ein doppelter Favorit (gleiche Ausdrücke mit gleichen Optionen) wird nicht übernommen: Ein Hinweis erscheint, und der vorhandene Favorit wird zum aktuellen Eintrag.
* Aufruf: Button "Favorites..." der Filteransicht, Strg+Umschalt+D und das Menü View → "Filter Favorites...". Der Dialog funktioniert auch ohne geöffnete Datei; ist er schon offen, kommt er nur nach vorn.
* Die Liste übernimmt die Gestaltung aus Phase 10A: Kopf mit Spaltenüberschriften (Checkbox, "Options", "Name", "Searchtext/-expression", "Description"), permanent sichtbar, Rollbalken unterhalb des Kopfs, Anzahl der markierten Einträge im Tooltip der Kopf-Checkbox, Leertaste/Strg+A zum Markieren. Die Buttons heißen wie im Highlighting-Dialog Add, Update, Delete, Clear, Move up, Move down; der Dialog hat OK, Apply und Cancel.
* Die Breiten der Spalten für Name, Suchtext/-ausdruck und Beschreibung kann der Benutzer im Kopf mit zwei Trennern (Name|Suchtext und Suchtext|Beschreibung) ändern: Name und Beschreibung behalten die gezogene Breite, der Suchtext füllt den Rest; Mindestbreiten werden eingehalten, ein Doppelklick auf einen Trenner stellt die Standardbreite (6x "W") wieder her. Die Breiten werden nicht persistiert - beim nächsten Öffnen gelten wieder die Standardbreiten. Gilt nur für die Favoritenliste, nicht für die Liste der Highlighting Regeln.

Ergänzungen und Festlegungen (Prüfung der Phase 11):

* Wird in der Filteransicht ein Favorit hinzugefügt (Strg+D bzw. Button "Add"), wird er wie bisher an die Liste der Favoriten angefügt. Ist der Favoriten-Dialog dabei offen, erscheint der Eintrag dort ebenfalls als letzter Eintrag der Liste.

## Phase 13

Diese Phase ermöglicht es dem Benutzer, Konfigurationssätze zu verwalten. Alle Stellen, die prinzipiell mit mehreren Konfigurationssätzen umgehen können sollen (es aber aktuell nicht müssen, weil nur der [default] Satz existiert), müssen geprüft werden bzw. muss dort die Integration erfolgen.

Das System der Konfigurationssätze soll wie folgt funktionieren:

* Es können beliebig viele Konfigurationssätze definiert werden.

  * Der Konfigurationssatz "[default]" existiert immer und kann vom Benutzer zwar geändert aber nicht gelöscht oder umbenannt werden.

* Für jede Ansicht (Datei in einem Tab) ist ein Konfigurationssatz individuell gewählt bzw. wählbar

  Das gilt auch für Tabs, die dieselbe Datei beinhalten (es können unterschiedliche Konfigurationssätze gewählt sein).

* Ein Konfigurationssatz besteht aus

  * spezifischen Einstellungen zum Konfigurationssatz

    * ein eindeutiger Name (Pflicht)

    * eine Beschreibung (optional)

    * ein Kennzeichen, ob der Konfigurationssatz in Auswahllisten verfügbar sein soll

      * der [default] Konfigurationssatz ist immer verfügbar

    * ein Namensmuster, dass beim Öffnen einer Datei herangezogen wird, und, falls es passt, den betreffenden Konfigurationssatz initial für diese Datei auswählt.

      Optional kann die Berücksichtigung eines Konfigurationssatzes explizit abgewählt werden.

      Der erste Treffer wird verwendet.

      Das Namensmuster kann ein Glob-Muster oder regulärer Ausdruck sein.

      Erfolgt keine Angabe, dann wird der entsprechende Konfigurationssatz beim Öffnen einer Datei ignoriert.

  * Highlighting Regeln (Liste kann leer sein)

  * Suchtext/-ausdruck Favoriten (Liste kann leer sein)

  * Optional: Standardeinstellungen für die Anzeige (Schriftart, -größe, -auszeichnung, Vorder- und Hintergrundfarbe)

    Die Einstellungen für die Anzeige müssen jeweils aktiviert werden. Sie kommen dann statt der Standardeinstellungen des Programms zur Anwendung. Für eine nicht aktivierte explizite Einstellung kommt der betreffende Standardwert zum Einsatz.

    Der [default] Konfigurationssatz verwendet immer die Standardeinstellungen. Hier kann nicht übersteuert werden.

* Konfigurationssätze werden in einer Liste verwaltet

  Der Benutzer kann die Position eines Konfigurationssatzes in der Liste manuell festlegen. Dies dient der Festlegung der Reihenfolge, in der die Konfigurationssätze zur Auswahl beim Öffnen einer Datei bewertet werden.

  * Mit Ausnahme des [default] Konfigurationssatzes, der als Sonderfall immer auf dem ersten Listenplatz angezeigt wird.

  * Wird dem Benutzer eine Auswahlliste für Konfigurationssätze präsentiert, dann

    * werden dort nur Einträge angezeigt, für die die Anzeige nicht abgewählt wurde

    * wird der [default] Konfigurationssatz immer an erster Stelle angezeigt

    * die restlichen Listeneinträge so vorhanden alphabetisch aufsteigend

      Explizit nicht in der Reihenfolge, die der Benutzer festgelegt hat.

      Groß-/Kleinschreibung wird ignoriert.

* Beim Öffnen einer Datei (egal auf welche Art) wird ein initialer Konfigurationssatz ausgewählt

  * Die Auswahl erfolgt an Hand des hinterlegten Musters für den Namen/Pfad der Datei.

  * Sie beginnt mit dem zweiten Eintrag der Liste der Konfigurationssätze

    Der erste ist der [default] Eintrag.

  * Ist die Berücksichtigung eines Konfigurationsatzes explizit abgewählt oder kein Muster oder Ausdruck angegeben, dann wird der betreffende Konfigurationssatz bei der Suche übersprungen.

  * Ergibt sich kein Suchtreffer, dann wird der [default] Konfigurationssatz gewählt.

* Der Benutzer kann jederzeit einen anderen Konfigurationssatz wählen

  Die Parameter des neu gewählten Konfigurationssatzes werden dann direkt wirksam

  * das betrifft u.a. das Highlighting und die Favoritenliste der Suchtexte/-ausdrücke

    Die Listen aktualisieren sich direkt - ggf. auch die offenen Dialoge.

    Sind in den Dialogen ungespeicherte Änderungen vorhanden, dann erfolgt eine Hinweismeldung, die das Speichern erlaubt (im Hinweistext erscheint der Name der betreffenden Konfiguration, auf die sich das Speichern bezieht) - oder zum Verwerfen der Änderungen führt. Der Hinweistext nennt auch die Anzahl der Änderungen.

  * die Anzeige muss aktualisiert werden

    Wegen des mglw. geänderten Highlightings und/oder abweichenden Standardwerten zur Darstellung.

  Eine laufende Filteroperation bleibt vom Wechsel des Konfigurationssatzes unberührt.

* Für die Auswahl eines Konfigurationssatzes durch den Benutzer:

  * Ein Menüeintrag im View Menü, der die für die Auswahl freigegebenen Konfigurationssätze als Untermenüpunkte enthält

    Reihenfolge wie bei Listenansicht.

  * Eine Combobox in der Symbolleiste

    Position: Links von der Combobox zur Auswahl der Zeichenkodierung

    Die Combobox zeigt immer den aktuell aktiven Konfigurationssatz an (wichtig bei Wechsel des Tabs, da für jeden Tab ein eigener Konfigurationssatz gewählt sein kann)

* Wählt der Benutzer das Zurücksetzen der Darstellungsoptionen auf die Standardwerte, kommen die Standardwerte des aktuell  ausgewählten Konfigurationssatzes zum Zuge.

* Änderungen am Highlighting oder den Such-Favoriten beziehen sich immer auf den aktuellen Konfigurationssatz im aktiven Tab.

### Bearbeitungsdialog für Konfigurationssätze

Der Dialog vereint zwei Aufgaben: die Verwaltung der Liste der Konfigurationssätze und die Bearbeitung eines einzelnen Konfigurationssatzes. Dazu ist er als Master-Detail-Dialog aufgebaut: links die Liste der Konfigurationssätze, rechts der in der Liste gewählte Konfigurationssatz. Darunter mittig zentriert die Buttons OK, Apply und Cancel.

```
+- Configuration Sets -------------------------------------------------------------+
| Sets                   | Configuration set "Service logs"                        |
| +--------------------+ | [General] [Highlighting] [Favorites] [Display]          |
| | [default]          | | +-----------------------------------------------------+ |
| | Service logs   *   | | | Name         [Service logs                        ] | |
| | IIS                | | | Description  [Logs of the backend services       ] | |
| | (Old format)       | | | [x] Show in selection lists                         | |
| |                    | | | --- File name pattern ----------------------------- | |
| |                    | | | [x] Use for new files  (o) Glob ( ) Regex           | |
| |                    | | | Pattern [**\services\*.log                        ] | |
| +--------------------+ | | Test    [C:\logs\services\a.log] -> matches; would  | |
| [New] [Copy] [Delete]  | |         be chosen (first match)                     | |
| [Move up] [Move down]  | +-----------------------------------------------------+ |
|------------------------+---------------------------------------------------------|
|                            [ OK ]  [ Apply ]  [ Cancel ]                         |
+----------------------------------------------------------------------------------+
```

Der Dialog ist modal. Sind beim Aufruf der Highlighting Dialog und/oder der Favoriten Dialog geöffnet, dann fragen diese zuvor nach ungespeicherten Änderungen (übernehmen, verwerfen oder den Aufruf abbrechen) und werden geschlossen. So bearbeiten nie zwei Dialoge gleichzeitig dieselben Daten.

Das Dialogfenster kann in der Größe verändert werden. Die Minimalgröße ergibt sich aus der Breite der Liste plus der Minimalbreite des breitesten Bearbeitungscontrols (Highlighting) und der Minimalhöhe des höchsten Bearbeitungscontrols. Die Größenänderung wird nicht persistiert.

#### Liste der Konfigurationssätze (links)

* Der [default] Konfigurationssatz steht immer an erster Stelle, optisch abgesetzt und mit einem Schloss-Symbol.
* Die übrigen Konfigurationssätze stehen in der vom Benutzer festgelegten Reihenfolge - das ist die Reihenfolge, in der beim Öffnen einer Datei die Namensmuster geprüft werden (nicht alphabetisch). Ein kurzer Hinweis über der Liste erklärt das.
* Kennzeichen in der Liste:
  * ein Stern (*) für Konfigurationssätze mit ungespeicherten Änderungen
  * grau bzw. in Klammern: Konfigurationssätze, die nicht in Auswahllisten angezeigt werden
  * ein Symbol für Konfigurationssätze ohne aktives Namensmuster
* Buttons unter der Liste:
  * "New" - legt einen neuen, leeren Konfigurationssatz an (am Ende der Liste) und wählt ihn aus.
  * "Copy" - legt eine Kopie des gewählten Konfigurationssatzes an (auch von [default]), direkt hinter dem Original; der Name erhält einen eindeutigen Zusatz.
  * "Delete" - löscht den gewählten Konfigurationssatz nach Sicherheitsabfrage.

    Ist der [default] Konfigurationssatz gewählt, dann ändert der Button seine Beschriftung zu "Reset". Reset verwirft die Highlighting Regeln und die Suchtext/-ausdruck Favoriten des [default] Konfigurationssatzes - ebenfalls erst nach einer Sicherheitsabfrage.
  * "Move up" / "Move down" - verschieben den gewählten Konfigurationssatz in der Liste. Für [default] nicht möglich; ein Konfigurationssatz kann nicht vor [default] geschoben werden.
* Umbenannt wird über das Namensfeld auf der Seite "General".

#### Bearbeitung des gewählten Konfigurationssatzes (rechts)

Ein Titel nennt immer den Konfigurationssatz, der gerade bearbeitet wird. Darunter ein Tab-Control mit vier Seiten. Die gewählte Seite bleibt beim Wechsel des Konfigurationssatzes erhalten.

* "General" - die spezifischen Einstellungen des Konfigurationssatzes (neues Control)
  * Name (Pflicht; eindeutig, Groß-/Kleinschreibung wird ignoriert)
  * Beschreibung (optional)
  * Checkbox "Show in selection lists"
  * Namensmuster:
    * Checkbox, ob das Muster beim Öffnen einer Datei berücksichtigt wird
    * explizite Wahl Glob-Muster oder regulärer Ausdruck (Umschalter wie im Eingabebereich der Suchansicht); Standard ist Glob
    * Eingabe des Musters mit fortwährender Syntaxprüfung (Status-/Fehleranzeige wie im Favoriten Dialog)
    * Testfeld: Für einen eingegebenen Pfad wird angezeigt, ob das Muster passt - und welcher Konfigurationssatz beim Öffnen tatsächlich gewählt würde (erster Treffer gemäß Reihenfolge der Liste)
  * Beim [default] Konfigurationssatz sind Name, Checkbox und Namensmuster gesperrt; ein Hinweis erklärt warum.
* "Highlighting" - das Control zur Definition der Highlighting Regeln (Phase 10/10A)
* "Favorites" - das Control zur Bearbeitung der Suchtext/-ausdruck Favoriten (Phase 11)
* "Display" - die optionalen Standardeinstellungen für die Anzeige (neues Control)
  * je Einstellung eine Checkbox zum Aktivieren und das zugehörige Steuerelement: Schriftart, Schriftgröße, Auszeichnung (über den Schriftoptionen Dialog), Vorder- und Hintergrundfarbe (Farbauswahl wie im Highlighting Control)
  * eine nicht aktivierte Einstellung ist ausgegraut und zeigt den Standardwert des Programms
  * beim [default] Konfigurationssatz ist die Seite gesperrt - mit dem Hinweis, dass er immer die Standardeinstellungen des Programms verwendet

#### Übernehmen und Verwerfen

* Änderungen werden je Konfigurationssatz gesammelt (Stern in der Liste).
* Änderungen an den Highlighting Regeln und den Einstellungen der Anzeige wirken sofort (Vorschau) in allen Tabs, die den bearbeiteten Konfigurationssatz verwenden.
* OK übernimmt die Änderungen aller Konfigurationssätze und schließt den Dialog; Apply übernimmt sie und der Dialog bleibt geöffnet.
* Cancel (bzw. Schließen) verwirft alle Änderungen seit dem Öffnen bzw. dem letzten Apply und nimmt die Vorschau zurück - ab einer Änderung erst nach einer Warnmeldung, die die Anzahl der geänderten Konfigurationssätze nennt und die Rückkehr zum Dialog ermöglicht.
* Nicht übernommene Eingaben in einem Bearbeitungscontrol (z.B. ein Suchtext ohne Add/Update) werden beim Wechsel des Konfigurationssatzes oder der Seite sowie bei OK/Apply abgefragt.

Ergänzungen und Festlegungen (Rückfragen zu Phase 13):

* Beim Wechsel des Konfigurationssatzes gelten dessen Standards der Anzeige (bzw. die des Programms) wie beim Reset: Schriftart, -größe, -auszeichnung, Farben und Zeichenkodierung. Der Zeilenabstand bleibt erhalten.
* Reset in der Symbolleiste setzt die Standards des Konfigurationssatzes und den Zeilenabstand 0.
* Die Zeichenkodierung gehört zu den Standardeinstellungen der Anzeige eines Konfigurationssatzes.
* Glob-Muster ohne `\` bzw. `/` prüfen nur den Dateinamen, mit Trennzeichen den kompletten Pfad. `*` passt nicht über Trennzeichen hinweg, `**` schon. Reguläre Ausdrücke suchen im kompletten Pfad. Beide ignorieren Groß-/Kleinschreibung.
* Aufruf des Dialogs: View → "Configuration Sets..." (Strg+Umschalt+K) und der letzte Eintrag der Combobox in der Symbolleiste ("Edit configuration sets...").
* Migration: Die bisherigen Schlüssel der Highlighting Regeln und Favoriten werden in den [default] Konfigurationssatz übernommen und danach gelöscht.
* Umsetzung: Die Auszeichnung wird auf der Seite "Display" mit Checkboxen gewählt (statt über den Schriftoptionen Dialog).
* Rückmeldung zur Umsetzung: Die Farbauswahl ist in allen Dialogen einheitlich (Klappliste mit Farbkreis-Button für den Farbdialog).
* In der Liste der Konfigurationssätze stehen rechts vom Schloss-Symbol Symbole für "Show in selection lists" und "Use the pattern", jeweils mit Tooltip.

## Phase 14 - Referenzen für Highlighting Regeln und Such Favoriten

Nachdem in Phase 13 die Verwaltung von Konfigurationssätzen umgesetzt wurde, sind mehr Konfigurationssätze als nur [default] möglich. In dieser Phase erfolgt die Umsetzung der Referenzen für Highlighting Regeln und Such Favoriten.

Wie in [A1] beschrieben sollen sowohl Highlighting Regeln als auch Such-Favoriten aus anderen Konfigurationssätzen als Referenz übernommen werden können. Dies soll es ermöglichen, dass ein einheitlicher Satz von Einträgen erstellt und ggf. global wirksam verändert werden kann.

Für den Konfigurationssatz, der eine Referenz übernimmt, gilt:

* In der Liste wird ein zusätzliches Symbol angezeigt, dass den Eintrag als Referenz kennzeichnet

  Das Symbol erscheint in einer eigenen Spalte zwischen den Checkboxen und den Options.

  Spaltenüberschrift ist [...Diskussion folgt...]

  Das Symbol ist ein nach rechts oben weisender Pfeil.

  Das Symbol ist ein Button mit einer nach unten weisenden Dreiecksmarkierung. Bei Betätigung klappt ein Control mit folgender Funktionalität aus:

  * ein Textfeld im Nur-Lesen Modus, das den Namen des Konfigurationssatzes zeigt, der den Eintrag definiert. Der Text kann in die Zwischenablage übernommen werden.

  * Ein Button "Break Reference"

    Bei Betätigung wird statt der Referenz eine lokale Kopie des referenzierten Eintrags angelegt; dieser hat keinen Bezug mehr zu dem ursprgl. Eintrag.

  Die Zeile in der Listbox erhält eine pastell-hellblaue Hervorhebung.

  Der Tooltip nennt den Konfigurationssatz, der den Eintrag definiert.

* Der Eintrag verhält sich bzgl. der Listenposition so, als ob er lokal definiert worden wäre

  Kann also hoch/runter geschoben werden etc.

* Wird der Eintrag gelöscht, wird nur die Referenz gelöscht.

  Im Herkunftskonfigurationssatz bleibt der Eintrag bestehen.

  * analog dazu bei einem Clear der Liste

* Der Eintrag kann als aktiver Eintrag angewählt werden

  Das Textfeld zur Bearbeitung des Ausdrucks erhält dann den gleichen hellblauen Hintergrund und zeigt links das Symbol für die Referenz an.

* Der Eintrag kann editiert werden

  * Bei "Add" wird ein neuer lokaler Eintrag erzeugt, der keinen Bezug mehr zum ursprgl. referenzierten Eintrag hat

  * Bei "Update" erscheint ein Hinweis-Dialog

    Der Hinweis weist auf die Referenz hin und nennt den definierenden Konfigurationssatz.

    Er erlaubt das Überschreiben des definierenden Eintrags selbst. Es erscheint ein weiterer Hinweisdialog, der nochmals auf die Referenz hinweist - und alle Konfigurationssätze auflistet, die von der Änderung betroffen sind.

    Alternativ besteht die Möglichkeit ein "Break Reference" auszuführen.

    Dritte Option ist der Abbruch der Aktion (keine Übernahme der Änderungen).

* Ein zusätzlicher Button "Add References..." ermöglicht das Hinzufügen von Referenzen

  Beschreibung des Dialogs folgt weiter unten.



Für den Konfigurationssatz, in dem ein von einem anderen Konfigurationssatz referenzierter Eintrag definiert wird, gilt:

* In der Liste wird ein zusätzliches Symbol angezeigt, dass den Eintrag als referenziert kennzeichnet

  Das Symbol erscheint in einer eigenen Spalte zwischen den Checkboxen und den Options.

  Das Symbol ist [...Diskussion folgt...]

  Spaltenüberschrift ist [...Diskussion folgt...].

  Das Symbol ist ein Button mit einer nach unten weisenden Dreiecksmarkierung. Bei Betätigung klappt ein Control mit folgender Funktionalität aus:

  * ein Textfeld im Nur-Lesen Modus, das die Namen aller Konfigurationssätze zeigt, die den Eintrag definieren. Ein Eintrag pro Zeile. Alphabetisch aufsteigend sortiert. Der Text kann in die Zwischenablage übernommen werden.

  * Ein Button "Break References"

    Bei Betätigung wird in jedem referenzierendem Konfigurationssatz statt der Referenz eine lokale Kopie des referenzierten Eintrags angelegt; dieser hat keinen Bezug mehr zu dem ursprgl. Eintrag. Vorab erfolgt eine Warnung, die die Anzahl der refernzierenden Konfigurationssätze und deren Namen nennt. Mit OK wird die Operation ausgeführt. Mit Cancel abgebrochen. Cancel ist die Standardoption.

  Die Zeile in der Listbox erhält eine pastell-hellmagenta Hervorhebung.

  Der Tooltip nennt die Anzahl und die Konfigurationssätze (Name), die den Eintrag referenzieren.

* Der Eintrag verhält sich bzgl. der Listenposition normal

  Kann also hoch/runter geschoben werden etc.

* Wird der Eintrag gelöscht:

  * Anzeige eines Hinweis Dialogs, der auf die Referenzierung hinweist, die Anzahl der Referenzen und die Namen der referenzierenden Konfigurationssätze nennt; der Hinweisdialog erlaubt folgende Operationen:
    * Löschen des Eintrags und aller Referenzen - es erfolgt eine weitere Warnmeldung, die nochmal den Abbruch erlaubt.
    * "Break References" für alle Referenzen (d.h. es wird in den betroffenen Konfigurationssätzen eine lokale Kopie angelegt)
    * Abbruch der Operation (dies ist die Standardoption)

  * analog dazu bei einem Clear der Liste für alle referenzierten Einträge

    Nicht für jeden referenzierten Eintrag einzeln, sondern en bloc für alle. Genannt werden die Gesamtanzahlen der Referenzen und die Gesamtliste der referenzierenden Konfigurationssätze

* Der Eintrag kann als aktiver Eintrag angewählt werden

  Das Textfeld zur Bearbeitung des Ausdrucks erhält dann den gleichen Hellmagenta Hintergrund und zeigt links das Symbol für die Referenzierungen an.

* Der Eintrag kann editiert werden

  * Bei "Add" wird einfach ein neuer lokaler Eintrag erzeugt

  * Bei "Update" erscheint ein Hinweis-Dialog

    Der Hinweis weist auf die Referenzen hin und nennt die referenzierenden Konfigurationssätze.

    Er erlaubt das Überschreiben des Eintrags (kein weiterer Hinweis); dies ist die Standardoption.

    Alternativ besteht die Möglichkeit ein "Break References" auszuführen.

    Dritte Option ist der Abbruch der Aktion (keine Übernahme der Änderungen).



### Dialog für Add References

In dem Dialog kann über eine Combobox ein beliebiger Konfigurationssatz ausgewählt werden. Die Liste umfasst wirklich alle Konfigurationssätze - auch jene, die ansonsten von Listenanzeigen ausgeschlossen sind. Der aktuelle Konfigurationssatz ist in der Liste nicht enthalten. [default] ist der erste Listeneintrag (falls der aktuelle Konfigurationssatz nicht selber [default] ist) - alle anderen folgen alphabetisch aufsteigend.

In einer Listbox werden dann alle Einträge (also entweder Highlighting oder Such-Favoriten) mit ihren Optionen (Symbole etc.) angezeigt (wie in der Liste des zugehörigen Controls selber). Dies beinhaltet auch Einträge, die im jeweiligen Quell-Konfigurationssatz als Referenz eingebunden sind. Links von den Einträgen eine Checkbox zur Auswahl. Im Kopf eine Checkbox zur An-/Abwahl aller Einträge (mit Tristate Anzeige bei Teilauswahl).

Mit "Add References" werden alle ausgewählten Einträge als Referenz in die lokale Liste übernommen - der Dialog bleibt geöffnet, alle ausgewählten Einträge werden abgewählt. OK funktioniert analog zu "Add References" aber schließt den Dialog. "OK" und "Add References" sind nur wählbar, wenn mindestens ein Eintrag ausgewählt wurde. Mit Exit wird der Dialog geschlossen - etwa ausgewählte Einträge werden nicht mehr angefügt.

Das Anfügen von Einträgen läuft wie folgt:

* Die Einträge werden hinter dem aktiven Eintrag eingefügt

  * ist kein Eintrag ausgewählt, dann am Ende der Liste angefügt

* Es werden nur neue Referenzen eingefügt

  In der Liste bereits vorhandene Referenzen werden nicht gedoppelt - und verbleiben an der Listenposition, an der sie sich aktuell befinden.

* Wurde ein Eintrag ausgewählt, der schon in der Quelle eine Referenz ist, dann wird die Originalreferenz übernommen

  Das ergibt sich auch aus der eindeutigen Kennung per ID und definierendem Konfigurationssatz (keine Referenzen auf Referenzen bilden).



Ergänzungen und Festlegungen (Rückfragen zu Phase 14):

* Referenz und referenzierter Eintrag teilen sich eine schmale Spalte "Ref" zwischen den Checkboxen und den Options (ein Eintrag ist entweder das eine oder das andere). Die Spaltenüberschrift hat einen Tooltip, der beide Symbole erklärt.
* Symbol für einen referenzierten Eintrag: ein Punkt, von dem drei Pfeile nach rechts auffächern, in dunklem Magenta. Die Referenz (Pfeil nach rechts oben) ist dunkelblau. Beide Symbole tragen die Dreiecksmarkierung und sehen unter der Maus wie ein Button aus.
* Tastatur: Alt+Cursor runter in der Liste klappt das Control des aktuellen Eintrags aus, Esc schließt es, Tab wechselt zwischen Textfeld und Button. Beim Öffnen ist der Text markiert (Strg+C kopiert sofort).
* Löschen eines Konfigurationssatzes bzw. Reset von [default], wenn andere Konfigurationssätze dessen Einträge referenzieren: eine Warnung nennt die Anzahl der Referenzen und die Namen der Konfigurationssätze. OK führt "Break References" aus und löscht dann, Cancel (Standardoption) bricht ab.
* Highlighting- und Favoriten-Dialog arbeiten auf einer Arbeitskopie aller Konfigurationssätze: Änderungen an anderen Konfigurationssätzen (Break References, Überschreiben des Originals, Löschen mit Referenzen) werden mit OK/Apply wirksam und mit Cancel verworfen; sie zählen bei den Rückfragen mit. Die Vorschau der Highlighting Regeln wirkt sofort in allen betroffenen Tabs. Im Dialog der Konfigurationssätze gilt das für alle Sätze der Liste ("*" auch für die so geänderten Sätze).
* Update mit "Break Reference(s)": Die Änderung geht in die lokale Fassung. Bei einer Referenz wird diese zur lokalen Kopie mit der Änderung. Bei einem referenzierten Eintrag erhalten die referenzierenden Konfigurationssätze den Stand vor der Änderung als lokale Kopie, der Eintrag selbst wird geändert.
* Kopieren eines Konfigurationssatzes: Lokale Einträge werden echte Kopien mit neuer Kennung, Referenzen bleiben Referenzen. Schon vorhandene doppelte Kennungen (aus Kopien vor Phase 14) werden beim Laden einmalig neu vergeben.
* Referenzen, deren Original fehlt (z.B. nach Bearbeitung der Registry von Hand), werden beim Laden entfernt.
* Umsetzung: Der Button heißt "Add References..." (Highlighting: Alt+S, Favoriten: Alt+F). Strg+D in der Filteransicht erreicht auch die Arbeitskopie eines anderen Konfigurationssatzes im offenen Favoriten-Dialog.

Ergänzungen und Festlegungen (Prüfung der Phase 14):

* Das ausklappende Control ("Defined in" / "Referenced by") hat ein eigenes Kontextmenü nur mit Copy und Select All.
* Nach dem Wechsel des Konfigurationssatzes ist die Eingabezeile der Highlighting Regeln leer; ein vorher gewählter Eintrag löst keine Rückfrage "nicht hinzugefügt" mehr aus.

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

### Funktionen

* Anzeige duplizieren (Clone View)

  Im Hauptmenü im Menü "View" aufnehmen (bezieht sich dann auf den aktiven Tab) und im Kontextmenü eines Tabs.

  "Clone View" erzeugt einen weiteren Tab für dieselbe Datei (so als ob dieselbe Datei per Open ein weiteres Mal geöffnet und die Nachfrage mit Ja/Yes beantwortet worden). Der Tab erscheint direkt rechts von dem ursprünglichen Tab - und wird zum neuen aktiven Tab.

* Eine bereits geöffnete Datei ein weiteres Mal öffnen (bereits implementiert)

  In der Sicherheitsabfrage erscheint explizit "second view". Dies durch "another view" ersetzen.

