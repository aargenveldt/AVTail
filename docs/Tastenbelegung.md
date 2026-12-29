# AVTail – Tastenbelegung und Maus

Durchgängige Übersicht aller Tastenfunktionen, Hotkeys, Shortcuts und
Mausaktionen der Oberfläche.

> **Pflegeregel:** Dieses Dokument wird **kontinuierlich auf dem aktuellen
> Stand gehalten**. Jede Änderung, die eine Taste, ein Tastenkürzel oder
> eine Mausaktion hinzufügt, entfernt oder in ihrer Wirkung ändert, ergänzt
> im selben Commit auch dieses Dokument. Maßgeblich ist der Code; das *Warum*
> steht in `docs/Decisions.md` (Verweise als `#NN`), die Vorgaben in
> `requirements/[12] GUI (in Phasen).md`.
>
> Ebenso im selben Commit: die englische Benutzerhilfe ([23]) – das
> Cheat-Sheet `docs/help/en/cheatsheets/20-keyboard.md` und das Thema des
> betroffenen Bereichs unter `docs/help/en/`.
>
> Stand: 2026-12-06.

**Begriffe:** *Cursortasten* schließt Bild auf/ab (Page Up/Down) ein.
*Aktuelle Zeile* = die zuletzt angeklickte bzw. bewegte markierte Zeile;
ohne Markierung die letzte Zeile der Ansicht (#31). *Hauptansicht* = obere
Dateiansicht, *Trefferansicht* = Ergebnisliste der Filteransicht unten.

**Wo eingehängt (für die Pflege):** Beschleuniger-Tabelle
`IDR_ACCELERATORS` und Menütexte in `src/AVTail/resources/AVTail.rc`;
`MainWindow::PreTranslateMessage()`; `FileTab::HandleFilterHotkey()`;
`TextViewBase::OnKeyDown()`/`OnEditKey()`/`OnMouseDown()`;
`SearchInput::OnEditKeyDown()`; `FilterDropDown::HandleNavigationKey()`;
`HighlightRulesEditor::HandleKey()`; `FavoritesEditor::HandleKey()`;
`ConfigSetsDialog::PreTranslateMessage()`;
`OptionsDialog::PreTranslateMessage()`; `ToolbarLayoutEditor::ListProc()`;
`CheckListView` (Listen der Dialoge); `TabStrip`;
`MainToolbar` (Comboboxen); F1/Shift+F1 im Nachrichten-Hook von
`ContextHelp.cpp` (`GetMessageHook`, Hilfemodus im Hilfsfenster dort),
Tasten des Hilfefensters und der Cheat-Sheets in `HelpWindow.cpp`
(`HelpFrame::CommonKey()`, `HandleKey()` der beiden Fenster, `ChildProc`).

---

## 1. Programmweit (Hauptfenster)

| Taste | Funktion |
|---|---|
| Ctrl+O | File → Open... (öffnet in der Ansicht mit dem Fokus, [17]) |
| Ctrl+W, Ctrl+F4 | aktuellen Tab schließen |
| Alt+F4 | Programm beenden |
| Ctrl+Tab / Ctrl+Shift+Tab | nächster / vorheriger Tab (innerhalb der Ansicht mit dem Fokus, [17]) |
| Ctrl+Shift+F6 | zur anderen Ansicht wechseln (View → Switch to Other View, Alt+V, I; nur bei zwei Ansichten, [17], #48) |
| Ctrl+C, Ctrl+Einfg | Copy – markierte Zeilen der Zielansicht (im Edit-Modus: markierte Zeichen). In einem Eingabefeld kopiert es dessen Text. |
| Ctrl+Shift+C | Copy with Highlighting (Text + HTML) |
| Ctrl+A | Edit → Select All ([18], #49) – alle Zeilen der Zielansicht: Hauptansicht = die ganze Datei, Trefferansicht = alle Treffer der Ergebnisliste (Marker bleiben unmarkiert). Der Stand jetzt; später eintreffende Zeilen/Treffer werden nicht nachmarkiert. Im Edit-Modus alle Zeichen der Zeile (Abschnitt 3); in einem Eingabefeld markiert es dessen Text. |
| Ctrl+S | File → Save Filter Results... ([18], #49): Inhalt der Trefferansicht des aktiven Tabs in eine Datei – Speichern-Dialog mit Dateityp (= Format: Text only / All columns, TAB / JSON Lines), Encoding und "Append if file exists"; ausgegraut ohne Filterlauf. Auch im Kontextmenü der Trefferansicht. |
| Ctrl+Shift+S | File → Start Spooling... bzw. Stop Spooling (Dateiname) ([18] Phase 2, #49): neue Treffer des aktiven Tabs laufend in eine Datei schreiben – derselbe Speichern-Dialog wie bei Ctrl+S, Append vorausgewählt, dazu "Write current results first"; noch einmal gedrückt beendet es den Spool. Auch im Kontextmenü der Trefferansicht. |
| Ctrl+G | Goto Line... (Abschnitt 6) |
| Ctrl+F | Edit → Find... ([22], #52): Suchdialog für die Zielansicht – Haupt- oder Trefferansicht (Abschnitt 6). Auch im Kontextmenü beider Ansichten. |
| F3 / Shift+F3 | Edit → Find Next / Find Previous ([22]): letzte Suche dieser Ansicht vorwärts / rückwärts fortsetzen (bereits gefundene Treffer kommen aus dem Cache); ohne vorherige Suche öffnet sich der Suchdialog. Kein (weiterer) Treffer: Toast mit der Anzahl bisheriger Treffer. In der gefundenen (markierten) Zeile sind die Fundstellen orange hinterlegt (bei einem Treffer der Trefferansicht auch in der Hauptansicht), bis eine andere Zeile aktuell wird oder der Edit-Modus beginnt |
| Ctrl+T | "Follow Tail" des aktiven Tabs umschalten (an ↔ aus; View → Follow Tail, Haken = folgt); wirkt auch bei Fokus in der Trefferansicht und in Eingabefeldern, die Ctrl+T selbst nicht belegen ([14]) |
| Alt+Z | Zeilenumbruch der Hauptansicht ein/aus |
| Ctrl+H | Highlighting-Dialog öffnen bzw. nach vorn holen |
| Ctrl+Shift+D | Favoriten-Dialog öffnen bzw. nach vorn holen (auch ohne offene Datei; View → Filter Favorites...) |
| Ctrl+Shift+K | Dialog der Konfigurationssätze (modal; View → Configuration Sets..., #42) |
| Ctrl+Plus / Ctrl+Minus (Haupttastatur und Ziffernblock) | Schrift des aktiven Tabs um einen Punkt größer / kleiner (View → Font → Larger / Smaller, wie Symbolleiste "Font +"/"Font -"); der Fokus bleibt, wo er ist (#45, 2026-11-29) |
| View → Filter Results View (Alt+V, R) | Filteransicht ein-/ausklappen (wie F8 und Symbolleiste "Filter"; Haken = ausgeklappt) |
| View → Encoding (Alt+V, N) → Eintrag | Kodierung des aktiven Tabs (die Einträge der Kodierungsauswahl der Symbolleiste, Optionspunkt am aktuellen) |
| View → Encoding → Code Page... (Alt+V, N, P) | Codepage-Nummer eingeben (wie Eingabe in der Kodierungsauswahl); ENTER = OK, ESC = Cancel; ungültige Nummer: Meldung, Dialog bleibt offen |
| View → Special Characters (Alt+V, P) | [24], #54: Off (O) / Replacement Character (R) / Abbreviations (A) als Optionsgruppe, Unicode Format Characters (U), Tab Arrows (T), Line Ends (L), Reset to Configuration (C) – für den aktiven Tab, Haupt- und Trefferansicht gemeinsam; ohne Tastenkürzel. Symbolleisten-Knopf "Special Characters" (¶, seit 1.9.0 in der Standardbelegung) schaltet Abbreviations ↔ Off |
| View → Font (Alt+V, O) | Larger (L), Smaller (S), Font Size (Z) → Größe, Font... (F: Standarddialog für Schriftart und -größe), Line Spacing Larger (A) / Smaller (M) |
| View → Reset Display (Alt+V, D) | Kodierung, Schrift, Größe und Zeilenabstand auf die Vorgaben des Konfigurationssatzes (wie Symbolleiste "Reset") |
| Edit → Copy Full Path (Alt+E, P) | vollständigen Pfad der Datei des aktiven Tabs kopieren (Gegenstück zum Pfadfeld der Symbolleiste) |
| View → Configuration Set → Eintrag | Konfigurationssatz des aktiven Tabs wechseln |
| ESC | bricht ein laufendes "Goto Line" der Hauptansicht ab (Wartecursor) bzw. eine laufende Suche (Ctrl+F, F3, Shift+F3; wie "Cancel" der Aktivitätsanzeige oben rechts in der Ansicht) – dabei wird der Treffer-Cache verworfen |
| Alt+Buchstabe | Menüs per Mnemonic (File, Edit, View, Tools = Alt+O, Help); Alt+T bleibt "Textsearch" der Filteransicht |
| Tools → Options... (Alt+O, O) | Konfigurationsdialog (modal, [14], #45) |
| Tools → Export Configuration... (Alt+O, E) / Import Configuration... (Alt+O, I) | Export bzw. Import der Konfiguration als TOML-Datei ([15], #46): Auswahldialog, dann Datei-Dialog bzw. umgekehrt |
| Tools → Reload Configuration (Alt+O, D) | Konfiguration neu laden und anwenden wie "Apply" ([15] Phase 3, #46) – z.B. nach Änderungen einer anderen Instanz oder von Hand; offene Highlighting-/Favoriten-Dialoge fragen vorher nach |
| Tools → Configuration from File... (Alt+O, F) | Konfigurationsdatei statt Registry wählen ([15] Phase 2); Checkbox "Remember this file"; Tooltip mit der aktiven Datei, State-Datei und Nur-Lesen-Hinweis; Haken an der aktiven Quelle |
| Tools → Configuration from Registry (Alt+O, R) | zurück auf die Registry (Export-Angebot vorher) |
| Tools → Clear Configuration from Registry... (Alt+O, C) | alle Registry-Einträge von AVTail löschen (Sicherheitsabfrage mit Export-Angebot) |
| File → Open Recent Files: 0–9 | Eintrag direkt wählen (auch Ziffernblock) |
| File → Fast Open (Alt+F, F) → Gruppe | Fast-Open-Gruppe öffnen ([13], #44); das Untermenü gibt es nur bei mindestens einer aktiven Gruppe, Tooltip mit Name und Beschreibung |
| File → Fast Open Groups... (Alt+F, G) | Verwaltungsdialog der Fast-Open-Gruppen (modal) |
| View → Show Second View (Alt+V, S) | zweite Ansicht einblenden (leer, bekommt den Fokus; [17], #48) |
| View → Hide Empty View (Alt+V, Y) | die leere Ansicht mit dem Fokus ausblenden; die verbleibende wird die erste |
| View → Close All and Hide View (Alt+V, L) | alle Tabs der Ansicht mit dem Fokus schließen und sie ausblenden |
| View → Move All to Other View and Hide (Alt+V, M) | alle Tabs der Ansicht mit dem Fokus hinter die der anderen hängen und sie ausblenden |
| F1 | Kontexthilfe ([23], #53): öffnet das Hilfethema des Bereichs mit dem Fokus (Hauptansicht, Trefferansicht, Filteransicht, Eingabezeile, Reiterleiste, Symbolleiste, Dialoge – auch modale). Bei offenem Menü das Thema des markierten Menübefehls. Help → Contents zeigt F1 an. |
| Shift+F1 | Hilfemodus ([23]; Help → Context Help, Alt+H, H): Cursor mit Fragezeichen, der nächste Linksklick auf ein Element (Ansicht, Knopf, Toolbar-Eintrag, Dialog-Steuerelement) öffnet dessen Thema; ESC, Rechts- oder Mittelklick brechen ab |
| Help → Contents (Alt+H, C) / Search the Help... (Alt+H, S) | Hilfefenster (nicht modal) mit dem zuletzt gezeigten Thema bzw. mit dem Fokus im Suchfeld |
| Help → Cheat Sheets (Alt+H, T) | Untermenü aus den Hilfeinhalten (Kommandozeile, Tastatur, Regex, Globbing, Filtersymbole, Scoped Groups); öffnet das Cheat-Sheet nicht modal, ein schon offenes kommt nach vorn |
| Help → Write Diagnostic State to Log (Alt+H, D) | schreibt den aktuellen Zustand (Fenster, alle Tabs, Konfigurationssätze, Einstellungen, Speicher/Handles) ins Diagnose-Log, unabhängig vom Level; ausgegraut, solange kein Log offen ist ([08]) |
| Help → Licenses... (Alt+H, L) | zeigt die Lizenz von AVTail (MIT, `LICENSE`) und die Lizenztexte der enthaltenen Fremdkomponenten (PCRE2, toml++, Fugue Icons) in einem kopierbaren Textfenster; auch über den Button "Licenses..." im About-Dialog (Alt+L dort) |

| Maus | Funktion |
|---|---|
| Symbolleiste "Following"/"Paused" (grün/bernstein) | "Follow Tail" des aktiven Tabs umschalten ([14]); Tooltip mit Zustand und Ctrl+T |
| Maus über Button, Auswahlfeld oder Pfadfeld der Symbolleiste | Tooltip: Beschreibung (mit Tastenkürzel, wo es eines gibt) – auch bei Buttons mit Textbeschriftung; über dem Pfadfeld der volle Pfad (#45, 2026-11-29) |
| Klick auf die Hinweisleiste "Follow Tail paused" unten in der Hauptansicht | Folgen wieder aufnehmen (wie Ctrl+Ende, [14]) |
| Dateien aus dem Explorer auf das Fenster ziehen (beliebige Stelle) | öffnen wie über File → Open... mit "Follow Tail" an, jede in einem eigenen Tab; Ordner werden übergangen (#39). Bei zwei Ansichten in der Ansicht unter dem Mauszeiger ([17]) |
| Klick in eine Ansicht (Reiterleiste, Inhalt, leere Fläche) | gibt ihr den Fokus ([17]); farbiger Rahmen = Ansicht mit dem Fokus (Option `FocusFrameColor`) |
| Senkrechten Trenner zwischen den Ansichten ziehen | Breitenverteilung ändern (Verhältnis bleibt beim Vergrößern, Mindestbreite je Ansicht) |
| Doppelklick auf den Trenner zwischen den Ansichten | auf die Mitte zurücksetzen |
| Rechtsklick in eine leere Ansicht oder auf die freie Fläche der Reiterleiste | Kontextmenü: Hide Empty View, Close All and Hide View, Move All to Other View and Hide |

*Zielansicht* von Copy und Goto Line: die Ansicht mit dem Fokus, sonst die,
in der zuletzt markiert wurde, anfangs die Hauptansicht (#31).

## 2. Haupt- und Trefferansicht (Navigation und Markieren)

Gilt für beide Ansichten gleich (#31, #35).

| Taste | Funktion |
|---|---|
| Cursor hoch/runter | aktuelle Zeile um eine Zeile bewegen (einzige markierte, bleibt sichtbar). Ohne aktuelle Zeile markiert der erste Druck die oberste sichtbare. |
| Bild auf/ab | aktuelle Zeile um eine Seite bewegen |
| Shift+Cursor / Shift+Bild auf/ab | Markierung vom Anker bis zur bewegten aktuellen Zeile erweitern |
| Ctrl+Shift+Cursor / Bild | dasselbe, weitere markierte Bereiche bleiben erhalten |
| Ctrl+Cursor hoch/runter | nur rollen (zeilen- bzw. teilzeilenweise) |
| Ctrl+Bild auf/ab | nur seitenweise rollen |
| Ctrl+Pos1 | an den Dateianfang bzw. den Anfang der Trefferliste |
| Ctrl+Ende | ans Ende; nimmt das Folgen wieder auf ("Follow Tail" bzw. "Follow Filter Tail" in Automatik) – schaltet es aber nie aus (dafür Ctrl+T) |
| Pos1 / Ende | ganz nach links / rechts rollen (ohne Zeilenumbruch) |
| Cursor links/rechts | waagerecht rollen |
| F2 | Edit-Modus für die aktuelle Zeile (Abschnitt 3) |
| F6, Shift+F6 | Fokus zwischen Haupt- und Trefferansicht wechseln (aus der Hauptansicht in die Trefferansicht, klappt sie ggf. aus; von überall sonst im Tab – auch aus Kopf-/Eingabebereich – in die Hauptansicht; #36) |
| 2x ESC (kurz hintereinander) | Markierung verwerfen |
| Shift+F10, Kontextmenü-Taste | Kontextmenü (Copy, Copy with Highlighting, Select All, Goto Line; in der Trefferansicht zusätzlich Save Filter Results... und Start/Stop Spooling, [18]) |

| Maus | Funktion |
|---|---|
| Linksklick | nur diese Zeile markieren (aktuelle Zeile) |
| Shift+Linksklick | Bereich vom Anker bis hierher |
| Ctrl+Linksklick | Zeile zusätzlich markieren bzw. bei markierter Zeile abwählen |
| Ziehen | Bereich markieren, am Fensterrand automatisch rollen |
| Doppelklick, "langsamer" Doppelklick (zweiter Klick auf die einzige markierte Zeile) | Edit-Modus, Caret an der Klickstelle |
| Rechtsklick | Kontextmenü |
| Mausrad, Rollbalken | nur rollen; die Markierung bleibt |

**Kopplung (#35):**

- Markieren in der Hauptansicht (Klick, Tasten, Edit-Modus) beendet
  "Follow Tail".
- Wird in der Trefferansicht eine Zeile zur aktuellen (Klick, Cursortasten
  mit/ohne Shift, Ziehen), wird dieselbe Zeile in der Hauptansicht die
  aktuelle und einzige markierte; "Follow Tail" endet, die Hauptansicht
  rückt die Zeile ggf. mit bis zu `kFilterSyncContextLines` Zeilen darüber
  ins Bild. Umgekehrt (Haupt- → Trefferansicht) gibt es keine Kopplung.

## 3. Edit-Modus einer Zeile (#32)

Eine Zeile wird nicht verändert, nur mit einem Caret durchsucht/markiert.

| Taste | Funktion |
|---|---|
| F2, Doppelklick | Edit-Modus beginnen. In der Hauptansicht hält F2 "Follow Tail" an und holt die aktuelle Zeile ins Bild, falls sie nicht (mehr) sichtbar ist. |
| ESC | Edit-Modus beenden (Zeile bleibt markiert; danach 2x ESC verwirft) |
| Cursor links/rechts | ein Zeichen |
| Ctrl+Cursor links/rechts | wortweise (Trennzeichen wie "Whole word") |
| Cursor hoch/runter | nur bei Umbruch: dargestellte Zeile darüber/darunter; die Zeile wird nie verlassen |
| Pos1 / Ende | Anfang/Ende der (bei Umbruch: dargestellten) Zeile |
| Ctrl+Pos1 / Ctrl+Ende | Anfang/Ende der ganzen Zeile |
| Shift + obige Tasten | Zeichen markieren |
| Ctrl+A | ganze Zeile markieren |
| Bild auf/ab, Mausrad, Rollbalken | rollen; der Edit-Modus bleibt |
| Ctrl+C / Ctrl+Shift+C | markierte Zeichen kopieren (mehrere Bereiche je als eigene Zeile) |

| Maus | Funktion |
|---|---|
| Klick | Caret setzen, Markierung verwerfen |
| Doppelklick ([19]) | Wort an der Klickstelle markieren - bis zu den Worttrennzeichen (alle aus [10], wie Ctrl+Cursor); auf Trennzeichen: deren zusammenhängende Folge. Caret ans Wortende |
| Dreifachklick ([19]) | wie Doppelklick, aber nur Whitespace trennt (z.B. ganzer Pfad, URL) |
| Ctrl+Doppel-/Dreifachklick | das Wort als weiteren Bereich hinzufügen |
| Shift+Klick | vom Anker bis hierher markieren |
| Ziehen | Bereich markieren |
| Ctrl+Ziehen | weiteren unabhängigen Bereich hinzufügen |
| Klick auf eine andere Zeile | Edit-Modus beenden, wirkt wie in Abschnitt 2 |

Ist genau ein Bereich markiert (nicht nur Leerzeichen/Tabs), erhalten alle
anderen gleichen Stellen der Ansicht (Groß-/Kleinschreibung beachtet) einen
hellen grüngelben Hintergrund – auch beim Rollen ([22], #52; Farbe: Option
"Background of matches of the marked text").

Wird "Follow Tail" wieder aufgenommen (Hinweiszeile, Symbolleiste, Ctrl+T,
Ctrl+Ende), endet der Edit-Modus; die Zeile bleibt die aktuelle Zeile.

## 4. Filteransicht (Kopf- und Eingabebereich, #33)

Diese Hotkeys gelten im aktiven Tab, egal welches Kind-Fenster den Fokus hat.

| Taste | Funktion |
|---|---|
| F8 | Filteransicht ein-/ausklappen (wie Symbolleiste "Filter"); bis 2026-12 auf F4. F4 tut dasselbe zusätzlich, wenn die Option "F4 also shows or hides the filter view" an ist (Standard aus) |
| Shift+F8 | Eingabezeile aktivieren (klappt bei Bedarf aus); bis 2026-12 auf F3, bis 2026-11 auf F6 |
| F9, ENTER in der Eingabezeile | Start / Neu starten |
| Ctrl+F9 | Pause / Fortsetzen |
| Shift+F9 | Stopp |
| F7 | "Filter Tail" umschalten |
| Shift+F7 | "Follow Filter Tail" durchschalten (Automatik → immer → nie) |
| Ctrl+Shift+F9 | Clear; bis 2026-12 auf Ctrl+F8 |
| Ctrl+D | aktuellen Suchtext den Favoriten hinzufügen |
| Ctrl+Shift+D | Favoriten-Dialog (#41) |
| Ctrl+E | Gruppe bearbeiten (Stift): Bearbeitungsdialog für Filtergruppen ([20], #50); ist er schon offen (auch für einen anderen Tab), wird er nur nach vorn geholt |
| Alt+R / Alt+T | Regex / Textsearch – auch während der Eingabe |
| Alt+C / Alt+W / Alt+I | Ignore Case / Whole word / Invert match |
| Alt+Cursor runter | Liste ein-/ausklappen (Fokus in der Eingabezeile) |
| F5 | reserviert für manuelle Aktualisierung (spätere Phase) – nicht belegen |

**Eingabezeile:**

| Taste | Funktion |
|---|---|
| ENTER | in offener Liste: markierten Eintrag übernehmen; sonst Start (eine angezeigte Vervollständigung wird übernommen) |
| Cursor hoch/runter, Bild auf/ab | in der offenen Liste navigieren |
| Ctrl+Leertaste | in offener Liste: Favoritenbereich ein-/ausklappen |
| Ctrl+Z | Rückgängig (eigener Verlauf der Eingabe) |
| Ctrl+A | alles markieren |
| Ctrl+X / Ctrl+C / Ctrl+V / Entf | Ausschneiden / Kopieren / Einfügen / Löschen (auch Kontextmenü) |
| ESC | gewählte Mehrfach-Gruppe verlassen (Schreibschutz aufheben) |
| 3x ESC (innerhalb 1,5 s) | Eingabe auf den Stand zu Beginn der Editiersitzung zurücksetzen |

**Trefferansicht mit Spalten ([16], #47):**

| Taste / Maus | Funktion |
|---|---|
| Ctrl+L | "Nur Fundtext" umschalten: alle Spalten vor dem Fundtext aus-/einblenden, die Spaltenauswahl bleibt (bei Fokus in der Trefferansicht oder im Kopf-/Eingabebereich; sonst ohne Wirkung) |
| Trenner im Spaltenkopf ziehen | Breite der Spalte links davon ändern |
| Doppelklick auf einen Trenner | Spalte auf optimale Breite (kleiner als optimal oder breiter als optimal + 3 px) bzw. minimieren (sonst) |
| Rechtsklick auf den Spaltenkopf | Kontextmenü: Spalten Line/Time/Groups ein/aus, Text Only (Ctrl+L), optimale Breite bzw. minimieren (Spalte unter der Maus), alle Spalten optimal, alle minimiert |
| Maus auf dem Spaltenkopf / einer abgeschnittenen Zelle / der Nummer im Gutter | Tooltip: Erläuterung bzw. Ausdruck und Gruppe; voller Zellinhalt; der vollständige Ausdruck |
| Kontextmenü der Trefferansicht → Copy Text Only | nur den Zeilentext kopieren (erscheint, wenn Spalten angezeigt werden) |
| Rechtsklick auf eine Zelle (Line, Time, Gruppe) → Copy Cell "‹Spalte›" | nur den Inhalt dieser Zelle kopieren, unabhängig von der Markierung (bei leerer Zelle ausgegraut) |
| Ctrl+C / Ctrl+Shift+C in der Trefferansicht | mit Spalten: sichtbare Spalten TAB-getrennt vor dem Zeilentext; mit Highlighting zusätzlich als HTML-Tabelle |

| Maus | Funktion |
|---|---|
| Trenner zwischen den Ansichten ziehen | Höhenverteilung ändern |
| Klick auf "Word Wrap" in der Kopfzeile (rechts von "Follow") | Umbruch der Trefferansicht umschalten (wie View → Word Wrap in Filter Results); ohne Tastenkürzel |
| Anfasser unten in der Hauptansicht ziehen/klicken (nur Variante "eingeklappt ohne Kopfzeile") | Filteransicht ausklappen |

## 5. Reiterleiste (Tabs)

| Eingabe | Funktion |
|---|---|
| Linksklick | Tab aktivieren |
| Mittelklick | Tab schließen (abschaltbar: Option "Close tabs with the middle mouse button", [14]) |
| Rechtsklick | Kontextmenü des Tabs; oben Move to Second View / Duplicate to Second View (bei zwei Ansichten "…Other View"), unten Close All and Hide View, Move All to Other View and Hide (nur bei zwei Ansichten) – [17] |
| Ziehen | Tab verschieben; ESC bricht das Ziehen ab |
| Ziehen in die andere Ansicht | auf deren Reiterleiste: an der Einfügemarke; irgendwo sonst auf die Ansicht (Inhalt, leere Ansicht): ans Ende ihrer Reiter. Tab dorthin verschieben – voller Zustand, wird dort aktiv, die Ansicht bekommt den Fokus. Beim Ziehen folgt ein halb durchsichtiges Bild des Reiters der Maus, die Zielansicht bekommt einen hellen Rahmen ([17], #48) |
| Ctrl beim Ziehen in die andere Ansicht | duplizieren statt verschieben (Mauszeiger und Bild des Reiters mit "+"; Ctrl darf während des Ziehens wechseln) |
| Mausrad | Reiter rollen (wenn nicht alle hineinpassen) |
| Ctrl+Tab / Ctrl+Shift+Tab | nächster / vorheriger Tab |

## 6. Dialoge und Symbolleiste

**Goto Line (Ctrl+G):**

| Taste | Funktion |
|---|---|
| ENTER / OK | springen (relative Zeilenzahl; der letzte Wert steht vorbelegt und markiert – ENTER springt erneut um ihn) |
| Ctrl+ENTER / OK mit Ctrl | bestehende Auswahl erweitern statt ersetzen |
| Alt+L / Alt+S | Eingabefeld / "Select range" |
| ESC | abbrechen |

**Find (Ctrl+F, [22], #52):** Eingabe wie in der Eingabezeile der
Filteransicht, aber nur ein einzelner Ausdruck (Gruppen werden nicht
angeboten). Der Titel nennt die durchsuchte Ansicht.

| Taste | Funktion |
|---|---|
| ENTER / Find | suchen; der Dialog schließt sich, während der Suche zeigt eine Aktivitätsanzeige oben rechts in der Ansicht Fortschritt und "Cancel" |
| ESC / Cancel | abbrechen |
| Alt+R / Alt+T | Regex / Textsearch |
| Alt+C / Alt+W / Alt+I | Ignore Case / Whole word / Invert match |
| Alt+Cursor runter | Liste (Favoriten mit einem Ausdruck und Verlauf) ein-/ausklappen |
| Alt+F / Alt+B | ab der aktuellen Zeile vorwärts / rückwärts (ausgegraut ohne aktuelle Zeile) |
| Alt+A / Alt+E | vom Anfang vorwärts / vom Ende rückwärts |

**Highlighting-Dialog (Ctrl+H, #34):** Der Dialog erhält seine Tastatur
selbst; die Hotkeys des Hauptfensters gelten dort nicht.

| Taste | Funktion |
|---|---|
| ENTER in der Eingabezeile | Update (ohne aktuellen Eintrag: Add) |
| Alt+R/T/C/W/I | wie in der Filteransicht |
| Alt+M / Alt+H | match only / whole line |
| Alt+Y | "Always" (nur bei match only) |
| Alt+Cursor runter | Liste der Suchtexte ein-/ausklappen |
| Alt+A / Alt+P / Alt+D / Alt+E | Add / Update / Delete / Clear |
| Alt+U / Alt+N | Move up / Move down |
| Alt+G / Alt+K | Vorder- / Hintergrundfarbe |
| Alt+B / Alt+L / Alt+F / Alt+Z / Alt+O | Bold / Italic / Font / Size / Font options... |
| Regelliste: Cursor hoch/runter, Bild auf/ab, Pos1, Ende | Regel auswählen |
| Regelliste: Leertaste | Markierung des aktuellen Eintrags umschalten (Phase 10A, #40) |
| Regelliste: Ctrl+A | wie die Kopf-Checkbox: alle markieren bzw. alle Markierungen entfernen |
| Regelliste: Alt+Cursor runter | Klappfeld der Referenz des aktuellen Eintrags (Phase 14, #43) – nur bei einem Symbol in der Spalte "Ref" |
| Alt+S | Add References... (Phase 14) |
| TAB / Shift+TAB, ESC | Fokus wechseln, Dialog abbrechen (Standard-Dialogverhalten) |

| Maus (Regelliste) | Funktion |
|---|---|
| Klick auf das Symbol in der Spalte "Ref" | Klappfeld der Referenz (Phase 14) |
| Klick auf die Checkbox eines Eintrags | Markierung umschalten – der aktuelle Eintrag bleibt |
| Klick auf die Kopf-Checkbox | alle markieren; sind Einträge markiert, alle Markierungen entfernen |
| Klick in den Rest der Zeile | Eintrag wird aktuell |

**Favoriten-Dialog (Ctrl+Shift+D, #41):** Der Dialog erhält seine
Tastatur selbst; die Hotkeys des Hauptfensters gelten dort nicht.

| Taste | Funktion |
|---|---|
| ENTER in der Eingabezeile, in Name oder Beschreibung | Update (ohne aktuellen Eintrag: Add) |
| Alt+S / Alt+M / Alt+O | Eingabezeile / Name / Beschreibung |
| Alt+R/T/C/W/I | wie in der Filteransicht |
| Alt+Cursor runter | Verlauf der Filter-Eingabe ein-/ausklappen (ohne Favoriten) |
| ESC in der Eingabezeile bei einer Gruppe | Gruppe verlassen: der erste Ausdruck wird editierbar |
| Alt+A / Alt+P / Alt+D / Alt+E | Add / Update / Delete / Clear |
| Alt+U / Alt+N | Move up / Move down |
| Liste: Cursor hoch/runter, Bild auf/ab, Pos1, Ende | Favorit auswählen |
| Liste: Leertaste / Ctrl+A | Markierung des aktuellen / aller Einträge umschalten |
| Liste: Alt+Cursor runter | Klappfeld der Referenz des aktuellen Eintrags (Phase 14, #43) |
| Alt+F | Add References... (Phase 14) |
| TAB / Shift+TAB, ESC | Fokus wechseln, Dialog abbrechen (Standard-Dialogverhalten) |

| Maus (Favoritenliste) | Funktion |
|---|---|
| Klick auf das Symbol in der Spalte "Ref" | Klappfeld der Referenz (Phase 14) |
| Klick auf die Checkbox eines Eintrags / die Kopf-Checkbox | Markierung umschalten / alle markieren bzw. alle Markierungen entfernen |
| Klick in den Rest der Zeile | Eintrag wird aktuell |
| Trenner im Kopf (Name\|Suchtext, Suchtext\|Beschreibung) ziehen | Breite von Name bzw. Beschreibung ändern – nur bis zum Schließen des Dialogs |
| Doppelklick auf einen Trenner | Standardbreite (6× "W") wiederherstellen |
| Button "Edit group..." (Alt+G) | Bearbeitungsdialog für Filtergruppen mit dem aktuellen Eintrag ([20], #50) |

**Bearbeitungsdialog für Filtergruppen (Ctrl+E bzw. Stift der
Filteransicht, "Edit group..." im Favoriten-Editor; [20], #50):** aus der
Filteransicht nicht modal (höchstens einer, an seinen Tab gebunden, über dem
Hauptfenster; das Hauptfenster bleibt bedienbar), aus dem Favoriten-Editor
modal; erhält seine Tastatur selbst.

| Taste | Funktion |
|---|---|
| Alt+L / Alt+G | Typ "List of expressions" / "Scoped group" |
| Alt+M / Alt+O | Name / Beschreibung der Gruppe |
| Alt+S | Eingabezeile des Elements |
| ENTER in der Eingabezeile oder der Beschreibung des Elements | zeigt die Eingabe den Text des aktuellen Elements: Update, sonst Add (nach dem aktuellen Element) |
| Alt+R/T/C/W/I | wie in der Filteransicht ("Invert match" bei Trigger und Terminator gesperrt) |
| Alt+K | Terminator umschalten: das letzte Element ist Terminator bzw. allgemeines Element (nur Scoped group, ab zwei Elementen) |
| Alt+Cursor runter | Liste der Eingabezeile (Favoriten und Verlauf) ein-/ausklappen |
| Alt+A / Alt+P / Alt+D / Alt+E | Add / Update / Delete / Clear |
| Alt+U / Alt+N | Move up / Move down |
| Alt+X / Alt+Y | "Max. lines per open group" / "Only one open group at a time" (Scoped group) |
| Alt+F | "Save as favorite" bzw. "Update favorite" (nur aus der Filteransicht) |
| Ctrl+N | New: leere Gruppe beginnen (mit Rückfrage, wenn der Dialog Inhalt hat) |
| Alt+V | Save as new: als neue Gruppe ablegen (vergebener Name erhält still einen Zähler) und schließen |
| Liste: Cursor hoch/runter, Bild auf/ab, Pos1, Ende | Element auswählen |
| Liste: Leertaste / Ctrl+A | Markierung des aktuellen / aller Elemente umschalten (Delete löscht markierte) |
| Liste: Kontextmenü-Taste, Shift+F10 | Kontextmenü (Terminator umschalten) |
| ENTER (sonst), ESC | OK (prüft die Gruppe; bei einem Fehler bleibt der Dialog offen) / Cancel |

| Maus | Funktion |
|---|---|
| Klick auf das Rollensymbol des letzten Elements (umrahmt) | Terminator umschalten |
| Rechtsklick in die Liste | Kontextmenü: "Last element is the terminator" |
| Maus auf Rollensymbol / Optionen / Ausdruck / Beschreibung | Tooltip: Rolle; Zustand der Option; voller Text |
| Info-Button ("i") der Makrohilfe | nicht modales Infofenster zum gewählten Makro bzw. zur Trigger-Gruppe |
| Insert | gewähltes Makro an der Cursorposition der Eingabezeile einfügen |

**Klappfeld einer Referenz (Phase 14, #43):** zeigt den definierenden
bzw. die referenzierenden Konfigurationssätze.

| Taste | Funktion |
|---|---|
| TAB / Shift+TAB | zwischen Textfeld und Button "Break Reference(s)" wechseln |
| Ctrl+C / Ctrl+A | markierten Text kopieren (beim Öffnen ist alles markiert) / alles markieren |
| ENTER auf dem Button, Leertaste | Break Reference(s) |
| ESC, Klick daneben | schließen |

| Maus (Klappfeld) | Funktion |
|---|---|
| Rechtsklick ins Textfeld | Kontextmenü nur mit Copy und Select All |

**Add References (Phase 14, #43):** modal.

| Taste | Funktion |
|---|---|
| Alt+C | Auswahl des Quellsatzes |
| Liste: Cursor, Leertaste, Ctrl+A | Eintrag wählen, Markierung umschalten, alle markieren bzw. keine |
| Alt+A | Add References (Markierungen übernehmen, der Dialog bleibt offen) |
| ENTER / ESC | OK / Exit |

**Konfigurationssätze (Ctrl+Shift+K, #42):** modal; der Dialog erhält
seine Tastatur selbst. Auf den Seiten Highlighting und Favorites gelten die
Tasten der jeweiligen Dialoge (oben), sobald der Fokus in der Seite steht.

| Taste | Funktion |
|---|---|
| Ctrl+TAB / Ctrl+Shift+TAB | nächste / vorige Seite (General, Highlighting, Favorites, Display) |
| Cursor links/rechts auf den Reitern | Seite wechseln |
| Liste: Cursor hoch/runter, Bild auf/ab, Pos1, Ende | Konfigurationssatz wählen |
| Alt+W / Alt+Y | New / Copy |
| General: Alt+N / Alt+D / Alt+S | Name / Description / Show in selection lists |
| General: Alt+U / Alt+G / Alt+R / Alt+P / Alt+T | Use the pattern / Glob / Regular expression / Pattern / Test path |
| Display: Alt+F / Alt+Z / Alt+E / Alt+O / Alt+B / Alt+N | Font / Size / Decoration / Foreground / Background / Encoding |
| Display: Alt+L / Alt+I / Alt+U / Alt+T / Alt+K / Alt+P | Bold / Italic / Underline / Strikethrough / Double strikethrough / Letter-spaced |
| ENTER / ESC | OK / Cancel |

Per Tastatur geöffnet sind die Mnemonics sofort unterstrichen, sonst ab
Alt (auch im Highlighting- und Favoriten-Dialog).

| Maus | Funktion |
|---|---|
| über einem Symbol der Liste (Schloss, Auge, Blatt mit Stern) | Tooltip mit der Bedeutung bzw. dem Muster |
| Farbkreis neben einer Farbauswahl (Highlighting, Display) | Farbdialog; die Farbe wird zu "Custom" |

**Export/Import Configuration ([15], #46):** modal; Baum mit Checkboxen
(Leertaste schaltet die markierte Checkbox, Eltern und Kinder folgen).

| Taste | Funktion |
|---|---|
| Alt+S / Alt+F | Import: Modus der Konfigurationssätze / Fast-Open-Gruppen (Merge, Replace) |
| Alt+E | Export: "Export with explanations (comments)" |
| Enter / ESC | OK / Cancel |


**Options (Tools → Options..., [14], #45):** modal; der Dialog erhält
seine Tastatur selbst.

| Taste | Funktion |
|---|---|
| Ctrl+F / Ctrl+E | in das Suchfeld (Inhalt markiert) |
| ESC im Suchfeld mit Text | Suche leeren (sonst: Cancel) |
| Alt+G | Liste der Gruppen |
| Liste der Gruppen: Cursor hoch/runter, Pos1, Ende | Gruppe (Seite) wechseln |
| Alt+P / Alt+U | Reset Page / Undo Page (Reset mit Rückfrage) |
| Alt+L / Alt+H | Reset All / Undo All Changes (mit Rückfrage) |
| TAB / Shift+TAB | durch die Optionen der Seite; der Bereich rollt mit |
| Alt+O / ESC | OK / Cancel (bei nicht übernommenen Änderungen Rückfrage "Discard Changes" / "Back to the Dialog", Alt+D / Alt+B) |
| ENTER | schließt den Dialog nie ([19]): löst nur einen Button mit Fokus aus bzw. übernimmt die Auswahl einer aufgeklappten Klappliste; sonst (Suchfeld, Eingabefelder, Listen) ohne Wirkung |
| ESC im Info-Fenster | Info-Fenster schließen (nicht modal) |

Symbolleiste (Seite Toolbar):

| Taste | Funktion |
|---|---|
| Liste "On the toolbar": Leertaste | Anzeigeart des Buttons weiterschalten (Symbol → Text → Symbol + Text) |
| Liste "On the toolbar": Entf | Eintrag entfernen (wie "< Remove") |

| Maus | Funktion |
|---|---|
| Mausrad über dem Optionsbereich | rollen (nicht bei offener Klappliste) |
| Button "Info" einer Option | Beschreibung in einem eigenen, nicht modalen Fenster |
| Button "Reset" einer Option | Standardwert dieser Option (Tooltip zeigt ihn) |
| Toolbar: Doppelklick in "Available" | Eintrag hinzufügen (der Trenner beliebig oft) |
| Toolbar: Doppelklick in "On the toolbar" | Eintrag entfernen |
| Toolbar: Klick auf den Schalter rechts im Eintrag | Anzeigeart weiterschalten |

**Fast Open Groups (File → Fast Open Groups..., [13], #44):** modal;
Eingaben wirken sofort auf die gewählte Gruppe bzw. den gewählten Eintrag.

| Taste | Funktion |
|---|---|
| Listen: Cursor hoch/runter, Bild auf/ab, Pos1, Ende | Gruppe bzw. Eintrag wählen |
| Alt+N / Alt+C / Alt+D / Alt+L | New / Copy / Delete / Clear (Gruppen) |
| Alt+M / Alt+R / Alt+E / Alt+B | Name / Description / Enabled / Base folder |
| Alt+A / Alt+V / Alt+U / Alt+O / Alt+W | Add / Remove / Move up / Move down (Einträge) / Preview... |
| Alt+G / Alt+X | Glob / Regex |
| Alt+F / Alt+S / Alt+P / Alt+T | Folder / Include subfolders / Pattern / Test path |
| Alt+I | Makro-Combobox („Insert macro“); Insert fügt in das zuletzt benutzte Feld Pattern/Folder/Base folder an der Cursorposition ein |
| ENTER / ESC | OK / Cancel (in der Vorschau: Close) |
| ESC / ENTER im Makro-Infofenster | Fenster schließen (nicht modal; der Dialog bleibt bedienbar) |

| Maus | Funktion |
|---|---|
| über einer Gruppe | Tooltip mit Name und Beschreibung |
| über einem Eintrag | Tooltip mit Art (`*?` Glob, `.*` Regex) und vollständigem Eintrag |
| über "..." (Base folder bzw. Folder), Preview, Glob, Regex | Tooltip mit der Bedeutung |
| Klick auf "..." neben Folder (nur Regex) | Ordnerauswahl; im Basisordner wird der Ordner relativ eingetragen |
| über "Insert" | Tooltip mit dem Zielfeld |
| über der Makro-Combobox oder dem Info-Button (i) | Tooltip mit Parametern, Formatelementen und live expandierten Beispielen des gewählten Makros |
| Klick auf den Info-Button (i) | dieselbe Information in einem nicht modalen Fenster |

**Ausklappliste der Filteransicht:** Die Maus über einem Eintrag zeigt
seinen vollständigen Ausdruck als Tooltip, bei einem Favoriten mit Name
oder Beschreibung darüber "Name: Beschreibung".

**Font Options:** Mnemonics Alt+U (Underline), Alt+S (Strikethrough),
Alt+D (Double strikethrough), Alt+L (Letter-spaced), Alt+F (Font), Alt+Z
(Size), Alt+A (Defaults); ENTER = OK, ESC = Cancel.

**Auswahl des Konfigurationssatzes (Symbolleiste):** Klappliste – der
letzte Eintrag "Edit configuration sets..." öffnet den Dialog und lässt die
Auswahl unverändert.

**Comboboxen der Symbolleiste (Kodierung, Schrift, Größe):** ENTER
übernimmt die Eingabe, ESC stellt den aktuellen Wert wieder her (bei offener
Liste wirken beide wie gewohnt auf die Liste).

**Hilfefenster (F1, Help → Contents, [23], #53):** nicht modal, eine Instanz;
die Tasten gelten im ganzen Fenster (jedes Steuerelement leitet sie weiter).

| Taste / Maus | Funktion |
|---|---|
| TAB / Shift+TAB | Fokus reihum (Knöpfe, Suchfeld, Optionen, Reiter, Baum bzw. Liste, Text) |
| F6 | zwischen Baum bzw. Trefferliste und Text wechseln |
| Ctrl+F | Suchfeld fokussieren; ENTER sucht (Reiter "Search Results") |
| F3 / Shift+F3 | nächste / vorherige Fundstelle im Text |
| Alt+Links / Alt+Rechts, Backspace (nicht im Suchfeld), Maustasten Zurück/Vor | Verlauf zurück / vor |
| Ctrl+C | markierten Text kopieren (RTF, HTML und Text) |
| Ctrl+Shift+C | Markierung bzw. Thema als Markdown kopieren |
| Ctrl+A | ganzen Text markieren (im Suchfeld: dessen Text) |
| Ctrl+P / Ctrl+S | Drucken / Exportieren (Abfrage: Thema, Thema mit Unterthemen, alles) |
| Ctrl+Plus / Ctrl+Minus / Ctrl+0 | Zoom größer / kleiner / Standard (Option HelpZoomPercent) |
| ESC | Fenster schließen (abschaltbar: Option HelpEscCloses) |
| Klick auf einen Link | internes Thema öffnen; Web-Link nach Rückfrage im Browser |
| Rechtsklick in den Text, Knopf "Copy" | Kopiermenü (Copy, Copy as Markdown, Copy as HTML, Select All) |
| Splitter ziehen | Breite von Baum und Text |

**Cheat-Sheet-Fenster (Help → Cheat Sheets, [23]):** nicht modal, je Sheet
eine Instanz; dieselben Tasten wie im Hilfefenster für TAB, Kopieren,
Markieren, Drucken, Export, Zoom und ESC, dazu:

| Taste | Funktion |
|---|---|
| Ctrl+F | Suchfeld des Sheets fokussieren |
| ENTER (im Suchfeld), F3 / Shift+F3 | nächste / vorherige Fundstelle (Text, ohne Groß-/Kleinschreibung) |
| "Always on top" (Checkbox) | Fenster bleibt im Vordergrund (Vorgabe: Option CheatSheetsOnTop) |
| "Open in Help" | dasselbe Thema im Hilfefenster |
