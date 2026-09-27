# AVTail - Prämissen

Dieses Dokument fasst die globalen Vorgaben, Rahmenbedingungen und Prämissen zusammen, denen alle Komponenten von AVTail unterliegen. Die nachfolgenden Anforderungsdokumente setzen dieses Dokument voraus und wiederholen seine Inhalte nicht, sondern referenzieren es.

## Auslieferung und Zielplattform

* AVTail ist eine Windows-Desktop-Anwendung.
* AVTail soll im Wesentlichen aus einer einzigen - möglichst kleinen - EXE-Datei bestehen. Nur optional soll eine Konfigurationsdatei im Textformat hinzukommen. Bibliotheken/Module werden dazu statisch gebunden bzw. in die EXE integriert.
* Es soll keine gesonderte, vorab zu installierende Laufzeitumgebung notwendig sein (z.B. .NET [Core], .NET Framework, eine Python-Umgebung o.ä.). Auch die Laufzeitbibliothek des Compilers wird statisch eingebunden, damit die EXE außer den Windows-eigenen Systembibliotheken keine weitere Abhängigkeit hat.
* Die GUI wird über die WinAPI realisiert - ohne Einsatz eines zusätzlichen GUI-Frameworks.
* Es gibt zwei Zielarchitekturen: x64 auf einer aktuellen Windows-Baseline, sowie x86 mit explizitem Support für Windows 7 SP1 als Mindest-Zielsystem. Beide Zielarchitekturen müssen mit identischem Quellcode gebaut werden können.

## Ressourcenverbrauch

* AVTail soll zur Laufzeit mit möglichst wenig Speicherressourcen auskommen - unwesentlich mehr als der/die Anzeigepuffer pro geöffneter/überwachter Textdatei. Der Speicherverbrauch darf insbesondere nicht mit der Größe einer überwachten Datei wachsen.
* Es soll möglichst wenig CPU-Performance beansprucht werden.
* Diese Ressourcenziele werden durch das Architektur-Design erreicht (begrenzte Fenster/Puffer statt vollständigem Laden von Dateien), nicht durch Mikro-Optimierung auf Code-Ebene. Lesbarer, klarer Code hat Vorrang vor Performance-Tricks, solange das Architektur-Ziel eingehalten wird.
* Da AVTail auch unbeaufsichtigt über lange Zeit laufen können soll, darf der Speicherverbrauch unter keinen Umständen unbegrenzt akkumulieren - auch nicht in Grenzfällen (z.B. extrem lange oder nie terminierte Zeilen, sehr schnell wachsende Dateien).

## Umgang mit überwachten Dateien

* Der schreibende Prozess einer von AVTail überwachten Datei darf zu keinem Zeitpunkt behindert werden - weder kurzzeitig noch in seltenen Sonderfällen (z.B. Verkleinern/Rotieren der Datei während AVTail sie liest). Diese Vorgabe ist nicht verhandelbar und hat Vorrang vor sonstigen Implementierungsvereinfachungen.
* Überwachte Dateien können beliebig groß werden (deutlich über 2 bzw. 4 GiB). Jede Position innerhalb einer Datei (Offset, Index, Suchtrefferposition) muss dafür ausgelegt sein, unabhängig von der Zielarchitektur (x86/x64).
* Pfade zu überwachten Dateien können die klassische Windows-Pfadlängenbegrenzung überschreiten; AVTail muss auch mit solchen Pfaden zuverlässig arbeiten.

## Phaseneinteilung

* AVTail wird in zwei Phasen entwickelt:
  * **v1:** Anzeige, Verfolgung (Tail), Highlighting, sowie einfache Such- und Filterfunktionen.
  * **v2:** komplexe, mehrzeilige Filterbeziehungen (ein Treffer löst die Anwendung weiterer Ausdrücke auf Folgezeilen aus, bedingt durch Start-/Endebedingungen).
* Die grundlegende funktionale Beschreibung des Gesamtprojekts findet sich in [01] AVTail - Beschreibung.md.

## Konfigurierbarkeit

* Viele der in den folgenden Dokumenten genannten Grenzwerte, Fenstergrößen und Zeittakte sind zum jeweiligen Umsetzungszeitpunkt zunächst feste Standardwerte. Sie sollen jedoch perspektivisch über eine noch zu bauende Konfigurationsschicht (Kommandozeile, Konfigurationsdatei und/oder GUI) einstellbar werden.
* Bis zur Existenz dieser Konfigurationsschicht gelten die in den einzelnen Dokumenten genannten Standardwerte als bindend. Eine vollständige, laufend gepflegte Liste aller Konfigurationskandidaten wird außerhalb dieser Anforderungsdokumente geführt (`docs/ToDo.md`).
