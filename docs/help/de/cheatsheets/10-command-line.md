## Kommandozeile {#cheat.command-line}

{{generated:command-line}}

Beispiele:

| Befehl | Wirkung |
|---|---|
| `AVTail.exe C:\logs\app.log` | eine Datei öffnen |
| `AVTail.exe "C:\logs\*.log"` | alle `.log`-Dateien des Ordners öffnen, nach Namen sortiert |
| `AVTail.exe D:\logs\**\error*.log` | alle Unterordner durchsuchen |
| `AVTail.exe 1:a.log 2:b.log` | `a.log` in der ersten, `b.log` in der zweiten Ansicht |
| `AVTail.exe --fast-open="Service X"` | die Dateien einer Fast-Open-Gruppe öffnen |
| `AVTail.exe --log --log-level=Dbg app.log` | mit Diagnose-Log |
| `AVTail.exe --config-file=D:\tools\avtail.toml` | eine Konfigurationsdatei verwenden |
| `AVTail.exe --export-config=backup.toml` | die Konfiguration exportieren und beenden |

Siehe auch: [Globbing](#cheat.globbing), [Kommandozeile](#files.command-line).
