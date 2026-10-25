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

Aktuell sind alle unten genannten Werte feste Konstanten oder
Default-Parameter im Code (Kommandozeile/Konfigurationsdatei existieren noch
nicht) – Fundstelle jeweils angegeben.

### Puffer-/Fenstergrößen und Zeittakte

- **Manueller Anzeigepuffer – Fenstergröße:**
  `ManualWindowPlanner::Config::windowSize` (Standard 1 MiB), Abschnitt 15.
- **Manueller Anzeigepuffer – Reload-Triggergrenze (Sicherheitsabstand):**
  `ManualWindowPlanner::Config::reloadMarginBytes` (Standard 100 KB),
  Abschnitt 15. Perspektivisch evtl. zusätzlich/alternativ als
  Bildschirmseiten-Vielfaches statt fixer Byte-Zahl (siehe Abschnitt 15,
  "Verworfene Alternative").
- **Follow-Fenster (Rohbytes) beim `FileWatchHandler`:**
  Konstruktorparameter `followWindowSize` von `FileWatchHandler`/
  `FileViewManager` (Standard 1 MiB), Abschnitt 11. Aktuell nirgends von
  `main.cpp` überschrieben.
- **Follow-Zeilenpuffer-Budget bei `TextViewControl`:** eigenständig von
  obigem – begrenzt, wie viel *dekodierten* Zeileninhalt
  `TextViewControl::followLines_` vorhält, unabhängig von der
  Rohbyte-Fenstergröße des `FileWatchHandler`. Aktuell
  `kFollowLinesBudgetBytes` (4 MiB, Rohbyte-*Spanne* der Zeilen, nicht
  dekodierte Größe) in `src/AVTail/TextViewControl.cpp`, Abschnitt 15. Siehe
  Abschnitt 16 (Speicherbedarf) zum Zusammenhang mit dem tatsächlichen
  Speicherverbrauch.
- **Zykluszeit für Datei-Änderungs-Polling:** Konstruktorparameter
  `pollInterval` von `FileWatchHandler`/`FileViewManager` (Standard 100 ms),
  Abschnitt 11.
- **Debounce-Schwelle "Datei gelöscht":** `kConsecutiveErrorsBeforeDeletedEvent`
  (Standard 3 Zyklen, `src/Common/FileWatchHandler.cpp`), Abschnitt 11 –
  niedrige Priorität, aber am selben Zeittakt hängend wie die Polling-Zykluszeit.
- **Follow-Modus – harte Obergrenze für eine unterminierte Zeile:**
  `StreamingTextDecoder::kDefaultMaxLineBytes`/Konstruktorparameter
  `maxLineBytes` (Standard 8 MiB, durchgereicht über
  `FileViewManager`s Konstruktorparameter gleichen Namens), Abschnitt 17.
- **Manueller Modus – Obergrenze für aufeinanderfolgende erfolglose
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
  (Event, aktueller Wert, Änderungserkennung) steht bereits bis `main.cpp`,
  dort aber bewusst nur als `OutputDebugStringW`-Diagnose verdrahtet, noch
  ohne sichtbare GUI-Anzeige (kein Statuszeilen-Control existiert bisher
  überhaupt in `TextViewControl`/`main.cpp`).
- Adaptive Fenstervergrößerung (Maßnahme 1 aus der ursprünglichen
  Diskussion) wurde nicht umgesetzt – bewusst zurückgestellt, da Maßnahme 2
  allein bereits die geforderte Konsistenz/Speichersicherheit liefert; bei
  Bedarf später nachrüstbar, ohne die jetzige Lösung zu verwerfen.

### Ausgabeformat/Darstellung

- **Schriftart:** aktuell feste Fallback-Kette Cascadia Mono → Consolas →
  Courier New (`kFontFallbackChain`, seit Abschnitt 21 in
  `src/AVTail/TextViewBase.cpp`), Abschnitt 13.
