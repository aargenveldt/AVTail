# AVTail - Zweite Ansicht

Optional kann im Hauptfenster eine zweite Ansicht eingeblendet werden. Zwei Ansichten - jede bestehend aus Hauptansicht und Filteransicht ihrer Tabs - liegen dann nebeneinander. Ziel ist, zwei Anzeigen parallel im Blick zu haben.

Bezug: [12] GUI (Tabs, Symbolleiste, Menü), [13] Fast Open und Kommandozeile, [14] Konfiguration, [15] Export und Import.



## Begriffe

* Ansicht: eine Tab-Leiste mit ihren Tabs und dem Anzeigebereich des aktiven Tabs.

* Erste Ansicht: die Standardansicht (links). Zweite Ansicht: die optional eingeblendete (rechts).

* Fokussierte Ansicht: die Ansicht, in der zuletzt gearbeitet wurde. Genau eine Ansicht ist fokussiert.



## Anordnung

* Die beiden Ansichten liegen nebeneinander, getrennt durch einen senkrechten Trenner.

* Beim Einblenden der zweiten Ansicht steht der Trenner in der Mitte.

* Der Trenner verhält sich wie der Trenner zwischen Haupt- und Filteransicht:

  * mit der Maus verschiebbar
  * bei Größenänderung des Fensters (auch Maximieren/Wiederherstellen) bleibt die Aufteilung relativ erhalten
  * Mindestbreite je Ansicht
  * Doppelklick setzt ihn auf die Mitte zurück

* Tabs oben oder unten: Jede Ansicht hat ihre eigene Tab-Leiste über bzw. unter sich. Die Leisten liegen nebeneinander, jede so breit wie ihre Ansicht.

* Tabs links oder rechts: Es bleibt bei einer gemeinsamen senkrechten Leiste, um horizontal Platz zu sparen. Sie wird hälftig geteilt, mit einem Trennbereich dazwischen:

  * obere Hälfte: Tabs der ersten (linken) Ansicht
  * untere Hälfte: Tabs der zweiten (rechten) Ansicht

* Struktur: Die Ansicht wird als eigene Einheit umgesetzt (Tab-Leiste, Tabs, aktiver Tab, Platzhalter). Eine spätere Anordnung übereinander (z.B. für einen Monitor im Hochformat) soll ohne Umbau möglich sein. Sie ist nicht Teil dieser Anforderung.



## Fokus

* Genau eine Ansicht ist fokussiert. Sie

  * bestimmt die Anzeige der Symbolleiste und der Statusanzeigen
  * ist das Ziel der Operationen von Symbolleiste und Hauptmenü
  * ist das Ziel der Tastenkürzel, die auf den aktiven Tab wirken (z.B. Ctrl+W, Ctrl+T, Ctrl+G)

* Kennzeichnung:

  * In der nicht fokussierten Ansicht wird der aktive Reiter abgeschwächt gezeichnet (wie ein inaktiver Fensterrahmen).
  * Die fokussierte Ansicht erhält einen schmalen farbigen Rahmen. Die Farbe ist konfigurierbar.
  * Ohne zweite Ansicht entfällt der Rahmen - die Anzeige ist dann wie bisher.

* Fokuswechsel:

  * Klick in eine Ansicht (Reiter, Haupt- oder Filteransicht, Kopf-/Eingabebereich)
  * Ctrl+Shift+F6: Wechsel zur anderen Ansicht
  * Ctrl+Tab / Ctrl+Shift+Tab wechseln weiterhin nur innerhalb der fokussierten Ansicht.

* Modelose Dialoge (Highlighting, Favoriten), die sich auf den aktiven Tab beziehen, folgen dem aktiven Tab der fokussierten Ansicht. Ein Wechsel der Ansicht wirkt für sie wie ein Tabwechsel.

* Aktualisiert werden stets beide Ansichten - die nicht fokussierte Ansicht folgt der Datei, filtert und zeichnet wie die fokussierte.



