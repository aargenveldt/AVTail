# AVTail - Datei-Zugriff und Änderungsüberwachung

Dieses Dokument beschreibt die Grundlage jeder Anzeige in AVTail: den Zugriff auf eine beliebig große Textdatei sowie die laufende Überwachung dieser Datei auf Änderungen. Es setzt [00] Prämissen.md voraus, insbesondere die Vorgaben zu Ressourcenverbrauch, Nicht-Behinderung des schreibenden Prozesses und Unterstützung großer Dateien/langer Pfade.

## Zugriffsmodell

* Der Zugriff auf eine überwachte Textdatei erfolgt über ein gleitendes Fenster fester, konfigurierbarer Größe um die jeweils relevante Position - nicht durch vollständiges Laden der Datei in den Speicher.
* Es werden zwei voneinander unabhängige Fenster geführt:
  * ein **Verfolgungsfenster**, das stets am Ende der Datei gehalten wird (Grundlage für den Automatikmodus und künftige Streaming-Suchfunktionen),
  * ein **Anzeigefenster**, das ausschließlich auf explizite Anforderung hin an eine andere Position bewegt wird (Grundlage für die manuelle Navigation).

  Beide Fenster sind unabhängig voneinander nutzbar, damit die Verfolgung nie den Anschluss ans Dateiende verliert, während der Nutzer manuell woanders in der Datei schaut, und umgekehrt.
* Der Lesezugriff selbst darf unter keinen Umständen ein Sperren der Datei oder eine sonstige Blockade des schreibenden Prozesses bewirken (siehe [00] Prämissen.md).
* Liest AVTail während ein anderer Prozess gerade schreibt, darf dabei kein Fehler entstehen; es genügt, dass in diesem Moment ggf. weniger Daten oder eine unvollständige Zeile sichtbar sind, bis der nächste Überwachungszyklus nachzieht.

## Änderungsüberwachung

* Die überwachte Datei wird in einem konfigurierbaren Zyklus (Standard: 100 ms) auf Änderungen geprüft.
* Die Überwachung läuft unabhängig von der GUI-Nachrichtenschleife weiter, damit eine kurzzeitig blockierte Oberfläche die Überwachung selbst nicht zum Stillstand bringt.
* Folgende Zustände/Ereignisse werden unterschieden:
  * **Erstmaliges Laden** der Datei (nach Start der Überwachung).
  * **Keine Änderung** - wird auch dann in jedem Zyklus signalisiert, damit erkennbar bleibt, dass die Überwachung selbst noch aktiv ist (Unterscheidung von "keine Änderung" und "Überwachung reagiert nicht mehr").
  * **Anhängen** von Daten am Dateiende.
  * **Verkürzung an Ort und Stelle** (Datei wird kleiner, ohne umbenannt zu werden - manche Programme rotieren auf diese Weise).
  * **Umbenennung/Rotation:** die überwachte Datei wurde durch eine neue Datei gleichen Pfads ersetzt; sofern über eine Umbenennung erkennbar, wird zusätzlich der neue Pfad der vorherigen Datei mitgeteilt.
  * **Löschung** - wird erst nach mehreren aufeinanderfolgenden Zyklen ohne erfolgreichen Zugriff gemeldet (Entprellung), um eine kurzzeitige, harmlose Nichterreichbarkeit nicht fälschlich als endgültige Löschung zu werten.
  * **Überlastung** (siehe unten).
* Wächst die Datei innerhalb eines Zyklus um mehr als die Fenstergröße, wird der komplette neue Bereich vollständig und lückenlos nachgelesen - in mehreren aufeinanderfolgenden Häppchen, in Schreibreihenfolge -, damit einer künftigen Such- oder Filterfunktion kein Byte der Historie entgeht.
* Kann ein solcher Aufholvorgang nicht innerhalb der Zykluszeit abgeschlossen werden, wird er zeitbasiert abgebrochen und der Zustand als **überlastet** signalisiert; der nächste Zyklus setzt den Aufholvorgang exakt dort fort, wo abgebrochen wurde. Der bereits verarbeitete Stand geht dabei nie verloren.

## Rotationsverhalten

* Im Automatikmodus folgt AVTail einer Rotation immer automatisch zur neuen Datei.
* Befindet sich der Nutzer gerade in manueller Navigation innerhalb der Datei, soll ihm stattdessen angeboten werden, die alte (jetzt umbenannte) Datei unter ihrem neuen Pfad in einem separaten Tab weiter zu betrachten, statt unterbrechungslos zur neuen Datei zu wechseln.

## Fehlerrobustheit

* Ein Fehler innerhalb der Überwachung oder in der Verarbeitung eines Ereignisses darf die Anwendung als Ganzes nicht zum Absturz bringen; die Überwachung soll nach einem Fehler mit dem nächsten Zyklus fortfahren.

## Bezug zu weiteren Dokumenten

Die von diesem Baustein gelieferten Rohbytes sind Grundlage für die Text-Dekodierung ([03] Text-Dekodierung.md). Die Fensteranforderung für die manuelle Navigation wird in [06] Manuelle Navigation und dateigrößenorientierter Rollbalken.md näher beschrieben.
