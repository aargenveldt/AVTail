# AVTail - Konfigurationsmöglichkeiten und Konfigurationsdialog

Im Zuge der bisherigen Entwicklung sind bereits viele Konfigurationsoptionen vorgesehen worden. Für diese und alle zukünftigen Optionen soll ein zentraler Bearbeitungsdialog erstellt werden.

Dieser Bearbeitungsdialog integriert explizit folgende Einstellungsoptionen nicht:

* Highlighting Regeln
* Suchtext-/ausdruck Favoriten
* Fast Open Sätze

Geänderte Einstellungen werden nicht direkt wirksam, sondern erst, wenn der Dialog mit OK beendet wird. Wird der Dialog geschlossen oder abgebrochen, werden die Änderungen verworfen. - Hat der Benutzer aber Konfigurationsänderungen vorgenommen, erscheint eine Warnmeldung, die darauf hinweist und die Rückkehr zum Konfigurationsdialog ermöglicht (s.u.).



## Vorbereitungen

### Hervorhebung von "Follow Tail"

"Follow Tail" wird häufig umgeschaltet, geht aber in der Symbolleiste visuell unter: Der Schalter sieht aus wie "Filter" und "Word Wrap" daneben. Der Benutzer muss den Zustand ohne Suchen erkennen und den Schalter ohne Suchen bedienen können.

#### Symbolleiste

* Der Schalter "Follow Tail" zeigt seinen Zustand durch eine Hintergrundfarbe:

  * an (folgt): grün
  * aus (folgt nicht): bernsteinfarben
  * kein Tab offen: deaktiviert in der Standarddarstellung der Symbolleiste, ohne Farbe

* Beschriftung und Symbol wechseln mit dem Zustand: "Following" mit dem bisherigen Follow-Symbol bzw. "Paused" mit einem Pause-Symbol. Der Zustand darf nicht allein an der Farbe erkennbar sein (Farbfehlsichtigkeit).

* Text und Symbol sind auf beiden Hintergründen gut lesbar.

* Im Hochkontrastmodus von Windows entfällt die eigene Farbgebung; dort gilt die Systemdarstellung. Beschriftung und Symbol wechseln weiterhin.

* Der Tooltip nennt Funktion, Zustand und Tastenkombination, z.B. "Follow Tail: on (Ctrl+T)".

* Beim Wechsel des Tabs zeigt der Schalter sofort den Zustand des aktiven Tabs.

#### Hinweis in der Hauptansicht

* Folgt die Hauptansicht nicht (Follow Tail aus), zeigt sie am unteren Rand eine schmale Hinweisleiste, z.B. "Follow Tail paused – Ctrl+End or click to resume".

* Ist die Datei seit dem Ende des Folgens gewachsen, nennt die Leiste das, z.B. "new data: 37 lines" bzw. die Größe in Bytes, wenn sich die Zeilenzahl nicht billig ermitteln lässt. Das ist optional; mindestens muss erkennbar sein, dass neue Daten vorliegen.

* Ein Klick auf die Leiste nimmt das Folgen wieder auf (wie Ctrl+Ende).

* Die Leiste verdeckt keinen Inhalt dauerhaft: Die letzte Zeile bleibt erreichbar und lesbar.

* Bei Follow Tail an verschwindet die Leiste.

* Die Leiste gilt nur für die Hauptansicht. Die Trefferansicht der Filterung ("Follow Filter Tail") ist nicht Teil dieser Anforderung.

#### Markierung im Tab-Reiter

* Folgt ein Tab nicht, zeigt sein Reiter eine Markierung (Pause-Symbol) vor oder hinter dem Dateinamen. So ist bei mehreren offenen Dateien ohne Umschalten erkennbar, welche nicht mehr folgt.

* Die Markierung muss auch unter Windows 7 korrekt dargestellt werden: entweder ein selbst gezeichnetes Symbol (wie die übrigen Glyphen) oder ein Textzeichen, das in der Standardschrift von Windows 7 vorhanden ist. Unicode-Symbole wie U+23F8 sind dort nicht verfügbar.

* Ein Tooltip des Reiters nennt den Zustand.

#### Tastenkombination

* Ctrl+T schaltet "Follow Tail" des aktiven Tabs um (an ↔ aus); Ctrl+Ende nimmt das Folgen weiterhin nur wieder auf.

* Ctrl+T wirkt in der Hauptansicht und in der Trefferansicht. In Eingabefeldern (Filter-Eingabezeile, Edit-Modus) hat das Eingabefeld Vorrang, falls es Ctrl+T selbst belegt.

