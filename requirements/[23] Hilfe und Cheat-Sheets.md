# AVTail - Hilfe und Cheat-Sheets

Dieses Dokument beschreibt die Benutzerhilfe von AVTail. Sie besteht aus einem Hilfefenster mit Themenbaum, Volltextsuche und Export, aus der kontextbezogenen Hilfe über F1 und einen Hilfemodus, und aus nicht modalen Cheat-Sheets.

Bezug: [00] Prämissen, [12] GUI (Hauptmenü, Filteransicht, Dialoge), [13] Fast Open und Kommandozeile, [14] Konfigurationsdialog, [19] Intermezzo (`--help`/`--help-panel`), [20] Filtergruppen, [22] Find Text

**Grundsatz:** Die Hilfe kommt ohne Bilddateien und ohne Screenshots aus und benötigt keine zusätzliche Laufzeitumgebung. Es bleibt bei einer einzigen, statisch gelinkten EXE, die ab Windows 7 SP1 läuft.



## Begriffe

* **Hilfefenster:** nicht modales Fenster. Links stehen Themenbaum und Suche, rechts der formatierte Text des gewählten Themas.
* **Thema (Topic):** ein Abschnitt der Hilfe mit einer sprachunabhängigen **Themen-ID** (z.B. `filter.scoped-groups`). Themen sind hierarchisch gegliedert, wie die Kapitel und Unterkapitel eines Handbuchs.
* **Cheat-Sheet:** kompakte Übersicht zu genau einem Thema, z.B. Tastatur oder Regex. Sie wird in einem eigenen, kleinen und nicht modalen Fenster angezeigt.
* **Kontexthilfe:** Die Hilfe öffnet direkt das Thema, das zum aktuellen Bereich, Steuerelement oder Menübefehl gehört.
* **Hilfemodus:** Der Mauszeiger wird zum Hilfecursor. Der nächste Klick auf einen Bereich, Knopf oder ein Steuerelement öffnet dessen Thema, statt die Aktion auszulösen.
* **Laufzeitbild:** Grafik in einem Hilfetext, die beim Anzeigen mit dem Zeichencode der Anwendung erzeugt wird. Sie liegt nicht als Bilddatei vor.



## Grundsatzentscheidungen

### Darstellung: RichEdit und Markdown

Die Hilfetexte werden als Markdown (eine festgelegte Teilmenge, siehe unten) gepflegt und zur Laufzeit in RTF übersetzt. Angezeigt werden sie in einem schreibgeschützten RichEdit-Steuerelement (`Msftedit.dll`, RichEdit 4.1 und neuer). Begründung:

* `Msftedit.dll` ist in jedem unterstützten Windows (ab Windows 7) vorhanden. Es muss also nichts mitgeliefert werden und die EXE wird nicht größer.
* RichEdit bringt die benötigten Fähigkeiten bereits mit:

  * Schriftarten, fett, kursiv, Farben, Einzüge, Listen, einfache Tabellen und Hyperlinks (`EN_LINK`)
  * Markieren und Kopieren mit Formatierung (RTF und Text gelangen automatisch in die Zwischenablage, beim Einfügen etwa in Word bleibt die Formatierung erhalten)
  * Textsuche (`EM_FINDTEXTEXW`)
  * seitenweises Drucken (`EM_FORMATRANGE`)

* Decisions #1 schließt RichEdit für die Log-Ansicht aus, wegen Dateigröße und Performance. Für Hilfetexte mit überschaubarem Umfang gelten diese Gründe nicht.

Verworfene Alternativen:

* **Eigener GDI-Renderer:** Umbruch, Markieren, Kopieren mit Formatierung und Druck müssten neu gebaut werden. Das ist viel Aufwand ohne erkennbaren Nutzen.
* **WebView2:** läuft nicht unter Windows 7, und die externe Runtime widerspricht dem Single-EXE-Grundsatz.
* **MSHTML (IE-Engine):** veraltet und für moderne Inhalte (z.B. Mermaid) ohnehin nicht geeignet.

### Laden von Msftedit.dll

* Die DLL wird **nicht importiert**. Sie wird erst geladen, wenn die Hilfe oder ein Cheat-Sheet zum ersten Mal geöffnet wird. Ein Fehler beim Laden kann damit nie den Programmstart verhindern.
* Geladen wird **nur aus System32**, damit keine fremde DLL gleichen Namens etwa aus dem Programmordner geladen wird:

  * `LoadLibraryExW(L"msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)`
  * Unter Windows 7 ohne Update KB2533623 kennt Windows dieses Flag nicht. Dann wird der volle Pfad über `GetSystemDirectoryW` zusammengesetzt und mit diesem Pfad geladen.

