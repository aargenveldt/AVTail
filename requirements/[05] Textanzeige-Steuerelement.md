# AVTail - Textanzeige-Steuerelement

Dieses Dokument beschreibt das eigenständige Steuerelement, das den Inhalt eines Tabs anzeigt. Es setzt [00] Prämissen.md voraus und bezieht seine Daten über die FileView-Managementebene ([04] FileView-Managementebene.md).

## Grundlegende Darstellung

* Die Textanzeige erfolgt zeilenweise und im Standardfall ohne Zeilenumbruch (siehe [01] AVTail - Beschreibung.md).
* Schrift, Schriftgröße und Farben haben feste Startwerte (Monospace-Schrift mit Fallback-Kette auf eine andere verfügbare Monospace-Schrift, 10 Punkt, schwarze Schrift auf weißem Hintergrund). Diese Werte sollen künftig konfigurierbar bzw. Teil eines Profils werden (siehe [xx] AVTail - Text Highlighting.md).
* Das Neuzeichnen der Anzeige soll ohne sichtbares Flackern erfolgen.

## Rollbalken

* Horizontaler und vertikaler Rollbalken folgen dem gewohnten Systemverhalten: Ein Rollbalken wird ausgeblendet, wenn der Inhalt ohnehin vollständig sichtbar ist; der Griff wird mit wachsender Inhaltsmenge kleiner, aber nie unter eine Mindestgröße.
* Der vertikale Rollbalken orientiert sich an der tatsächlichen Größe der Datei, nicht an der Menge aktuell geladener/gepufferter Zeilen (siehe [06] Manuelle Navigation und dateigrößenorientierter Rollbalken.md für Details).

## Navigation

* Tastaturnavigation:
  * Hoch/Runter: zeilenweise.
  * Bild-Hoch/Bild-Runter: seitenweise, mit einer Zeile Überlappung zur vorherigen Ansicht.
  * Strg+Pos1/Strg+Ende: an Anfang bzw. Ende des Inhalts springen.
  * Links/Rechts: horizontal um eine Zeichenbreite.
  * Pos1/Ende (ohne Zusatztaste): horizontal ganz nach links bzw. ganz nach rechts.
* Zusätzlich wird das Mausrad für vertikales Scrollen unterstützt, wobei die Systemeinstellung für die Anzahl der Zeilen pro Rastung berücksichtigt wird.

## Automatik- und Manuell-Modus

* Die Anzeige kann jederzeit zwischen Automatik- und manuellem Modus umgeschaltet werden (siehe [01] AVTail - Beschreibung.md).
* Standard-Policies:
  * Ein Scrollen weg vom Dateiende verlässt den Automatikmodus.
  * Das Erreichen des Dateiendes - gleich auf welchem Weg - aktiviert den Automatikmodus wieder.
* Zwei alternative Policies sind als künftige Konfigurationsoption vorgesehen, aber noch nicht wählbar:
  * Automatikmodus nur manuell (de-)aktivierbar (kein automatischer Wiedereintritt bei Erreichen des Dateiendes).
  * Automatikmodus wird auch bei manuellem Scrollen beibehalten (kein automatisches Verlassen).
* Beim Öffnen eines Tabs springt die Anzeige an das Ende der Datei und folgt ab dort (Tail-Verhalten) - nicht an den Anfang der Datei.

## Tastaturfokus

* Das Steuerelement muss sowohl beim Öffnen eines Tabs als auch bei Rückkehr zur Anwendung (z.B. nach Alt-Tab oder Klick auf die Titelleiste) automatisch den Eingabefokus erhalten, ohne dass dafür ein Klick in den Inhalt nötig ist.

## Bezug zu weiteren Dokumenten und offene Ausbaustufen

Dieses Dokument beschreibt die Grundfunktionalität der Anzeige. Folgende Ausbaustufen sind vorgesehen, aber eigenständige, hier nicht weiter beschriebene Erweiterungen:

* Mehrere gleichzeitig geöffnete Dateien/Sichten über eine Tab-Leiste (siehe [01] AVTail - Beschreibung.md, [02] Datei-Zugriff und Änderungsüberwachung.md zur Rotationsausnahme).
* Fundstellen-/musterbasierte farbliche Hervorhebung (siehe [xx] AVTail - Text Highlighting.md).
* Zeichenweise Textmarkierung und Übernahme in die Zwischenablage.
* Ein Status-Symbol-Rand neben dem Text (z.B. für Suchtreffer-Marker).
* Spaltenorientierte Anzeige (z.B. ein-/ausblendbare, extrahierte Spalten).
* Anpassung von Schriftgröße/Zeilenhöhe/Zeichenbreite bei einem DPI-Wechsel zur Laufzeit (z.B. Monitorwechsel).

Für das Verhalten bei manueller Navigation über den aktuell geladenen Bestand hinaus siehe [06] Manuelle Navigation und dateigrößenorientierter Rollbalken.md.
