# AVTail - Export und Import von Konfigurationen

* Phase 1

  Alle Konfigurationen von AVTail sollen in eine Textdatei exportiert und von dort wieder eingelesen werden können - zur Sicherung, zur Übertragung auf andere Rechner und zur Bearbeitung von Hand.

* Phase 2

  In einer zweiten Phase soll die Konfiguration statt in der Registry vollständig in einer Konfigurationsdatei gehalten werden.

* Phase 3

  Änderungen anderer Instanzen (oder von Hand) ohne Neustart wirksam werden lassen; gleichzeitige Änderungen desselben Bereichs je Wert zusammenführen.



## Phase 1

### Umfang

Export und Import umfassen:

* die Konfigurationsoptionen der Anwendung (Konfigurationsdialog, [14])
* die Konfigurationssätze mit ihren Highlighting Regeln, Suchtext-Favoriten und Anzeige-Standards
* die Fast Open Gruppen

Verläufe (Filter-, Highlighting-Verlauf) und die Recent-Liste sind nicht Teil des Exports.



### Format

* Das Dateiformat ist TOML (Version 1.0).

* Begründung:

  * für Konfigurationsdateien entworfen, gut lesbar und von Hand bearbeitbar
  * Kommentare sind Bestandteil der Syntax
  * echte Datentypen (Zahl, Bool, String, Liste, Tabelle)
  * Strings in einfachen Anführungszeichen werden nicht escaped - reguläre Ausdrücke bleiben unverändert lesbar
  * weit verbreitet (u.a. Rust/Cargo, Python/pyproject.toml)

* Werte ohne eigenen TOML-Typ werden als String in einer festen Schreibweise abgelegt, z.B. Farben als "#RRGGBB".

* Die Datenstruktur wird möglichst flach gehalten, damit die Datei auch bei vielen Einträgen übersichtlich bleibt.

* Dateiendung: .toml, Kodierung: UTF-8 ohne BOM.



#### Erweiterbarkeit um weitere Formate

* Export und Import arbeiten intern über ein formatneutrales Zwischenmodell (Baum aus Abschnitten, Listen und typisierten Werten, jeweils mit optionalem Kommentar).

* Die Zuordnung der AVTail-Daten zu diesem Modell, die Validierung, die Versionsbehandlung und die Konfliktbehandlung sind nur einmal vorhanden und unabhängig vom Dateiformat.

* Je Dateiformat gibt es nur einen Writer und einen Reader.

* Ein weiteres Format soll sich so ergänzen lassen, ohne Zuordnung und Validierung zu ändern.

  Vorgemerkt (nicht Teil dieser Anforderung): XML über XmlLite (Systembibliothek ab Windows Vista, damit auch unter Windows 7 ohne zusätzliche Abhängigkeit verfügbar).



#### Bibliothek

* Zum Einlesen wird eine etablierte TOML-Bibliothek verwendet (Kandidat: toml++, header-only, MIT-Lizenz, in vcpkg verfügbar). Sie muss statisch eingebunden werden und unter Windows 7 (x86) lauffähig sein ([00] Prämissen).

* Der Export wird mit einem eigenen Writer erzeugt, da TOML-Bibliotheken beim Schreiben keine Kommentare ausgeben.

* Der Zuwachs der Programmgröße wird gemessen und in docs/ToDo.md (Programmgröße) festgehalten.



### Kommentare im Export

* Kommentare im Export sind optional (Schalter "Mit Erläuterungen exportieren").

* Je Konfigurationsoption enthält der Kommentar:

  * Kurzbeschreibung der Option
  * Standardwert
  * Bereichsgrenzen bzw. zulässige Werte, falls vorhanden

* Die Texte stammen aus derselben Quelle wie die Hilfetexte des Konfigurationsdialogs ([14]) - es gibt keine zweite, separat zu pflegende Beschreibung.

* Beim Import werden Kommentare ignoriert.



### Dateikopf und Versionierung

