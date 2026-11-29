# AVTail - Textexport der Filteransicht

Der Inhalt der Filteransicht kann direkt in eine Datei geschrieben werden - als Momentaufnahme (Export) oder laufend (Spool). Nebenbei erhalten Haupt- und Filteransicht ein "Alles markieren".

Bezug: [11] Filter, [12] GUI (Markieren und Kopieren), [14] Konfiguration, [15] Export und Import, [16] Spalten der Filteransicht.



## Alles markieren

* Ctrl+A markiert alle Zeilen der Zielansicht (wie bei Copy: die Ansicht mit dem Fokus, sonst die zuletzt markierte).

  * Hauptansicht: alle Zeilen der Datei
  * Filteransicht: alle Treffer der Ergebnisliste, die Marker-Zeilen (verdrängt, fehlend, Lücke) bleiben unmarkiert

* Menü: Edit → Select All, außerdem im Kontextmenü der Ansichten.

* Nach dem Markieren eintreffende Zeilen bzw. Treffer werden nicht nachträglich markiert.

* Kopieren danach unterliegt der bestehenden Rückfrage bei großen Mengen.

* Unverändert bleibt Ctrl+A im Edit-Modus (ganze Zeile), in Eingabefeldern und in den Listen der Dialoge.



## Export (Momentaufnahme)

### Bedienung

* Menü: File → Save Filter Results... (Ctrl+S), außerdem im Kontextmenü der Filteransicht.

* Nicht verfügbar, solange der Tab keine Filterung hat.

* Es erscheint der Speichern-Dialog von Windows mit zusätzlichen Elementen:

  * Dateityp - bestimmt das Format:

    * Text only (*.txt) - nur der Fundtext
    * Columns, TAB (*.tsv) - alle Spalten
    * JSON Lines (*.jsonl)
    * All files (*.*) - Format wie Text only

  * Encoding: UTF-8 (Standard), UTF-8 mit BOM, UTF-16 LE, ANSI (Codepage des Systems). Bei JSON Lines immer UTF-8, die Auswahl ist dann gesperrt.

  * Checkbox "Append if file exists": an eine bestehende Datei anhängen. Ohne Haken wird überschrieben - nach der üblichen Rückfrage des Dialogs.

* Ordner, Dateityp, Encoding und Append werden für den nächsten Aufruf gemerkt.

* Große Exporte laufen im Hintergrund mit Fortschrittsanzeige und können abgebrochen werden. Das Ergebnis (Anzahl, Größe, Datei) wird kurz eingeblendet.



### Umfang

* Exportiert wird die gesamte Ergebnisliste zum Zeitpunkt des Aufrufs - nicht nur der sichtbare Ausschnitt und unabhängig von einer Markierung.

* Treffer, die während des Exports eintreffen, gehören nicht dazu.

* Rollover der Datei oder Neustart der Filterung während des Exports: Abbruch mit Hinweis. Bereits Geschriebenes bleibt stehen.



### Formate

* Text only: eine Zeile je Treffer, nur der Fundtext. Marker-Zeilen entfallen.

* Columns, TAB:

  * alle Spalten des Filterlaufs - Zeilennummer, Zeit (immer mit Datum), Gruppenspalten - unabhängig davon, welche Spalten gerade eingeblendet sind, dahinter der Fundtext
  * Trennzeichen TAB; ein TAB innerhalb einer Gruppenspalte wird durch ein Leerzeichen ersetzt
  * eine Kopfzeile mit den Spaltennamen, aber nur in eine neue bzw. leere Datei
  * Marker-Zeilen entfallen

* JSON Lines:

  * ein JSON-Objekt je Zeile, z.B. `{"type":"hit","line":123,"time":"2026-11-29T14:03:12.4+01:00","filter":2,"groups":{"user":"abc"},"text":"..."}`
  * Felder ohne Wert entfallen (z.B. die Zeit bei Treffern aus der Datei, die vor dem Tail lagen)
  * Marker werden als eigene Objekte geschrieben: `{"type":"marker","kind":"evicted|missing|gap"}` - so ist erkennbar, dass die Liste unvollständig ist
  * Vorteil: Anhängen und Spoolen sind ohne Umschreiben der Datei möglich, die Datei lässt sich Zeile für Zeile verarbeiten (jq, PowerShell, Python)

* Zeilenende ist CRLF.

* Anhängen:

  * Ein BOM wird nur in eine neue bzw. leere Datei geschrieben.
  * Passt das Encoding nicht zum BOM der bestehenden Datei, wird gewarnt; der Export kann abgebrochen werden.



## Spool (laufendes Mitschreiben)

### Zweck

* Neue Treffer werden laufend in eine Datei geschrieben - auch über Rollover der überwachten Datei und über die Grenze der Ergebnisliste hinaus.



### Bedienung

* Menü: File → Start Spooling... bzw. Stop Spooling (Ctrl+Shift+S), außerdem im Kontextmenü der Filteransicht.

* Start öffnet denselben Dialog wie der Export (Datei, Format, Encoding, Append - hier mit Append als Vorgabe) und zusätzlich die Checkbox "Write current results first": schreibt zunächst die aktuelle Ergebnisliste wie beim Export, danach laufend weiter.