- **Schriftgröße:** `kDefaultFontPointSize` (10 pt), gleiche Datei.
- **Schriftschnitt/Auszeichnung** (fett, kursiv, unterstrichen,
  durchgestrichen, doppelt durchgestrichen, gesperrt): je Highlighting-Regel
  bereits unterstützt (Abschnitt 18) - nur die Standardschrift der Zeile
  selbst (ohne jede Regel) kennt weiterhin keine Auszeichnung.
- **Zeilenabstand:** aktuell reine Font-Metrik ohne Zusatzabstand
  (`lineHeightPx_ = tmHeight + tmExternalLeading`), kein eigener
  konfigurierbarer Wert. Die Zeilen*höhe* selbst ist seit Abschnitt 18 pro
  Zeile variabel (an den tatsächlichen Bedarf angepasst), das ist davon
  unabhängig.
- **Text-/Hintergrundfarbe:** `kTextColor`/`kBackgroundColor`
  (`src/AVTail/TextViewBase.cpp`), Abschnitt 13.
- Weitere, geringer priorisierte Kandidaten aus derselben Schicht: horizontale
  Bildlauf-Schrittweite (aktuell eine Zeichenbreite), Bild-Hoch/-Runter-
  Überlappung (aktuell fix eine Zeile lt. Spezifikation) – beide in
  `TextViewBase` (gilt damit für Haupt- und Trefferansicht), Abschnitt 13.

### Verhalten

