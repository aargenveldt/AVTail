# AVTail – Gruppen des Konfigurationsdialogs ([14])

**Stand 2026-11-28:** Stufe A und B sind umgesetzt (`docs/Decisions.md`
#45; die Optionen selbst stehen in `src/AVTail/SettingsCatalog.cpp`).
Abweichungen von der Spalte "Wirkung" unten: Text-/Hintergrundfarbe gelten
für neue Tabs, Reset und den Wechsel des Konfigurationssatzes; die
Wortgrenzen gelten für das Highlighting sofort, für Filter ab dem nächsten
Start; Overwrite und der Hinweis "Logdatei nicht öffenbar" erst beim
nächsten Start. Stufe C (Gruppe "Advanced") ist offen.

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

## 2. Opening Files

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| "Follow Tail" im Öffnen-Dialog vorausgewählt | Checkbox | an | – | A | sofort |
| Bereits geöffnete Treffer eines Musters nachfragen | Checkbox | aus | – | A | sofort |
| Rückfrage ab mehr als n Dateien | Up/Down | 50 | 0–10000 (0 = nie) | A | sofort |

## 3. Display

Programmstandard; ein Konfigurationssatz kann Schrift, Größe, Farben und
Kodierung weiterhin selbst festlegen (Seite Display der Konfigurationssätze).

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Standardschrift | Schrift-Combobox | Cascadia Mono → Consolas → Courier New | installierte Schriften | A | Reset/neue Tabs |
| Standard-Schriftgröße | Up/Down | 10 | 4–99 pt | A | Reset/neue Tabs |
| Standard-Zeilenabstand | Up/Down | 0 | 0–20 px | A | Reset/neue Tabs |
| Textfarbe / Hintergrundfarbe | Farbauswahl | Systemfarben | – | B | sofort (wo kein Satz sie setzt) |
| Zeilenumbruch beim Öffnen (Hauptansicht) | Checkbox | aus | – | A | neue Tabs |
| Zeilenumbruch beim Öffnen (Trefferansicht) | Checkbox | aus | – | A | neue Tabs |
| Einzug der Folgezeilen beim Umbruch | Up/Down | 2 | 0–20 Zeichenbreiten ("W") | A | sofort |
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
| Inhalt und Reihenfolge der Symbolleiste | Listenpaar | wie heute ohne Schriftauswahl/-größe, Follow Tail in eigener Gruppe | – | A | sofort |
| Beschriftung Kopfzeile der Filteransicht | Combobox | Symbol+Text | Symbol/Text/beides | A | sofort |
| Beschriftung Eingabebereich der Filteransicht | Combobox | nur Symbol | Symbol/Text/beides | A | sofort |

## 6. Filter

| Option | Control | Standard | Bereich | Stufe | Wirkung |
|---|---|---|---|---|---|
| Größe des Suchverlaufs (Filter) | Up/Down | 50 | 0–500 | A | sofort |
| Kontextzeilen beim Mitführen der Hauptansicht | Up/Down | 3 | 0–20 | A | sofort |
| Eingeklappt: Kopfzeile bleibt sichtbar | Checkbox | an | – | B | sofort |
| Pausiert und Eingabe geändert: "Neu starten" hervorheben statt "Fortsetzen" sperren | Checkbox | aus | – | B | sofort |
| Höchstgröße der Trefferliste | Up/Down | 8 MiB | 1–256 MiB | B | neue Filterläufe |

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

## 11. Advanced (Stufe C, später)

Puffergrößen (manuelles Fenster, Follow-Fenster, Zeilenbudget, Höchstlänge
einer Zeile), Polling-Takt, Debounce "Datei gelöscht", Trefferansicht
(Fenster, Nachladegrenze), Takte (Reiter, Toast, Autoscroll, ESC-Fenster),
Aktivitätsanzeige-Grenzwerte, Farben von Leiste/Markern/Referenzen.
