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

## Persistenz

* Meldungen der Level Fehler und Warnung werden unmittelbar auf die Platte durchgeschrieben, damit sie einen Absturz oder ein Hängenbleiben von AVTail selbst überleben.
* Meldungen der übrigen Level dürfen zugunsten der Performance gepuffert bleiben.

## Bezug zu weiteren Dokumenten

Das Diagnose-Logging ist eine eigenständige, von den übrigen Komponenten unabhängig nutzbare Querschnittsfunktion; es setzt lediglich [00] Prämissen.md voraus.
