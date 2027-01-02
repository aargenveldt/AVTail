# AVTail – ToDo

Sammelstelle für zurückgestellte Arbeiten, die nicht bereits als "Noch
offen"-Punkt bei der jeweiligen Entscheidung in `docs/Decisions.md`
mitgeführt werden (dort steht das *Warum* zu einer bereits getroffenen
Entscheidung; hier stehen Punkte, die noch keine eigene Entscheidung
brauchten, aber nicht vergessen werden sollen).

## Konfigurierbare Parameter (künftig)

**Prozessregel:** Ab sofort wird dieser Abschnitt ergänzt, sobald in einem
Prompt auf eine mögliche künftige Konfigurationsoption verwiesen wird – auch
wenn deren Umsetzung selbst (noch) nicht ansteht. Ziel: eine einzige,
vollständige Stelle, an der spätestens beim Bau einer echten
Konfigurationsschicht (Kommandozeile/Konfigurationsdatei/GUI-Dialog)
nachgeschaut werden kann, statt verstreute Hinweise in `docs/Decisions.md`
und alten Prompts erneut zusammensuchen zu müssen.

Seit [14] (`docs/Decisions.md` #45) gibt es den Konfigurationsdialog
(Tools → Options, `src/AVTail/SettingsCatalog.cpp`). Was er abdeckt, ist
unten mit *Umgesetzt mit [14]* und dem Namen der Option markiert; die
Fundstelle im Text beschreibt dann den Stand davor. Alle übrigen Werte sind
weiterhin feste Konstanten im Code – die technischen davon sind für die
Gruppe "Advanced" (Stufe C, `docs/Konfigurationsgruppen.md`) vorgesehen.

### Puffer-/Fenstergrößen und Zeittakte

- *Umgesetzt mit [14] (Advanced): `ManualWindowKiB`.* **Manueller Anzeigepuffer – Fenstergröße:**
  `ManualWindowPlanner::Config::windowSize` (Standard 1 MiB), Abschnitt 15.
- *Umgesetzt mit [14] (Advanced): `ManualReloadMarginKiB` (höchstens ein Viertel des Fensters).* **Manueller Anzeigepuffer – Reload-Triggergrenze (Sicherheitsabstand):**
  `ManualWindowPlanner::Config::reloadMarginBytes` (Standard 100 KB),
  Abschnitt 15. Perspektivisch evtl. zusätzlich/alternativ als
  Bildschirmseiten-Vielfaches statt fixer Byte-Zahl (siehe Abschnitt 15,
  "Verworfene Alternative").
- *Umgesetzt mit [14] (Advanced): `FollowWindowKiB`.* **Follow-Fenster (Rohbytes) beim `FileWatchHandler`:**
  Konstruktorparameter `followWindowSize` von `FileWatchHandler`/
  `FileViewManager` (Standard 1 MiB), Abschnitt 11. Aktuell nirgends
  überschrieben (`FileTab::Open()` nutzt den Default).
- *Umgesetzt mit [14] (Advanced): `FollowLinesBudgetKiB`.* **Follow-Zeilenpuffer-Budget bei `TextViewControl`:** eigenständig von
  obigem – begrenzt, wie viel *dekodierten* Zeileninhalt
  `TextViewControl::followLines_` vorhält, unabhängig von der
  Rohbyte-Fenstergröße des `FileWatchHandler`. Aktuell
  `kFollowLinesBudgetBytes` (4 MiB, Rohbyte-*Spanne* der Zeilen, nicht
  dekodierte Größe) in `src/AVTail/TextViewControl.cpp`, Abschnitt 15. Siehe
  Abschnitt 16 (Speicherbedarf) zum Zusammenhang mit dem tatsächlichen
  Speicherverbrauch.
- *Umgesetzt mit [14] (Advanced): `PollIntervalMs`.* **Zykluszeit für Datei-Änderungs-Polling:** Konstruktorparameter
  `pollInterval` von `FileWatchHandler`/`FileViewManager` (Standard 100 ms),
  Abschnitt 11.
- *Umgesetzt mit [14] (Advanced): `DeletedDebounceCycles`.* **Debounce-Schwelle "Datei gelöscht":** `kConsecutiveErrorsBeforeDeletedEvent`
  (Standard 3 Zyklen, `src/Common/FileWatchHandler.cpp`), Abschnitt 11 –
  niedrige Priorität, aber am selben Zeittakt hängend wie die Polling-Zykluszeit.
- *Umgesetzt mit [14] (Advanced): `MaxLineMiB`.* **Follow-Modus – harte Obergrenze für eine unterminierte Zeile:**
  `StreamingTextDecoder::kDefaultMaxLineBytes`/Konstruktorparameter
  `maxLineBytes` (Standard 8 MiB, durchgereicht über
  `FileViewManager`s Konstruktorparameter gleichen Namens), Abschnitt 17.
- *Umgesetzt mit [14] (Advanced): `ManualMaxEmptyReloads`.* **Manueller Modus – Obergrenze für aufeinanderfolgende erfolglose
  Nachlade-Versuche:** `ManualWindowPlanner::Config::maxConsecutiveEmptyReloads`
  (Standard 5), Abschnitt 17.

### Robustheit bei extrem langen Zeilen (Grenzfall) – umgesetzt, siehe Abschnitt 17

Die beiden am 2026-09-20 diskutierten Stabilitätsmaßnahmen (Maßnahme 2:
Obergrenze für erfolglose manuelle Nachladeversuche; Maßnahme 3: harte
Speichergrenze für eine nie terminierende Zeile im Follow-Modus) sind
implementiert – siehe Abschnitt 17 für Design, Verifikation (inkl. eines
end-to-end-Tests mit einer live von 30 MB auf 150 MB wachsenden
Einzeilendatei, Prozessspeicher nachweislich konstant) und die beiden neuen
Konfigurationsparameter (oben in "Puffer-/Fenstergrößen und Zeittakte"
bereits eingetragen).

**Weiterhin offen (siehe Abschnitt 17 "Noch offen"):**
- **Echte Statuszeile/UI-Anzeige** für die beiden neuen Diagnosewerte
  (`LineChangeEvent::followLineLengthCapped`/`maxObservedLineBytes`,
  `TextViewControl::ManualStallStatusChangedCallback`) – die Infrastruktur
  (Event, aktueller Wert, Änderungserkennung) steht bereits bis `FileTab`
  (seit Abschnitt 24, vorher `main.cpp`), dort aber bewusst nur als
  Meldung im Diagnose-Log verdrahtet (Abschnitt 10), noch ohne sichtbare
  GUI-Anzeige (eine Statuszeile gibt es auch nach GUI-Phase 1 nicht).
- Adaptive Fenstervergrößerung (Maßnahme 1 aus der ursprünglichen
  Diskussion) wurde nicht umgesetzt – bewusst zurückgestellt, da Maßnahme 2
  allein bereits die geforderte Konsistenz/Speichersicherheit liefert; bei
  Bedarf später nachrüstbar, ohne die jetzige Lösung zu verwerfen.

### Ausgabeformat/Darstellung

- *Umgesetzt mit [14]: `FontFace`.* **Standardschrift:** aktuell feste Fallback-Kette Cascadia Mono → Consolas →
  Courier New (`kFontFallbackChain`/`TextViewBase::DefaultFontFace()` in
  `src/AVTail/TextViewBase.cpp`), Abschnitt 13. Seit GUI-Phase 4 (Abschnitt
  27) je Tab über die Symbolleiste änderbar; [12] sieht ausdrücklich eine
  vom Benutzer in der Konfiguration vorgegebene Standardschrift vor (sie
  steht dann zuoberst in der Schriftliste und gilt für Reset/neue Tabs).
- *Umgesetzt mit [14]: `FontSize`.* **Standard-Schriftgröße:** `TextViewBase::kDefaultFontPointSize` (10 pt),
  gleiche Datei – je Tab über die Symbolleiste änderbar (4..99).
- *Umgesetzt mit [14]: `LineSpacing`.* **Standard-Zeilenabstand:** 0 zusätzliche Pixel (Reset/neue Tabs),
  Abschnitt 27.
- **Schriftschnitt/Auszeichnung** (fett, kursiv, unterstrichen,
  durchgestrichen, doppelt durchgestrichen, gesperrt): je Highlighting-Regel
  bereits unterstützt (Abschnitt 18) - nur die Standardschrift der Zeile
  selbst (ohne jede Regel) kennt weiterhin keine Auszeichnung.
- **Zeilenabstand:** aktuell reine Font-Metrik ohne Zusatzabstand
  (`lineHeightPx_ = tmHeight + tmExternalLeading`), kein eigener
  konfigurierbarer Wert. Die Zeilen*höhe* selbst ist seit Abschnitt 18 pro
  Zeile variabel (an den tatsächlichen Bedarf angepasst), das ist davon
  unabhängig.
- *Umgesetzt mit [14]: `TextColor`/`BackgroundColor` (leer = Windows-Fensterfarben).* **Text-/Hintergrundfarbe:** `kTextColor`/`kBackgroundColor`
  (`src/AVTail/TextViewBase.cpp`), Abschnitt 13.
- *Umgesetzt mit [14]: `WordWrap`/`FilterWordWrap`.* **Zeilenumbruch – Standardeinstellung** (GUI Phase 6, Abschnitt 29): in
  [12] als Konfigurationsoption verlangt; heute startet jeder Tab ohne
  Umbruch (Default von `TextViewBase::wordWrap_`), für Haupt- und
  Trefferansicht. Umschalten je Tab über Symbolleiste/Menü.
- *Umgesetzt mit [14]: `WrapIndent`.* **Einzug der Folgezeilen beim Umbruch:** 2× die Breite von "W" der
  eingestellten Schrift (`wrapIndentPx_`, `TextViewBase::EnsureFont()`),
  laut [12] konfigurierbar, ≥ 0.
- *Umgesetzt (1.2.0): `TabWidth`.* **Breite eines Tab-Zeichens:** GDI zeichnete Tabs ohne Breite;
  jetzt wie n Leerzeichen der Schrift des jeweiligen Laufs (0–24, Standard 4), feste Breite ohne
  Tabstopps (`TabbedTextOut()`/`TabbedTextWidth()` in `src/AVTail/TextViewBase.cpp`). *Umgesetzt
  (1.8.0, [24] Phase 6): echte Tabstopps als Standard, Option `TabMode`.*
- *Umgesetzt mit [14] (Advanced): `GutterColor`, `GutterLineColor`, `MarkerBorderColor`, `MarkerFillColor`, `GutterWidthPx`, `MarkerDiameterPx`, `TextPaddingPx` (die Trennlinie bleibt 1 px).* **Linke Leiste mit Zeilenanfangs-Markierung** (Abschnitt 29), laut [12]
  später konfigurierbar, alle in `src/AVTail/TextViewBase.cpp`: Farben
  (`kGutterColor` RGB 96/96/96, `kGutterLineColor`, `kMarkerBorderColor`,
  `kMarkerFillColor`), Breite der Leiste `kGutterWidthPx` (12 px ohne
  Trennlinie), Kreisdurchmesser `kMarkerDiameterPx` (6 px), Abstand zum Text
  `kTextPaddingPx` (3 px, ≥ 0). Die Füllfarbe soll später weitere Zustände
  der Zeile anzeigen ([12]).
- Weitere, geringer priorisierte Kandidaten aus derselben Schicht: horizontale
  Bildlauf-Schrittweite (aktuell eine Zeichenbreite), Bild-Hoch/-Runter-
  Überlappung (aktuell fix eine Zeile lt. Spezifikation) – beide in
  `TextViewBase` (gilt damit für Haupt- und Trefferansicht), Abschnitt 13.

### Verhalten

- *Umgesetzt mit [17] (Decisions §48).* **Zweite Ansicht:**
  `AutoHideEmptyView` – leere Ansicht automatisch ausblenden (Standard aus:
  leere Ansicht bleibt mit Infotext stehen); `FocusFrameColor` – Farbe des
  Rahmens der fokussierten Ansicht (Standard `#0078D7`, bei hohem Kontrast
  die Systemfarbe); Fast Open: Zielansicht je Eintrag (Standard erste).
- **Zweite Ansicht – feste Werte** ([17], §48), niedrige Priorität:
  Breite des Trenners `kViewSplitterPx` (6 px), Mindestbreite je Ansicht
  `kMinViewPx` (150 px), Rahmenbreite `kViewFramePx` (2 px), Lücke zwischen
  den Hälften der gemeinsamen senkrechten Reiterleiste `kSharedStripGapPx`
  (12 px) mit Balken `kSharedStripBarPx` (4 px) – alle in `MainWindow.cpp`,
  bei 96 dpi; Startverhältnis 50 %. Deckkraft des Geisterbilds beim Ziehen
  `kGhostAlpha` (190 von 255, `TabStrip.cpp`).
- **Sitzung speichern/wiederherstellen** (zurückgestellt): offene Tabs je
  Ansicht, Position des Ansichtstrenners, ggf. Fensterposition.

- **Automatikmodus – (De-)Aktivierungs-Policy:** aktuell nur die beiden
  Standard-Policies aus der Spezifikation fest verdrahtet (Scrollen weg vom
  Ende verlässt den Automodus; Erreichen des Endes reaktiviert ihn) – die
  jeweilige Nicht-Standard-Alternative ("Automodus nur manuell
  (de-)aktivieren" / "Automodus halten, auch bei manuellem Scrollen") ist
  nicht umgesetzt. Siehe Abschnitt 13 ("Noch offen") und Abschnitt 15
  (`ScrollVerticalTo()`/`ResumeFollowing()`).
- *Umgesetzt mit [14]: `LineEnding`.* **Zeilenende-Modus:** aktuell fest `LineEndingMode::CrAndLf` in
  `FileTab::Open()` (`src/AVTail/FileTab.cpp`, bis Abschnitt 24 in
  `main.cpp`) verdrahtet, obwohl `FileViewManager` `Lf`/`Cr` bereits
  unterstützt, Abschnitt 12/14.
- *Umgesetzt mit [14]: `DefaultEncoding`/`FallbackEncoding`/`AnsiCodePage`.* **Kodierung:** Auto-Erkennung vs. feste Kodierung
  (`EncodingConfig::mode`), Fallback-Kodierung bei fehlgeschlagener
  Heuristik (`EncodingConfig::fallbackEncoding`, Standard Ansi), Ansi-Code-Page
  (`EncodingConfig::ansiCodePage`, Standard 0 = Systemvorgabe) – Bausteine
  (`FileViewManager::SetEncodingOverride()`/`SetEncodingAuto()`) existieren
  bereits, nur keine CLI-/Konfigurationsanbindung. Abschnitt 12/14.

### Hervorhebung/Suche

- **Fundstellen-/Muster-basiertes Einfärben** einzelner Zeilen oder
  Zeilenteile anhand von Suchtexten/-mustern (Farbe, ggf. Auszeichnung) –
  umgesetzt als eigenständige Engine (`avtail::CompiledHighlightRules`,
  Match-/Prioritäts-/Layering-Logik) plus `TextViewControl`-Rendering
  inkl. variabler Zeilenhöhe, siehe Abschnitt 18. Seit GUI-Phase 10
  (Abschnitt 34) über den Highlighting-Dialog bearbeitbar, gespeichert
  unter `HighlightRules\[default]` in der Registry; offen bleibt der
  folgende Punkt:
- **Zurückgestellt (bewusst, Text-Highlighting-Session):** die zentrale
  Pool-/Verwaltungsstruktur für Regeln – globaler Regel-Pool plus
  dateispezifische Verweislisten darauf, adressiert über
  Dateinamen-Masken/-Muster ([10] AVTail - Text Highlighting.md, Abschnitt
  "Ansatz") – sowie jegliche Persistenz/GUI dafür. Die Engine (Abschnitt 18)
  nimmt nur ein bereits fertig zusammengestelltes, geordnetes Regel-Array
  pro Datei entgegen; wie dieses Array aus einem Pool plus Verweisen
  entsteht und aktuell gehalten wird (siehe dortiger Hinweis "muss
  aktualisiert werden, wenn das Highlighting rekonfiguriert wird"), ist ein
  eigenständiger, späterer Schritt.
- *Umgesetzt mit [14]: die Wortgrenzen `WordSeparators`/`SeparatorWhitespace`/`SeparatorPunctuation`/`SeparatorControl` (die Regel-Schalter sind Sache des Highlighting-Dialogs).* **Konfigurationskandidaten aus der Engine selbst** (aktuell nur als
  Programmcode in `main.cpp`/`Highlighting.h`-Defaults gesetzt, Abschnitt
  18): Standard-Trennzeichenliste sowie die drei Zeichenklassen-Schalter
  (`WordBoundaryConfig::separatorChars`/`includeWhitespaceClass`/
  `includePunctuationClass`/`includeControlClass`); je Regel
  `caseInsensitive`/`wholeWord`/`invert`/`highlightAlways`
  (`HighlightRule`) sowie die eigentlichen Muster/Stile selbst (das ist
  letztlich identisch mit "das Regelwerk konfigurierbar machen" oben).
- *Umgesetzt mit [14]: `VerticalAlignment`.* **Grundlinie vs. vertikal zentriert** ([10], Abschnitt "Optionen für das
  Highlighting") – Rendering-seitig umgesetzt (`TextViewBase::
  VerticalAlignment`, Standard `SharedBaseline`; `Centered` per trivialem
  Ansatz ohne Grundlinien-Ausgleich, siehe Abschnitt 18 "Zweiter
  Ausrichtungsmodus"). Noch offen: die eigentliche Konfigurationsanbindung
  – `SetVerticalAlignment()` hat bisher keinen Aufrufer außer dem
  Default-Konstruktorwert, da es weder CLI/Konfigurationsdatei noch eine
  GUI-Option dafür gibt.
- *Umgesetzt mit [14]: `WholeLineToEdge`.* **Ganzzeilen-Highlighting bis zum rechten Rand oder bis zum Textende**
  (Wunsch des Projektverantwortlichen, 2026-11-21):
  `kWholeLineHighlightToRightEdge` (`src/AVTail/TextViewBase.cpp`,
  Standard `true`). `true`: der Hintergrund der gewinnenden G-Regel
  (`StyledLine::lineBackground`) füllt auch die Fläche hinter dem Text –
  ohne Zeilenumbruch bis zum Ende der längsten Zeile (`maxLineWidthPx_`),
  mit Umbruch jede Teilzeile bis zum Rand der Ansicht. `false`: das
  Highlighting endet mit dem Text der Zeile (Verhalten bis 2026-11).
  Gilt für Haupt- und Trefferansicht gleich (Abschnitt 38).

### Zeilen-Filterung

- *Umgesetzt mit [14]: `FilterMaxResultsMiB` (je Filterstart).* **Maximalgröße der Ergebnisliste:** `FilterResultStore::Config::maxBytes`
  (Standard 8 MiB ≙ 524288 Treffer à 16 Bytes, [11]), Abschnitt 20. Im
  Modus CF+T dauerhaft eine Page mehr erlaubt.
- **Page-Größe der Ergebnisliste:** `FilterResultStore::Config::pageBytes`
  (Standard 100 KiB ≙ 6400 Treffer, [11]), Abschnitt 20. Beide Werte
  werden aktuell nur über den Konstruktor von `LineFilterEngine`
  durchgereicht, `FileTab::Open()` nutzt die Defaults.
- **Blockgröße des CF-Durchlaufs:** `LineFilterEngine::kCurrentFileChunkBytes`
  (1 MiB), Abschnitt 20 – niedrige Priorität.
- **Event-Takt der Filterung:** `LineFilterEngine::kEventInterval` (100 ms,
  Fortschritt/Treffer gebündelt), Abschnitt 20 – niedrige Priorität.
- **Thread-Priorität des CF-Durchlaufs:** fest `THREAD_PRIORITY_BELOW_NORMAL`
  (`LineFilterEngine::WorkerMain()`), Abschnitt 20 – niedrige Priorität.
- **Filterausdrücke selbst:** seit GUI-Phase 9 (Abschnitt 33) über die
  Eingabezeile der Filteransicht; Verlauf und Favoriten liegen in der
  Registry (siehe "Filteransicht" unten). Die feste Beispielliste
  (`BuildExampleFilters()`) und die Provisoriums-Tasten F5–F9 sind
  entfallen. Die Wortgrenzen der Filterung kommen seit [14] aus denselben
  Optionen wie die des Highlightings (je Filterstart).
- *Umgesetzt mit [14] (Advanced): `FilterViewWindowHits`, `FilterViewTextBudgetKiB`, `FilterViewReloadMarginRows`.* **Trefferansicht – Fenstergröße/Nachladegrenze:**
  `FilterResultView::kWindowHits` (600 Einträge),
  `kWindowTextBudgetBytes` (2 MiB Rohtext), `kReloadMarginRows`
  (100 Zeilen), Abschnitt 23.
- **Trefferansicht – Lesebündelung:** `FilterLineReader::kMaxGapBytes`
  (4 KiB) und `kMaxRunBytes` (1 MiB), Abschnitt 23 – niedrige Priorität.
- **Trefferansicht – Layout:** Startaufteilung Haupt-/Trefferansicht
  (60/40, `FileTab::ShowFilterView()`), Trennerbreite `kSplitterPx`
  (6 px), Mindesthöhe je Bereich `kMinPanePx` (60 px), Abschnitt 23/24.
  Perspektivisch auch: zuletzt benutzte Aufteilung merken.
- *Diskutiert 2026-11-28, noch nicht umgesetzt.* **Trefferansicht –
  Zeilennummer und Zeitstempel:** Spalten optional ein-/ausblendbar;
  Zeitformat der Erkennungszeit (T-Treffer). **Zähldurchlauf** (nur
  Zeilenenden zählen, ohne Filtern) zur Bestimmung der absoluten
  Zeilennummer im T-Modus bzw. nach abgebrochenem CF – ein/aus; die
  Standardeinstellung wird nach einer Performance-Messung festgelegt.
  Zerteilte überlange Zeilen zählen als mehrere Zeilen. Kopieren: sichtbare
  Spalten (TAB-getrennt) oder Option „Nur Zeilentext kopieren“.
  Spaltenbreiten (größenänderbar; merken?).
- *Diskutiert 2026-11-28, offen.* **Trefferansicht – Regex-Gruppen als
  Spalten:** Ein/aus, Umfang (nur Hauptausdruck bzw. alle Ausdrücke),
  Höchstzahl der Gruppenspalten (konfigurierbar, Standard 6). Entschieden: Gruppen vor dem Fundtext;
  Kontextmenü am Spaltenkopf (optionale Spalten, Toggle „Nur Fundtext“,
  auch per Taste). Nummer des treffenden Ausdrucks im Gutter der
  Filteransicht statt des Kreises (bei nur einem Ausdruck bleibt der
  Kreis). Später: Gutter der Hauptansicht markiert Zeilen mit Filtertreffer.

- *Umgesetzt mit [14] (Advanced): `HitMarkerColor` (nur die Farbe; die Zeichen bleiben fest).* **Trefferansicht – Marker-Zeichen/-Farbe:** `kMarkerEvicted`/
  `kMarkerMissing`/`kMarkerGap` (↑/↓/…, je 20) und `kMarkerColor` (grau),
  `FilterResultView`, Abschnitt 23 – niedrige Priorität.

### Oberfläche (GUI Phase 1, Abschnitt 24)

Alle Werte aus [12] GUI (in Phasen).md, Phase 1, dort ausdrücklich als
Konfigurationseinstellung genannt (sofern nicht anders vermerkt):

- *Umgesetzt mit [14]: `FollowTailOnOpen` (gilt jetzt auch für die Kommandozeile).* **"Follow Tail" vorausgewählt im Öffnen-Dialog:** `kDefaultFollowTail`
  (Standard `true`, `src/AVTail/MainWindow.cpp`). Gilt auch für Dateien aus
  der Recent-Liste; Dateien von der Kommandozeile starten immer im
  Tail-Modus.
- *Umgesetzt mit [14]: `RecentFilesCount`.* **Anzahl gemerkter Dateien (Recent-Liste, n):** `kRecentFilesCapacity`
  (Standard 15, `MainWindow.cpp`).
- *Umgesetzt mit [14]: `RecentPathMaxChars`.* **Pfadlänge im Recent-Menü, ab der gekürzt wird (x):**
  `kRecentPathMaxChars` (Standard 50, `MainWindow.cpp`); Kürzungsregeln in
  `AbbreviatePath()` (`src/Common/DisplayText.cpp`).
- **Speicherort der Recent-Liste:** heute fest die Registry,
  `HKCU\Software\Aargenveldt\AVTail\RecentFiles`
  (`src/AVTail/RecentFilesRegistry.cpp`). HKCU statt des in [12] genannten
  HKLM – Begründung siehe Abschnitt 24.
- **Recent-Liste – Existenzprüfung von Netzwerkpfaden:** UNC-Pfade und
  verbundene Netzlaufwerke werden heute nicht geprüft und immer angezeigt
  (`IsRecentFileAvailable()`, `MainWindow.cpp`) – als erster Ansatz
  abgestimmt; denkbar wäre eine Prüfung mit Zeitlimit im Hintergrund.
  (Kein [12]-Konfigurationswert, eher Verhaltenspunkt.)
- *Umgesetzt mit [14]: `TabNameMaxChars`.* **Maximale Länge des Dateinamens auf dem Tab-Reiter (n):**
  `kTabNameMaxChars` (Standard 30, Minimum 20 – erzwungen in
  `AbbreviateFileName()`), `MainWindow.cpp`.
- *Umgesetzt mit [14] (Advanced): `ActivityLevel1`–`4`.* **Aktivitätsanzeige – Grenzwerte:** `ActivityMeter::Config::thresholds`
  (Standard 10/20/50/100 Zeilen/s, `src/Common/ActivityMeter.h`).
- *Umgesetzt mit [14] (Advanced): `ActivityWindowMs`, `ActivityIdleMs` (für Reiter und Filteransicht).* **Aktivitätsanzeige – Zeitfenster für den Durchsatz und Idle-Grenze:**
  `ActivityMeter::Config::windowMs` (3 s) und `idleMs` (10 s) – in [12]
  als feste Werte genannt, technisch aber bereits konfigurierbar.
  Niedrige Priorität.
- *Umgesetzt mit [14] (Advanced): `IndicatorRefreshMs`.* **Aktualisierungstakt der Reiter-Anzeigen:** `kIndicatorRefreshMs`
  (500 ms, `MainWindow.cpp`) – niedrige Priorität.
- *Umgesetzt mit [14]: `MiddleClickClosesTab`.* **Tab schließen per Mittelklick auf den Reiter – abwählbar:** heute immer
  aktiv (`TabStrip::WndProc()`, `WM_MBUTTONUP`, `src/AVTail/TabStrip.cpp`).
  Soll per Konfiguration abgeschaltet werden können (Vorgabe des
  Projektverantwortlichen); Standard: eingeschaltet.
- *Umgesetzt mit [14]: `DefaultEncoding` (der Eintrag "Default" in der Kodierungsliste der Symbolleiste bleibt offen).* **Standard-Kodierung ("Default" in der Kodierungsliste):** [12] Phase 4
  sieht einen Eintrag "Default" vor = die vom Benutzer konfigurierte
  Standard-Kodierung; er entfällt, solange diese "Auto" ist – und das ist
  ohne Konfigurationsschicht immer so (`EncodingChoice`,
  `src/Common/EncodingChoice.h`, Abschnitt 27). Zusammen mit dem
  Kodierungs-Punkt unter "Verhalten" umzusetzen.
- **Sprache der Oberfläche:** soll später auswählbar werden
  ([12]-Rückfrage 4). Heute nur Englisch, alle sichtbaren Texte in der
  `STRINGTABLE`/den Menü- und Dialogvorlagen von `resources/AVTail.rc`
  (LANG_NEUTRAL = Fallback für unbekannte Sprachen). Siehe Abschnitt 24
  zu den Texten, die Windows selbst in der Systemsprache liefert.
- *Umgesetzt mit [14]: `TabPosition`, das View-Menü schreibt dieselbe Einstellung; `Settings.cpp` entfällt.* **Position der Reiterleiste (GUI Phase 5, Abschnitt 28):** in [12] als
  Benutzereinstellung verlangt; heute über das Menü "View → Tab Position"
  umschaltbar und in `HKCU\Software\Aargenveldt\AVTail\Settings`, Wert
  `TabPosition` gespeichert (`src/AVTail/Settings.cpp`), Standard `Top`.
  Zieht in die Konfigurationsschicht um, sobald es sie gibt.
- **Mindestbreite der senkrechten Reiterleiste:** 12 Zeichenbreiten
  (`minVerticalWidth_`, `TabStrip::ComputeMetrics()`); die Breite folgt
  sonst dem längsten Reiter. Niedrige Priorität.
- *Umgesetzt mit [14] (Advanced): `TabDragScrollMs`.* **Autoscroll-Takt beim Ziehen eines Reiters:** `kAutoScrollMs` (150 ms,
  `src/AVTail/TabStrip.cpp`) – niedrige Priorität.
- Perspektivisch (nicht in [12]): Fenstergröße/-position und zuletzt
  geöffnete Tabs beim nächsten Start wiederherstellen – dann auch in der
  per Drag & Drop eingestellten Reihenfolge (heute nicht gespeichert,
  Abschnitt 28).

### Markieren und Kopieren (GUI Phase 7, Abschnitt 31)

- *Umgesetzt mit [14]: `CopyConfirmMB`.* **Grenze für die Rückfrage beim Kopieren:** `kCopyConfirmBytes` (100 MB,
  `src/AVTail/FileTab.cpp`) – in [12] ausdrücklich als künftige
  Konfigurationsoption genannt.
- *Umgesetzt mit [14]: `CopyHtmlMaxMB`.* **Grenze für die HTML-Fassung bei "Copy with Highlighting":**
  `kCopyHtmlMaxChars` (~10 MB Text, `src/AVTail/FileTab.cpp`) – laut [12]
  später konfigurierbar.
- *Umgesetzt mit [14] (Advanced): `SelectionDragScrollMs` (nur der Takt; Beschleunigung und Höchstwert bleiben fest).* **Automatisches Rollen beim Ziehen einer Markierung:** Takt `kDragTimerMs`
  (60 ms), Beschleunigung 1 + d + d²/4 Zeilen je Takt (d = Abstand zum Rand
  in Zeilenhöhen) und Höchstwert `kDragMaxRowsPerTick` (2000 Zeilen),
  `src/AVTail/TextViewBase.cpp` – niedrige Priorität.
- *Umgesetzt mit [14] (Advanced): `DoubleEscapeMs`.* **Zeitfenster für "2x ESC verwirft die Markierung":** `kDoubleEscapeMs`
  (1 s, `src/AVTail/TextViewBase.cpp`) – niedrige Priorität.
- *Umgesetzt mit [14]: über `WordSeparators` und die Klassen-Schalter.* **Wort-Trennzeichen im Edit-Modus (GUI Phase 8, Abschnitt 32):** kommen
  bereits aus derselben Quelle wie die Suche nach ganzem Wort in [10]
  (`WordBoundaryConfig`, heute fest mit den Standardwerten in `main.cpp`
  erzeugt) – wird diese konfigurierbar, gilt das automatisch auch für
  Ctrl+Cursor im Edit-Modus.
- **Farben der Markierung:** heute die Systemfarben (`COLOR_HIGHLIGHT`/
  `COLOR_HIGHLIGHTTEXT`); ohne Fokus `COLOR_HIGHLIGHT` zu
  `kInactiveSelectionPercent` (45 %) auf den Hintergrund gemischt, mit
  normaler Textfarbe (`src/AVTail/TextViewBase.cpp`, `docs/Decisions.md`
  #35) – ein Kandidat zusammen mit den übrigen Farben der Ansicht.

### Filteransicht (GUI Phase 9, Abschnitt 33)

- *Umgesetzt mit [14]: `FilterInputLabels` und `FilterHeaderLabels`, seit 1.9.0 je Button der Kopfzeile (`FilterButtonStart` … `FilterButtonWordWrap`).* **Beschriftung der Buttons (Symbol, Text oder beides):** je Bereich –
  Kopfzeile `kLabels` (Standard Symbol und Text wie die Symbolleiste),
  Eingabebereich `kInputLabels` (Standard nur Symbol), beide
  `src/AVTail/FilterPanel.cpp` – in [12] ausdrücklich als
  Konfigurationsoption genannt. Denkbar auch für die Symbolleiste des
  Hauptfensters (heute fest Symbol und Text bzw. nur Symbol je Button).
- **Platz von "Word Wrap" in der Kopfzeile:** heute fest rechts von "Follow"
  nach einem Trenner (`FilterPanel::Layout()`, `src/AVTail/FilterPanel.cpp`,
  `docs/Decisions.md` #55). Variante mit Reiz: rechtsbündig, nach einem
  Trenner rechts vom Dreieck zum Ein-/Ausklappen.
- **Abstand über der ersten Zeile der Trefferansicht:** `kTopPaddingPx`
  (Standard 1 Pixel, nicht DPI-skaliert; `src/AVTail/FilterResultView.h`).
- *Umgesetzt mit [14]: `CollapsedKeepsHeader`.* **Eingeklappte Darstellung:** Kopfzeile bleibt unten sichtbar oder nur
  ein Anfasser auf der Hauptansicht – `kCollapsedKeepsHeader` (Standard
  `true`, `src/AVTail/FileTab.cpp`); beide Varianten sind umgesetzt.
- *Umgesetzt mit [14]: `PausedChangeHighlightsRestart`.* **Pausiert und Eingabe geändert:** "Fortsetzen" sperren (Standard) oder
  stattdessen "Neu starten" hervorheben –
  `kChangedWhilePausedHighlightsRestart` (Standard `false`,
  `FileTab.cpp`), in [12] als alternative Option beschrieben.
- *Umgesetzt mit [14] (Advanced): `FilterActivityLevel1`–`4`.* **Aktivitätsanzeige der Filteransicht – Grenzwerte:**
  `kFilterActivityConfig` (`FileTab.cpp`, heute die Standardwerte von
  `ActivityMeter::Config`, 10/20/50/100 je s), unabhängig von denen des
  Reiters.
- *Umgesetzt mit [14]: `FilterHistorySize`.* **Größe des Verlaufs (n):** `FilterLibrary::kDefaultHistoryCapacity`
  (Standard 50, `src/AVTail/FilterLibrary.h`) – in [12] ausdrücklich als
  Konfigurationsoption genannt.
- **Speicherort von Verlauf und Favoriten:** heute die Registry,
  `HKCU\Software\Aargenveldt\AVTail\FilterHistory` (global) und
  `…\ConfigSets\<Id>\FilterFavorites` je Konfigurationssatz (Phase 13,
  Abschnitt 42; `src/AVTail/FilterLibraryRegistry.cpp`).
- **Schrift der Eingabezeile:** heute die Monospace-Standardschrift der
  Ansichten (`filterInputFont_`, `MainWindow.cpp`), Größe der
  Oberflächenschrift.
- *Umgesetzt mit [14] (Advanced): `TripleEscapeMs`.* **Zeitfenster für 3x ESC in der Eingabezeile:** `kTripleEscapeMs`
  (1,5 s, `FilterPanel.cpp`) – niedrige Priorität.
- **Größe der Liste:** Standardhöhe `kVisibleRowsDefault` (12 Zeilen,
  `src/AVTail/FilterDropDown.cpp`); eine per Anfasser geänderte Größe gilt
  nur für die Sitzung – perspektivisch merken.
- **Zustand des Favoritenbereichs der Liste (eingeklappt):** gilt nur für
  die Sitzung – perspektivisch merken.
- **Rückgängig-Tiefe der Eingabezeile:** `EditUndoStack::kMaxSteps` (50,
  `src/Common/FilterInputModel.h`) – niedrige Priorität.
- **Takt der Kopfzeile / Blinken bei fehlerhaftem Add:** `kHeaderRefreshMs`
  (500 ms, `FileTab.cpp`), `kFlashTimerMs`/`kFlashColor` (`FilterPanel.cpp`)
  – niedrige Priorität.
- *Umgesetzt mit [14]: `FollowFilterTail`.* **Standardzustand von "Follow Filter Tail":** Automatik (Verhalten wie die
  Hauptansicht), je Tab, nicht gespeichert (`FilterPanel::Create()`) –
  Kandidat für eine Benutzereinstellung.
- **Abstand nach Regex|Textsearch:** `kOptionsGapPx` (8 px bei 96 dpi,
  `FilterPanel.cpp`) – niedrige Priorität.
- **Taste F5:** reserviert für die manuelle Aktualisierung der aktuellen
  Ansicht (spätere Phase, [12] Rückfragen zu Phase 9) – nicht anderweitig
  belegen.
- *Umgesetzt mit [14]: `FilterSyncContext`.* **Kontextzeilen beim Mitführen der Hauptansicht (n):** Wird die
  aktuelle Zeile der Trefferansicht in der Hauptansicht angezeigt und muss
  diese dafür verschoben werden, stehen bis zu n Zeilen über ihr –
  `kFilterSyncContextLines` (Standard 3, `src/AVTail/FileTab.cpp`).
  Erlaubter Bereich 0–20 (`kMin…`/`kMaxFilterSyncContextLines`, per
  `static_assert` geprüft; eine künftige Konfigurationsschicht klemmt auf
  diesen Bereich). 0 = die Zeile steht ganz oben. Bleibt neben der
  (ggf. umbrochenen) Zeile weniger Platz, werden es entsprechend weniger;
  ihr Anfang ist immer sichtbar. Siehe `docs/Decisions.md` #35.

### Highlighting-Dialog (GUI Phase 10, Abschnitt 34)

- *Umgesetzt mit [14]: `TextColor`/`BackgroundColor` als Programmstandard.* **"Default"-Farben:** heute die Systemfarben der Anzeige
  (`COLOR_WINDOWTEXT`/`COLOR_WINDOW`) – [12]: "der vom Benutzer
  konfigurierte Standardwert"; mit der Konfigurationsschicht aus dem
  Konfigurationssatz bzw. den Anwendungseinstellungen.
- *Umgesetzt mit [14]: `HighlightHistorySize`.* **Größe des Verlaufs (n):** wie bei der Filteransicht
  `FilterLibrary::kDefaultHistoryCapacity` (50) – in [12] als
  Konfigurationsoption genannt (eigener Wert denkbar).
- **Speicherort der Regeln:** heute die Registry
  (`ConfigSets\<Id>\HighlightRules` je Konfigurationssatz seit Phase 13,
  `HighlightHistory` global; `src/AVTail/HighlightRulesRegistry.cpp`).
- *Umgesetzt mit [14]: `DialogInitialSize`.* **Anfangsgröße des Dialogs:** "Minimal" (Mindestgröße, Standard) oder
  "Optimiert" (Mindestgröße plus `kExtraWidth`/`kExtraHeight`, 160 × 60 px
  bei 96 dpi) – `kInitialSize` (`HighlightRulesDialog.cpp`), vom
  Projektverantwortlichen als Konfigurationsoption gewünscht. Die Größe
  selbst wird bewusst nicht gespeichert ([12]).
- **Demotext der Regelliste:** "Lorem ipsum dolor" (`kDemoWords`,
  `HighlightRuleListView.cpp`), Grundgröße
  `TextViewBase::kDefaultFontPointSize` – niedrige Priorität.
- **Abstände des Controls:** `kMargin`, `kGap`, `kButtonGapMin` (8 px),
  `kOptionGapMax` (30 px), Breiten der Schrift-/Größenauswahl
  (`kFontComboWidth`/`kSizeComboWidth`, `HighlightRulesEditor.cpp`) –
  niedrige Priorität.
- **Werte der Schriftgrößen-Auswahl:** `FontSizeChoices()`
  (`HighlightRuleList.cpp`); eingetippt werden können 4–99 Punkt und die
  Prozentstufen – niedrige Priorität.
- **Maximalbreite der Tooltips:** 400 px bei 96 dpi (Regelliste,
  Farbauswahl, Toolbars des Controls; Abschnitt 40) – niedrige Priorität.
- **Wechsel des Konfigurationssatzes bei offenem Dialog:** umgesetzt mit
  Phase 13 (`MainWindow::SyncActiveConfigSet()`, Abschnitt 42).

### Favoriten-Dialog (GUI Phase 11, Abschnitt 41)

- **Spaltenbreiten der Favoritenliste:** Standardbreite von Name und
  Beschreibung 6× "W" + 12 px, Mindestbreiten 30 px (Name/Beschreibung)
  bzw. 60 px (Suchtext) – `FavoritesListView::DefaultWidth()`,
  `minColumn_`/`minPattern_`. Die gezogenen Breiten werden bewusst nicht
  gespeichert ([12]).
- **Breite des Namensfelds:** anfangs 20× "W" (`kNameChars`), zusätzliche
  Breite Name:Beschreibung 1:3 (`kNameShare`/`kDescriptionShare`,
  `FavoritesEditor.cpp`) – niedrige Priorität.
- *Umgesetzt mit [14]: `DialogInitialSize`.* **Anfangsgröße des Dialogs:** wie beim Highlighting-Dialog "Minimal"
  oder "Optimiert" (`kInitialSize`, `FavoritesDialog.cpp`) – sinnvoll
  zusammen mit der Option des Highlighting-Dialogs.
- **Farbe der Fehlermeldung in der Statuszeile:** Dunkelrot
  (`kErrorColor`, `FavoritesEditor.cpp`) – niedrige Priorität.
- **Wechsel des Konfigurationssatzes bei offenem Dialog:** umgesetzt mit
  Phase 13 (Abschnitt 42).

### Konfigurationssätze (GUI Phase 13, Abschnitt 42)

- **Speicherort:** die Registry, `HKCU\Software\Aargenveldt\AVTail\ConfigSets`
  (`src/AVTail/ConfigSetRegistry.cpp`) – mit einer Konfigurationsdatei
  dorthin umziehen (Export/Import der Sätze).
- *Umgesetzt mit [14]: `DialogInitialSize` gilt auch hier.* **Liste im Dialog:** Mindesthöhe `kMinListHeight` (120 px bei 96 dpi),
  Breite aus drei Buttons (`ConfigSetsDialog.cpp`); Anfangsgröße = die
  Mindestgröße wie bei den anderen Dialogen (eine Option "Optimiert" wäre
  zusammen mit `kInitialSize` der anderen Dialoge sinnvoll) – niedrige
  Priorität.
- **Farben der Seite General:** Fehler im Muster dunkelrot
  (`kErrorColor`), "wird gewählt" im Testergebnis grün (`kMatchColor`,
  `ConfigSetGeneralEditor.cpp`) – niedrige Priorität.
- **Werte der Größenauswahl auf der Seite Display:** `kFontSizes`,
  eingetippt 4–99 (`kMinFontSize`/`kMaxFontSize`,
  `DisplayDefaultsEditor.cpp`) – niedrige Priorität.

### Referenzen (GUI Phase 14, Abschnitt 43)

- *Umgesetzt mit [14] (Advanced): `ReferenceSymbolColor`, `ReferencedSymbolColor`, `ReferenceTint`, `ReferencedTint`.* **Farben der Spalte "Ref":** Symbol der Referenz `kReferenceGlyphColor`
  (dunkelblau), des referenzierten Originals `kReferencedGlyphColor`
  (dunkelmagenta), Tönung der Zeilen und der Eingabezeile
  `kReferenceTint`/`kReferencedTint` (pastell; `GlyphDrawing.h`) –
  niedrige Priorität.
- **Größe des Klappfelds:** höchstens 8 Zeilen ohne Rollen, Breite 200–480
  px bei 96 dpi (`ReferencePopup.cpp`) – niedrige Priorität.

### Wildcards beim Öffnen und Toast ([13], Abschnitt 44)

- *Umgesetzt mit [14]: `AskForDuplicates`.* **Bereits geöffnete Treffer eines Musters:** Registry
  `Open\AskForDuplicates` (REG_DWORD, Standard 0 = still übergehen, 1 =
  gemeinsame Rückfrage) – in den künftigen Konfigurationsdialog aufnehmen.
- *Umgesetzt mit [14]: `ConfirmThreshold`.* **Grenze für die Rückfrage bei vielen Dateien:** Registry
  `Open\ConfirmThreshold` (REG_DWORD, Standard 50, 0 = nie fragen) – in den
  Konfigurationsdialog aufnehmen.
- **Verzögerung bis zum Fortschrittsdialog der Dateisuche:**
  `kSearchProgressDelayMs` (1 s, `SearchProgress.h`) – niedrige Priorität.
- *Umgesetzt mit [14] (Advanced): `ToastVisibleMs` (nur die Anzeigedauer).* **Toast:** Anzeigedauer `kVisibleMs` (6 s), Ausblenden `kFadeMs` (0,5 s),
  Restzeit nach dem Verlassen mit der Maus `kAfterHoverMs` (2 s), höchstens
  `Toast::kMaxLines` (5) Zeilen, Breite höchstens 520 px bei 96 dpi
  (`Toast.cpp`) – niedrige Priorität.
- **Fast Open:** höchstens 100 Gruppen im Untermenü
  (`ID_FILE_FAST_OPEN_FIRST`..`LAST`), Größe der Vorschau (90 % des
  Dialogs, `FastOpenDialog.cpp`) – niedrige Priorität. Größe und Position
  des Fast-Open-Dialogs werden wie beim Dialog der Konfigurationssätze
  nicht gespeichert.

### Export/Import und Konfigurationsdatei ([15], umgesetzt – Decisions §46)

- **Anzahl der Sicherungen beim Schreiben:** eine Generation `<Datei>.bak`
  (Anforderung [15] Phase 2, "Schreiben") – niedrige Priorität.
- **Suchorte der impliziten Konfigurationsdatei:** fest EXE-Verzeichnis vor
  `%APPDATA%\Aargenveldt\AVTail\` – ggf. Reihenfolge oder zusätzlicher Ort
  (z.B. `%LOCALAPPDATA%`) konfigurierbar; niedrige Priorität (müsste selbst
  außerhalb der Datei stehen, z.B. Kommandozeile).
- **Wartezeit auf den Mutex der Konfigurationsdatei:** fest 10 s
  (`ConfigFile.cpp`); danach geht es ohne Sperre weiter (WRN) – niedrige
  Priorität.
- **Größengrenze beim Lesen einer Konfigurations-/Importdatei:** fest 64 MiB
  (`ConfigTransfer.cpp`) – niedrige Priorität.
- **Zeilenbreite der Erläuterungen im Export:** fest 100 Zeichen
  (`ConfigTransfer.cpp`) – niedrige Priorität.
- **Sicherung auch der State-Datei:** derzeit keine `.bak` (ändert sich bei
  jeder Eingabe) – nur bei Bedarf.

### Spalten der Filteransicht ([16], Decisions §47)

Umgesetzt als Optionen der Seite "Filter" (Konfigurationsdialog, Export/Import):

- *Umgesetzt:* `FilterColumnLine`, `FilterColumnTime`, `FilterColumnGroups`
  (Spalten ein/aus, Standard an), `FilterTextOnly` ("Nur Fundtext", Standard
  aus) – Startwerte je Tab; Spaltenkopf-Menü und Ctrl+L ändern sie nur für
  den Tab.
- *Umgesetzt:* `FilterCopyLineTextOnly` – kopiert wird nur der Zeilentext
  (Standard aus).
- *Umgesetzt:* `FilterLineCountPass` – Zähldurchlauf ein/aus (Standard an,
  nach der Messung in §47).
- *Umgesetzt:* `FilterGroupScope` (alle Ausdrücke / nur Hauptausdruck) und
  `FilterMaxGroupColumns` (Standard 6, 0–50).
- *Umgesetzt:* `FilterTimeFormat` (Datum und Uhrzeit / nur Uhrzeit) und
  `FilterTimeStep` (1 s / 100 ms; 100 ms zeigt Zehntelsekunden).
- *Umgesetzt:* `FilterColumnWidth` (minimal / optimal / Startwert) und
  `FilterColumnWidthPx` (Standard 80 px).

Weitere Kandidaten (fest im Code):

- **Innenabstand einer Zelle:** `kCellPadPx` (4 px links und rechts,
  `FilterResultColumns.cpp`) – niedrige Priorität; bei hoher DPI prüfen.
- **Toleranz "optimal" beim Doppelklick:** `kOptimalTolerancePx` (3 px, aus
  [16]) – niedrige Priorität.
- **Kleinste Spaltenbreite beim Ziehen:** `kMinColumnPx` (8 px) – niedrige
  Priorität.
- **Schrift der Ausdrucksnummer im Gutter:** vier Fünftel der UI-Schrift
  (`FilterResultView::SetUiFont()`) – niedrige Priorität.
- **Spaltenbreiten merken:** Breiten gelten je Tab über Filterläufe hinweg
  (Schlüssel Spaltenname bzw. "Nr.Gruppe"), werden aber nicht gespeichert –
  Kandidat: im Konfigurationssatz oder in der State-Datei ablegen.
- **Kopfzeile beim Kopieren:** Text und HTML-Tabelle haben keine Zeile mit
  den Spaltenüberschriften ([16]-Beispiel ohne) – Kandidat als Option.
- **Optimale Breite über alle Treffer:** "optimal" misst nur die geladenen
  Zeilen (Fenster um die Anzeige, Standard 600 Treffer) – bei Bedarf über
  alle Treffer (teuer: Matching je Zeile).

### Textexport der Filteransicht ([18], Decisions §49)

Phase 1 (Select All, Save Filter Results) – Kandidaten (fest im Code):

- **Wahl des Speichern-Dialogs dauerhaft merken:** Ordner, Dateityp,
  Encoding und Append gelten nur für die Sitzung
  (`MainWindow::filterExportMemory_`) – Kandidat: in Registry bzw.
  State-Datei ablegen (wie `DialogSearchState`).
- **Vorgabe für Dateityp und Encoding:** Text only, UTF-8 ohne BOM
  (`FilterExportMemory`) – niedrige Priorität.
- **Vorgeschlagener Dateiname:** Name der überwachten Datei ohne Endung plus
  `_filter` (`MainWindow::SaveFilterResults()`) – niedrige Priorität.
- **Kopfzeile bei "All columns":** immer in eine neue bzw. leere Datei, nie
  beim Anhängen – Kandidat als Option (mit/ohne Kopfzeile).
- **Lesepaket und Schreibpuffer:** `kExportBatch` (1000 Einträge je
  Durchgang), `kFlushBytes` (1 MiB, `FilterExport.cpp`) – niedrige
  Priorität.
- **Nicht lesbare Zeile:** wird als leerer Text exportiert (die Anzeige
  zeigt "[Zeile nicht lesbar]") – bei Bedarf als Marker in JSON Lines.

Phase 2 (Spool) – umgesetzt als Optionen der Seite "Filter"
(Konfigurationsdialog, Export/Import):

- *Umgesetzt:* `SpoolMaxFileMiB` (Höchstgröße der Spool-Datei, Standard
  100 MiB, 1–4096), `SpoolMaxHours` (Höchstdauer, Standard 24 h, 0 = ohne
  Grenze, bis 720), `SpoolMinFreeDiskMiB` (mindestens freier Platz auf dem
  Ziellaufwerk, Standard 10240 MiB, 0 = keine Prüfung).

Weitere Kandidaten (fest im Code):

- **Warteschlange des Spools:** `FilterSpool::kMaxQueuedEntries` (100000
  Einträge; darüber werden Treffer verworfen und als Lücke vermerkt) –
  niedrige Priorität, greift nur bei einem sehr langsamen Ziel.
- **Prüftakt des Spools:** `kCheckIntervalMs` (1 s, Dauer) und
  `kDiskCheckEvery` (freier Platz alle 5 Prüfungen) – niedrige Priorität.
- **Vorgeschlagener Dateiname:** `_spool` an den Namen der überwachten
  Datei (`MainWindow::StartSpool()`) – niedrige Priorität.
- **Wahl des Spool-Dialogs dauerhaft merken:** wie beim Export nur für die
  Sitzung (`MainWindow::spoolMemory_`).

### Filtergruppen ([20], umgesetzt)

Umgesetzt als Optionen (Konfigurationsdialog, Export/Import; siehe
docs/Konfigurationsgruppen.md und docs/Decisions.md #50):

- **Höchstzahl Zeilen je offener Scoped group:** Standard 1000; Vorbelegung
  im Bearbeitungsdialog, dort je Gruppe änderbar.
- **Höchstzahl gleichzeitig offener Scoped groups:** Standard 20; darüber
  wird die älteste offene Gruppe abgebrochen.
- **Toast bei Abbruch einer offenen Gruppe:** Standard an (zusammengefasst je
  Event-Takt).
- **Farben der Gutter-Symbole:** Treffer/allgemeine Elemente (blau), Trigger
  (grün), Terminator (rot).
- **Gutter-Breite und Symbolhöhe:** neue Standardwerte für eine lesbare
  einstellige Nummer (bisher `GutterWidthPx` 12, `MarkerDiameterPx` 6);
  Bezeichner "Gutter" statt "Bar at the left edge".

Ausblick (kein Konfigurationswert):

- **Parallele CF-Auswertung:** blockweise und ausdrucksparallel (je Thread ein
  Element über einen 1-MiB-Block, danach kleinster Index je Zeile) – nur für
  List of expressions, nicht für Scoped groups; erst nach Messung.

### Optimierung der Filterengine ([21], noch nicht umgesetzt)

Nur Diagnose bzw. Feinabstimmung, keine Benutzeroptionen (siehe
requirements/[21] Optimierung Filterengine.md):

- **Byte-Vorfilter an/aus:** zur Fehlersuche, falls ein Ergebnis abweicht.
- **PCRE2-JIT an/aus und Schwelle:** zur Fehlersuche bzw. bei Problemen mit
  ausführbarem Speicher. Heute fest: JIT nach 256 Suchaufrufen eines
  Matchers (`kDefaultRegexJitThreshold`); `SetRegexJitThreshold()` nimmt
  schon 0 (sofort) und `kRegexJitNever` (aus) – fehlt nur die Einstellung.
- **Blockgröße der CF-Suche:** heute fest 1 MiB (`kCurrentFileChunkBytes`).
- **Rückfallregel des Vorfilters:** heute fest "mehr als jede 2. Zeile eines
  Blocks ist ein Kandidat" (`kPrefilterDensity`) und höchstens 16 Blöcke
  Pause (`kPrefilterMaxPauseBlocks`) - gemessen, siehe [21] "Umsetzung".

### Find Text ([22], umgesetzt)

Umgesetzt als Optionen: `FindCacheSize` (Standard 100 Einträge),
`FilterViewKeyF4` (Standard aus), `SelectionMatchBackground` (helles
Grüngelb), `FindMatchBackground` (helles Orange). Weitere Kandidaten (heute fest, docs/Decisions.md #52):

- **Verzögerung der Aktivitätsanzeige:** 200 ms (`kFindActivityDelayMs`).
- **Takt des Fortschrittstexts:** 300 ms (`FindActivity::kTextRefreshMs`).
- **Abschnittsgröße der Rückwärtssuche:** 4096 Zeilen
  (`FileFindParams::backwardChunkLines`).
- **Stückgröße der Suche in der Ergebnisliste:** 512 Treffer (`kHitListChunk`).
- **Hervorhebung des markierten Texts:** Groß-/Kleinschreibung beachten
  (heute immer), Mindestlänge (heute 1 Zeichen), auch in der anderen Ansicht.

### Hilfe und Cheat-Sheets ([23], umgesetzt)

Umgesetzt als Optionen (General; docs/Konfigurationsgruppen.md,
docs/Decisions.md #53): `HelpZoomPercent` (Standard 100 %),
`CheatSheetsOnTop` (Standard aus; im Fenster je Sheet umschaltbar),
`HelpEscCloses` (Standard an). Weiterhin Kandidaten:

- **Fensterpositionen dauerhaft speichern:** Position, Größe, Splitter, Zoom
  und letztes Thema von Hilfe und Cheat-Sheets gelten heute nur für die
  Sitzung (Registry/TOML wie bei den übrigen Fenstern).
- **"Always on top" je Sheet merken:** heute nur für die Sitzung.
- **Hilfe-Knopf in der Symbolleiste:** zurückgestellt; Standard wäre "nicht
  enthalten", über die Toolbar-Anpassung hinzufügbar.
- **Sprache der Hilfe:** Standard wie UI; erst relevant, wenn eine
  Übersetzung existiert.
- **Eigene Tasten für einzelne Cheat-Sheets:** heute nur der Menüaufruf.
- **Kompression der Hilfeinhalte in der EXE:** heute unkomprimiert.
- **"Open help on first start":** Hilfe beim ersten Programmstart öffnen.

### Steuerzeichen ([24], umgesetzt – Decisions §54)

Aus requirements/[24] Steuerzeichen.md (programmweit, die ersten fünf auch je
Konfigurationssatz):

- **Darstellung von Steuerzeichen (`ControlChars`):** Aus / Ersatzzeichen /
  Kürzel, Standard Kürzel.
- **Ersatzzeichen (`ControlCharReplacement`):** Standard `¿`.
- **Unsichtbare Unicode-Zeichen anzeigen (`ShowUnicodeFormatChars`):** Standard an.
- **Tabs mit Pfeil markieren (`ShowTabArrows`):** Standard aus.
- **Zeilenenden anzeigen (`ShowLineEnds`):** Standard aus.
- *Advanced:* Schriftgröße im Kürzel-Kästchen (`ControlBoxFontPercent`, 75 %,
  50–100 %), Kästchen- und Kürzelfarbe (`ControlBoxBackground`/
  `ControlBoxForeground`, leer = invertierte Lauffarben), Farbe des Tab-Pfeils
  (`TabArrowColor`, Orange).

Weitere Kandidaten:

- **Besondere Leerzeichen markieren:** U+00A0, U+2000–U+200A, U+202F, U+205F,
  U+3000 (heute bewusst nicht erfasst).
- **Leerzeichen als Punkte** wie "Show All Characters" in Notepad++.
- **NUL beim Kopieren:** ein NUL beendet `CF_UNICODETEXT` in vielen
  Zielanwendungen; ggf. beim Kopieren ersetzen (Option).
- **Kopieren mit Kürzeln** statt Originalzeichen.
- **`TabWidth` je Konfigurationssatz.**
- **Tastenkürzel** für "View › Special Characters" (zunächst keins).

### Leistung

- **Highlighting sehr langer Zeilen – umgesetzt, siehe Abschnitt 30:** zwei
  quadratische Stellen beseitigt (UTF-Prüfung je Suchschritt, Sweep über
  alle Treffer); eine 1-MB-Zeile braucht jetzt ~30 ms statt ~8 s (x86
  Release). Offen, bei Bedarf: Highlighting nur für den sichtbaren Teil
  einer Zeile, oder die Segmente über das Neuladen des Manual-Fensters
  hinweg behalten.

### Programmgröße (Stand 2026-11-08, nur dokumentiert – nichts umgesetzt)

Release-Build: x64 ca. 1,2 MB, x86 ca. 1,1 MB. Aufteilung laut Linker-Map
(x64): PCRE2 283 KB (davon 118 KB Unicode-Tabellen, nötig für
`PCRE2_UTF`/`PCRE2_UCP`; JIT nur ein 1,6-KB-Stummel – seit [21] Ansatz 3
wird JIT genutzt: x64 +208 KiB, x86 +160 KiB), Ressourcen 226 KB,
eigener Code ca. 350 KB, statische C/C++-Laufzeit 181 KB. Ungenutzte
Bibliotheken oder Ressourcen gibt es nicht.

- **Icons als PNG-Frames speichern – Potential ca. 120 KB:** Die
  Symbolleisten-Icons (je 16/20/24/32 px) und `AVTail.ico` liegen als
  unkomprimierte Bitmaps vor (215 KB); als PNG-Frames ca. 90 KB, ohne
  Qualitätsverlust. Umzustellen wäre nur `tools/make_toolbar_icons.py`.
  Vorher prüfen: Laden kleiner PNG-Frames unter Windows 7 (offiziell sind
  PNG-Frames erst für 256 px vorgesehen). Einzige Maßnahme, die bei Bedarf
  in Frage kommt.
- **`/O1` statt `/O2` – NICHT umsetzen (Empfehlung):** spart geschätzt
  50–80 KB eigenen Code, macht aber Filtern und Highlighting langsamer –
  der Gewinn steht in keinem Verhältnis.
- **Dynamische Laufzeit (`/MD`) statt statischer (`/MT`) – AUF KEINEN FALL
  umsetzen:** spart ca. 150 KB, setzt aber auf jedem Zielrechner das
  VC-Redistributable voraus (unter Windows 7 eine zusätzliche Installation).
  AVTail muss als einzelne EXE ohne Installation laufen. Bei jedem künftigen
  Versuch, `CMAKE_MSVC_RUNTIME_LIBRARY` bzw. die vcpkg-Triplets
  (`*-windows-static`) zu ändern, ausdrücklich davor warnen.

### Programmgröße – Nachtrag (Stand 2026-11-22, nur dokumentiert – nichts umgesetzt)

Gemessen am x64-Release-Build mit Linker-Map (Map neu gelinkt, Builds
außerhalb des Projekts), MSVC 14.52:

| Stand | AVTail.exe |
|---|---|
| 2026-11-08 (oben) | ca. 1,2 MB |
| vor [13] (`841eb85`, nach GUI-Phase 14) | 1,75 MB |
| nach [13] (`86ac1a5`) | 2,01 MB |

- **GUI-Phasen 10–14 (ca. +550 KB):** Highlighting-Dialog, Favoriten,
  Konfigurationssätze, Referenzen. Heute die größten Teile davon:
  `ReferenceEditing` 52 KB, `ConfigSetsDialog` 50 KB,
  `HighlightRulesEditor` 45 KB, `FavoritesEditor` 36 KB,
  `ConfigSetReferences` 33 KB.
- **[13] (+241 KB, +14 %):** `FastOpenDialog` 78 KB, `MainWindow` +39 KB
  (Öffnen mit Wildcards, Fast-Open-Menü), Logging-Aktivierung und
  Kommandozeile zusammen 38 KB, Fast-Open-Modell und Registry 25 KB,
  `PathMacros` 16 KB, `Glob` 16 KB, `FileCollector` und Toast 16 KB,
  Ressourcen +9 KB. PCRE2 und CRT/STL sind praktisch nicht gewachsen.
- **Aufteilung heute:**
  - Eigener GUI-Code ca. 900 KB, `AVTailCommon` ca. 300 KB.
  - PCRE2 286 KB (Unicode-Tabellen 118 KB).
  - Ressourcen 252 KB (vor allem Icons), statische CRT/STL 202 KB.
  - Der eigene Code ist gegenüber 2026-11-08 also auf gut das Dreifache
    gewachsen.
- **Ursache:** Jede Dialogdatei instanziiert die
  `std::wstring`-/`std::vector`-/Lambda-Templates selbst, und für jede
  Funktion mit Strings kommen Unwind-Daten hinzu (`.pdata`/`.xdata`
  wachsen mit). Beispiele: `FastOpenDialog::Create` 9 KB, `OnPreview`
  7 KB.
- **Link-Time-Optimization (`/GL` + `/LTCG`) – NICHT umsetzen:** gemessen,
  die EXE wird größer (2,03 MB statt 2,01 MB), weil der Compiler mehr
  inlined.
- **Unverändert gilt:** Die Icons als PNG-Frames zu speichern bleibt der
  einzige sinnvolle Hebel (ca. −120 KB). `/O1` und `/MD` nicht (siehe
  oben).
- **Erwartung:** Mit weiteren Features ähnlicher Art (je großer Dialog
  50–80 KB plus Anteil in Modell und `MainWindow`) liegt die EXE bald bei
  etwa 3 MB. Laut Projektverantwortlichem nicht besorgniserregend.
- **Optionen gegen weiteres Wachstum – ausdrücklich KEINE Anforderungen,
  nicht direkt umsetzen.** Sie sind nur festgehalten, damit sie bei Bedarf
  bekannt sind. In Frage kommen sie am ehesten, wenn ohnehin ein Dialog
  überarbeitet wird; eine Umsetzung nur nach ausdrücklicher Entscheidung
  des Projektverantwortlichen. Alle Einsparungen sind geschätzt, nicht
  gemessen.
  - **Gemeinsame Dialog-Bausteine:** Die Listen mit
    Add/Remove/Move up/down, die Statuszeile mit laufender Prüfung und der
    Testpfad wiederholen sich in den Dialogen für Highlighting, Favoriten,
    Konfigurationssätze und Fast Open. Eine gemeinsame Implementierung
    würde je neuem Dialog geschätzt 20–40 % sparen.
  - **Layout als Daten statt als Code:** eine Tabelle aus Control,
    Position und Anker statt vieler `CreateWindow`-Aufrufe mit eigener
    Rechnung; das würde die `Create`-/`Arrange`-Funktionen verkleinern.
  - **String-Hilfsfunktionen nicht inline:** Hilfsfunktionen mit
    `std::wstring_view` in einer `.cpp` statt Header-Templates, die jede
    Datei neu instanziiert.

### Programmgröße – Nachtrag [15] (Stand 2026-11-28, nur dokumentiert – nichts umgesetzt)

Release-Builds von `5542e71` (vor [15]) und `46134fd` (nach S6), beide neu
gebaut mit denselben Presets, MSVC 14.52:

| Build | vor [15] | nach [15] | Zuwachs |
|---|---|---|---|
| x64 (`release`) | 2.465.280 B (2,35 MiB) | 3.071.488 B (2,93 MiB) | +592 KiB (+24,6 %) |
| x86 (`x86-win7-release`) | 2.242.560 B (2,14 MiB) | 2.798.592 B (2,67 MiB) | +543 KiB (+24,8 %) |

- **Aufteilung per Linker-Map** (x64, `/MAP`, Build außerhalb des
  Projekts mit identischer Größe 3.071.488 B; Größe je Objekt = Abstand der
  Symbole in der Map, ohne `.pdata` – grobe, aber konsistente Werte):

  | Teil | Größe |
  |---|---|
  | toml++ (`tomlplusplus.lib`, `toml.cpp.obj`) | 114 KB |
  | STL `<charconv>`-Tabellen (Ryu, `xcharconv_ryu_tables` u.a.) | 121 KB |
  | **toml++ zusammen** | **ca. 235 KB** |
  | `ConfigExchange` (Zuordnung, Prüfung, Zusammenführen) | 107 KB |
  | `ConfigFile` (Datei-Backend, Start, Umschalten) | 62 KB |
  | `ConfigTransfer` (Dateidialoge, Lesen, Export) | 38 KB |
  | `TomlFormat` (eigener Writer, Brücke zu toml++) | 32 KB |
  | `ConfigExchangeDialog` | 12 KB |
  | `ConfigStore`, `ConfigTree`, `ChoiceDialog` | 11 KB |
  | Rest (Unwind-Daten `.pdata`, `MainWindow`, Menü, Strings, Registry-Umbau) | ca. 110 KB |

  Die Ryu-Tabellen der STL braucht nur toml++ (per `dumpbin /symbols`
  geprüft: kein eigenes Objekt verweist darauf); sie gehören zum Formatieren
  von Gleitkommazahlen (`std::to_chars`). Gebraucht wird das nur an einer
  Stelle: Der Reader (`TomlFormat.cpp`, `Convert`) gibt Gleitkomma- und
  Datum/Zeit-Werte per `operator<<` von toml++ als Text in den Baum – die
  Konfiguration selbst enthält keine Gleitkommawerte, sie werden nur für
  Warnungen mitgeführt. toml++ macht damit rund 40 % des Zuwachses von [15]
  aus.
- **Einsparung bei toml++ – umgesetzt (2026-11-28):** vcpkg liefert toml++
  kompiliert (`TOML_HEADER_ONLY=0`) mit allen Formatierern. Jetzt bindet
  `TomlFormat.cpp` es header-only mit `TOML_ENABLE_FORMATTERS=0` ein (CMake
  nimmt nur den Include-Pfad, nicht das Target); Gleitkomma- und
  Datum/Zeit-Werte formatiert der Reader selbst (`swprintf`, mit
  Smoke-Tests). `TOML_FLOAT_CHARCONV` bleibt an – der Parser nutzt nur
  `std::from_chars` (`charconv.obj`, 2 KB), nicht die Ryu-Tabellen.
  Gemessen:

  | Build | vorher | nachher | Ersparnis |
  |---|---|---|---|
  | x64 (`release`) | 3.071.488 B | 2.873.856 B | −193 KiB (−6,4 %) |
  | x86 (`x86-win7-release`) | 2.798.592 B | 2.606.080 B | −188 KiB (−6,9 %) |

  Laut Map (x64) ist toml++ jetzt ca. 74 KB groß (in `TomlFormat.cpp.obj`,
  zusammen mit dem eigenen Writer 105 KB) statt ca. 235 KB; die
  Ryu-Tabellen fehlen ganz. Der Zuwachs durch [15] sinkt damit von +592 KiB
  auf +399 KiB (x64, +16,6 %).
- **Einordnung:** Die Erwartung aus dem Nachtrag vom 2026-11-22 („bald etwa
  3 MB“) war mit der x64-EXE erreicht (vor der Einsparung bei toml++). Die dort genannten Optionen gegen
  weiteres Wachstum gelten unverändert; nichts davon ist beschlossen.

### Diagnose

- *Umgesetzt mit [14]: Seite "Diagnostic Logging".* **Diagnose-Logging – Konfigurationsdialog** ([13], Abschnitt 10): Die
  Aktivierung über Kommandozeile und Registry ist umgesetzt
  (`HKCU\Software\Aargenveldt\AVTail\Logging`: `Enabled`, `Level`,
  `File`, `Generations`, `MaxSize`, `Overwrite`, `OpenErrorNotice`). Der
  Bereich „Diagnose-Logging“ im künftigen Konfigurationsdialog fehlt noch
  (Checkbox, Level-Combobox mit Kurzbeschreibung, Datei mit „…“ und „Ordner
  öffnen“, Generationen 0..100, Größe mit Einheit; beim Einschalten die Wahl
  „sofort“ oder „beim nächsten Start“, Abschalten sofort).
- *Umgesetzt mit [14]: `OpenErrorNotice`.* **Hinweis „Logdatei nicht öffenbar“ – Dialog oder Toast:** Registry-Wert
  `Logging\OpenErrorNotice` (`Dialog`/`Toast`, Standard `Dialog`) – in den
  Konfigurationsdialog aufnehmen.
- *Umgesetzt mit [14]: Dump ein/aus (`CrashDump`); Dumptyp, Ordner und Aufräumen bleiben offen.* **Absturz-Dump** (Decisions §10, 2026-11-28): fest „Logzeile + Minidump“
  mit `MiniDumpNormal | WithThreadInfo | WithUnloadedModules` neben der
  Logdatei. Kandidaten: Dump ein/aus, Dumptyp (klein / mit Heap für
  schwierige Fälle – dann aber mit vollständigen Dateiinhalten), eigener
  Dump-Ordner, Höchstzahl aufbewahrter Dumps (derzeit räumt niemand auf).
- **Terminate-Handler nur im Hauptthread** (Grenze, kein Parameter):
  `std::set_terminate` gilt in der MSVC-CRT je Thread. Bei Bedarf in den
  Hintergrund-Threads (`FileWatchHandler`, `LineFilterEngine`) ebenfalls
  setzen.

### Nicht als Kandidat vorgesehen (bewusst)

- Mausrad-Zeilen pro Rastung: liest bereits die System-Einstellung
  (`SPI_GETWHEELSCROLLLINES`) – eine eigene App-Konfiguration würde diese
  nur überschreiben, ohne erkennbaren Zusatznutzen.
- `kScrollRangeMax` (Rollbalken-Skalierungsauflösung, Abschnitt 15): rein
  technische Implementierungskonstante ohne sichtbares Nutzerverhalten dahinter.

## Zurückgestellte Arbeiten

- ~~**Verweise zwischen Konfigurationssätzen** (Phase 13)~~ – umgesetzt
  als Referenzen in GUI-Phase 14 (Abschnitt 43).

- **Offizielle Code-Signatur** (Stand 2026-11-29, recherchiert – nichts
  beantragt). Bis dahin signiert `tools/Sign-Release.ps1` selbst (SSH-signierte
  Prüfsummen, optional selbst ausgestelltes Authenticode-Zertifikat, siehe
  lokale Anleitung "Sign Release.md", nicht versioniert). Ergebnis der Recherche:
  - **Rahmen:** Seit 2023 liegt der private Schlüssel eines öffentlichen
    Code-Signing-Zertifikats nur noch auf Hardware-Token/HSM bzw. in der
    Cloud der CA (keine `.pfx` mehr). Seit 2026-03-01 höchstens 460 Tage
    gültig. EV bringt keinen SmartScreen-Vorsprung mehr – das Vertrauen
    wächst so oder so über Downloads; OV genügt.
  - **Pseudonym:** Jedes von einer CA ausgestellte Zertifikat (OV, auch
    Certum Open Source) und Azure Artifact Signing nennen den geprüften
    echten Namen als Herausgeber – damit ausgeschlossen.
  - **Gewählter Weg: SignPath Foundation** (kostenlos für Open Source).
    Herausgeber im Zertifikat ist "SignPath Foundation", nicht der
    Projektverantwortliche. Voraussetzungen:
    - OSI-Lizenz für alle Bestandteile, keine proprietären Teile, keine
      kommerzielle Doppellizenz. Lizenzen der vcpkg-Abhängigkeiten (PCRE2:
      BSD, toml++: MIT) und von `third_party/` prüfen. Fugue-Icons
      (`third_party/fugue-icons`): CC BY 3.0 – eine freie Lizenz (erlaubt
      Weitergabe und Bearbeitung, auch kommerziell; nur Namensnennung,
      Lizenzhinweis, Kennzeichnung der Bearbeitung). Die Kauflizenz des
      Autors ist nur eine Alternative für den Verzicht auf Namensnennung,
      keine Doppellizenz von AVTail. Formal keine OSI-Lizenz (die gilt für
      Code) – im Antrag kurz bei SignPath bestätigen lassen, dass
      CC-BY-Grafiken zulässig sind. Die Pflichten sind erfüllt: About-Dialog,
      README, eingebettete und mitgelieferte `THIRD-PARTY-NOTICES.txt`
      (Help → Licenses).
    - ~~**AVTail selbst hat noch keine Lizenz**~~ – erledigt 2026-12-12:
      MIT (`LICENSE`, Copyright-Zeile mit Repo-URL), eingebettet und im
      About-Dialog/Help → Licenses gezeigt, jedem Release beigelegt.
    - Öffentliches Repository; Build in einer CI (GitHub Actions,
      Windows-Runner, Presets `release`/`x86-win7-release`, vcpkg-Binärcache).
      Signiert wird nur, was die CI gebaut hat.
    - MFA für GitHub und SignPath.
    - Code-Signing-Richtlinie auf der Projektseite mit dem Pflichtsatz
      "Free code signing provided by SignPath.io, certificate by SignPath
      Foundation" und den Rollen (Freigabe je Release von Hand).
    - Das Projekt sollte schon veröffentlicht und gepflegt wirken (Releases,
      README, Doku) – erst unsignierte bzw. selbst signierte Releases, dann
      Antrag. Kein Anspruch, die Foundation entscheidet.
    - **Vorher bei SignPath klären:** ob intern ein Identitätsnachweis
      verlangt wird und wie mit einem Pseudonym umgegangen wird.
  - **Mit dem CI-Build zusätzlich möglich:** GitHub Artifact Attestations
    (`gh attestation verify`, Herkunft aus Commit und Workflow, ohne eigenen
    Schlüssel).
  - **Verworfen bzw. später:** Certum Open Source (ca. 49–69 €/Jahr, echter
    Name im Zertifikat); reguläres OV-Zertifikat (ca. 200–500 €/Jahr, echter
    Name); Azure Artifact Signing (ca. 10 $/Monat, Einzelpersonen nur USA/
    Kanada; Öffnung für die EU angekündigt, ohne Termin – echter Name
    bliebe ohnehin).
  - **Windows 7:** SHA-256-Authenticode braucht dort KB4474419 und
    KB4490628; ohne sie gilt die Signatur als ungültig – in der
    Release-Beschreibung für x86 erwähnen.
  - **Beim Umstieg:** `Sign-Release.ps1` um den SignPath-Weg ergänzen bzw.
    durch die CI ersetzen; die SSH-signierten Prüfsummen können bleiben.

## Offene Prüfungen

- ~~**[13] von Hand** (Abschnitte 10, 44): Fast-Open-Dialog mit echter Maus
  und Tastatur, insbesondere der „...“-Button des Basisordners
  (Shell-Dialog, nicht automatisch getestet), Menü-Tooltips, Toast;
  Logging mit mehreren gleichzeitig laufenden Instanzen im Alltag.~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-28).

- ~~**Zweite Ansicht von Hand** ([17], §48): erste Runde geprüft
  (2026-11-29), Rückmeldungen nachgebessert. Noch einmal ansehen: Ziehen
  des Ansichtstrenners (Flackern/Ruckeln), Cursor mit "+" beim Ziehen mit
  Ctrl, Geisterbild des Reiters, Ablage auf die Inhaltsfläche der anderen
  Ansicht, Trenner der gemeinsamen Leiste links/rechts, Aussehen des
  aktiven und des abgeschwächten Reiters, Duplikat mit ausgeklappter
  Filteransicht. Noch nicht geprüft: Explorer-Drop auf die Ansicht unter
  der Maus, nicht modale Dialoge beim Fokuswechsel.~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-29).

- ~~**Textexport von Hand** ([18] Phase 1, §49): Ctrl+A und Ctrl+S mit
  echter Tastatur (getestet nur über die Menübefehle per `WM_COMMAND`),
  Ctrl+A im Suchfeld und im Edit-Modus (markiert weiter dort), im
  Speichern-Dialog den Wechsel des Dateityps (Endung im Namen folgt,
  Encoding bei JSON Lines gesperrt auf UTF-8 und danach wieder die vorige
  Wahl), Export als "All columns" mit Gruppenspalten und als JSON Lines
  sowie in UTF-8 mit BOM, UTF-16 LE und ANSI, die Warnung beim Anhängen mit
  anderem Encoding, der Fortschrittsdialog bei einer großen Liste
  (Abbrechen), Export während Tail läuft, der Toast nach dem Speichern.~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-29).

- ~~**Spool von Hand** ([18] Phase 2, §49): Ctrl+Shift+S mit echter Tastatur
  (getestet nur über `WM_COMMAND`), die Spool-Anzeige im Kopf der
  Filteransicht (Text, Größe wächst mit, Tooltip, Platz bei schmalem
  Fenster) und der rote Punkt am Reiter (auch vertikale Reiter, hoher
  Kontrast), ein Stopp an der Größengrenze über die GUI (Option klein
  setzen: Hinweis, "Spool stopped: ...", Klick quittiert), Rollover durch
  Umbenennen (TestDataGenerator), Spool als JSON Lines und Spalten über den
  Dialog, Encoding-Wechsel des Tabs während des Spools (Abschnittsmarke),
  zwei Tabs in dieselbe Datei (abgelehnt), die Spool-Datei in einem zweiten
  Tab mitlesen, Schließen des Tabs bzw. des Programms während des Spools
  (Abschlussmarke "tab closed"), "Write Diagnostic State to Log".~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-29).

- ~~**Intermezzo von Hand** ([19]): Breite der aufgeklappten Schriftliste im
  Configuration-Sets-Dialog (automatisch nur an der ausgeblendeten
  Schriftauswahl der Symbolleiste gemessen), Button "Copy" im Fenster von
  `--help-panel` (im Test nicht gedrückt - Zwischenablage).~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-29).

- ~~**Spalten der Filteransicht von Hand** ([16], §47): Ctrl+L mit echter
  Tastatur (getestet nur über den Menübefehl per `WM_COMMAND`), Ziehen und
  Doppelklick der Spaltentrenner, Kontextmenü des Spaltenkopfs, Tooltips
  (Spaltenkopf, abgeschnittene Zelle, Ausdrucksnummer), die Nummer im Gutter
  bei einer Filtergruppe mit mehreren Ausdrücken, Ctrl+Shift+C (HTML-Tabelle)
  in Word/Excel einfügen.~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-29).

- ~~**Referenzen von Hand** (GUI-Phase 14, Abschnitt 43): bis auf die
  Darstellung der Glyphen bei hoher DPI geprüft und in Ordnung (siehe
  "Darstellung bei hoher DPI").~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-29).

- ~~**Zeilenumbruch im Dauerbetrieb** (GUI-Phase 6, Abschnitt 29): Bedienung
  mit echter Maus/Tastatur über längere Zeit, auch bei laufend wachsender
  Datei mit eingeschaltetem Umbruch (Folgen, Rollen nach Teilzeilen,
  Trefferansicht). Vom Projektverantwortlichen auf später verschoben.~~ –
  vom Projektverantwortlichen geprüft und in Ordnung (2026-11-29).

- **Darstellung bei hoher DPI** (Skalierung > 100 %, auch Wechsel zwischen
  Monitoren mit unterschiedlicher DPI): Symbolleiste (Icon-Größe 20/24/32 px,
  Comboboxen, Pfadfeld), Reiter mit Aktivitätsanzeige/Filtersymbol,
  Roll-Buttons, About-Dialog, Textansichten, senkrechte Reiterleiste
  (Breite, Abschnitt 28). Vom Projektverantwortlichen auf
  später verschoben (GUI-Phase 4, Abschnitt 27). Bekannt vorab: Schrift und
  Reiter-Metriken werden einmal beim Start bestimmt und bei einem DPI-Wechsel
  zur Laufzeit nicht nachgeführt (Abschnitte 7, 24). Die linke Leiste der
  Textansichten (Abschnitt 29) hat feste Pixelmaße aus [12] (12/6/3 px) –
  bei hoher DPI prüfen, ob sie mitskalieren sollen.
  Dazu die Glyphen und das ▾ der Spalte "Ref" sowie das Klappfeld
  (GUI-Phase 14, Abschnitt 43).
