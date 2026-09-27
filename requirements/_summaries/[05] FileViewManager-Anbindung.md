# FileViewManager-Anbindung

### Zusammenfassung dieses Gesprächs

**Auftrag:** `TextViewControl` an `FileViewManager` anbinden — echte Datei-Anzeige statt des bisherigen Demo-Puffers/-Timers in `main.cpp`.

**Umgesetzte Änderungen:**

- FileViewManager.h/.cpp: neuer threadsicherer Getter `CurrentDecoderConfig()` (liefert die volle `DecoderConfig`, nicht nur `CurrentEncoding()`) — nötig, damit der UI-Thread `TextLine`-Bytes korrekt dekodieren kann.
- main.cpp: kompletter Umbau —
  - Dateipfad kommt jetzt über den ersten Kommandozeilen-Parameter (`CommandLineToArgvW`, robust bei Leerzeichen im Pfad); fehlt er, zeigt eine `MessageBoxW` einen Verwendungshinweis.
  - `FileViewManager`s Hintergrund-Thread-Callback wird per heap-allokiertem `LineChangeEvent` + `PostMessageW(hwnd, kLineChangeMessage, …)` auf den UI-Thread marshalled (`kLineChangeMessage = WM_APP+1`).
  - `WindowProc` übernimmt den Zeiger als `unique_ptr`, dekodiert die Zeilen und mapped `FileChangeKind`: `Loaded`/`Rotated`/`TruncatedInPlace` → `SetLines()`, `Appended`/`Overload` → `AppendLines()`, `Unchanged`/`Deleted` → keine Änderung.
  - Sauberes Herunterfahren: `WM_DESTROY` stoppt zuerst `FileViewManager` (joint den Thread), leert dann gezielt noch wartende `kLineChangeMessage`-Nachrichten aus der Queue (Leak-/Stale-HWND-Vermeidung), erst danach werden die `unique_ptr`s zurückgesetzt.
  - Fehlerfall `Start()` schlägt fehl → `MessageBoxW` + regulärer `DestroyWindow()`-Pfad.
- **Bewusst nicht angebunden:** `LineChangeEvent::pendingLeftover` (die live mitwachsende, noch nicht terminierte letzte Zeile) — `TextViewControl` hat keine "letzte Zeile ersetzen"-Operation dafür; zurückgestellt statt erzwungen.

**Verifikation:**

- Vollständiger Rebuild über VS2022 Developer Command Prompt + Ninja (`build/default`-Preset) erfolgreich.
- Alle bestehenden Smoke-Tests (`AVTailSmokeTests.exe`) grün.
- Manueller End-to-End-Test mit echter, wachsender Log-Datei: initiales Laden springt korrekt ans Dateiende (tail-Verhalten), zehn separat per Shell angehängte Zeilen erscheinen live im Auto-Modus (per Screenshot verifiziert), sauberes Beenden über den Fenster-Schließen-Button bestätigt.

**Doku:** docs/Decisions.md Abschnitt 14 neu hinzugefügt (dokumentiert alle Design-Entscheidungen der Anbindung); der entsprechende "Noch offen"-Punkt in Abschnitt 13 ist durchgestrichen und verweist dorthin.

**Commit:** `65f126e` "Wire TextViewControl to FileViewManager for real file watching" (musste einmal per `--amend` korrigiert werden, weil die vorgeschriebene `Co-Authored-By`-Zeile im ersten Versuch fehlte).

**Hinweis für den neuen Chat:** docs/ToDo.md zeigt inzwischen deutlich mehr Struktur (Abschnitte 15–17, `ManualWindowPlanner`, Pfade unter `src/AVTail/...` statt `src/...`) als zum Ende dieses Gesprächs bekannt war — das ist Stand aus späteren, hier nicht sichtbaren Sessions, nicht Teil dieser Arbeit. Die Konfigurationskandidaten aus dieser Anbindung (Kodierung, Zeilenende-Modus) sind dort bereits unter "Konfigurierbare Parameter (künftig)" erfasst; kein Nacharbeitsbedarf aus diesem Gespräch.