* **Ausweichlösung:** Schlägt das Laden trotzdem fehl, zeigt die Hilfe den Text unformatiert in einem normalen EDIT-Steuerelement an, wie heute `--help-panel`. Zusätzlich wird ein Eintrag ins Diagnose-Log ([08]) geschrieben. Themenbaum, Suche und Export funktionieren weiter, nur ohne Formatierung und ohne Laufzeitbilder.

### Grafiken und Diagramme

* **Keine Bilddateien und keine Screenshots.** Die Hilfe enthält keine eingebetteten Bilder.
* **Laufzeitbilder (Pflicht):** Ein Platzhalter im Markdown, z.B. `![Trigger](avtail:gutter/trigger)`, wird beim Rendern durch ein Bild ersetzt, das mit dem **Originalzeichencode** erzeugt wird: `IndicatorDrawing`, `GutterSymbols`, `GlyphDrawing` und die Glyphen der Eingabezeile.

  * Das Bild wird als Metafile oder DIB über RTF `\pict` eingefügt. Beides funktioniert ab Windows 7.
  * Die Bilder werden passend zur DPI des Fensters erzeugt und verwenden die konfigurierten Farben.
  * Die Darstellung in der Hilfe stimmt damit immer mit der Anwendung überein und kostet keinen Platz in der EXE.
  * Ein unbekannter Platzhalter wird als Text `[?avtail:…]` angezeigt. Ein Smoke-Test verhindert unbekannte Platzhalter in den ausgelieferten Inhalten.

* **Text-Boxdiagramme (Pflicht):** Einfache Diagramme, z.B. zum Fensteraufbau oder zum Ablauf einer Scoped group, werden als Codeblock mit Unicode-Rahmenzeichen (`┌─┐│└┘├┤▶`) in Monospace-Schrift gesetzt. Sie lassen sich wie Text suchen, kopieren und exportieren.
* **Mermaid o.ä.: nicht machbar.** Mermaid benötigt eine JavaScript-Engine samt DOM- und SVG-Layout, also einen Browser. Siehe die verworfenen Alternativen oben.
* **Option für später: Diagramm-Mini-Sprache.** Eine kleine eigene Beschreibungssprache für Kästen, Beschriftungen und Pfeile, z.B. als Codeblock ` ```avtail-diagram `. Sie würde per GDI in eine Metafile gerendert und wie ein Laufzeitbild eingefügt. Das ist nicht Teil der ersten Umsetzung, das Markdown-Format hält dafür aber den Codeblock-Typ frei (siehe "Umsetzungsphasen", Phase 6).

### Druck und PDF

* **Drucken** geschieht über den Standard-Druckdialog (`PrintDlgExW`) und `EM_FORMATRANGE`.

  * Kopfzeile: Titel des Themas bzw. Cheat-Sheets. Fußzeile: "AVTail <Version>" und Seitenzahl.
  * Umfang: aktuelles Thema, aktuelles Thema mit Unterthemen, gesamte Hilfe, oder die Markierung.

* **PDF** entsteht über einen PDF-Druckertreiber, unter Windows 10 und neuer z.B. "Microsoft Print to PDF". Ein eigener PDF-Writer, der für Unicode Schriften einbetten müsste, ist unverhältnismäßig und nicht vorgesehen.
* Ergänzend: Der **HTML-Export** (siehe unten) lässt sich in jedem Browser öffnen und von dort als PDF drucken. Das geht auch unter Windows 7 ohne PDF-Drucker.

### Sprache und Mehrsprachigkeit

* Die Hilfetexte werden **in Englisch** geschrieben, passend zu UI, Meldungen und Tooltips (Decisions #10, #24). Begriffe in der Hilfe sind exakt die Begriffe auf dem Bildschirm.
* Die Struktur ist **mehrsprachfähig**:

  * Die Inhalte liegen je Sprache in einem eigenen Ordner, `docs/help/en/` (und später z.B. `docs/help/de/`).
  * Je Sprache gibt es eine eigene RCDATA-Ressource, mit dem Sprachblock analog zu den String-Tabellen (Decisions #24).
  * Ausgewählt wird nach der UI-Sprache. Fallback ist Englisch.
  * **Themen-IDs sind sprachunabhängig.** Die Zuordnung der Kontexthilfe und alle internen Links gelten damit für jede Sprache.
  * Fehlt ein Thema in einer Übersetzung, wird das englische Thema angezeigt, mit einem Hinweis "(not yet translated)".



## Inhalt und Format

### Quelle

* Je Hauptkapitel liegt eine Datei in `docs/help/en/` (z.B. `10-overview.md`, `40-highlighting.md`). Die Cheat-Sheets liegen in `docs/help/en/cheatsheets/`.
* Der Build fügt die Dateien zu einer Ressource `IDR_HELP_CONTENT` (RCDATA, UTF-8) zusammen. Das folgt dem Muster von `IDR_THIRD_PARTY_NOTICES` (Laden wie in `AboutDialog.cpp`). Die Hilfedateien gehören in `OBJECT_DEPENDS` von `AVTail.rc`, damit Änderungen einen Neubau auslösen.
* `cmake/CheckNoLocalTraces.cmake` gilt auch für die Hilfeinhalte. Sie dürfen keine lokalen Pfade, Benutzer- oder Rechnernamen enthalten.
* Die Größe ist überschaubar. Der reine Text der vollständigen Hilfe wird auf deutlich unter 500 KB geschätzt. Eine Kompression ist zunächst nicht vorgesehen (siehe docs/ToDo.md).

### Markdown-Teilmenge

Unterstützt werden:

* Überschriften `#` bis `####` mit Themen-ID: `## Scoped groups {#filter.scoped-groups}`. Jede Überschrift mit ID ist ein Thema im Baum. Überschriften ohne ID gliedern nur den Text.
* Absätze, harte Umbrüche, **fett**, *kursiv*, `Code`, ~~durchgestrichen~~
* Aufzählungen und nummerierte Listen (verschachtelt)
* Tabellen (Pipe-Syntax, linksbündig, zentriert oder rechtsbündig)
* Codeblöcke (Monospace, auch für Text-Boxdiagramme)
* Hinweisboxen: `> **Note:** …`, `> **Tip:** …`, `> **Caution:** …`, farbig abgesetzt
* Interne Links `[Text](#themen-id)` und externe Links `[Text](https://…)`. Externe Links werden erst nach Rückfrage im Browser geöffnet.
* Tastenkürzel `<kbd>Ctrl</kbd>+<kbd>F</kbd>`, als Tastenkappen dargestellt
* Laufzeitbilder `![Alt-Text](avtail:…)`
* Einfügungen generierter Inhalte: `{{generated:command-line}}` (siehe "Generierte Inhalte")

