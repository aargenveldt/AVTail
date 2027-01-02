# Fehlerbehebung {#troubleshooting}

| Problem | Was zu prüfen ist |
|---|---|
| Sonderzeichen sehen falsch aus | die Kodierung des Tabs (Feld Encoding der Symbolleiste); UTF-8, UTF-16 oder eine Codepage versuchen - siehe [Kodierung](#files.encoding) |
| Die Ansicht wandert nicht mit neuen Zeilen mit | Follow Tail ist pausiert (bernsteinfarbene Markierung): <kbd>Ctrl+End</kbd> oder Klick auf die Hinweisleiste - siehe [Follow Tail](#views.follow-tail) |
| Der Filter findet nichts | Regex oder Textsearch, Ignore Case, Whole word und Invert match neben der Eingabe; eine Gruppe mit <kbd>Ctrl+E</kbd> öffnen |
| Der Filter zeigt Treffer verspätet | eine [Scoped group](#filter.scoped-groups) hält Treffer zurück, bis ihre Gruppe entschieden ist |
| Die Eingabe blinkt | der reguläre Ausdruck ist ungültig; die Kopfzeile zeigt den Fehler |
| Highlighting fehlt | der Tab verwendet einen anderen Konfigurationssatz (Feld der Symbolleiste); die Regel steht unter einer Whole-line-Regel ohne "Always" - siehe [Priorität](#highlighting.rules) |
| Ein Wildcard-Muster öffnet nichts | versteckte Dateien und Ordner passen nur auf Muster, die mit einem Punkt beginnen; das Muster im Fast-Open-Dialog mit Preview prüfen |
| Einstellungen werden nicht gespeichert | AVTail verwendet möglicherweise eine schreibgeschützte Konfigurationsdatei - siehe [Speicherort](#options.storage) |

## Diagnose-Logging {#troubleshooting.logging}

Für schwer nachstellbare Probleme kann AVTail ein Diagnose-Log schreiben.

- Einschalten auf der Seite [Diagnostic Logging](#options.logging) oder für
  einen einzelnen Lauf mit `--log` (und `--log-level=Dbg` für mehr Details).
- Standarddatei: `%LOCALAPPDATA%\Aargenveldt\AVTail\AVTail.log`; ältere
  Dateien werden als Generationen aufbewahrt.
- Level: Err, Wrn, Inf (Standard), Dbg, Trc, Vbs - jedes schließt die
  vorherigen ein.
- **Help › Write Diagnostic State to Log** schreibt den aktuellen Zustand
  (Fenster, Tabs, Konfigurationssätze, Einstellungen, Speicher) unabhängig
  vom Level.
- Mehrere Instanzen schreiben in dieselbe Datei; jede Zeile nennt ihren
  Prozess.
- Nach einem Absturz kann AVTail ein Absturzabbild schreiben (Option "Write a
  crash dump").

# Dialoge {#dialogs}

Übersicht der Dialoge und wo sie beschrieben sind:

| Dialog | Geöffnet mit | Thema |
|---|---|---|
| Open | File › Open..., <kbd>Ctrl+O</kbd> | [Eine Datei öffnen](#files.open) |
| Fast Open Groups | File › Fast Open Groups... | [Dialog Fast Open Groups](#files.fast-open.dialog) |
| Save Filter Results, Start Spooling | <kbd>Ctrl+S</kbd>, <kbd>Ctrl+Shift+S</kbd> | [Speichern und spoolen](#filter.export) |
| Goto Line | <kbd>Ctrl+G</kbd> | [Goto Line](#views.goto) |
| Find | <kbd>Ctrl+F</kbd> | [Find](#views.find) |
| Code Page, Font, Font Options | View › Encoding, View › Font | [Kodierung](#files.encoding), [Darstellung](#views.display) |
| Highlighting | <kbd>Ctrl+H</kbd> | [Highlighting-Dialog](#highlighting.dialog) |
| Favorites | <kbd>Ctrl+Shift+D</kbd> | [Favoriten-Dialog](#favorites.dialog) |
| Gruppen bearbeiten | <kbd>Ctrl+E</kbd> | [Dialog zum Bearbeiten von Gruppen](#filter.groups.dialog) |
| Configuration Sets, Add References | <kbd>Ctrl+Shift+K</kbd> | [Dialog der Konfigurationssätze](#config-sets.dialog), [Referenzen](#config-sets.references) |
| Options | Tools › Options... | [Optionen](#options) |
| Export / Import Configuration | Menü Tools | [Export und Import](#options.transfer) |
| Hilfe, Cheat-Sheets | <kbd>F1</kbd>, Menü Help | [Hilfefenster](#help.window) |
| About, Licenses | Menü Help | [Über AVTail](#about) |

In jedem Dialog zeigt <kbd>F1</kbd> sein Thema.

# Über AVTail {#about}

**Help › About** zeigt die Version von AVTail (mit Build-Nummer und der
Architektur des Builds, x64 oder x86), einen Link
auf die Projektseite bei GitHub und die Versionen der enthaltenen
Komponenten. **Help › Licenses...** (auch der
Button Licenses... im About-Dialog) zeigt die Lizenz von AVTail und die
Lizenztexte der enthaltenen Komponenten.

AVTail ist freie Software unter der MIT-Lizenz: Es darf verwendet, kopiert,
verändert und weitergegeben werden, auch in veränderten Fassungen, solange
der Copyright-Vermerk und der Lizenztext erhalten bleiben
(`Copyright (c) 2026-2027 aargenveldt (https://github.com/aargenveldt/AVTail)`).

Enthaltene Komponenten:

- PCRE2 - die Engine für reguläre Ausdrücke,
- toml++ - Lesen der Konfigurationsdateien,
- Fugue Icons - Symbole der Symbolleiste.

AVTail ist eine einzelne Programmdatei ohne Installation. Es läuft unter
Windows 7 SP1 und neuer.
