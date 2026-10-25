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