* Jede exportierte Datei beginnt mit einem Kopf, der mindestens enthält:

  * die Formatversion (z.B. formatVersion = 1)
  * die Programmversion von AVTail, die die Datei erzeugt hat
  * Zeitpunkt des Exports
  * die enthaltenen Bereiche

* Die Formatversion wird bei jeder inkompatiblen Änderung der Struktur erhöht.

* Ältere Formatversionen werden beim Import migriert.

* Eine neuere Formatversion als die vom Programm unterstützte wird abgelehnt, mit einer verständlichen Meldung.



### Teilweiser Export und Import

* Der Benutzer kann wählen, welche Bereiche exportiert werden:

  * Konfigurationsoptionen der Anwendung
  * Konfigurationssätze (alle oder eine Auswahl)
  * Fast Open Gruppen (alle oder eine Auswahl)

* Beim Import zeigt AVTail die in der Datei enthaltenen Bereiche und Einträge an. Der Benutzer wählt aus, was übernommen wird.



### Ersetzen oder Zusammenführen

* Beim Import ist je Bereich wählbar:

  * Ersetzen - der bisherige Stand des Bereichs wird vollständig durch den Inhalt der Datei ersetzt
  * Zusammenführen - Einträge der Datei werden zum bisherigen Stand hinzugefügt

* Bei Namenskonflikten (Konfigurationssatz, Fast Open Gruppe mit gleichem Namen) ist wählbar:

  * überschreiben
  * umbenennen (z.B. "Name (Import)", "Name (Import 2)")
  * überspringen

  Die Wahl gilt wahlweise für den einzelnen Konflikt oder für alle weiteren.

* Konfigurationsoptionen der Anwendung werden immer einzeln übernommen: Optionen, die in der Datei fehlen, behalten ihren bisherigen Wert.



### Ids und Referenzen

* Einträge mit Id (Konfigurationssätze, Highlighting Regeln, Suchtext-Favoriten, Fast Open Gruppen) werden mit ihrer Id exportiert.

* Referenzen zwischen Konfigurationssätzen (GUI Phase 14) werden über diese Ids aufgelöst und müssen nach dem Import weiter korrekt aufgelöst werden.

* Beim Import:

  * Ersetzen: die Ids der Datei werden übernommen.
  * Zusammenführen: kollidiert eine Id mit einem vorhandenen Eintrag, der nicht überschrieben wird, erhält der importierte Eintrag eine neue Id; Referenzen innerhalb der importierten Daten werden entsprechend umgeschrieben.

* Referenzen auf Originale, die weder in der Datei noch im vorhandenen Stand existieren, entfallen mit einer Warnung (wie beim Laden, siehe GUI Phase 14).



### Validierung und Fehlertoleranz

* Der Import liest die Datei vollständig ein und prüft sie, bevor etwas übernommen wird. Schlägt die Prüfung fehl, bleibt die bestehende Konfiguration unverändert.

* Syntaxfehler in der Datei werden mit Zeile und Spalte gemeldet; der Import wird abgebrochen.

* Unbekannte Schlüssel werden übersprungen und als Warnung gemeldet (z.B. Datei aus einer neueren Programmversion mit zusätzlichen Optionen).

* Werte mit falschem Typ werden übersprungen und als Warnung gemeldet; die Option behält ihren bisherigen Wert.

* Werte außerhalb der Bereichsgrenzen werden auf den Bereich geklemmt und als Warnung gemeldet.

* Ungültige Inhalte (z.B. fehlerhafter regulärer Ausdruck einer Regel) werden wie im jeweiligen Bearbeitungsdialog behandelt und als Warnung gemeldet.

* Nach dem Import zeigt AVTail eine Zusammenfassung: übernommene Einträge je Bereich, Warnungen, übersprungene Einträge.

* Export, Import und alle Warnungen werden im Diagnose-Log protokolliert ([08]); Dateiinhalte (Suchmuster, Pfade aus Regeln) nur ab Level DBG.



### Abnahme

