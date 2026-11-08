# Konfigurationen für angezeigte Dateien

Globale Rahmenbedingungen und Prämissen, die für das gesamte Projekt gelten, sind in [00] Prämissen.md zusammengefasst und werden hier nicht wiederholt. Designentscheidungen sind in .\docs\Decisions.md dokumentiert.

Dieses Dokument beschreibt die Konfigurationsoptionen, die für angezeigte Dateien zur Verfügung stehen sowie deren Organisation und Verwaltung.

## Allgemeines

Es können beliebig viele Sätze von Konfigurationen definiert werden. Der Benutzer kann zur Laufzeit einen beliebigen Konfigurationssatz auswählen. Die Angaben (Highlighting etc.) werden dann in der Anzeige direkt wirksam.

Es gibt immer einen Standardsatz (Bezeichner "[default]"). Dieser Satz kann vom Benutzer modifiziert aber nicht gelöscht werden. Alle anderen - vom Benutzer angelegten - Konfigurationssätze können auch wieder gelöscht werden.

Ein Satz umfasst die folgenden Konfigurationsoptionen:

* Liste von Highlighting Regeln
* Favoritenliste von Filtertexten/-ausdrücken
* Optional: Festlegung der Standardanzeige

Ein solcher Satz muss vom Benutzer eindeutig benannt werden.

Intern erhält der Satz eine eindeutige ID in Form einer GUID.

Der Satz beinhaltet auch eine Konfigurationsoption, ob er in der GUI für die Schnellauswahl angeboten werden soll oder nicht.

Ein optionaler Ausdruck definiert ein Suchmuster, dass auf den Pfad oder Dateinamen einer anzuzeigenden Datei angewandt wird und bei einem Treffer den jeweiligen Konfigurationssatz als Voreinstellung auswählt. Diese Auswertung erfolgt einmalig beim Öffnen einer Datei für die Anzeige. Wird auf diese Weise kann spezifischer Satz von Konfigurationsdaten gefunden, dann wird automatisch der Standardsatz für die Anzeige verwendet.

## Highlighting Regeln

Das Text Highlighting und die verfügbaren Optionen sowie die Anwendung der Regeln sind in "[10] AVTail - Text Highlighting" beschrieben. Der Konfigurationssatz beinhaltet eine Liste von Highlighting Regeln, die zum Einsatz kommen, wenn dieser spezifische Konfigurationssatz ausgewählt wird.

Eine Highlighting Regel kann entweder direkt im Konfigurationssatz definiert werden - oder ist eine Referenz auf eine Highlighting Regel, die in einem anderen Konfigurationssatz definiert wurde. Um letzteres zu ermöglichen, erhält jede Highlighting Regel einen eindeutigen Identifizierer in Form einer GUID.

Dieses Feature erlaubt es ggf. zentral definierte Highlighting Regeln je Konfigurationssatz neu zu kombinieren und trotzdem eine einheitliche Anzeige zu erhalten.

## Favoritenliste von Filtertexten/-ausdrücken

Aufbau, Organisation und Anwendung von Filtertexten/-ausdrücken sind in "[11] AVTail - Zeilen Filterung" beschrieben.

Zu einem späteren Zeitpunkt werden komplexe Filteroperationen umgesetzt. Zum jetzigen Zeitpunkt handelt es sich lediglich um Gruppen von Filtertexten-/ausdrücken, die einen Suchtreffer für die Filterung liefern oder nicht liefern.

Jeder Eintrag in der Favoritenliste ist also wiederum eine Liste von Filtertexten und -ausdrücken. Die Liste kann auch nur ein Element umfassen.

Zu einem einzelnen Filtertext/-ausdruck werden immer auch die vom Benutzer gewählten Optionen vermerkt (Regex oder Text, Groß-/Kleinschreibung ignorieren, Suche nach ganzem Wort, Invertierung des Suchergebnisses - siehe "[11] AVTail - Zeilen Filterung")

Jeder Eintrag in der Favoritenliste erhält einen eindeutigen Identifizierer in Form einer GUID. Er kann optional benannt werden und eine ebenso optionale Beschreibung erhalten. Jeder Eintrag in der Liste von Filtertexten und -ausdrücken innerhalb eines Eintrags in der Favoritenliste kann ebenfalls eine optionale Beschreibung erhalten (aber nicht benannt werden).

Wie bei den Highlighting Regeln ist auch eine Referenzierung auf Favoriten von Filtertexten/-ausdrücken in einem anderen Konfigurationssatz möglich.



## Optionale Festlegung der Standardanzeige

Standardanzeige = Die Textanzeige in Haupt- und Suchfenster eines Tabs, wenn keine Highlightingregeln zum Zuge kommen.

Die Konfiguration für die Standardanzeige ist als Ganzes und in den einzelnen Konfigurationsoptionen optional. Erfolgt keine explizite Konfiguration, dann wird die entsprechende Konfiguration aus der Basiskonfiguration der Anwendung verwendet. - Oder falls die noch nicht erfolgt ist, dann der jeweils im Code gesetzte Standardwert.

Der Standardsatz verwendet für die Standardzeige immer die Einstellungen der Anwendung (hier kann keine Konfiguration im Konfigurationssatz erfolgen).

Die Optionen für die Standardzeige umfassen:

* Zeichenkodierung

  Wie in der Auswahloption in der Anzeige entweder Auto oder eine explizit angegebene Zeichenkodierung (z.B. UTF8, UTF16LE, UTF16BE usw. - oder eine explizit angegebene Codepage oder Ansi für die aktuelle Codepage des Systems)

* Schriftart

* Vordergrundfarbe (=Schriftfarbe)

* Hintergrundfarbe (für den gesamten Anzeigebereich in einem Tab - Haupt- und Suchanzeige)

* Schriftgröße

* Schriftauszeichnung

  kursiv, fett usw.