Nicht unterstützt sind HTML (außer `<kbd>`), Fußnoten und externe Bilder. Ein Smoke-Test prüft, dass die ausgelieferten Inhalte nur die Teilmenge verwenden, dass alle internen Links auflösbar sind und dass alle Themen-IDs eindeutig sind.

### Generierte Inhalte (eine Quelle, keine doppelte Pflege)

* **Kommandozeile:** Der Text wird zur Laufzeit aus `CommandLineHelpText()` erzeugt, als Tabelle aufbereitet. Damit sind `--help`, `--help-panel`, Hilfe und Cheat-Sheet immer gleich.
* **Symbole:** Laufzeitbilder aus dem Originalzeichencode (siehe oben).
* **Tastenbelegung:** Die englische Tastenübersicht in `docs/help/en/` wird **die maßgebliche Tabelle für Benutzer**. `docs/Tastenbelegung.md` bleibt das Entwicklerdokument (Pflegeregel, "Wo eingehängt", deutsche Erläuterungen). Die Pflegeregel wird erweitert: Jede Tastenänderung aktualisiert beide Stellen im selben Commit. Zur Diskussion steht, ob die Tabellen in Tastenbelegung.md künftig per Build-Schritt aus der Hilfe erzeugt werden. Darüber wird in Phase 4 entschieden.



## Hilfefenster

### Aufbau

* Das Fenster ist nicht modal. Es gibt höchstens eins, Owner ist das Hauptfenster. Umgesetzt wird es nach dem Muster von `FilterGroupDialog`: eigene Fensterklasse, Steuerelemente im Code, `Show`/`Activate`/`Owns`/`PreTranslateMessage`, Routing über `MainWindow::PreTranslateMessage` vor `TranslateAcceleratorW`.
* **Links:**

  * oben ein Suchfeld mit Optionen (Groß-/Kleinschreibung, ganze Wörter, Regex)
  * darunter umschaltbar der **Themenbaum** (TreeView) oder die **Trefferliste** der Suche

* **Rechts:** der Text des gewählten Themas (RichEdit, schreibgeschützt). Unterthemen erscheinen im Text des Themas, darunter folgt eine Liste mit Links auf sie.
* **Splitter** zwischen links und rechts.
* **Symbolleiste bzw. Knöpfe:** Zurück, Vor, Home (Übersicht), Drucken, Kopieren, Export, Schrift größer/kleiner, Synchronisieren (wählt das angezeigte Thema im Baum aus).
* Größe, Position, Splitterposition und Schriftgröße werden gespeichert, wie bei den anderen Dialogen.
* Beim Wechsel der DPI wird alles neu skaliert, auch die Laufzeitbilder.

### Navigation

* Ein Klick im Baum zeigt das Thema. Interne Links springen zum Ziel.
* Es gibt eine Historie für Zurück und Vor (Alt+Links/Alt+Rechts, Maustasten 4 und 5, Backspace).
* Wird die Hilfe aus einem Kontext geöffnet, zeigt sie das Thema und wählt es im Baum aus.

### Volltextsuche

