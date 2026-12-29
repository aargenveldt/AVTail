# AVTail – Gruppen des Konfigurationsdialogs ([14])

**Stand 2026-11-28:** Stufe A und B sind umgesetzt (`docs/Decisions.md`
#45; die Optionen selbst stehen in `src/AVTail/SettingsCatalog.cpp`).
Abweichungen von der Spalte "Wirkung" unten: Text-/Hintergrundfarbe gelten
für neue Tabs, Reset und den Wechsel des Konfigurationssatzes; die
Wortgrenzen gelten für das Highlighting sofort, für Filter ab dem nächsten
Start; Overwrite und der Hinweis "Logdatei nicht öffenbar" erst beim
nächsten Start. Stufe C ist ebenfalls umgesetzt: drei Seiten "Advanced: …"
(Abschnitt 11 unten), jede mit einem hervorgehobenen Warnhinweis.

Ursprünglich der erste Stand der Gruppen und Optionen für den Konfigurationsdialog aus
[14] Konfigurationsmöglichkeiten und Konfigurationsdialog.md. Quelle der
Optionen: `docs/ToDo.md`, Abschnitt "Konfigurierbare Parameter (künftig)",
und die Konfigurationskandidaten von [14] selbst.

Nicht Teil des Dialogs (laut [14]): Highlighting-Regeln, Suchfavoriten,
Fast-Open-Gruppen.

Spalte **Stufe**:

* **A** – in [12]/[13]/[14] ausdrücklich als Option verlangt oder heute
  schon in der Registry gespeichert. Vorschlag: mit [14] umsetzen.
* **B** – sinnvolle Benutzeroption, bisher nur als Kandidat notiert.
  Vorschlag: mit [14] umsetzen, wenn der Aufwand klein ist.
* **C** – "niedrige Priorität" bzw. rein technischer Wert. Vorschlag: nicht
  mit [14], sondern später (Gruppe "Advanced").

Spalte **Wirkung**: *sofort* = beim OK/Apply in allen offenen Tabs;
*neue Tabs* = erst für danach geöffnete Dateien; *Neustart* = erst nach dem
nächsten Programmstart.

## 1. General (vorausgewählt)

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Position der Reiterleiste | Combobox | Top | Top/Bottom/Left/Right | A | sofort |
| Max. Länge des Dateinamens im Reiter | Up/Down | 30 | 20–200 | A | sofort |
| Tab per Mittelklick schließen | Checkbox | an | – | A | sofort |
| Anzahl gemerkter Dateien (Recent) | Up/Down | 15 | 0–50 | A | sofort |
| Pfadlänge im Recent-Menü, ab der gekürzt wird | Up/Down | 50 | 20–260 | A | sofort |
| Anfangsgröße der Dialoge (Highlighting, Favoriten, Sätze) | Combobox | Minimal | Minimal/Optimiert | A | nächstes Öffnen |
| Schriftgröße von Hilfe und Cheat-Sheets (`HelpZoomPercent`, [23]; Ctrl+0 im Fenster) | Up/Down | 100 % | 50–300 % | A | nächstes Öffnen |
| Cheat-Sheets "Always on top" (`CheatSheetsOnTop`, [23]; je Fenster umschaltbar) | Checkbox | aus | – | A | nächstes Öffnen |
| ESC schließt Hilfe- und Cheat-Sheet-Fenster (`HelpEscCloses`, [23]) | Checkbox | an | – | A | sofort |

## 2. Opening Files

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| "Follow Tail" im Öffnen-Dialog vorausgewählt | Checkbox | an | – | A | sofort |
| Bereits geöffnete Treffer eines Musters nachfragen | Checkbox | aus | – | A | sofort |
| Rückfrage ab mehr als n Dateien | Up/Down | 50 | 0–10000 (0 = nie) | A | sofort |

## 3. Display

Programmstandard; ein Konfigurationssatz kann Schrift, Größe, Farben und
Kodierung weiterhin selbst festlegen (Seite Display der Konfigurationssätze),
seit [24] Phase 2 auch die Sonderzeichen (`ControlChars`,
`ControlCharReplacement`, `ShowUnicodeFormatChars`, `ShowTabArrows`,
`ShowLineEnds`).

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Standardschrift | Schrift-Combobox | Cascadia Mono → Consolas → Courier New | installierte Schriften | A | Reset/neue Tabs |
| Standard-Schriftgröße | Up/Down | 10 | 4–99 pt | A | Reset/neue Tabs |
| Standard-Zeilenabstand | Up/Down | 0 | 0–20 px | A | Reset/neue Tabs |
| Textfarbe / Hintergrundfarbe | Farbauswahl | Systemfarben | – | B | sofort (wo kein Satz sie setzt) |
| Zeilenumbruch beim Öffnen (Hauptansicht) | Checkbox | aus | – | A | neue Tabs |
| Zeilenumbruch beim Öffnen (Trefferansicht) | Checkbox | aus | – | A | neue Tabs |
| Einzug der Folgezeilen beim Umbruch | Up/Down | 2 | 0–20 Zeichenbreiten ("W") | A | sofort |
| Tabs (`TabMode`, [24] Phase 6): bis zum nächsten Tabstopp oder feste Breite | Combobox | Tabstopps | Tabstopps / feste Breite | A | sofort (Neuumbruch) |
| Tab-Breite (`TabWidth`; Abstand der Tabstopps in Leerzeichen der Grundschrift bzw. feste Breite in Leerzeichen der Laufschrift) | Up/Down | 4 | 0–24 Leerzeichen | A | sofort |
| Darstellung von Steuerzeichen (`ControlChars`, [24]) | Combobox | Kürzel | Aus/Ersatzzeichen/Kürzel | A | sofort (wo weder Satz noch Tab abweichen) |
| Ersatzzeichen (`ControlCharReplacement`, [24]) | Textbox | `¿` | genau ein sichtbares Zeichen | A | sofort |
| Unsichtbare Unicode-Zeichen anzeigen (`ShowUnicodeFormatChars`, [24]) | Checkbox | an | – | A | sofort |
| Tabs mit Pfeil markieren (`ShowTabArrows`, [24]) | Checkbox | aus | – | A | sofort |
| Zeilenenden anzeigen (`ShowLineEnds`, [24] Phase 3; Kästchen CR/LF hinter der Zeile, nicht markierbar) | Checkbox | aus | – | A | sofort |
| Ganzzeilen-Highlighting bis zum rechten Rand | Checkbox | an | – | B | sofort |
| Ausrichtung gemischter Schriftgrößen | Combobox | gemeinsame Grundlinie | Grundlinie/zentriert | B | sofort |

## 4. Follow Tail

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Farbe "Following" | Farbauswahl | grün | – | A | sofort |
| Farbe "Paused" | Farbauswahl | bernstein | – | A | sofort |
| Hinweisleiste in der Hauptansicht | Checkbox | an | – | A | sofort |
| Markierung im Tab-Reiter | Checkbox | an | – | A | sofort |
| "Follow Filter Tail" beim Öffnen der Filteransicht | Combobox | Automatik | Automatik/an/aus | B | neue Filteransicht |

## 5. Toolbar

Eigene Seite mit den beiden Listen (Pool / gewählt), Anzeigeart je Button,
Spring/Breite für das Pfadfeld – [14] "Konfiguration der Symbolleiste".

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Inhalt und Reihenfolge der Symbolleiste | Listenpaar | wie heute ohne Schriftauswahl/-größe, Follow Tail in eigener Gruppe; seit 1.9.0 Word Wrap und Special Characters (nur Symbol) links der Schriftgröße | – | A | sofort |
| Beschriftung Kopfzeile der Filteransicht, je Button (Start, Pause, Stop, Clear, Filter Tail, Follow, Word Wrap) | 7 Comboboxen | Symbol+Text; Word Wrap nur Symbol | Symbol/Text/beides | A | sofort |
| Beschriftung Eingabebereich der Filteransicht | Combobox | nur Symbol | Symbol/Text/beides | A | sofort |

## 6. Filter

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Größe des Suchverlaufs (Filter) | Up/Down | 50 | 0–500 | A | sofort |
| Kontextzeilen beim Mitführen der Hauptansicht | Up/Down | 3 | 0–20 | A | sofort |
| Eingeklappt: Kopfzeile bleibt sichtbar | Checkbox | an | – | B | sofort |
| Pausiert und Eingabe geändert: "Neu starten" hervorheben statt "Fortsetzen" sperren | Checkbox | aus | – | B | sofort |
| Höchstgröße der Trefferliste | Up/Down | 8 MiB | 1–256 MiB | B | neue Filterläufe |
| Scoped group: max. Zeilen je offener Gruppe (`ScopedMaxLines`; Vorgabe, je Gruppe überschreibbar, [20]) | Up/Down | 1000 | 1–10.000.000 | B | neue Filterläufe |
| Scoped group: max. offene Gruppen (`ScopedMaxOpenGroups`, [20]) | Up/Down | 20 | 1–1000 | B | neue Filterläufe |
| Scoped group: Toast bei zwangsweise geschlossenen Gruppen (`ScopedAbortToast`, [20]) | Checkbox | an | – | B | sofort |

## 7. Highlighting & Search

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Größe des Highlighting-Verlaufs | Up/Down | 50 | 0–500 | A | sofort |
| Wort-Trennzeichen (ganzes Wort, Ctrl+Cursor) | Textbox | heutige Liste | – (Validierung: keine Steuerzeichen) | B | sofort |
| Leerraum zählt als Trenner | Checkbox | an | – | B | sofort |
| Satzzeichen zählen als Trenner | Checkbox | an | – | B | sofort |
| Steuerzeichen zählen als Trenner | Checkbox | an | – | B | sofort |

## 8. Encoding & Line Endings

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Standard-Kodierung | Kodierungs-Combobox | Auto | Auto + feste Kodierungen | A | neue Tabs (wo kein Satz sie setzt) |
| Fallback bei gescheiterter Erkennung | Combobox | Ansi | Ansi/UTF-8 | B | neue Tabs |
| Ansi-Codepage | Up/Down | 0 (System) | 0, gültige Codepages | B | neue Tabs |
| Zeilenende | Combobox | CR und LF | CR+LF/LF/CR | B | neue Tabs |

## 9. Copy

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Rückfrage beim Kopieren ab | Up/Down | 100 MB | 1–4096 MB | A | sofort |
| Höchstgröße der HTML-Fassung ("Copy with Highlighting") | Up/Down | 10 MB | 1–256 MB | A | sofort |

## 10. Diagnostic Logging

Heute in der Registry unter `Logging` (Abschnitt 10/[13]).

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Logging eingeschaltet | Checkbox | aus | – | A | Einschalten: sofort oder beim nächsten Start (Rückfrage); Ausschalten: sofort |
| Level | Combobox mit Kurzbeschreibung | INF | ERR/WRN/INF/DBG/VBS | A | sofort |
| Logdatei | Textbox + "…" + "Ordner öffnen" | heutige Vorgabe | gültiger Pfad | A | sofort |
| Generationen | Up/Down | heutige Vorgabe | 0–100 | A | sofort |
| Maximale Größe | Up/Down + Einheit | heutige Vorgabe | – | A | sofort |
| Überschreiben statt anhängen | Checkbox | heutige Vorgabe | – | A | nächster Start |
| Hinweis "Logdatei nicht öffenbar" | Combobox | Dialog | Dialog/Toast | A | sofort |
| Minidump bei Absturz | Checkbox | an | – | B | sofort |

## 11. Advanced (Stufe C, umgesetzt)

Drei Seiten am Ende der Gruppenliste, jede mit einem hervorgehobenen
Warnhinweis (Warnsymbol, bernsteinfarben) über den Optionen. Jede Option hat
einen ausführlichen Hilfetext (Wirkung, Folgen von Erhöhen/Senken, wann eine
Änderung sinnvoll ist, ab wann sie gilt).

### Advanced: Buffers

| Option (Schlüssel) | Standard | Bereich | Wirkung |
|---|---|---|---|
| Follow window (`FollowWindowKiB`) | 1024 KiB | 64–65536 | neue Tabs |
| Lines kept while following (`FollowLinesBudgetKiB`) | 4096 KiB | 256–262144 | sofort |
| Window read when scrolling or jumping (`ManualWindowKiB`) | 1024 KiB | 64–65536 | sofort (nächstes Fenster) |
| Reload distance to the window edge (`ManualReloadMarginKiB`) | 100 KiB | 4–16384, höchstens ¼ Fenster | sofort |
| Attempts to find a line break (`ManualMaxEmptyReloads`) | 5 | 1–100 | sofort |
| Maximum length of one line (`MaxLineMiB`) | 8 MiB | 1–256 | neue Tabs |
| Hits loaded at once in the hit view (`FilterViewWindowHits`) | 600 | 100–100000 | sofort (nächstes Laden) |
| Text loaded at once in the hit view (`FilterViewTextBudgetKiB`) | 2048 KiB | 256–262144 | sofort (nächstes Laden) |
| Reload distance in the hit view (`FilterViewReloadMarginRows`) | 100 Zeilen | 10–10000, höchstens ¼ Treffer | sofort |

### Advanced: Timing & Activity

| Option (Schlüssel) | Standard | Bereich | Wirkung |
|---|---|---|---|
| Poll interval (`PollIntervalMs`) | 100 ms | 10–10000 | neue Tabs |
| Checks before a file counts as deleted (`DeletedDebounceCycles`) | 3 | 1–100 | neue Tabs |
| Refresh interval of the tab indicators (`IndicatorRefreshMs`) | 500 ms | 100–5000 | sofort |
| Display time of notices (`ToastVisibleMs`) | 6000 ms | 1000–60000 | nächster Hinweis |
| Scroll step when selecting beyond the edge (`SelectionDragScrollMs`) | 60 ms | 10–1000 | sofort |
| Scroll step when dragging a tab (`TabDragScrollMs`) | 150 ms | 10–1000 | sofort |
| Time for Esc twice (`DoubleEscapeMs`) | 1000 ms | 200–5000 | sofort |
| Time for Esc three times (`TripleEscapeMs`) | 1500 ms | 200–5000 | sofort |
| Time span of the activity indicators (`ActivityWindowMs`) | 3000 ms | 500–60000 | sofort |
| Idle time until gray (`ActivityIdleMs`) | 10000 ms | 1000–600000 | sofort |
| Tab activity, levels 1–4 (`ActivityLevel1`–`4`) | 10/20/50/100 Zeilen/s | 1–10000000, sortiert | sofort |
| Filter activity, levels 1–4 (`FilterActivityLevel1`–`4`) | 10/20/50/100 Treffer/s | 1–10000000, sortiert | sofort |

### Advanced: Colors & Markers

| Option (Schlüssel) | Standard | Bereich | Wirkung |
|---|---|---|---|
| Bar: background (`GutterColor`) | #606060 | – | sofort |
| Bar: dividing line (`GutterLineColor`) | #000000 | – | sofort |
| Marker: border (`MarkerBorderColor`) | #000000 | – | sofort |
| Marker: fill (`MarkerFillColor`; [20]: nur Zeilen ohne Treffer in der Hauptansicht) | #D3D3D3 | – | sofort |
| Gutter: width (`GutterWidthPx`; [20]: Platz für eine Ziffer + 3 px je Seite) | 17 px (bis [20]: 12) | 4–48 | sofort (Neuumbruch) |
| Gutter: symbol height (`MarkerDiameterPx`; [20]: Höhe der Treffersymbole) | 11 px (bis [20]: 6) | 2–48, beim Zeichnen höchstens die Gutterbreite | sofort |
| Gutter: line start marker size (`LineMarkerDiameterPx`, [20]: reiner Zeilenanfangskreis der Hauptansicht) | 6 px | 2–48, beim Zeichnen höchstens die Gutterbreite | sofort |
| Gutter: hit / trigger / terminator symbol (`HitSymbolColor`, `TriggerSymbolColor`, `TerminatorSymbolColor`, [20]) | #4080E0 / #28AA46 / #DC3232 | – | sofort |
| Space between bar and text (`TextPaddingPx`) | 3 px | 0–20 | sofort (Neuumbruch) |
| Font size in abbreviation boxes (`ControlBoxFontPercent`, [24]) | 75 % | 50–100 % | sofort (Neuumbruch) |
| Abbreviation box color / text color (`ControlBoxBackground`, `ControlBoxForeground`, [24]) | leer = invertiert (Text-/Hintergrundfarbe des Laufs) | – | sofort |
| Tab arrow color (`TabArrowColor`, [24]) | #FF8C00 | – | sofort |
| Hit view: notice lines (`HitMarkerColor`) | #808080 | – | nächstes Laden |
| References: symbol colors (`ReferenceSymbolColor`, `ReferencedSymbolColor`) | #195ABE / #A51E8C | – | nächstes Öffnen eines Editierdialogs |
| References: tints (`ReferenceTint`, `ReferencedTint`) | #DDECFF / #FAE2F6 | – | nächstes Öffnen eines Editierdialogs |
