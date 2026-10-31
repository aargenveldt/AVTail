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
