## Globbing {#cheat.globbing}

Wildcards in Dateinamen auf der Kommandozeile, im Öffnen-Dialog, in
[Fast-Open](#files.fast-open)-Gruppen und in den Namensmustern der
[Konfigurationssätze](#config-sets).

| Muster | Passt auf |
|---|---|
| `*` | beliebig viele Zeichen, nicht `\` oder `/` |
| `?` | genau ein Zeichen, nicht `\` oder `/` |
| `**` | beliebig viele Ordnerebenen, auch keine (als eigener Pfadteil) |
| `[abc]` | eines der Zeichen |
| `[a-z]` | ein Zeichen aus dem Bereich |
| `[!abc]` | ein Zeichen, das nicht in der Klasse ist |
| `[[]` | ein wörtliches `[` |

- `\` und `/` trennen beide Ordner. Groß- und Kleinschreibung werden nicht
  unterschieden.
- Wildcards dürfen in jedem Teil des Pfads stehen: `C:\logs\srv*\app.log`.
- Relative Muster beginnen im aktuellen Ordner (Fast Open: im Basisordner
  der Gruppe). Umgebungsvariablen wie `%TEMP%` werden zuerst ersetzt.
- Versteckte und Systemdateien und -ordner sowie Namen, die mit `.`
  beginnen, passen nur, wenn der Musterteil wörtlich ist oder selbst mit `.`
  beginnt.
- Geöffnet werden nur Dateien, sortiert nach Pfad in natürlicher
  Zahlenreihenfolge (`app2.log` vor `app10.log`). Jede Datei öffnet sich nur
  einmal.
- `**` folgt keinen Links oder Junctions.
- Ein Name, der `[` enthält und so existiert, öffnet sich direkt.
- `--no-glob` auf der Kommandozeile schaltet die Auflösung ab.

### Beispiele {#cheat.globbing.examples}

| Muster | Öffnet |
|---|---|
| `C:\logs\*.log` | alle `.log`-Dateien in `C:\logs` |
| `C:\logs\**\*.log` | alle `.log`-Dateien in `C:\logs` und allen Unterordnern |
| `app-202?-*.log` | `app-2026-12.log`, `app-2025-01.log`, ... |
| `server[12].log` | `server1.log`, `server2.log` |
| `trace[!0-9]*.txt` | `traceA.txt`, aber nicht `trace1.txt` |
| `%TEMP%\setup*.log` | Setup-Logs im Temp-Ordner |
| `D:\logs\{x:DATE}\*.log` | der Ordner von heute (Fast-Open-Makro) |
| `**\*web*.log` | Muster eines Konfigurationssatzes: jedes Web-Log |

### Makros {#cheat.globbing.macros}

| Makro | Beispielergebnis |
|---|---|
| `{x:DATE}` | `2026-12-06` |
| `{x:DATE:-1}` | gestern |
| `{x:DATE::yyyyMMdd}` | `20261206` |
| `{x:DATE::dd.MM.yyyy}` | `06.12.2026` (mit dem Datumstrenner des Systems, z.B. `/` bei US-Einstellungen; `dd\.MM\.yyyy` schreibt immer Punkte) |
| `{x:TIMESTAMP::yyyyMMdd-HH}` | `20261206-14` |
| `{x:TIMESTAMPUTC:-01:00:00}` | UTC vor einer Stunde |

Details: [Makros](#files.fast-open.macros).