* Gesucht wird **in allen Themen** nach beliebigem Text. Optional sind Groß-/Kleinschreibung, ganze Wörter und Regex (PCRE2 über `Matcher`).
* Die Trefferliste zeigt je Thema: Titel, Pfad im Baum ("Filter › Scoped groups"), Anzahl der Treffer und einen Textausschnitt um den ersten Treffer.
* Die Rangfolge: Treffer im Titel vor Treffer im Text, dann nach Anzahl der Treffer.
* Im angezeigten Thema werden alle Treffer hervorgehoben. F3 und Shift+F3 springen zum nächsten bzw. vorigen Treffer, passend zu [22].
* Die Suche läuft über den Klartext der Themen (Markdown ohne Auszeichnung). Der Index wird beim ersten Öffnen aufgebaut.
* Ctrl+F setzt den Fokus in das Suchfeld.

### Kopieren und Export

* **Kopieren** (Ctrl+C, Kontextmenü): die Markierung mit Formatierung (RTF) und als Text. Zusätzlich gibt es "Copy as Markdown" (Thema oder Markierung als Markdown-Quelle; bei einer Markierung der Quelltext der betroffenen Blöcke) und "Copy as HTML", mit `ClipboardHtml` wie bei "Copy with highlighting".
* **Export** über einen Speichern-Dialog, mit diesem Umfang:

  * das aktuelle Thema
  * das aktuelle Thema mit Unterthemen
  * die gesamte Hilfe
  * ein Cheat-Sheet

* **Formate:**

  * **Markdown (Pflicht):** die Quelle. Generierte Inhalte werden dabei ausgeschrieben, Laufzeitbilder als Alt-Text mit Platzhalter, z.B. "*[Symbol: Trigger]*".
  * **HTML:** eine eigenständige Datei mit eingebettetem CSS. Laufzeitbilder werden als eingebettete PNG- oder SVG-Daten-URIs eingefügt, sofern das ohne neue Abhängigkeit machbar ist, sonst als Alt-Text.
  * **RTF:** direkt aus dem RichEdit. Lässt sich in Word öffnen.

* Exportierte Dateien sind UTF-8 ohne BOM (Markdown und HTML).



## Kontexthilfe

### F1

* **F1** öffnet die Hilfe, oder holt sie nach vorn, mit dem Thema des **Bereichs, der den Fokus hat**:

  * Hauptansicht, Edit-Modus
  * Filterbereich: Kopf, Eingabezeile, Dropdown, Trefferansicht, Spaltenkopf, Gutter
  * Reiterleiste, Symbolleiste, zweite Ansicht
  * jeder Dialog. Hat ein Steuerelement im Dialog ein eigenes Thema, wird dieses gezeigt, sonst das Thema des Dialogs (bzw. der aktuellen Seite im Optionsdialog).

* Ermittelt wird der Bereich vom fokussierten Fenster ausgehend, entlang der Elternkette, über eine zentrale Zuordnungstabelle (Bereich bzw. Steuerelement-ID → Themen-ID).
* **F1 bei geöffnetem Menü** zeigt das Thema des markierten Menübefehls (`WM_HELP` mit `HELPINFO_MENUITEM`, ersatzweise das zuletzt per `WM_MENUSELECT` markierte Element). Das gilt auch für Kontextmenüs.
* **Modale Dialoge** (Options, Configuration Sets, Fast Open usw.): F1 öffnet die Hilfe nicht modal neben dem Dialog. Das Hilfefenster muss bedienbar bleiben, obwohl das Hauptfenster deaktiviert ist. Owner und Nachrichtenrouting in den Dialogschleifen werden dafür in Phase 3 festgelegt und in Decisions dokumentiert.

### Hilfemodus ("What's this?")

* Aufruf: **Shift+F1**, der Menüpunkt "Help › Context Help", oder optional ein Knopf in der Symbolleiste (konfigurierbar wie die anderen Toolbar-Einträge, [14]).
* Der Mauszeiger wird zum Hilfecursor (`IDC_HELP`). Der **nächste Klick** auf einen Bereich, einen Knopf, einen Toolbar-Eintrag, einen Menüpunkt, einen Reiter oder ein Dialog-Steuerelement öffnet dessen Thema. Die eigentliche Aktion wird nicht ausgelöst.
* ESC, ein Rechtsklick oder ein Klick außerhalb der Anwendung beenden den Modus ohne Aktion.
* In Dialogen mit Hilfeknopf ("?" in der Titelleiste, `WS_EX_CONTEXTHELP`) wird derselbe Mechanismus genutzt.

### Zuordnung

* Es gibt eine zentrale Tabelle (`ContextHelp`): Bereich bzw. Befehls-ID bzw. Steuerelement-ID → Themen-ID.
* **Abdeckungs-Test:** Jede Menü-, Kontextmenü- und Toolbar-Befehls-ID und jeder Bereich hat ein Thema, und alle zugeordneten Themen-IDs existieren. Neue Befehle ohne Hilfethema lassen den Test fehlschlagen.



