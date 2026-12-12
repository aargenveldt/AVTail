# Die Hilfe verwenden {#help}

Die Hilfe beschreibt AVTail in Themen; die Cheat-Sheets fassen Tasten,
Ausdrücke und Symbole auf je einer Seite zusammen. Beide öffnen sich in
eigenen Fenstern neben dem Hauptfenster und können offen bleiben, während du
arbeitest.

## Hilfefenster {#help.window}

**Help › Contents** (<kbd>F1</kbd>) öffnet das Hilfefenster;
**Help › Search the Help...** öffnet es mit dem Cursor im Suchfeld.

- **Links:** das Suchfeld mit Match case, Whole word und Regex, darunter
  entweder das **Inhaltsverzeichnis** (alle Themen als Baum) oder die
  **Suchergebnisse**.
- **Rechts:** der Text des Themas; Links führen zu anderen Themen. Unter dem
  Text eines Themas stehen seine Unterthemen als Links.
- **Buttons:** Back, Forward, Home (dieser Überblick), Sync (wählt das
  angezeigte Thema im Inhaltsverzeichnis), Print, Export und Copy.

**Suche:** beliebigen Text eingeben und <kbd>Enter</kbd> drücken. Die
Ergebnisse listen jedes Thema, das ihn enthält - Themen mit einem Treffer im
Titel zuerst, dann nach der Anzahl der Treffer - mit seinem Ort und dem Text
um den ersten Treffer. Alle Treffer werden im angezeigten Thema
hervorgehoben; <kbd>F3</kbd> und <kbd>Shift+F3</kbd> springen zum nächsten
bzw. vorherigen.

**Kopieren, drucken, exportieren:**

- <kbd>Ctrl+C</kbd> kopiert die Markierung mit ihrer Formatierung;
  <kbd>Ctrl+Shift+C</kbd> kopiert die Markdown-Quelle der markierten Absätze;
  **Copy as HTML** steht im Menü Copy und im Kontextmenü.
- **Print** (<kbd>Ctrl+P</kbd>) druckt das aktuelle Thema, das Thema mit
  seinen Unterthemen oder die gesamte Hilfe, mit Seitenzahlen. Für ein PDF
  den Drucker "Microsoft Print to PDF" wählen.
- **Export** (<kbd>Ctrl+S</kbd>) speichert dieselbe Auswahl als Markdown,
  HTML (eine einzelne Datei mit eingebetteten Symbolen) oder RTF (für Word).

| Taste | Funktion |
|---|---|
| <kbd>Ctrl+F</kbd> | Suchfeld |
| <kbd>F3</kbd> / <kbd>Shift+F3</kbd> | nächster / vorheriger Treffer im Text |
| <kbd>Alt+Left</kbd> / <kbd>Alt+Right</kbd>, <kbd>Backspace</kbd> | zurück / vor |
| <kbd>F6</kbd> | zwischen Inhaltsverzeichnis (oder Ergebnissen) und Text wechseln |
| <kbd>Ctrl+Plus</kbd> / <kbd>Ctrl+Minus</kbd> / <kbd>Ctrl+0</kbd>, <kbd>Ctrl</kbd>+Mausrad | Text größer / kleiner / normal |
| <kbd>Ctrl+A</kbd> | alles markieren |
| <kbd>Esc</kbd> | Fenster schließen (abschaltbar) |

Die Maustasten "Zurück" und "Vorwärts" blättern ebenfalls im Verlauf. Die
Textgröße, Cheat-Sheets immer im Vordergrund und das Verhalten von
<kbd>Esc</kbd> sind Optionen auf der Seite [General](#options.general).

> **Note:** Auf einem System, auf dem die formatierte Anzeige nicht
> verfügbar ist, zeigt die Hilfe reinen Text. Inhaltsverzeichnis, Suche,
> Druck und Export funktionieren weiterhin.

## Kontexthilfe {#help.context}

- <kbd>F1</kbd> öffnet das Thema des Bereichs mit dem Fokus: Hauptansicht,
  Filtereingabe, Trefferansicht, ein Dialog und so weiter - auch während ein
  Dialog offen ist.
- <kbd>F1</kbd> bei geöffnetem Menü zeigt das Thema des hervorgehobenen
  Menübefehls.
- <kbd>Shift+F1</kbd> (**Help › Context Help**) schaltet in den Hilfemodus:
  Der Mauszeiger bekommt ein Fragezeichen, und der nächste Klick auf ein
  Fenster, einen Button, einen Eintrag der Symbolleiste oder ein Menü zeigt
  dessen Thema, statt es auszuführen. <kbd>Esc</kbd> oder ein Rechtsklick
  bricht den Hilfemodus ab.

## Cheat-Sheets {#help.cheat-sheets}

**Help › Cheat Sheets** öffnet eine kurze Zusammenfassung in einem eigenen,
kompakten Fenster. Mehrere Cheat-Sheets können gleichzeitig offen sein;
wählst du ein offenes erneut, kommt es nach vorn.

- **Find** (<kbd>Ctrl+F</kbd>): Text eingeben und <kbd>Enter</kbd> drücken;
  <kbd>F3</kbd> / <kbd>Shift+F3</kbd> springen zum nächsten / vorherigen
  Treffer.
- **Open in Help** zeigt denselben Inhalt im Hilfefenster.
- **Print**, **Export** und **Copy** funktionieren wie im Hilfefenster.
- **Always on top** hält das Fenster vor allen anderen (der Standard ist eine
  Option auf der Seite [General](#options.general)).

Die Cheat-Sheets sind unter [Cheat-Sheets](#cheatsheets) aufgeführt.