## Einblenden

* Die zweite Ansicht wird eingeblendet durch:

  * Kontextmenü eines Tabs: "In zweite Ansicht verschieben" bzw. "In zweite Ansicht duplizieren"
  * Menüfunktion (View): "Zweite Ansicht einblenden" - die zweite Ansicht erscheint leer
  * Öffnen mit Zielansicht 2 (Fast Open, Kommandozeile, siehe unten)

* Ist die zweite Ansicht bereits sichtbar, lauten die Einträge im Kontextmenü "In andere Ansicht verschieben" bzw. "In andere Ansicht duplizieren".



## Verschieben und Duplizieren

### Verschieben

* Der Tab wird mit seinem vollständigen Zustand in die andere Ansicht übernommen: Position, Markierung, laufender Filter mit Ergebnisliste, Follow Tail, Konfigurationssatz.

* In der Zielansicht wird er der aktive Tab. Die Zielansicht wird fokussiert.



### Duplizieren

* Es entsteht ein eigenständiger, neuer Tab derselben Datei - mit eigenem Lesen, eigener Überwachung und eigener Filterung.

* Übernommen werden:

  * Konfigurationssatz
  * Follow Tail
  * Scroll-Position
  * Filtereingabe (Suchtext bzw. Filtergruppe mit ihren Optionen)

* Eine laufende Filterung wird im Duplikat nicht gestartet - die Filtereingabe ist nur vorbelegt.

* Ein gemeinsam genutztes Lesen derselben Datei ist eine mögliche spätere Optimierung, nicht Teil dieser Anforderung.



### Drag & Drop

* Bei sichtbarer zweiter Ansicht lassen sich Tabs per Drag & Drop in die andere Ansicht ziehen:

  * auf deren Tab-Leiste - die Einfügeposition wird angezeigt
  * auf die Fläche einer leeren Ansicht

* Ohne Taste wird verschoben, mit gehaltener Ctrl-Taste dupliziert. Der Mauszeiger zeigt die Operation an (Pfeil bzw. Pfeil mit "+"). Wechselt Ctrl während des Ziehens, wechselt die Anzeige mit.

* Esc bricht das Ziehen ab.

* Das bestehende Umsortieren innerhalb einer Leiste bleibt unverändert.



## Leere Ansicht

* Eine Ansicht kann leer sein (keine Tabs).

* Sie zeigt dann einen Hinweistext, z.B. "Tab hierher ziehen oder Datei öffnen".

* Wird der letzte Tab einer Ansicht geschlossen oder verschoben, bleibt die leere Ansicht stehen.

  Konfigurationsoption: leere Ansicht automatisch ausblenden. Standard: aus.



## Ausblenden

* Eine Ansicht lässt sich nur ausblenden, wenn sie leer ist. Das gilt für jede der beiden Ansichten. Die verbleibende Ansicht ist danach die erste.

* Zusätzliche Operationen (Menü View und Kontextmenü der Tab-Leiste), jeweils für die Ansicht, auf die sie sich beziehen:

  * "Alle schließen und ausblenden": schließt alle Tabs der Ansicht und blendet sie aus
  * "Alle in die andere Ansicht verschieben und ausblenden": verschiebt alle Tabs in die andere Ansicht (in ihrer Reihenfolge, hinter die dortigen Tabs) und blendet die Ansicht aus

* Nach dem Ausblenden entspricht das Hauptfenster wieder der bisherigen Darstellung mit einer Ansicht.



## Öffnen von Dateien

### Interaktiv

* Ctrl+O, Recent und andere Menüfunktionen öffnen in der fokussierten Ansicht.

* Ziehen von Dateien aus dem Explorer: in die Ansicht, über der losgelassen wird.

* Ist eine Datei bereits geöffnet, gilt die Regel für Duplikate (`AskForDuplicates`, [13]) nur für die Zielansicht. Ein Tab derselben Datei in der anderen Ansicht gilt nicht als Duplikat - er ist gewollt.