* Zusätzlich gibt es einen Menüeintrag "View → Follow Tail" (Ctrl+T) mit Häkchen für den Zustand; ohne offenen Tab ist er ausgegraut.

* docs/Tastenbelegung.md wird ergänzt.

#### Logging

* Jedes Umschalten wird als DBG mit Tab-Tag und Auslöser protokolliert (Symbolleiste, Ctrl+T, Menü, Ctrl+Ende, Klick auf die Hinweisleiste, Rollen durch den Benutzer).

#### Konfigurationskandidaten

* Farben für an und aus (Vorgabe: grün / bernsteinfarben)
* Hinweisleiste ein/aus
* Markierung im Tab-Reiter ein/aus

#### Abnahme

* Mit einem Blick auf die Symbolleiste ist der Zustand des aktiven Tabs erkennbar, auch in Graustufen.
* Rollt der Benutzer nach oben, erscheinen die Hinweisleiste und die Markierung im Reiter sofort; ein Klick auf die Leiste oder Ctrl+Ende nimmt das Folgen wieder auf, und beides verschwindet.
* Ctrl+T schaltet um; Symbolleiste, Menü, Reiter und Leiste zeigen danach übereinstimmend denselben Zustand.
* Im Hochkontrastmodus und unter Windows 7 (x86) ist alles lesbar und korrekt dargestellt.

### Konfiguration der Symbolleiste

Der Benutzer soll die Symbolleiste selber umfassend konfigurieren können:

* welche Optionen angezeigt werden
* in welcher Reihenfolge
* beliebige Platzierung von Trennern

Bei den Buttonfunktionen soll wählbar sein:

* Anzeige nur Symbol
* Anzeige nur Text
* Anzeige Symbol+Text

Bei der Textbox soll wählbar sein:

* Spring Funktionalität
* ansonsten: Breite in Pixel



#### Ansicht

Für die Konfiguration zwei Listboxen vorsehen:

* Links der Pool aller für die Symbolleiste verfügbaren Optionen

* rechts die aktuell gewählten Optionen

  Für die Button Optionen:

  Anzeige eines Buttons/Symbol rechts vom Eintrag, das die Anzeigeoption

  * nur Symbol
  * nur Text
  * Symbol+Text

  zeigt.

  Bei Klick mit der Maus wird zwischen den Optionen umgeschaltet.

  Für die Textzeile zur Pfadangabe:

  * Die Springfunktion umschaltbar
  * wenn abgewählt, muss der Benutzer eine Breite in Pixel angeben.



#### Verhalten

* bei Auswahl zur Anzeige wird der Eintrag von links nach rechts verschoben

* bei Abwahl vice versa

* in der rechten Liste können die Positionen der Einträge verändert werden

  Anzeige erfolgt dann in der Symbolleiste von links nach rechts in der Listenreihenfolge

* Trennzeichen können beliebig platziert werden

  * Visualisierung der Trennzeichen durch eine durchgezogene Linie



#### Standard

Wie aktuell fix - mit folgenden Abweichungen:

* Ohne:

  * Auswahl Schriftart


  * direkte Größenauswahl für die Schrift

    die Schrift größer/kleiner Buttons bleiben
    
    Die beiden Optionen verbleiben standardmäßig im Pool, weil sie durch die Konfigurationsauswahl weitgehend obsolet geworden sind und für ihre jetzt geringere Bedeutung zuviel Platz einnehmen.

* "Follow Tail" wird in einer eigenen Gruppe angezeigt (Trenner links und rechts).



### Modifikation Combobox zur Auswahl einer Schriftart

Aktuell wird dort oben die Gruppe der Top-Schriftarten angezeigt (Consolas - ggf. Cascadia) - darunter dann alle verfügbaren Schriftarten.

Die Anzeige aller verfügbaren Schriftarten wie folgt modifizieren:

Es werden zwei Gruppen angezeigt (getrennt durch Zwischenüberschriften):

* alle monospaced Schriftarten, alphabetisch aufsteigend

  Die Einträge aus der Top-Gruppe werden hier ebenfalls angezeigt, wenn verfügbar.

* alle Proportional-Schriftarten, alphabetisch aufsteigend

Die Gruppen erhalten eine entsprechende Überschrift und zeigen die Anzahl der Einträge in der Gruppe. Die Gruppen lassen sich durch ein Dreieckssymbol rechts ein-/ausklappen. Die Monospace Gruppe ist standardmäßig ausgeklappt. Die Proportional Gruppe ist standardmäßig eingeklappt.