## Cheat-Sheets

### Fenster

* Ein Cheat-Sheet ist ein **kompaktes, nicht modales** Fenster mit derselben Darstellung wie die Hilfe, aber ohne Baum.
* Es können **mehrere** Cheat-Sheets gleichzeitig offen sein, je Sheet höchstens ein Fenster. Ein erneuter Aufruf holt das Fenster nach vorn.
* **Optionen:**

  * "Always on top"
  * Schrift größer/kleiner
  * Suchen im Sheet (Ctrl+F, F3)
  * Drucken
  * Kopieren
  * Export (Markdown, HTML, RTF)
  * "Open in Help", springt zum ausführlichen Thema

* Position und Größe werden je Sheet gespeichert. Die Fenster werden für den Druck auf eine Seite bzw. wenige Seiten ausgelegt, etwa durch Tabellen und kompakte Schrift.
* Aufruf über das Menü "Help › Cheat Sheets ›", aus dem Hilfefenster und über die Kontexthilfe dort, wo es passt. Beispiel: In der Filter-Eingabezeile bietet das Kontextmenü "Regex cheat sheet" an.

### Umfang

1. **Command line:** alle Parameter mit Kurzbeschreibung und Beispielen. Erzeugt aus `CommandLineHelpText()`, Beispiele aus der Hilfe.
2. **Keyboard:** alle Tasten und Mausaktionen, gegliedert wie docs/Tastenbelegung.md: Programmweit, Haupt-/Trefferansicht, Edit-Modus, Filteransicht, Reiterleiste, Dialoge und Symbolleiste, Hilfe und Cheat-Sheets.
3. **Regular expressions:** PCRE2-Syntax, soweit für AVTail relevant:

  * Zeichenklassen, Anker, Quantoren (gierig und genügsam), Gruppen, benannte Gruppen (Bezug zu den Regex-Gruppenspalten aus [16])
  * Alternativen, Lookaround, Flags wie `(?i)`
  * Escapes und typische Log-Beispiele, etwa für Zeitstempel, Log-Level und IP-Adressen
  * Hinweis auf Textsuche vs. Regex, Ignore Case und Whole Word in der Eingabezeile

4. **Globbing:** `*`, `?`, Zeichenklassen und `**`, soweit unterstützt (Stand `Glob.*`), Pfad-Makros (`PathMacros`), Beispiele für Fast Open und die Kommandozeile ([13]).
5. **Filter area symbols:** alle Symbole und Anzeigen des Filterbereichs, **jeweils als Laufzeitbild**:

  * Statussymbol und Aktivitätsanzeige in Reiter und Filterkopf (Tail, CF+Tail, CF ohne Tail, Pause, Leerlauf), roter Punkt für Spool
  * Knöpfe im Filterkopf, die drei Zustände von "Follow Filter Tail", Spool-Anzeige, Fehlertext
  * Glyphen der Eingabezeile (`.*`, `Aaa`, `Ab`, Whole Word, `!`, Listenknopf), Gruppen-Symbole `{≡` und `{⚙`, Blinken bei ungültigem Ausdruck
  * Gutter-Symbole (Treffer, nummerierter Treffer, Trigger, Terminator, Zeilenstart)
  * Ergebnismarker `↑`, `↓`, `…`
  * Markierung von Listentreffern im Dropdown

6. **Scoped groups:** ein eigenes Cheat-Sheet. Es enthält:

  * Rollen (Trigger, allgemeine Elemente, Terminator) und Mindestform
  * Ablauf je Zeile, Vorrang, Bestätigung und Zurückhalten, als Text-Boxdiagramm
  * Failsafes, Makros (`{x:TRIGGER:…}`, DATE), CF+Tail
  * Gutter-Darstellung, als Laufzeitbilder
  * Tasten im Bearbeitungsdialog

Weitere Cheat-Sheets (etwa Highlighting oder Fast-Open-Makros) können ohne Codeänderung ergänzt werden. Es genügt eine neue Datei in `cheatsheets/` plus ein Eintrag im Menü, der aus den Inhalten erzeugt wird.



## Gliederung der Hilfe

Der Entwurf folgt den gewünschten Schwerpunkten. Die Themen-IDs sind beispielhaft.

1. **Overview** (`overview`): Zweck von AVTail, erste Schritte, Aufbau des Fensters als Text-Boxdiagramm: Hauptfenster, zwei Ansichten, Reiterleiste, Hauptansicht, Filterbereich, Trefferansicht, Symbolleiste, Statusanzeigen.
2. **Opening files** (`files`): Öffnen, Drag & Drop, Rollover und Verkürzung, Kodierung und Zeilenenden.

  * **Fast Open** (`files.fast-open`, Schwerpunkt): Dialog, Einträge, Makros, Wildcards/Globbing, Mehrfachauswahl, Bezug zur Kommandozeile.
  * **Command line** (`files.command-line`)