* Spool gilt je Tab. Mehrere Tabs können gleichzeitig spoolen, aber nicht in dieselbe Datei.

* Ein Spool endet beim Schließen des Tabs bzw. des Programms. Er wird beim nächsten Start nicht fortgesetzt.

* Die Spool-Datei bleibt für andere lesbar - sie kann z.B. in AVTail selbst geöffnet werden. Abgelehnt wird nur ein Spool in die Datei, die der Tab selbst überwacht.



### Inhalt

* Geschrieben werden die Treffer, die nach dem Start eintreffen, in der Reihenfolge der Datei.

* Treffer einer noch laufenden Durchsuchung der vorhandenen Datei, die vor dem Startpunkt liegen, gehören nicht dazu - dafür gibt es "Write current results first".

* Abschnittsmarken machen Ereignisse in der Datei nachvollziehbar:

  * Start (Zeit, überwachte Datei, Filterausdrücke)
  * Wechsel der Filterkriterien - der Spool läuft weiter
  * Rollover bzw. Kürzen der überwachten Datei - der Spool läuft weiter
  * Wechsel des Encodings des Tabs
  * Ende (mit Grund: vom Benutzer, Grenze erreicht, Fehler, Tab geschlossen)

* Form der Marke:

  * Text und TAB: eine Zeile `--- AVTail <Zeit>: <Ereignis> ... ---`
  * JSON Lines: ein Objekt `{"type":"section","event":"start|filter|rollover|encoding|stop", ...}`

* Clear der Filteransicht (Ctrl+F8) wirkt nicht auf den Spool.

* Konnte der Spool nicht mithalten (Treffer bereits aus der Ergebnisliste verdrängt), wird eine Lückenmarke geschrieben.



### Sicherungen

* Der Spool stoppt selbständig, wenn

  * die Datei die Höchstgröße erreicht (Standard 100 MiB)
  * die Höchstdauer abgelaufen ist (Standard 24 Stunden, 0 = ohne Grenze)
  * der freie Platz auf dem Ziellaufwerk unter die Mindestgröße fällt (Standard 10 GiB)
  * ein Schreibfehler auftritt

* Beim selbständigen Stopp wird die Abschlussmarke geschrieben (sofern möglich) und ein Hinweis eingeblendet.

* Es gibt kein eigenes Rollover der Spool-Datei - wer weiter mitschreiben will, startet bewusst neu.



### Überblick behalten

* Ein laufender Spool ist immer sichtbar:

  * im Kopf der Filteransicht: rote Spool-Anzeige mit Dateiname und aktueller Größe; der Tooltip zeigt vollen Pfad, Laufzeit und Grenzen
  * am Reiter des Tabs ein Spool-Symbol
  * im Menü "Stop Spooling (Dateiname)"

* Ein selbständig gestoppter Spool bleibt in der Kopfanzeige als "gestoppt: Grund" stehen, bis die Anzeige quittiert (angeklickt) oder ein neuer Spool gestartet wird.

* "Write Diagnostic State to Log" nimmt laufende Spools auf.



## Konfiguration

Neue Optionen für den Konfigurationsdialog ([14]) und den Export/Import ([15]):

* Höchstgröße der Spool-Datei in MiB (Standard 100, 1-4096)
* Höchstdauer eines Spools in Stunden (Standard 24, 0 = ohne Grenze, bis 720)
* Mindestens freier Platz auf dem Ziellaufwerk in MiB (Standard 10240, 0 = keine Prüfung)

Die Optionen werden in docs/ToDo.md (Konfigurierbare Parameter) geführt.



## Nicht Teil dieser Anforderung

* Export der Hauptansicht.

* JSON als einzelnes Dokument (Array).

* Eigenes Rollover bzw. Komprimieren der Spool-Datei.

* Fortsetzen eines Spools nach Programmneustart.

* Kopfzeile beim Kopieren in die Zwischenablage (in docs/ToDo.md vorgemerkt).



## Umsetzung in Phasen

* Phase 1

  * Alles markieren (Ctrl+A)
  * Export in allen drei Formaten, mit Encoding und Append

* Phase 2

  * Spool mit Abschnittsmarken, Sicherungen und Anzeigen
  * die drei Optionen



## Dokumentation und Tests

* docs/Tastenbelegung.md: Ctrl+A, Ctrl+S, Ctrl+Shift+S, die neuen Menü- und Kontextmenüeinträge.

* docs/GUI-Baseline.md: Erweiterungen des Speichern-Dialogs, Spool-Anzeige im Kopf der Filteransicht und am Reiter.

* docs/Decisions.md: JSON Lines statt JSON-Dokument, Iteration nach Datei-Offset, Spool mit Abschnittsmarken statt Neustart, Sicherungen.

* Smoke-Tests:

  * Formate, Encodings und BOM, Anhängen mit und ohne Kopfzeile
  * JSON-Escaping (Steuerzeichen, Anführungszeichen, Zeichen außerhalb der BMP)
  * Abschnittsmarken, Stopp an der Größengrenze

* GUI-Tests (Tasten nur per PostMessage an das Ziel):

  * Export einer wachsenden Datei, Prüfung von Inhalt und Encoding; JSON Lines zeilenweise parsebar
  * Spool über Rollover und Kriterienwechsel, Stopp an der Größengrenze
