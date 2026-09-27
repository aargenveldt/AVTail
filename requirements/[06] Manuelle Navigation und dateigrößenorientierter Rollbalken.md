# AVTail - Manuelle Navigation und dateigrößenorientierter Rollbalken

Dieses Dokument beschreibt die Anforderungen an die manuelle Navigation innerhalb einer Datei, die größer als der geladene Anzeigepuffer ist. Es setzt [00] Prämissen.md voraus und baut auf [04] FileView-Managementebene.md sowie [05] Textanzeige-Steuerelement.md auf.

## Zweck

* Der Nutzer soll jede Stelle einer beliebig großen Datei manuell ansteuern und betrachten können, ohne dass die Datei dafür vollständig geladen werden muss (siehe [00] Prämissen.md, Ressourcenverbrauch).

## Unabhängiger Puffer

* Für die manuelle Navigation gibt es einen eigenen, vom Verfolgungspuffer unabhängigen Anzeigepuffer fester, konfigurierbarer Größe (Standard: 1 MiB), der um die aktuell angesteuerte Position zentriert angefordert wird.
* Dieser Puffer wird nicht durch einfaches Heranrücken der Ränder an eine Dateigrenze verkleinert, sondern das gesamte Fenster wird bei Bedarf verschoben, damit auch nahe an Dateianfang oder -ende ein vollständig gefülltes Fenster zur Verfügung steht.

## Nachladeverhalten

* Beim Scrollen wird nicht bei jedem einzelnen Schritt neu geladen. Ein Nachladen wird erst ausgelöst, wenn der verbleibende Puffer-Abstand zum jeweiligen Rand in Scrollrichtung unter einen konfigurierbaren Sicherheitsabstand fällt (Standard: 100 KB).
* Bei dieser Prüfung werden sowohl der obere als auch der untere sichtbare Rand berücksichtigt - wichtig bei sehr langen Zeilen, bei denen ein einzelner Bildschirm bereits einen erheblichen Teil des geladenen Fensters einnehmen kann.
* Ist der jeweils angenäherte Rand bereits der tatsächliche Dateianfang bzw. das tatsächliche, aktuelle Dateiende, unterbleibt ein Nachladen - dort gibt es ohnehin nichts weiter zu holen.

## Unbemerktes Nachladen

* Der Wechsel auf ein neu geladenes Fenster soll für den Nutzer nach Möglichkeit nicht sichtbar sein: Die aktuell angezeigte Position bleibt beim Fensterwechsel exakt erhalten. Die Wiedererkennung der Position erfolgt über die Dateiposition der jeweiligen Zeile, nicht über ihre Nummer innerhalb des Puffers.

## Moduswechsel

* Der erste Scroll-Schritt in Richtung Dateianfang schaltet sofort in den manuellen Modus um und löst die erste Fensteranforderung aus. Bis das neue Fenster eingetroffen ist, bleibt der zuletzt sichtbare Inhalt unverändert stehen.
* Das Erreichen des tatsächlichen Dateiendes beendet den manuellen Modus wieder automatisch (siehe [05] Textanzeige-Steuerelement.md, Standard-Policy).
* Ein Sprung an eine beliebige Position (z.B. Ziehen des Rollbalken-Griffs, Sprung an den Dateianfang) fordert direkt ein Fenster um das Sprungziel an. Führt der Sprung an eine noch nicht geladene, weit entfernte Position, bleibt der Bildschirm bis zum Eintreffen der neuen Daten unverändert stehen - eine Ladeanzeige ist dafür nicht vorgesehen, solange der Vorgang typischerweise deutlich unter einer Sekunde dauert.

## Dateigrößenorientierter Rollbalken

* Der vertikale Rollbalken orientiert sich an der tatsächlichen Größe der Datei, nicht an der Menge aktuell geladener Zeilen.
* Die Position des Rollbalkens wird bei jeder gemeldeten Größenänderung der Datei aktualisiert - unabhängig davon, was gerade angezeigt wird oder welcher Modus gerade aktiv ist.
* Die Größe des Rollbalken-Griffs soll den tatsächlich sichtbaren Anteil der Datei möglichst genau widerspiegeln, soweit dafür ausreichend Zeileninformation bereits geladen ist.

## Genauigkeitsgrenze (bewusst vorläufig)

* Die Positionierung ist byte-genau, aber zeilenmäßig nur näherungsweise, solange kein vollständiger, dateiweiter Zeilen-Index existiert. Ein exakter, zeilengenauer Rollbalken ist ein späterer Ausbauschritt, sobald ein solcher Index - etwa im Rahmen der künftigen Such-/Filterfunktion (siehe [01] AVTail - Beschreibung.md) - ohnehin aufgebaut wird.

## Bezug zu Grenzfällen

Das Verhalten bei aussichtslosem, wiederholtem Nachladen (z.B. bei einer einzelnen Zeile, die größer als das Anzeigefenster ist) ist in [07] Robustheit bei Extremfällen und Ressourcengrenzen.md beschrieben.