3. **Views and navigation** (`views`): Hauptansicht, Follow Tail, Goto Line, Edit-Modus, zweite Ansicht, Reiter.
4. **Highlighting** (`highlighting`, Schwerpunkt): Regeln, Text vs. Regex, Farben, Reihenfolge und Vorrang, Bereich (∀), Highlighting-Dialog und Editor, Kopieren mit Highlighting.
5. **Filter and search** (`filter`): Eingabezeile, Textsuche/Regex/Optionen, Current File, Tail und CF+Tail, Trefferansicht, Spalten (Zeilennummer, Zeitstempel, Regex-Gruppen), Gutter, Marker, Export und Spool, Find Text ([22]).

  * **Search groups** (`filter.groups`, Schwerpunkt): List of expressions, Bearbeitungsdialog, Verlauf.
  * **Scoped groups** (`filter.scoped-groups`, Schwerpunkt): siehe [20].

6. **Favorites** (`favorites`, Schwerpunkt): Favoriten anlegen, Verwaltung im Favoriten-Dialog, Filterbibliothek, Gruppen als Favoriten, Tooltips, Zuordnung zu Konfigurationssätzen.
7. **Configuration sets** (`config-sets`, Schwerpunkt): Zweck, Anlegen und Bearbeiten, Referenzen, Zuordnung zu Dateien ([A1]), Wechsel, Export und Import.
8. **Options** (`options`): je Seite des Optionsdialogs ein Unterthema, nach docs/Konfigurationsgruppen.md. Dazu Export und Import (TOML, [15]) und das Zurücksetzen über die Kommandozeile.
9. **Dialogs reference** (`dialogs`): je Dialog Zweck, Felder und Tasten. Ziel der Kontexthilfe in Dialogen.
10. **Troubleshooting and diagnostics** (`troubleshooting`): Diagnose-Logging ([08]), Diagnosezustand, typische Fehlerbilder.
11. **About, licenses** (`about`)



## Tastenbelegung

### Neu im Hauptfenster

| Taste | Funktion |
|---|---|
| F1 | Kontexthilfe: Hilfe mit dem Thema des fokussierten Bereichs (bei geöffnetem Menü: des markierten Befehls) |
| Shift+F1 | Hilfemodus ("What's this?") |

F1 und Shift+F1 sind bisher nicht belegt. Für die Cheat-Sheets gibt es zunächst keine eigenen Tasten, nur den Menüaufruf (siehe docs/ToDo.md).

### Im Hilfefenster und in Cheat-Sheets

| Taste | Funktion |
|---|---|
| Ctrl+F | Suchfeld (Hilfe) bzw. Suche im Sheet |
| F3 / Shift+F3 | nächster / voriger Treffer im Text |
| Alt+Links / Alt+Rechts, Backspace | Zurück / Vor (nur Hilfe) |
| Ctrl+C | Markierung mit Formatierung kopieren |
| Ctrl+Shift+C | als Markdown kopieren |
| Ctrl+A | alles markieren |
| Ctrl+P | Drucken |
| Ctrl+S | Export |
| Ctrl+Plus / Ctrl+Minus / Ctrl+0, Ctrl+Mausrad | Schrift größer / kleiner / Standard |
| F6 | Fokus wechseln: Baum/Trefferliste ↔ Text (nur Hilfe) |
| ESC | im Hilfemodus: abbrechen; sonst Fenster schließen (konfigurierbar) |

Die Tasten wirken nur, wenn das Hilfe- oder Cheat-Sheet-Fenster aktiv ist. Mit den Tasten des Hauptfensters kollidieren sie nicht, da diese Fenster vor `TranslateAcceleratorW` geroutet werden.



## Konfiguration

Neue Optionen für den Konfigurationsdialog ([14]) und Export/Import ([15]):

* Schriftgröße von Hilfe und Cheat-Sheets (Standard: Systemschrift, 100 %)
* Cheat-Sheets "Always on top" (Standard "Nein", je Sheet merkbar)
* ESC schließt Hilfe- bzw. Cheat-Sheet-Fenster (Standard "Ja")
* Hilfe-Knopf in der Symbolleiste (Standard: nicht in der Symbolleiste, über die Toolbar-Anpassung hinzufügbar)
* Sprache der Hilfe (Standard: wie UI; erst relevant, wenn eine Übersetzung existiert)

Die Optionen werden in docs/ToDo.md (Konfigurierbare Parameter) geführt. Dort kommen außerdem als Kandidaten hinzu:

* eigene Tasten für einzelne Cheat-Sheets
* Kompression der Hilfeinhalte in der EXE
* "Open help on first start"



