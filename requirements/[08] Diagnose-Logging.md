# AVTail - Diagnose-Logging

Dieses Dokument beschreibt die Anforderungen an das Diagnose-Logging von AVTail. Es setzt [00] Prämissen.md voraus und ist eine Querschnittsfunktion, die von allen übrigen Komponenten genutzt werden kann.

## Zweck

* Das Diagnose-Logging dient der Fehleranalyse auf Produktivsystemen ohne Debugger-Zugriff, insbesondere wenn sich ein Problem in der Entwicklungsumgebung nicht reproduzieren lässt.

## Ausgabe

* AVTail kann optional in eine eigene Logdatei schreiben. Ob überhaupt geloggt wird, wohin, sowie der Mindest-Level (siehe unten) sollen konfigurierbar sein.

## Log-Level

* Es werden mehrere, zunehmend detaillierte Level unterschieden: Fehler, Warnung, Info, Debug, Tracing (Methoden-Ein-/Ausgang), Verbose.
* Ein konfigurierter Mindest-Level lässt nur Meldungen bis zu dieser Verbositätsstufe zu; alle detaillierteren Meldungen werden unterdrückt.
* Für den Tracing-Level soll Methoden-Ein- und -Austritt zuverlässig und ohne manuellen Zusatzaufwand je Methode erfasst werden können, auch bei vorzeitigem Verlassen der Methode (z.B. über eine Ausnahme).

## Zeilenformat

* Jede Logzeile enthält mindestens: Zeitstempel (mit Millisekunden-Genauigkeit), Level, ausführenden Thread, sowie Klasse und Methode, in der die Meldung erzeugt wurde, gefolgt vom eigentlichen Meldungstext.
* Das Format ist so zu wählen, dass es sich gut maschinell weiterverarbeiten (z.B. filtern, durchsuchen) lässt.

## Inhalt der Meldungen (Ergänzung 2026-11-28)

* **Sprache:** Alle Logmeldungen sind englisch – unabhängig von der Sprache der Kommentare im Code und der Oberfläche. Das gilt für alle künftigen Meldungen.
* **Ziel:** Ein Fehler oder Problem muss sich allein anhand des Logs diagnostizieren lassen; auf dem betroffenen System besteht in der Regel keine Möglichkeit zu debuggen. Neue Funktionen bringen deshalb ihre Logmeldungen gleich mit.
* **Staffelung über die Level:**
  * **ERR** – eine Funktion ist ausgefallen oder ein Vorgang gescheitert (Ausnahme, Datei oder Registry nicht zugreifbar); immer mit Ursache (Win32-Fehlercode und -text).
  * **WRN** – Unerwartetes, das abgefangen wird (ungültige Werte, übersprungene Einträge, fehlende Dateien).
  * **INF** – je Benutzeraktion bzw. Zustandswechsel eine Zeile mit den wirksamen Werten: Datei geöffnet/geschlossen (Größe, Kodierung, gewählter Konfigurationssatz und warum), Filter gestartet/beendet (Ausdrücke, Optionen, Bereich, Treffer, Dauer), Truncate/Rotation/Löschen erkannt, Konfiguration geladen/gespeichert.
  * **DBG** – die Grundlage der Entscheidungen: geprüfte Muster, geladene Regeln/Favoriten, gelesene Einstellungen, Moduswechsel, Nachladen von Puffern.
  * **TRC** – Ein- und Austritt der wichtigen Methoden (nicht in Zeichen- und Zeilenschleifen).
  * **VBS** – Massendaten: jede erkannte Dateiänderung (Anhängen, Zeilenereignisse), jeder Filterabschnitt, Fensterpositionen. Ereignislose Poll-Durchläufe werden nicht geloggt.
* **Zuordnung:** Meldungen zu einer Ansicht tragen deren Kennung (z.B. `[tab 3]`), damit sie sich über Threads hinweg zuordnen lassen.
* **Datenschutz:** Inhalte der angezeigten Dateien werden nie geloggt – auf keinem Level. Erlaubt sind Pfade, Such-/Filterausdrücke, Positionen, Längen, Zeilennummern und Zählwerte.
* **Nur das eigene Logging:** Diagnose läuft ausschließlich über das Diagnose-Logging – kein `OutputDebugString`, `_RPT*`/`_CrtDbgReport` oder ähnliche Ausgaben an einen Debugger.
* **Kosten:** Ein abgeschaltetes Level kostet praktisch nichts; Meldungen in häufig durchlaufenem Code nur auf VBS.
* **Absturz:** Bei einer unbehandelten Ausnahme schreibt AVTail, wenn das Logging aktiv ist, eine ERR-Zeile (Ausnahmecode, Adresse mit Modul und Offset, Thread) und legt einen Minidump neben der Logdatei ab.
* **Zustand auf Anforderung:** Ein Menübefehl schreibt den aktuellen Zustand (Tabs, Dateien, Kodierung, Konfigurationssatz, Filter, Folgemodus, Einstellungen) unabhängig vom Level ins Log.

## Persistenz

* Meldungen der Level Fehler und Warnung werden unmittelbar auf die Platte durchgeschrieben, damit sie einen Absturz oder ein Hängenbleiben von AVTail selbst überleben.
* Meldungen der übrigen Level dürfen zugunsten der Performance gepuffert bleiben.

## Bezug zu weiteren Dokumenten

Das Diagnose-Logging ist eine eigenständige, von den übrigen Komponenten unabhängig nutzbare Querschnittsfunktion; es setzt lediglich [00] Prämissen.md voraus.
