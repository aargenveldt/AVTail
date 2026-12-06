# AVTail - Find Text

Dieses Dokument beschreibt das Feature "Find Text" (Suchen in Haupt- und Filteransicht).

Bezug: [12] GUI (Phase 9 Filteransicht), [16] Filteransicht, [17] Zweite Ansicht



## Beschreibung

Sowohl in der Hauptansicht als auch in der Filteransicht kann eine Textsuche an Hand eines Suchtexts oder regulären Ausdrucks erfolgen. Dafür kann in der jeweiligen Ansicht mit CTRL+F (siehe auch den Abschnitt Tastenbelegung weiter unten) ein Suchdialog aufgerufen werden.

Die Eingabemöglichkeiten sind dieselben wie bei der Definition eines Filters mit singulärem Suchtext/-ausdruck. Es soll auch dieselbe History angeboten werden - aber gefiltert auf diejenigen Einträge mit singulärem Suchtext/-ausdruck (d.h. Einträge für Suchgruppen mit mehreren Elementen oder Scoped Groups bleiben außen vor).

Der Dialog bietet die Möglichkeit, von der aktuellen Zeile Richtung Dateiende (vorwärts) oder Richtung Dateianfang (rückwärts) zu suchen. Ebenso ist es möglich, vom Dateianfang aus vorwärts zu suchen - oder vom Dateiende aus rückwärts. Ist in der jeweiligen Ansicht keine aktuelle Zeile festgelegt, dann nur die beiden letzteren Optionen.

Der Dialog selber wird ausgeblendet, wenn der Suchvorgang gestartet wird. Stattdessen erscheint eine Aktivitätsanzeige (mit Spinner) während der Suchvorgang läuft:

* Bei Suche vom Dateianfang wird zusätzlich die aktuelle Zeilennummer angezeigt.
* Bei Suche von der aktuellen Zeile aus wird die aktuelle Zeilennummer angezeigt, wenn die Information verfügbar ist. Ansonsten eine relative Zeilennummer (mit +x für Suchen Richtung Dateiende und -x für Suchen Richtung Dateianfang).  
* Bei Suche vom Dateiende wird die aktuelle Zeilennummer angezeigt, wenn die Information verfügbar ist. Ansonsten eine relative Zeilennummer (mit -x für Suchen Richtung Dateianfang).  

Die Aktualisierung der Zeilennummer erfolgt in einem Zyklus (ca. alle 300ms).

Die Aktivitätsanzeige hat einen Button, um den Suchvorgang abzubrechen. Betätigung von ESC bricht den Suchvorgang ebenfalls ab.

Liefert die Suche einen Treffer, dann wird die gefundene Zeile zur aktuellen Zeile (mit entsprechender Hervorhebung). 

Ergänzung bei der Umsetzung: In der gefundenen Zeile werden zusätzlich die Fundstellen hervorgehoben (Hintergrundfarbe als Konfigurationsoption, Standard helles Orange), bis eine andere Zeile zur aktuellen wird oder der Edit-Modus beginnt.

Für die Hauptansicht: Befindet sie sich bereits in der Anzeige, dann wird die Anzeige nicht gerollt. Befindet sie sich außerhalb der Anzeige, dann erfolgt die Anzeige so wie mit der Option "Context lines when the main view follows a hit" festgelegt. - Aber auf jeden Fall so, dass die neue aktuelle Zeile sichtbar wird, falls der vertikale Platz für den Offset nicht ausreichend ist.

Für die Filteransicht: Befindet sie sich bereits in der Anzeige, dann wird die Anzeige nicht gerollt. Befindet sie sich außerhalb der Anzeige, dann ist die neue aktuelle Zeile die erste Zeile in der Ansicht.

Die Suche kann per Hotkey fortgesetzt werde (siehe auch den Abschnitt Tastenbelegung): Mit F3 weitere Suche Richtung Dateiende, Shift+F3 weitere Suche Richtung Dateianfang.

Die Suche baut einen Cache pro Ansicht pro angezeigter Datei auf (die Größe ist eine Konfigurationsoption - Standardwert ist 100 Einträge), über den ggf. mit Fortsetzung per F3/Shift-F3 direkt die jeweilige Fundstelle angesteuert werden kann, ohne dass erneut gesucht wird, wenn der entsprechende Treffer für die Suchrichtung bereits im Cache ist. Eine neue Suche verwirft den Cache - ebenso ein Abbruch mit ESC.

