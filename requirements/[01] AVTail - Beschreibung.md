# AVTail - Beschreibung

Globale Rahmenbedingungen und Prämissen, die für das gesamte Projekt gelten, sind in [00] Prämissen.md zusammengefasst und werden hier nicht wiederholt.

AVTail steht für Aargenveldt's Visual Tail.

Bei AVTail handelt es sich um ein Programm, dass in einer Windows Desktop Anwendung den Inhalt von Textdateien anzeigen kann. Diese Textdateien sollen aber nicht komplett in den Speicher geladen werden, sondern stets nur ein kleiner Teil in einem Puffer rund um den Ausschnitt, der gerade angezeigt werden soll. "Tail" deutet bereits die Hauptfunktion an: Im Automatikmodus sollen immer die Teile der Textdatei, die [an deren Ende] neu hinzukommen, automatisch angezeigt werden.
Der Benutzer soll die Wahl haben, ob die Anwendung initial dem Verlauf der Textdatei folgt (Automatikmodus) oder er manuell per Maus oder Tastatur die gewünschte Stelle anzeigen lässt. Es soll stets per Mausklick/Hotkey zwischen den Modi umgeschaltet werden können. Optional (per Konfiguration) soll der Automatikmodus auch verlassen werden, wenn der Benutzer vom Ende der Datei wegscrollt.

* Es sollen mehrere Textdateien in TAB-Reitern angezeigt/verfolgt werden können.
* Die Fenster in TAB-Reitern sollen optional auch innerhalb des Hauptfensters neben- und übereinander angeordnet werden können.
* Die Textanzeige erfolgt zeilenweise - und im Standardfall ohne Umbruch.
* Textteile innerhalb einer Zeile sollen farblich hervorgehoben werden können, wenn sie einem Suchtext oder regulärem Ausdruck entsprechen (Highlighting). Alternativ soll die gesamte Zeile eingefärbt werden, wenn ein Teil einem der Suchtexte oder -ausdrücke entspricht.
* Es sollen beliebig viele dieser Highlighting-Ausdrücke definiert werden können. Highlighting-Ausdrücke und dokumentspezifische Einstellungen sollen zu Profilen zusammengefasst werden können, die der Benutzer einem Tab schnell zuweisen kann.
* Eine weitere Hauptfunktion ist eine Filteranzeige: Jedes Dokument [in einem TAB] soll horizontal gesplittet werden können. Im oberen Bereich erfolgt weiter die Anzeige des Textdokuments - im unteren alle Treffer, die auf einen Suchtext oder regulären Ausdruck passen. Auch hier sollen ggf. mehrere Suchtexte oder -ausdrücke definiert werden können. Außerdem soll eine Merkliste (mit Favoriten) - sowohl global als auch auf Wunsch im Rahmen eines der oben genannten Profile - sowie eine Historie verwaltet werden.
  Auch bei den Filtertreffern soll das Highlighting angewendet werden.
  Der Benutzer soll entscheiden können, ob die Filterung für die gesamte Datei erfolgen soll - oder nur für die Teile, die ab dem Zeitpunkt der Filterdefinition neu an die Textdatei angefügt werden. Im ersteren Fall wird die Textdatei im Hintergrund von Anfang bis Ende durchsucht - aber ohne sie komplett zu laden -, während die Treffer, die aktuell am Ende der Datei detektiert werden, sofort in der Anzeige erscheinen.
* Es ist geplant, für diese Filterfunktion komplexe Beziehungen definieren zu können. Beispiel: Ein regulärer Ausdruck liefert einen Treffer - und weitere reguläre Ausdrücke oder Suchtexte werden auf die folgenden Zeilen angewendet, solange eine Bedingung erfüllt wird - oder bis eine Endebedingung gefunden wurde. Aber die komplexen Filterfunktionen sind für eine spätere Implementierungsphase vorgesehen (v2 von AVTail).
  Es soll zudem möglich sein, nach Texten oder regulären Ausdrücken zu suchen - und die Hauptanzeige der Textdatei entsprechend zu positionieren. Der Benutzer kann auch hier angeben, ob er ab Anfang der Datei, Ende der Datei oder der aktuellen Position suchen möchte - und in welche Richtung (Anfang oder Ende der Datei).
* AVTail überwacht die anzuzeigenden Textdateien auf Änderungen - in welchem Zyklus ist ein Konfigurationswert. Es soll detektiert (und angezeigt) werden, wenn die Datei neu erzeugt oder gekürzt wird.
* AVTail soll zur Laufzeit mit möglichst wenig Speicherressourcen auskommen (unwesentlich mehr als der Anzeigepuffer pro geöffneter/überwachter Textdatei). Zudem soll möglichst wenig CPU Performance beansprucht werden.
* AVTail soll im wesentlichen aus einer einzigen - möglichst kleinen - EXE Datei bestehen. Nur optional soll eine Konfigurationsdatei [im Textformat] hinzukommen. Bibliotheken/Module müssen dazu statisch gebunden - oder in die EXE integriert werden.
* Die GUI soll falls möglich über die WinAPI realisiert werden - ohne Einsatz eines weiteren Frameworks.
* Es soll keine gesonderte Laufzeitumgebung notwendig sein, die vorab zu installieren wäre (z.B. .NET [Core], .NET Framework, eine Python Umgebung whatever).