- **Automatikmodus – (De-)Aktivierungs-Policy:** aktuell nur die beiden
  Standard-Policies aus der Spezifikation fest verdrahtet (Scrollen weg vom
  Ende verlässt den Automodus; Erreichen des Endes reaktiviert ihn) – die
  jeweilige Nicht-Standard-Alternative ("Automodus nur manuell
  (de-)aktivieren" / "Automodus halten, auch bei manuellem Scrollen") ist
  nicht umgesetzt. Siehe Abschnitt 13 ("Noch offen") und Abschnitt 15
  (`ScrollVerticalTo()`/`ResumeFollowing()`).
- **Zeilenende-Modus:** aktuell fest `LineEndingMode::CrAndLf` in
  `main.cpp` verdrahtet, obwohl `FileViewManager` `Lf`/`Cr` bereits
  unterstützt, Abschnitt 12/14.
- **Kodierung:** Auto-Erkennung vs. feste Kodierung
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
  inkl. variabler Zeilenhöhe, siehe Abschnitt 18. In `main.cpp` weiterhin
  nur über eine fest verdrahtete Beispiel-Regelliste angebunden (analog
  zum früheren synthetischen Demo-Puffer, Abschnitt 13) – die eigentliche
  Konfigurierbarkeit ist der nächste Punkt:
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
- **Konfigurationskandidaten aus der Engine selbst** (aktuell nur als
  Programmcode in `main.cpp`/`Highlighting.h`-Defaults gesetzt, Abschnitt
  18): Standard-Trennzeichenliste sowie die drei Zeichenklassen-Schalter
  (`WordBoundaryConfig::separatorChars`/`includeWhitespaceClass`/
  `includePunctuationClass`/`includeControlClass`); je Regel
  `caseInsensitive`/`wholeWord`/`invert`/`highlightAlways`
  (`HighlightRule`) sowie die eigentlichen Muster/Stile selbst (das ist
  letztlich identisch mit "das Regelwerk konfigurierbar machen" oben).
- **Grundlinie vs. vertikal zentriert** ([10], Abschnitt "Optionen für das
  Highlighting") – Rendering-seitig umgesetzt (`TextViewBase::
  VerticalAlignment`, Standard `SharedBaseline`; `Centered` per trivialem
  Ansatz ohne Grundlinien-Ausgleich, siehe Abschnitt 18 "Zweiter
  Ausrichtungsmodus"). Noch offen: die eigentliche Konfigurationsanbindung
  – `SetVerticalAlignment()` hat bisher keinen Aufrufer außer dem
  Default-Konstruktorwert, da es weder CLI/Konfigurationsdatei noch eine
  GUI-Option dafür gibt.

### Zeilen-Filterung

- **Maximalgröße der Ergebnisliste:** `FilterResultStore::Config::maxBytes`
  (Standard 8 MiB ≙ 524288 Treffer à 16 Bytes, [11]), Abschnitt 20. Im
  Modus CF+T dauerhaft eine Page mehr erlaubt.
- **Page-Größe der Ergebnisliste:** `FilterResultStore::Config::pageBytes`
  (Standard 100 KiB ≙ 6400 Treffer, [11]), Abschnitt 20. Beide Werte
  werden aktuell nur über den Konstruktor von `LineFilterEngine`
  durchgereicht, `main.cpp` nutzt die Defaults.
- **Blockgröße des CF-Durchlaufs:** `LineFilterEngine::kCurrentFileChunkBytes`
  (1 MiB), Abschnitt 20 – niedrige Priorität.
- **Event-Takt der Filterung:** `LineFilterEngine::kEventInterval` (100 ms,
  Fortschritt/Treffer gebündelt), Abschnitt 20 – niedrige Priorität.
- **Thread-Priorität des CF-Durchlaufs:** fest `THREAD_PRIORITY_BELOW_NORMAL`
  (`LineFilterEngine::WorkerMain()`), Abschnitt 20 – niedrige Priorität.
- **Filterausdrücke selbst** (je Ausdruck `SearchPattern`: Modus,
  Muster, `caseInsensitive`, `wholeWord`) sowie die Wortgrenzen-Konfiguration
  der Filterung (`WordBoundaryConfig`, eigene Instanz neben der des
  Highlightings): aktuell fest verdrahtet in `main.cpp`
  (`BuildExampleFilters()`), Steuerung nur über F5–F9. Offen analog zum
  Highlighting: Verwaltung/Persistenz/GUI der Filterlisten.
- **Trefferansicht – Fenstergröße/Nachladegrenze:**
  `FilterResultView::kWindowHits` (600 Einträge),
  `kWindowTextBudgetBytes` (2 MiB Rohtext), `kReloadMarginRows`
  (100 Zeilen), Abschnitt 23.
- **Trefferansicht – Lesebündelung:** `FilterLineReader::kMaxGapBytes`
  (4 KiB) und `kMaxRunBytes` (1 MiB), Abschnitt 23 – niedrige Priorität.
- **Trefferansicht – Layout:** Startaufteilung Haupt-/Trefferansicht
  (60/40, `ShowFilterView()` in `main.cpp`), Trennerbreite `kSplitterPx`
  (6 px), Mindesthöhe je Bereich `kMinPanePx` (60 px), Abschnitt 23.
  Perspektivisch auch: zuletzt benutzte Aufteilung merken.
- **Trefferansicht – Marker-Zeichen/-Farbe:** `kMarkerEvicted`/
  `kMarkerMissing`/`kMarkerGap` (↑/↓/…, je 20) und `kMarkerColor` (grau),
  `FilterResultView`, Abschnitt 23 – niedrige Priorität.

### Diagnose

- **Logging – Mindest-Level und Zieldatei:** Modul (`avtail::log`) ist
  implementiert (Abschnitt 10), aber Aktivierung/Konfiguration (ob überhaupt
  geloggt wird, wohin, ab welchem Level) ist nirgends verdrahtet.

### Nicht als Kandidat vorgesehen (bewusst)

- Mausrad-Zeilen pro Rastung: liest bereits die System-Einstellung
  (`SPI_GETWHEELSCROLLLINES`) – eine eigene App-Konfiguration würde diese
  nur überschreiben, ohne erkennbaren Zusatznutzen.
- `kScrollRangeMax` (Rollbalken-Skalierungsauflösung, Abschnitt 15): rein
  technische Implementierungskonstante ohne sichtbares Nutzerverhalten dahinter.