* Export → Import in eine leere Konfiguration ergibt einen identischen Stand (Hin-und-zurück-Test, auch als Smoke-Test).

* Eine von Hand bearbeitete Datei (Werte geändert, Kommentare entfernt, Einträge umsortiert) wird korrekt eingelesen.

* Fehlerhafte Dateien (Syntaxfehler, unbekannte Schlüssel, falsche Typen, Werte außerhalb der Grenzen) ändern die bestehende Konfiguration nicht bzw. nur um die gültigen Teile und werden verständlich gemeldet.

* Funktioniert unter x64 und unter Windows 7 (x86).



### Bedienung

* Menüeinträge:  "Tools → Export Configuration..." / "Import Configuration..."
* Kommandozeile: Export/Import auch per Argument

### Sonstiges

* Fensterzustände und Sitzungswerte (z.B. Suchmodus des Konfigurationsdialogs) nicht exportieren/importieren



## Phase 2

Eine Konfigurationsdatei wie in Phase 1 beschrieben soll alternativ das Speichern der Konfiguration in der Registry ersetzen. Die Registry bleibt der Standard.



### Umfang

* Im Datei-Modus wird nichts mehr in die Registry geschrieben (Ausnahme: der optionale Zeiger auf die gewählte Datei, siehe "Umschalten zur Laufzeit").

* Die Konfiguration liegt in zwei Dateien im selben Verzeichnis:

  * Konfigurationsdatei ```<Name der EXE>.config.toml```: Format und Inhalt wie der Export aus Phase 1, immer mit allen Bereichen (Konfigurationsoptionen inkl. Logging, Konfigurationssätze, Fast Open Gruppen).
  * State-Datei ```<Name der EXE>.state.toml```: alles, was in Phase 1 bewusst nicht exportiert wird - Filter- und Highlighting-Verlauf, Recent-Liste, Sitzungswerte (z.B. Suchzustand des Konfigurationsdialogs).

  Begründung der Trennung: Die Konfigurationsdatei ändert sich selten und wird ggf. von Hand bearbeitet. Verläufe ändern sich bei jeder Filtereingabe und würden die Datei sonst ständig neu schreiben.

* Bei explizit vorgegebener Konfigurationsdatei (beliebiger Name) heißt die State-Datei wie die Konfigurationsdatei, mit ".state" statt ".config" bzw. mit angehängtem ".state" vor der Extension, wenn der Name kein ".config" enthält.

* Fehlt die State-Datei, beginnen Verläufe und Recent-Liste leer; sie wird beim ersten Schreiben angelegt.



### Auswahl der Konfigurationsdatei

Reihenfolge, die erste zutreffende Quelle gewinnt:

1. Kommandozeile ```--config-file=<Pfad zur Konfigurationsdatei>```
2. Implizit im Verzeichnis der EXE
3. Implizit im AppData Verzeichnis des Benutzers
4. Zeiger in der Registry (siehe "Umschalten zur Laufzeit")
5. Registry (Standard)



#### Explizit per Kommandozeile

* Ein relativer Pfad bezieht sich auf das aktuelle Arbeitsverzeichnis und wird intern in einen absoluten Pfad umgewandelt.

* Existiert die Datei nicht, wird sie aus den Standardwerten angelegt (das Verzeichnis muss existieren). Ein Toast und das Log weisen darauf hin.

* Existiert das Verzeichnis nicht oder schlägt das Laden fehl, siehe "Fehler beim Laden".



#### Implizit per Namensschema

* Namensschema: ```<Name der EXE>.config.<Extension>```

  "Name der EXE" ist standardmäßig AVTail (kann abweichen, wenn der Benutzer die EXE umbenannt hat). Name ist alles außer der letzten Extension.

* Extension ist derzeit nur ".toml". Kommen weitere Formate hinzu (Phase 1, "Erweiterbarkeit"), gilt eine feste Suchreihenfolge der Extensions; gibt es mehrere Treffer im selben Verzeichnis, wird der erste verwendet und ein Toast weist darauf hin.

