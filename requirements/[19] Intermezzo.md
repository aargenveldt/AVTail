# AVTail - Intermezzo

Kleinere Punkte ohne eigenes Feature.

Bezug: [12] GUI (Phase 1 About, Phase 4/10 Schriftliste, Phase 8 Edit-Modus), [13] Kommandozeile, [14] Konfigurationsdialog.



## Aufräumen

* `requirements/[ZZ] - Umbauten.md` entfällt - alle Punkte daraus sind in anderen Sessions umgesetzt worden.



## Schriftliste: Breite der aufgeklappten Liste

* Die aufgeklappte Liste der Schriftauswahl (alle Stellen: Symbolleiste, Font-Dialog, Configuration Sets, Display Defaults) ist so breit, dass der längste angezeigte Schriftname in seiner eigenen Vorschauschrift vollständig lesbar ist - zusätzlich zu den Gruppenüberschriften.

* Gemessen wird jeder Name einmal, sobald er zum ersten Mal in der Liste steht (z.B. beim Aufklappen der Gruppe "Proportional"); die Liste wird dann bei Bedarf breiter, nie schmaler.

* Obergrenze: die halbe Breite des Arbeitsbereichs des Monitors. Längere Namen enden wie bisher mit "...".



## Edit-Modus: Markieren per Doppel- und Dreifachklick

Gilt in Haupt- und Filteransicht, nur auf der Zeile im Edit-Modus.

* Doppelklick: markiert das Wort an der Klickstelle - nach links und rechts bis zum nächsten Worttrennzeichen. Es zählen alle Trennzeichen aus [10] (konfigurierte Zeichen, Whitespace, Satzzeichen je nach Einstellung) - dieselben wie bei Ctrl+Links/Rechts.

* Dreifachklick: wie Doppelklick, aber nur Whitespace trennt (z.B. ein ganzer Pfad oder eine URL).

* Liegt die Klickstelle zwischen zwei Zeichen, zählt bevorzugt ein Wortzeichen: erst das Zeichen rechts, dann das links davon. Sind beide Trennzeichen, wird die zusammenhängende Folge von Trennzeichen markiert.

* Ein Dreifachklick ist ein Klick innerhalb der Doppelklickzeit und -distanz des Systems nach einem Doppelklick, der ein Wort markiert hat.

* Mit Ctrl kommt das Wort als weiterer Bereich zur bestehenden Markierung hinzu (wie Ctrl+Klick/Ziehen), sonst ersetzt es sie.

* Das Caret steht danach am Ende des Worts.

* Unverändert: Ein Doppelklick auf eine Zeile außerhalb des Edit-Modus beginnt ihn (Caret an der Klickstelle) und markiert noch nichts.



## Kommandozeile: --help und --help-panel

* `--help` (auch `/?`) schreibt die Parameterhilfe nach StdOut und beendet AVTail (Exit Code 0).

  * StdOut umgeleitet (Datei, Pipe, z.B. `AVTail --help | more` oder `> help.txt`): Ausgabe dorthin, UTF-8, Zeilenenden CRLF.

  * Sonst die Konsole des aufrufenden Prozesses. Da AVTail ein GUI-Programm ist, wartet die Konsole nicht auf das Ende: Die Hilfe erscheint hinter dem bereits ausgegebenen Prompt; nach der Ausgabe ist ein Enter nötig, um wieder einen Prompt zu sehen. Mit Umleitung (`| more`) bzw. in PowerShell z.B. `AVTail --help | Out-Host` wartet die Konsole.

  * Ohne Konsole und ohne Umleitung (Start per Explorer, Verknüpfung, Win+R): das Hilfefenster wie bei `--help-panel`.

* `--help-panel` öffnet das Hilfefenster:

  * Text in einer Festbreitenschrift in einem schreibgeschützten, scrollbaren Feld - darin markieren und mit Ctrl+C kopieren.

  * Button "Copy" kopiert den ganzen Text in die Zwischenablage, "Close" schließt.

  * Die Größe ist veränderbar.

* Werden beide angegeben, gilt `--help-panel`.



## About: Datei- und Produktversion

* Der About-Dialog zeigt die Produktversion (Hash an 4. Stelle, mit "+" bei nicht eingecheckten Änderungen) und in Klammern die Dateiversion (laufende Commit-Nummer an 4. Stelle), z.B. `Version 1.0.0.abcdef+ (1.0.0.220)`.

* In der VERSIONINFO der EXE bekommt der String "FileVersion" ebenfalls die numerische Form (`1.0.0.220`) - passend zum numerischen FILEVERSION und zur Anzeige im Explorer. "ProductVersion" bleibt die Form mit Hash.



## Konfigurationsdialog: Enter schließt nicht

Nachtrag: Enter im Suchfeld des Konfigurationsdialogs (Tools → Options...) beendete den Dialog mit OK.

* Enter im Suchfeld wird ignoriert - die Suche filtert ohnehin während der Eingabe.

* Der Dialog wird nie einfach über Enter geschlossen:

  * OK ist kein Standardbutton mehr und bekommt den Mnemonic Alt+O ("&OK").

  * Enter löst nur einen Button aus, der selbst den Fokus hat, und übernimmt in einer aufgeklappten Klappliste die Auswahl.

  * Sonst (Suchfeld, Eingabefelder, Checkboxen, Listen) hat Enter keine Wirkung.

* Unverändert: ESC wirkt wie Cancel (im Suchfeld mit Text leert es erst die Suche).