Das Rendering der Einträge erfolgt weiter wie gehabt (in der betreffenden Schriftart).



## Konfigurationsdialog

* Die Konfigurationsoptionen sind sinnvoll in Gruppen organisiert.



### Konfigurationsoptionen

* Jede Konfigurationsoption erhält einen Titel (Label, links) und ein Eingabecontrol (rechts) je nach Option:

  * Checkbox

  * Combobox

    ggf. die bereits verfügbaren Spezialversionen (z.B. zur Schriftauswahl)

  * Numeric Up/Down mit Möglichkeit zur Handeingabe

  * Textbox

  Sind Eingabegrenzen vorhanden, werden die rechts vom Eingabecontrol als Labeltext angezeigt

* Die Konfigurationsoptionen erlauben nur gültige Eingaben - oder wo Freitexte notwendig sind erfolgt bei jeder Änderung durch den Benutzer eine Validierung

  Wo eine Validierung notwendig ist, werden Validierungsfehler direkt unterhalb des Eingabecontrols als Labeltext in rot angezeigt.

* Jede Konfigurationsoption erhält einen Hilfetext:

  * Kurze Beschreibung der Option (was wird konfiguriert bzw. beeinflusst).
  * Standardwert
  * Bereichsgrenzen, falls vorhanden

  Die Anzeige erfolgt als Tooltip - und per Druck auf einen Info Button (s.u.) in einem nicht modalen Dialogfenster (stets in Front zum AVTail Hauptfenster bzw. dem Dialogfenster).

* Neben jeder Konfigurationsoption sind rechtsbündig zwei Button angeordnet:

  * Info Button

    Zeigt denselben Tooltip wie die Konfigurationsoption; bei Betätigung Anzeige des Texte in einem nicht modalen Dialogfenster (stets in Front zum AVTail Hauptfenster bzw. dem Dialogfenster) mit einer mehrzeiligen, nur lesen Textbox.

    Es wird immer nur ein Dialogfenster angezeigt. Wird ein anderer Inforbutton betätigt, wechselt die Anzeige im Dialogfenster.

  * Reset Button

    Setzt den Konfigurationswert auf den Standardwert zurück.

    Der Button ist nur aktiv, wenn die Konfigurationsoption vom Standard abweicht.



### Konfigurationgruppen

* Die Konfigurationsoptionen einer Gruppe werden gemeinsam auf einer Seite angezeigt.

* Wenn sinnvoll, kann eine Konfigurationsoption auch auf mehreren Seiten erscheinen.

  Die Anzeige ist dann aber stets synchronisiert. Sie zeigt überall den aktuellen Stand...

* Auf jeder Seite ist ein Reset Button platziert, der alle Konfigurationsoptionen auf der Seite zurücksetzt

  * der Button ist nur aktiv, wenn mindestens eine Konfigurationsoption auf der Seite vom Standard abweicht
  * es erfolgt eine Warnmeldung unter Nennung des Titels der Gruppe und der Anzahl an Konfigurationsoptionen, die zurückgesetzt würden mit der Möglichkeit zum Abbruch

* Auf jeder Seite ist ein Undo Button platziert, der alle Konfigurationsoptionen auf den zuletzt gespeicherten Stand zurücksetzt

  * der Button ist nur aktiv, wenn mindestens eine Konfigurationsoption auf der Seite vom Benutzer geändert wurde
  * es erfolgt eine Warnmeldung unter Nennung des Titels der Gruppe und der Anzahl an Konfigurationsoptionen, die zurückgesetzt würden mit der Möglichkeit zum Abbruch

* Passen nicht alle Konfigurationsoptionen in die Ansicht, wird vertikal gerollt (dann einen vertikalen Rollbalken einblenden)



### Layout des Dialogs

* Links ein Panel mit den Konfigurationsgruppen

  Der Benutzer kann hier per Maus oder Tastatur eine Konfigurationsgruppe zur Bearbeitung auswählen.

  Die oberste Konfigurationsgruppe ist "General" mit den allgemeinen Konfigurationsoptionen. Diese ist vorausgewählt.

* Rechts die Anzeige der ausgewählten Konfigurationsgruppe.