## Persistenz

* Registry bzw. TOML wie bei den übrigen Fenstern: Position, Größe, Splitter und Schriftgröße des Hilfefensters; je Cheat-Sheet Position, Größe und "Always on top"; zuletzt angezeigtes Thema.
* Die Hilfeinhalte selbst sind nicht konfigurierbar und werden nicht exportiert.



## Umsetzungsphasen (Vorschlag)

1. **Engine und Hilfefenster:**

  * Markdown-Parser mit Themenbaum (`src/Common/HelpMarkdown.*`, ohne Win32) und RTF-Writer (`HelpRtfWriter.*`)
  * verzögertes, abgesichertes Laden von `Msftedit.dll` samt EDIT-Ausweichlösung
  * RCDATA-Einbettung je Sprache
  * `HelpWindow` mit Baum, Text, Links und Historie
  * Menü "Help › Contents", Gerüst der Inhalte
  * Smoke-Tests

2. **Suche, Kopieren, Export, Druck:**

  * Suchindex (`HelpIndex.*`), Trefferliste, Hervorhebung, F3
  * Kopieren (RTF, Markdown, HTML)
  * Export (Markdown, HTML, RTF)
  * Drucken (`HelpPrinting.*`)

3. **Kontexthilfe:**

  * F1 nach Bereich und Steuerelement, F1 im Menü
  * Hilfemodus (Shift+F1)
  * Zuordnungstabelle (`ContextHelp.*`) und Abdeckungs-Test
  * F1 aus modalen Dialogen

4. **Cheat-Sheets:**

  * `CheatSheetWindow` mit gemeinsamem RichEdit-Wrapper (`HelpTextView`)
  * Laufzeitbilder (`HelpPictures.*`, `avtail:`-Platzhalter)
  * die sechs Cheat-Sheets
  * Entscheidung zur Single Source der Tastenbelegung

