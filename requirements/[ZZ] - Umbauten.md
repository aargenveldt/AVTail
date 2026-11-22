## Phase Z - Umbauten...

Dies ist bis auf weiteres ein Sammeldokument für ausstehende Überarbeitung. - Bis auf weiteres ignorieren.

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