Wird kein (weiterer) Treffer gelandet, wird das in einem Toast angezeigt (der Text nennt dann auch die Anzahl bisheriger Suchtreffer).



## Tastenbelegung

### Neue Belegung für das Suchen

| Taste | Funktion |
|---|---|
| Ctrl+F | Suche öffnen (vorgesehen) |
| F3 | Weitersuchen |
| Shift+F3 | Rückwärtssuchen |

F3 und Shift+F3 sind unter Windows der Standard für Weiter- und Rückwärtssuchen. F3 steht deshalb nicht mehr für "Filtereingabe aktivieren" zur Verfügung.

### Umbelegung in der Filteransicht

| Funktion | bisher | neu |
|---|---|---|
| Filteransicht ein-/ausklappen (wie Symbolleiste "Filter") | F4 | **F8** - und optional zusätzlich F4 |
| Eingabezeile der Filteransicht aktivieren (klappt bei Bedarf aus) | F3 | **Shift+F8** |
| Clear | Ctrl+F8 | **Ctrl+Shift+F9** |

Es ist eine Konfigurationsoption, ob der Benutzer das Ein-/Ausblenden der Filteransicht zusätzlich auf der F4 zur Verfügung haben möchte (Standard ist: Aus (nur F8)).

Unverändert bleiben:

| Taste | Funktion |
|---|---|
| F9, ENTER in der Eingabezeile | Start / Neu starten |
| Ctrl+F9 | Pause / Fortsetzen |
| Shift+F9 | Stopp |
| F7 | "Filter Tail" umschalten |
| Shift+F7 | "Follow Filter Tail" durchschalten |
| F6, Shift+F6 | Fokus zwischen Haupt- und Trefferansicht |
| F5 | reserviert für manuelle Aktualisierung |

F4 ist danach frei und bleibt unbelegt.

### Begründung

* **F4 wird standardmäßig nicht weiter genutzt:** Alt+F4 (Programm beenden) und Ctrl+F4 (Schließen) sind Windows-Standard und werden nicht umbelegt. Eine F4-Kombination für die Filteransicht läge zu nah an diesen Tasten.

  Der Benutzer bekommt aber die Konfigurationsoption, die Filteransicht per F4 (zusätzlich zu F8) umschalten zu können (s.o.)

* **F8 für die Filteransicht:** Die Taste liegt rechts im Block F5 - F8. Der Block bildet damit eine Gruppe "Ansichten und Fokus": F5 Aktualisierung (reserviert), F6 Fokuswechsel, F7 Filter Tail, F8 Filteransicht. Shift+F8 für die Eingabe folgt demselben Muster wie F7/Shift+F7.

* **Clear auf Ctrl+Shift+F9:** Clear gehört inhaltlich zur Laufsteuerung, die auf F9 liegt (Start, Pause, Stopp). Mit zwei Modifiern ist die Taste schwer versehentlich zu treffen. Ctrl+F8 ist ungeeignet, weil F8 künftig die Ansicht umschaltet und eine löschende Aktion daneben läge. F10 scheidet aus: F10 aktiviert unter Windows die Menüleiste, Shift+F10 öffnet das Kontextmenü, Ctrl+F10 ist in MDI-Programmen "Fenster maximieren".

### Bei der Umsetzung mitzuziehen

* docs/Tastenbelegung.md (mit Vermerk "bis 2026-12 auf F4 / F3 / Ctrl+F8").
* Tooltips und Menütexte, die die Tasten nennen.
* Smoke-Tests, die Tasten prüfen.



## Hervorhebung von markierten Text an anderen Stellen in der Anzeige

Aktiviert der Benutzer den Edit-Modus für eine Zeile (z.B. per F2) und markiert dort Text, dann soll der markierte Text an anderen Fundstellen in der Anzeige hervorgehoben werden (die Hintergrundfarbe ist eine Konfigurationsoption; Standardwert ist ein helles Grüngelb). Die Hervorhebung soll auch erfolgen, wenn die Anzeige gerollt wird ohne den Edit-Modus und die Markierung zu beenden.

Umgesetzt (Details in docs/Decisions.md #52): nur bei genau einem markierten Bereich, der nicht nur aus Leerzeichen/Tabs besteht; Groß-/Kleinschreibung zählt; nur in der Ansicht mit dem Edit-Modus.
