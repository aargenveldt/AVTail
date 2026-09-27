# Custom Control für Dateiinhalte

### Zusammenfassung dieser Session (Stand 2026-09-19, Projekt: AVTail)

**Kontext:** AVTail ist ein rohes Win32-C++-Tail-Tool (kein Framework, siehe docs/Decisions.md). Layer-Architektur zu Sitzungsbeginn: `FileWindow` → `FileWatchHandler` → `TextDecoder`/`FileViewManager` (Rohbytes→Zeilen), noch ohne GUI-Anzeige.

**Hauptaufgabe – Custom Control zur Textanzeige (Phase 1):**

- Vor der Umsetzung zwei Rückfragen gestellt und vom Nutzer entschieden: (1) Datenquelle = statischer Demo-Puffer statt sofortiger `FileViewManager`-Anbindung, (2) vertikaler Rollbalken = zeilenanzahl-basiert über den geladenen Puffer statt sofort dateigrößen-orientiertes virtuelles Scrollen.
- Umgesetzt: `avtail::TextViewControl` (src/TextViewControl.h/.cpp) – owner-drawn Win32-Kindfenster, native Scrollbalken (kein Wrap), Tastatur-/Mausrad-Navigation, Schrift-Fallback Cascadia Mono→Consolas→Courier New (10pt, schwarz/weiß), Doppelpufferung, Auto-/Manuell-Modus mit den beiden Standard-Policies aus der Spezifikation fest verdrahtet (Scrollen weg vom Ende verlässt Automodus, Erreichen des Endes reaktiviert ihn). `SetLines()`/`AppendLines()`-API, `tail`-typisch: öffnet am Dateiende und folgt dort.
- Eingebunden in `main.cpp` (Kindfenster + Demo-Timer, der testweise Zeilen anhängt) und `CMakeLists.txt`.
- Gebaut (VS2022-Toolset nötig, nicht die im System vorhandene "VS 18"-Vorschauversion – deren MSVC-Header sind intern inkonsistent) und per Screenshot-gestütztem Win32-Automatisierungstest verifiziert: Rendering, Auto-Follow, Verlassen/Wiedereintritt Automodus, horizontales Scrollen inkl. Sonderfall "kurze Zeile bei Rechts-Scroll unsichtbar", Resize.
- Alle nicht umgesetzten Spec-Punkte (echte Datei-Anbindung, dateigrößen-orientiertes Scrollen, Tabs, Nicht-Standard-Policy-Optionen, konfigurierbare Schrift/Farben, Suchhervorhebung, Textmarkierung, Status-Symbol-Rand, Spaltenansicht, DPI-Rescaling, automatisierte Tests) als Abschnitt 13 in docs/Decisions.md dokumentiert.
- **Commit:** `c637668` auf `master` – "Add TextViewControl: minimal owner-drawn text display custom control".

**Nebenthema – Push-Benachrichtigungen (Claude-Code-App, nicht AVTail-Code):**

- Erklärt: `PushNotification`-Tool sendet Desktop-Banner immer, Handy-Push nur wenn die Session mit "Remote Control" verbunden ist.
- Setup fürs Smartphone geklärt (Claude-App installieren, gleicher Account, Benachrichtigungen erlauben, `/config`-Push-Schalter).
- Drei App-Benachrichtigungseinstellungen (`task_complete_notifications`, `permission_request_notifications`, `question_notifications`) explizit auf "banner" gesetzt.
- Test-Pushes schlugen fehl: zunächst "Session aktiv" (Unterdrückung bei frischer Nutzerinteraktion), nach künstlicher Wartepause (Hintergrund-Agent) dann klar "Remote Control inactive" – **diese laufende Desktop-Session lässt sich nachträglich nicht mit Remote Control verbinden**, das geht nur beim Start einer Session.
- Account-Standard "Neue Sessions automatisch mit Remote Control verbinden" war bereits aktiv (nichts zu ändern) → **eine neu gestartete Session sollte Push-Tests unterstützen, diese hier nicht.**

**Wichtiger Hinweis für den neuen Chat:** Laut docs/ToDo.md (bereits vorhanden, jüngste Einträge bis "Abschnitt 17", Pfade unter `src/AVTail/...`) ist die Codebasis seit dieser Session bereits deutlich weitergewachsen (u.a. `ManualWindowPlanner`, Verzeichnis-Umstrukturierung, Robustheits-Feature für extrem lange Zeilen). Vor Weiterarbeit unbedingt aktuellen Code-/Doku-Stand (docs/Decisions.md, docs/ToDo.md, `git log`) neu einlesen statt auf Basis dieser Zusammenfassung anzunehmen, der hier beschriebene Stand sei noch aktuell.