### Fast Open

* Jeder Eintrag (Muster) einer Fast Open Gruppe erhält die Option Zielansicht: erste (Standard) oder zweite Ansicht.

* So lassen sich mit einem Aufruf z.B. Server-Logs links und Client-Logs rechts öffnen.

* Eine Zielansicht 2 blendet die zweite Ansicht bei Bedarf ein.

* Die Option wird im Fast Open Dialog und im Export/Import ([15]) berücksichtigt.



### Kommandozeile

* Einer Dateiangabe kann die Zielansicht als Präfix vorangestellt werden: "1:" bzw. "2:".

  Beispiel: 1:C:\meine\Datei.txt 2:D:\meine\andere\Datei.txt

* Ohne Präfix wird wie bisher in der ersten Ansicht geöffnet.

* Mit Wildcards ([13]) gilt das Präfix für alle Treffer des Musters, z.B. 2:C:\logs\*.log.

* Das Präfix hat immer Vorrang. Eine Datei namens "1" oder "2" mit NTFS-Datenstrom ("1:stream") ist über die Kommandozeile damit nicht erreichbar - das wird hingenommen.

* Andere Präfixe ("0:", "3:" usw.) sind ein Fehler in den Argumenten und werden wie die übrigen Fehler in den Argumenten gemeldet.

* Ein Präfix "2:" blendet die zweite Ansicht bei Bedarf ein.

* Die Syntax wird in die Hilfe zur Kommandozeile aufgenommen.



## Konfiguration

Neue Optionen für den Konfigurationsdialog ([14]) und den Export/Import ([15]):

* Leere Ansicht automatisch ausblenden (Standard: aus)
* Farbe des Rahmens der fokussierten Ansicht

Die Optionen werden in docs/ToDo.md (Konfigurierbare Parameter) geführt.



## Nicht Teil dieser Anforderung

* Speichern und Wiederherstellen einer Sitzung (Tabs je Ansicht, Position des Trenners) - in docs/ToDo.md vorgemerkt.

* Anordnung der Ansichten übereinander.

* Mehr als zwei Ansichten.

* Gemeinsames Lesen einer Datei durch Tab und Duplikat.



## Umsetzung in Phasen

* Phase 1

  * Umbau auf die Einheit Ansicht - mit einer Ansicht ändert sich für den Benutzer nichts
  * zweite Ansicht, Trenner, Fokus und seine Kennzeichnung
  * Verschieben über das Kontextmenü des Tabs und das Menü
  * leere Ansicht, Ausblenden und die beiden Ausblende-Operationen
  * Zielansicht beim Öffnen (interaktiv, Fast Open, Kommandozeile)

* Phase 2

  * Duplizieren

* Phase 3

  * Drag & Drop zwischen den Ansichten (Verschieben und Duplizieren)



## Dokumentation und Tests

* docs/Tastenbelegung.md: Ctrl+Shift+F6, Kontextmenüs, Trenner, Drag & Drop mit und ohne Ctrl.

* docs/GUI-Baseline.md: Aufbau des Hauptfensters mit zwei Ansichten, beide Anordnungen der Tab-Leiste.

* docs/Decisions.md: Einheit Ansicht, Verschieben per Umhängen des Tabs, Duplizieren als eigenständiger Tab.

* Smoke-Tests:

  * Kommandozeile: Präfixe 1:/2:, ohne Präfix, Wildcards mit Präfix, ungültige Präfixe, Datei mit Laufwerksbuchstabe direkt nach dem Präfix.
  * Fast Open: Zielansicht je Eintrag, Export/Import der Option.

* GUI-Tests (Tasten nur per PostMessage an das Ziel):

  * Verschieben, Duplizieren (übernommener Zustand, Filter nicht gestartet), Fokuswechsel, Ausblenden leerer Ansichten.