* Gesucht wird:

  * im Verzeichnis, aus dem die aktuelle Instanz gestartet wurde (Verzeichnis der EXE)
  * im AppData Verzeichnis des Benutzers: ```%APPDATA%\Aargenveldt\AVTail\```

* Das Verzeichnis der EXE hat den Vorrang (übliches Portable-Schema: eine Datei neben der EXE ist ein bewusstes Signal, z.B. auf einem USB-Stick).

  Werden an beiden Orten Dateien gefunden, weist ein Toast auf die verwendete Konfigurationsdatei hin.

* Beschreibbarkeit: Vor der Verwendung einer Datei wird geprüft, ob Datei **und** Verzeichnis beschreibbar sind (das Verzeichnis wegen des atomaren Schreibens, siehe "Schreiben"). Das gilt vor allem für die Datei neben der EXE (z.B. EXE unter Program Files oder auf einem schreibgeschützten Netzlaufwerk).

  Ist eine der beiden nicht beschreibbar, wird die Datei im Nur-Lesen-Modus verwendet: Änderungen gelten nur für die laufende Sitzung. Ein Toast und das Log weisen beim Start darauf hin; ein weiterer Hinweis erscheint bei der ersten Änderung der Sitzung, die nicht gespeichert werden kann.



#### Fehler beim Laden

* Gilt für die explizit vorgegebene und die implizit gefundene Datei gleichermaßen.

* Syntaxfehler (mit Zeile und Spalte), nicht lesbare Datei oder neuere, nicht unterstützte Formatversion: modaler Fehlerdialog. Der Dialog lässt die Wahl:

  * die Anwendung direkt wieder zu beenden
  * auf die Registry gestützte Konfiguration umzuschalten (nur für diese Sitzung; die Datei bleibt unverändert)

* Warnungen der Validierung (unbekannte Schlüssel, falsche Typen, geklemmte Werte, ungültige Inhalte - wie Phase 1, "Validierung und Fehlertoleranz") führen nicht zum Dialog: Die gültigen Teile werden übernommen, ein Toast nennt die Anzahl der Warnungen, die Details stehen im Log.

* Fehlende Bereiche (z.B. ein Phase-1-Export nur mit Fast Open Gruppen als Konfigurationsdatei) erhalten Standardwerte. Beim nächsten Schreiben werden alle Bereiche ergänzt.

* Fehler in der State-Datei führen nie zum Dialog: Verläufe und Recent-Liste beginnen leer, Warnung im Log.



#### Start

* Die Konfigurationsdatei wird gesucht und gelesen, **bevor** das Diagnose-Logging gestartet wird ([08]) - die Logging-Einstellungen stehen in der Datei. Priorität wie bisher: Kommandozeile > Konfigurationsdatei bzw. Registry > Standard.

* Meldungen der Dateiauswahl (geprüfte Orte, Ergebnis, Beschreibbarkeit, Warnungen) werden gepuffert und nach dem Start des Logs ausgegeben.

* Die aktive Konfigurationsdatei und Details zur Auswahl erscheinen im Log.



### Schreiben

* Wie heute bei der Registry wird sofort bei jeder Änderung geschrieben, nicht erst beim Beenden.

* AVTail schreibt die Datei mit dem Writer aus Phase 1 vollständig neu, immer **mit** Erläuterungen. Eigene Kommentare und eine eigene Reihenfolge aus einer Handbearbeitung gehen dabei verloren - das wird in der Dokumentation und im Kopf der Datei erwähnt.

* Atomares Schreiben: zuerst in eine temporäre Datei im selben Verzeichnis, dann Ersetzen der Zieldatei (ReplaceFile / MoveFileEx). Ein Absturz oder voller Datenträger hinterlässt nie eine halb geschriebene Datei.

* Vor dem Ersetzen bleibt eine Sicherung der vorherigen Fassung erhalten (```<Datei>.bak```, eine Generation).

* Wurde die Datei seit dem letzten Lesen von außen geändert (z.B. von Hand im Editor), wird sie vor dem Schreiben neu eingelesen; die Änderung von außen geht nicht verloren (siehe "Mehrere Instanzen").

* Schlägt das Schreiben fehl (z.B. Datei inzwischen schreibgeschützt), wechselt die Sitzung in den Nur-Lesen-Modus mit Toast und Log-Eintrag.



### Mehrere Instanzen

* Mehrere Instanzen dürfen dieselbe Konfigurationsdatei verwenden.

* Ein benannter Mutex je Datei (aus dem normalisierten absoluten Pfad abgeleitet) schützt Lesen und Schreiben.

* Lesen-Mischen-Schreiben: Vor dem Schreiben wird die Datei unter dem Mutex neu gelesen; ersetzt wird nur der geänderte Bereich (Konfigurationsoptionen, einzelner Konfigurationssatz, Fast Open Gruppen, Verlauf ...). Das entspricht dem heutigen Verhalten je Registry-Teilbaum - eine Instanz überschreibt nicht die Änderungen einer anderen in anderen Bereichen.

* Wie heute werden Recent-Liste, Fast Open Gruppen und Verläufe vor Nutzung bzw. Änderung neu gelesen. Konfigurationsoptionen und Konfigurationssätze werden wie heute nicht laufend neu gelesen.



### Umschalten zur Laufzeit

Im Tools Menü erscheinen weitere Unterpunkte:

* "Configuration from File..."

  Ein Tooltip zeigt den Pfad zur aktuell verwendeten Konfigurationsdatei (dieselbe Mimik wie die Tooltips im Fast Open Menü). Im Nur-Lesen-Modus nennt der Tooltip das zusätzlich.

  Eine Betätigung des Menüpunkts öffnet einen Dialog zum Öffnen einer Konfigurationsdatei; die aktuelle Konfigurationsdatei ist dort die Voreinstellung. Der Benutzer kann ggf. eine andere Konfigurationsdatei auswählen oder einen neuen Dateinamen eingeben, die dann bei Beendigung mit OK verwendet wird. Bei Beendigung mit Cancel ändert sich nichts am Status quo.

  * Option im Dialog (Checkbox) "Remember this file" (Zeiger in der Registry), Standard: abgewählt.

    * Abgewählt: Die Auswahl gilt nur für die laufende Sitzung.
    * Angewählt: Der Pfad wird als einzelner Wert in der Registry gemerkt und beim nächsten Start verwendet (Rang 4 der Auswahl - Kommandozeile und implizite Dateien haben Vorrang).
    * Entspricht die ausgewählte Datei dem Namensschema an einem der impliziten Ablageorte, ist die Checkbox deaktiviert - die Datei wird ohnehin automatisch geladen.

      Die Checkbox wird beim Markieren einer Datei im Dialog umgeschaltet. Wird der Name nur eingetippt, wird erst bei OK geprüft; eine gesetzte Checkbox wird dann ignoriert (Hinweis im Log).

  * Wirkung bei OK, sofort:

    * Vorhandene Datei: wird geladen und sofort angewendet. Zuvor wird ein Export des bisherigen Stands angeboten. Fehler beim Laden: Meldung, der bisherige Stand bleibt aktiv.
    * Neue Datei: wird aus dem aktuellen Stand angelegt.
    * Offene Reiter und Fenster übernehmen die neue Konfiguration wie nach "Apply" im Konfigurationsdialog ([14]).

* "Configuration from Registry"

  Dies ist der Standard.

  Wechselt sofort auf die Registry; geladen wird deren gespeicherter Stand (ein Export des bisherigen Stands wird angeboten). Ein gemerkter Zeiger in der Registry wird dabei entfernt.

  Läuft AVTail mit einer implizit gefundenen Datei, gilt das Umschalten nur für die Sitzung; ein Hinweis erklärt, dass die Datei beim nächsten Start wieder verwendet wird, solange sie dort liegt.

Die aktive Option ist markiert.



* "Clear Configuration from Registry"

  Löscht ALLE Konfigurationseinträge der Anwendung aus der Registry (```HKCU\Software\Aargenveldt\AVTail``` vollständig, inkl. Verläufe, Recent-Liste und gemerktem Zeiger). Läuft AVTail auf der Registry, fällt es auf die Standardwerte zurück.

  Es erfolgt eine Sicherheitsabfrage, die **deutlich** auf die Konsequenzen hinweist und einen Export der Konfiguration anbietet. Bei Abbruch wird nichts gelöscht. Die Abfrage weist darauf hin, dass andere laufende Instanzen auf der Registry ihre Werte bei der nächsten Änderung wieder schreiben.

  Im Datei-Modus ist der Menüpunkt ebenfalls verfügbar (z.B. zum Aufräumen nach dem Umstieg); die Abfrage weist darauf hin, dass die laufende Konfiguration aus der Datei nicht betroffen ist.

  * ```--clear-configuration-from-registry``` ist der analoge Kommandozeilenparameter

    Der Kommandozeilenparameter wird ausgewertet, bevor die eigentliche Anwendung startet. Dieselbe Sicherheitsabfrage wie bei der Menüoption erscheint. Nach dem Löschen (oder Abbruch) meldet AVTail das Ergebnis und beendet sich - es ist ein reines Wartungskommando.



### Anzeige

* Die aktive Konfigurationsdatei (bzw. "Registry") wird im About Dialog angezeigt, inkl. Nur-Lesen-Modus und State-Datei.

* Log: siehe "Start".



### Architektur

* Voraussetzung ist eine Speicher-Abstraktion (z.B. "ConfigStore") mit zwei Backends: Registry und Datei. Die Module (Konfigurationsoptionen, Konfigurationssätze, Fast Open, Verläufe, Recent-Liste, Logging) greifen nur noch über diese Abstraktion zu statt direkt auf die Registry.

  Heute ruft jedes Modul die Registry-API selbst auf und führt den Root-Schlüssel selbst - das wird dabei zusammengeführt.

* Das Datei-Backend verwendet das formatneutrale Zwischenmodell, die Zuordnung und die Validierung aus Phase 1. Es gibt keine zweite Zuordnung der AVTail-Daten.

* Die Abstraktion bietet bereichsweises Lesen und Schreiben, damit Lesen-Mischen-Schreiben (siehe "Mehrere Instanzen") ohne Sonderwege möglich ist.



### Abnahme

* Start mit ```--config-file``` auf eine nicht vorhandene Datei legt sie aus den Standardwerten an; Änderungen landen in der Datei, nicht in der Registry (Registry vorher/nachher vergleichen).

* Reihenfolge der Auswahl: Kommandozeile > EXE-Verzeichnis > AppData > Zeiger > Registry; Toast bei Dateien an beiden impliziten Orten.

* Datei neben der EXE in einem schreibgeschützten Verzeichnis: Nur-Lesen-Modus mit Hinweis, keine Fehler bei Änderungen.

* Fehlerhafte Datei: Fehlerdialog; "Beenden" beendet, "Registry" startet mit dem Registry-Stand, die Datei bleibt unverändert.

* Zwei Instanzen auf derselben Datei ändern verschiedene Bereiche; beide Änderungen bleiben erhalten.

* Absturz bzw. Abbruch während des Schreibens hinterlässt eine gültige Datei.

* Umschalten Registry ↔ Datei per Menü wirkt sofort, mit und ohne "Remember this file".

* "Clear Configuration from Registry" (Menü und Kommandozeile) löscht den Root-Schlüssel vollständig; Abbruch löscht nichts.

* Funktioniert unter x64 und unter Windows 7 (x86).



## Phase 3

Beobachtung aus dem Test von Phase 2 (2026-11-29): Zwei Instanzen auf derselben Konfigurationsdatei verlieren keine Änderungen, solange sie verschiedene Bereiche ändern. Die jeweils andere laufende Instanz wendet die Änderungen aber erst nach einem Neustart an. Ändern beide denselben Bereich (z.B. beide Konfigurationsoptionen), überschreibt der zuletzt Speichernde den ganzen Bereich mit seinem Stand - auch die Werte, die er gar nicht geändert hat.

Phase 3 schließt diese Lücke und lässt Änderungen anderer Instanzen (oder einer Bearbeitung von Hand) ohne Neustart wirksam werden.



### Umfang

1. Zusammenführen je Wert beim Speichern (Dreiwege-Abgleich).
2. Menüpunkt "Reload Configuration" - von Hand, im Datei- und im Registry-Modus.
3. Automatisches Neuladen im Datei-Modus.
4. Konfigurationsoptionen dazu - werden gleich mit umgesetzt (nicht nur vorgemerkt).
5. Nachträge zum Importdialog (Phase 1).



### Zusammenführen je Wert beim Speichern

* Jede Instanz merkt sich je Bereich den Stand, den sie zuletzt geladen bzw. geschrieben hat (Basis).

* Beim Speichern wird wie bisher unter dem Mutex neu gelesen. Statt den ganzen Bereich zu ersetzen, werden nur die Unterschiede zwischen Basis und eigenem Stand auf den Stand der Datei angewendet:

  * Konfigurationsoptionen: je Schlüssel. Ein auf den Standard zurückgesetzter Wert entfernt den Schlüssel.
  * Konfigurationssätze: je Satz (über die Id) - hinzugefügt, entfernt, geändert. Regeln und Favoriten eines Satzes werden schon heute je Satz gespeichert und zählen zum Satz. Reihenfolge: die der eigenen Instanz; von anderen hinzugefügte Sätze bleiben an ihrer Stelle bzw. hinten.
  * Fast Open Gruppen: je Gruppe (über die Id), wie die Konfigurationssätze.
  * Recent-Liste und Verläufe: unverändert (werden ohnehin vor jeder Nutzung neu gelesen).

* Haben beide Seiten denselben Schlüssel bzw. denselben Satz geändert, gewinnt der zuletzt Speichernde; das wird im Log vermerkt (WRN).

* Nach dem Speichern ist der geschriebene Stand die neue Basis. Was andere Instanzen in der Zwischenzeit geändert haben, steht damit auch im eigenen Speicher und wird angewendet wie beim Neuladen (siehe unten).

* Registry-Modus: Die Registry kennt keine Sperre über mehrere Instanzen; dort bleibt es bei den heutigen Teilbäumen. (Die Konfigurationsoptionen werden in der Registry ohnehin je Wert geschrieben.)



### Reload Configuration (von Hand)

* Neuer Menüpunkt "Tools → Reload Configuration", in Datei- und Registry-Modus.

* Lädt alle Bereiche aus dem aktiven Speicher und wendet sie an wie "Apply" im Konfigurationsdialog, ohne zurückzuschreiben (dieselbe Funktion wie beim Umschalten zur Laufzeit in Phase 2).

* Offene Dialoge auf den Konfigurationssätzen werden wie beim Umschalten geschlossen (sie fragen nach ihren Änderungen); bei Abbruch wird nicht neu geladen.

* Nützlich auch nach einer Bearbeitung der Datei von Hand im Editor. Ein Syntaxfehler in der Datei wird gemeldet, der bisherige Stand bleibt aktiv.



### Automatisches Neuladen (Datei-Modus)

* Erkennen:

  * Überwachung des Verzeichnisses der Konfigurationsdatei (Änderungsbenachrichtigung für Dateinamen und Schreibzeit - das atomare Schreiben ersetzt die Datei per Umbenennen) in einem eigenen Thread, der das Hauptfenster benachrichtigt.
  * Kurz warten (Konfigurationsoption, Standard 300 ms; weitere Meldungen verlängern die Wartezeit nicht - im selben Verzeichnis kann laufend eine Logdatei wachsen), dann Prüfung über Zeitstempel und Größe, ob sich die Datei wirklich geändert hat.
  * Eigene Schreibvorgänge lösen kein Neuladen aus.
  * Zusätzlich beim Aktivieren des Hauptfensters eine Prüfung über Zeitstempel und Größe - das fängt Laufwerke ab, die keine zuverlässigen Benachrichtigungen liefern (z.B. manche Netzlaufwerke).

* Anwenden: wie "Reload Configuration", ohne Rückfrage. Hinweis per Toast oder nur im Log (Konfigurationsoption).

* Offene Dialoge mit eigenem, noch nicht übernommenem Stand (Konfigurationsdialog, Konfigurationssätze, Highlighting, Favoriten, Fast Open) werden nicht von außen geändert:

  * Das Neuladen der betroffenen Bereiche wartet, bis der Dialog geschlossen ist. Der Toast nennt das.
  * Bei OK bzw. Apply greift das Zusammenführen je Wert; nur die im Dialog geänderten Werte überschreiben die Änderungen von außen.

* Eine Datei mit Syntaxfehler (z.B. während einer Bearbeitung von Hand gespeichert) wird nicht übernommen; der bisherige Stand bleibt, Hinweis per Toast (einmal je Änderung) und Log.

* State-Datei: wird nicht überwacht (Verläufe und Recent-Liste werden ohnehin vor jeder Nutzung neu gelesen).

* Registry-Modus: kein automatisches Neuladen. Die Registry wird in vielen kleinen Schritten und ohne Sperre geschrieben; eine Benachrichtigung käme mitten in einem Schreibvorgang. Dort gibt es "Reload Configuration".



### Konfigurationsoptionen

Werden mit Phase 3 umgesetzt (Konfigurationsdialog, Hilfetexte, Export):

| Option | Seite | Werte | Standard |
|---|---|---|---|
| `ConfigAutoReload` - Änderungen anderer Instanzen automatisch übernehmen (nur Datei-Modus) | General | an/aus | an |
| `ConfigReloadNotice` - Hinweis beim automatischen Neuladen | General | `Toast` / `Log` (nur Log) | `Toast` |
| `ConfigReloadDelayMs` - Wartezeit nach einer Änderung im Verzeichnis | Advanced: Timing & Activity | 50 - 5000 ms | 300 ms |

Die Optionen wirken sofort (Apply).



### Importdialog (Nachträge zu Phase 1)

* Der Dialog zeigt den Zeitstempel des Exports aus der Datei (```[file] exported```) in lokaler Zeit an.

* Weicht die letzte Änderung der Datei im Dateisystem um mehr als 2 s davon ab (z.B. nach einer Bearbeitung von Hand), wird sie zusätzlich angezeigt.

* Fehlt der Zeitstempel in der Datei, wird nur die letzte Änderung im Dateisystem angezeigt.

* "Choose what to import" steht in einer eigenen Zeile unter der Quelldatei (bisher ohne Zwischenraum direkt dahinter).



### Abnahme

* Zwei Instanzen ändern verschiedene Werte desselben Bereichs (z.B. Schriftgröße und Tabulatorbreite); beide Änderungen bleiben erhalten.

* Eine Änderung in Instanz A wird in Instanz B ohne Neustart wirksam (automatisch bzw. per "Reload Configuration"), auch eine Bearbeitung der Datei von Hand.

* Ist in Instanz B ein Dialog offen, wird er nicht verändert; nach dem Schließen sind die Änderungen von A wirksam, die im Dialog geänderten Werte von B bleiben erhalten.

* Eine von Hand kaputt gespeicherte Datei wird nicht übernommen; nach der Korrektur wird sie übernommen.

* Die drei Konfigurationsoptionen wirken; mit `ConfigAutoReload` aus wird nur von Hand neu geladen.

* Importdialog: Zeitstempel aus der Datei, ggf. die abweichende Änderungszeit; "Choose what to import" in eigener Zeile.

* Funktioniert unter x64 und unter Windows 7 (x86).