* Oberhalb der Anzeige für die Konfigurationsgruppe:

  * Eingabezeile für einen Suchfilter

    Wenn der Benutzer hier eine Eingabe macht, dann wird die Anzeige der Konfigurationsgruppen im rechten Panel und die Anzeige der Konfigurationsoptionen wie folgt gefiltert:

    Ein Treffer für Konfigurationsoptionen wird erzielt, wenn die eingebene Zeichenfolge im Titel der Konfigurationsoption oder deren Hilfstext vorkommt. Groß-/Kleinschreibung wird ignoriert.

    Ein Treffer für Konfigurationsgruppen wird erzielt, wenn die eingegeben Zeichenfolge im Namen der Gruppe vorkommt (Groß-/Kleinschreibung wird ignoriert) - oder wenn in einer Konfigurationsgruppe mindestens ein Treffer für eine Konfigurationsoption vorkommt.

  * Button mit Symbol x, um den Suchfiltertext zu löschen

  * Umschalt Button für Suchmodus

    * Beliebige Wörter/Fragmente (ODER)

      Es wird nach allen Wörtern bzw. Textfragmenten gesucht, die durch Leerzeichen getrennt eingegeben werden - Suchtreffer werden erzielt, wenn mindestens ein beliebiger Fund erfolgt (dies ist der Standardmodus)

      Beispiel: "Hallo Welt" findet alle Einträge, die entweder "Hallo" oder "Welt" beinhalten

    * Alle Wörter/Fragmente (UND)

      Es wird nach allen Wörtern bzw. Textfragmenten gesucht, die durch Leerzeichen getrennt eingegeben werden - Suchtreffer werden erzielt, wenn alle Wörter/Textfragmente gefunden werden (aber egal, in welcher Reihenfolge).

      Beispiel: "Hallo Welt" findet alle Einträge, die sowohl "Hallo" als auch "Welt" beinhalten

    * Exakt

      Es wird nach der exakten Zeichenkette (auch hier ohne Groß-/Kleinschreibung gesucht).

      Beispiel: "Hallo Welt" findet nur noch Einträge, die die exakte Phrase "Hallo Welt" (mit dem Leerzeichen) enthalten.

  * Umschaltbutton für Ergebnisanzeige

    * Nur Suchtreffer anzeigen

      Sowohl im Panel der Konfigurationsgruppen als auch bei der Anzeige der Konfigurationsoptionen erscheinen nur noch die Einträge, die Suchtreffer sind. Die anderen werden ausgeblendet. Bei den Konfigurationsoptionen so, dass ausgeblendete Einträge auch keinen vertikalen Raum mehr einnehmen. Dies ist die Standardoption.

    * Nur Suchtreffer wählbar

      Sowohl im Panel der Konfigurationsgruppen als auch bei der Anzeige der Konfigurationsoptionen sind nur diejenigen Einträge anwählbar, die Suchtreffer sind. Die anderen Einträge werden deaktiviert und ausgegraut dargestellt.

  * Reset Button für die gesamte Konfiguration, der alle Konfigurationswerte auf den Standardwert zurücksetzt
    * der Button ist nur aktiv, wenn mindestens eine Konfigurationsoption vom Standard abweicht
    * es erfolgt eine Warnmeldung unter Nennung des Titels der Gruppen und der Anzahl an Konfigurationsoptionen, die dort zurückgesetzt würden mit der Möglichkeit zum Abbruch

  * Undo Button für die gesamte Konfiguration, der alle Konfigurationsoptionen auf den zuletzt gespeicherten Stand zurücksetzt
    * der Button ist nur aktiv, wenn mindestens eine Konfigurationsoption auf der Seite vom Benutzer geändert wurde
    * es erfolgt eine Warnmeldung unter Nennung des Titels der Gruppe und der Anzahl an Konfigurationsoptionen, die zurückgesetzt würden mit der Möglichkeit zum Abbruch

* Unterer Rand des Dialogs

  * Button OK

    Übernimmt alle Änderungen und schließt den Dialog

  * Button Apply

    Übernimmt alle Änderungen und lässt den Dialog offen

  * Button Cancel

    Verwirft alle Änderungen und schließt den Dialog.

    Hat der Benutzer Änderungen vorgenommen, dann wird ein Meldungsdialog angezeigt, der auf die Änderungen hinweist und die geänderten Konfigurationsgruppen sowie die Anzahl der Änderungen hinweist. Der Dialog erlaubt die  Rückkehr zum Konfigurationsdialog.



Wenn eine Filterung aktiv ist, dann zeigen die Konfigurationsgruppen im linken Panel einen Zusatz in Klammern, der die Anzahl der Suchtreffer für die Konfigurationsoptionen angibt.