5. **Inhalte vollständig:** alle Themen der Gliederung, Schwerpunkte zuerst. Das ist der größte Teil des Aufwands und kann parallel zu den Phasen 2 bis 4 laufen.
6. **Option: Diagramm-Mini-Sprache** (` ```avtail-diagram `), wird nur bei Bedarf umgesetzt.



## Nicht Teil dieser Anforderung

* Bilddateien, Screenshots, Videos
* Mermaid oder andere Diagrammformate, die einen Browser oder eine JavaScript-Engine voraussetzen
* ein eigener PDF-Writer (PDF entsteht über einen Druckertreiber oder den HTML-Export)
* Online-Hilfe, Aktualisierung der Hilfe aus dem Netz, CHM/HtmlHelp
* Übersetzungen (nur die Struktur ist vorbereitet)
* Bearbeitung der Hilfeinhalte durch Benutzer



## Dokumentation und Tests

* docs/Tastenbelegung.md: F1 und Shift+F1, die Tasten in Hilfe und Cheat-Sheets, "Wo eingehängt" um `HelpWindow`, `CheatSheetWindow` und `ContextHelp` ergänzen. Die Pflegeregel um die englische Tastenübersicht der Hilfe erweitern.
* docs/Decisions.md, neuer Eintrag:

  * RichEdit für Hilfetexte (Abgrenzung zu #1)
  * verzögertes Laden aus System32 mit Ausweichlösung
  * Markdown-Teilmenge als Quelle
  * Laufzeitbilder statt Bilddateien
  * kein Mermaid
  * PDF über Druckertreiber
  * Mehrsprachigkeit mit sprachunabhängigen Themen-IDs
  * Routing der Hilfe bei modalen Dialogen

* docs/ToDo.md: Optionen und Kandidaten (siehe "Konfiguration").
* README.md: Rolle von `docs/help/` in der Dokumenttabelle. Neue **Pflegeregel**: Neue oder geänderte Funktionen, Befehle, Dialoge und Optionen aktualisieren im selben Commit das zugehörige Hilfethema und die Zuordnung der Kontexthilfe.
* Smoke-Tests:

  * Markdown-Parser: alle Elemente der Teilmenge, Themen-IDs, Verschachtelung, fehlerhafte Eingaben
  * RTF- und HTML-Writer: Golden-Tests, Maskierung von Sonderzeichen (`\`, `{`, `}`, Unicode)
  * Inhalte: eindeutige Themen-IDs, auflösbare interne Links, keine unbekannten `avtail:`-Platzhalter und generierten Einfügungen, nur erlaubte Auszeichnung, keine lokalen Spuren
  * Suchindex: Groß-/Kleinschreibung, ganze Wörter, Regex, Rangfolge
  * Abdeckung: jede Menü-, Kontextmenü- und Toolbar-Befehls-ID und jeder Bereich hat ein existierendes Thema
  * Mehrsprachigkeit: Fallback auf Englisch bei fehlendem Thema
  * Markdown-Export: Ausschreiben generierter Inhalte, Ersatz für Laufzeitbilder

* Manuelle Prüfungen:

  * x64 und x86 unter Windows 7, mit und ohne KB2533623
  * Ausweichlösung mit nicht ladbarer `Msftedit.dll`
  * F1 in jedem Bereich und Dialog, auch in modalen Dialogen, im Menü und im Kontextmenü
  * Hilfemodus
  * Kopieren nach Word und in einen Editor
  * Export (Markdown, HTML, RTF), Drucken und "Microsoft Print to PDF"
  * mehrere Cheat-Sheets gleichzeitig mit "Always on top"
  * DPI-Wechsel zwischen Monitoren



## Nachtrag nach der Umsetzung

Umgesetzt auf dem Branch `feature/23-help` (docs/Decisions.md #53). Abweichungen und Ergänzungen gegenüber dem Vorschlag oben:

* **Dateien:** Parser, Themenbaum, RTF/HTML/Markdown-Ausgabe, Suche und Prüfung liegen zusammen in `src/Common/HelpDocument.*` (statt `HelpMarkdown`, `HelpRtfWriter`, `HelpHtmlWriter`, `HelpIndex`). Druck und Export stehen in `HelpActions.*` (statt `HelpPrinting`). Das Cheat-Sheet-Fenster steckt mit dem Hilfefenster in `HelpWindow.cpp` (gemeinsame Basis), nicht in `CheatSheetWindow.*`.
* **F1 und Shift+F1** fängt ein Nachrichten-Hook des UI-Threads ab (`ContextHelp.cpp`), nicht die Beschleuniger-Tabelle. So wirken sie auch in modalen Dialogen und in Steuerelementen, die Tasten selbst verarbeiten; ein eigenes Routing in den Dialog-Schleifen ist nicht nötig.
* **Persistenz:** Position, Größe, Splitter, Zoom und letztes Thema von Hilfe und Cheat-Sheets sowie "Always on top" je Sheet gelten nur für die Sitzung. Dauerhaft sind die Optionen `HelpZoomPercent`, `CheatSheetsOnTop` und `HelpEscCloses` (Seite General). Das dauerhafte Speichern ist Kandidat in docs/ToDo.md.
* **Hilfe-Knopf der Symbolleiste:** zurückgestellt (docs/ToDo.md); F1, Shift+F1 und das Menü genügen vorerst.
* **Menü:** Help → Contents (F1), Search the Help..., Context Help (Shift+F1), Cheat Sheets. Das Untermenü hat die Zugriffstaste T ("Chea&t Sheets"), weil S schon "Search the Help..." gehört.
* **Tastenbelegung (Single Source):** `docs/Tastenbelegung.md` (deutsch, für die Entwicklung) bleibt neben dem englischen Cheat-Sheet `docs/help/en/cheatsheets/20-keyboard.md`. Die Pflegeregel dort verlangt, beide im selben Commit anzupassen. Eine Erzeugung des Cheat-Sheets aus einer gemeinsamen Quelle lohnt erst bei weiteren Sprachen.
* **Bilder:** gehen als EMF (`\emfblip`) ins RTF. RichEdit verwirft Bilder ohne `IRichEditOleCallback` (Speicher für das OLE-Objekt) stillschweigend; die Hilfe setzt einen minimalen Callback und ruft beim ersten Öffnen `OleInitialize`.
* **Tabellen in RichEdit:** Die privaten Marken (Links, Blockanfänge) werden über `EM_FINDTEXTEXW` gesucht, weil der Text aus `EM_GETTEXTRANGE` die Strukturzeichen der Tabellen weglässt und seine Indizes dort nicht stimmen. Die Blockmarke einer Tabelle steht vor der Tabelle. Der Druck nimmt die Textlänge ebenfalls in Zeichenpositionen, die Suche den Text mit `GT_RAWTEXT`; RichEdit-Versionen ohne `GT_RAWTEXT` könnten Suchtreffer hinter einer Tabelle leicht verschoben hervorheben.
* **Mehrsprachigkeit:** Die Struktur ist vorbereitet (Ressource je Sprache, sprachunabhängige Themen-IDs). Einen Rückfall auf Englisch je fehlendem Thema gibt es noch nicht, da nur Englisch existiert; der Smoke-Test dazu entfällt bis zur ersten Übersetzung.
* **Inhalte:** 98 Themen einschließlich der sechs Cheat-Sheets; die Kommandozeile wird beim Laden aus demselben Text wie `--help` (`IDS_CMD_HELP`) eingesetzt (`{{generated:command-line}}`).

Noch offen sind die manuellen Prüfungen aus "Dokumentation und Tests", vor allem Windows 7 (x86, mit und ohne KB2533623), Druck auf "Microsoft Print to PDF", Kopieren nach Word und der DPI-Wechsel.
