## Command line {#cheat.command-line}

{{generated:command-line}}

Examples:

| Command | Effect |
|---|---|
| `AVTail.exe C:\logs\app.log` | open one file |
| `AVTail.exe "C:\logs\*.log"` | open all `.log` files of the folder, sorted by name |
| `AVTail.exe D:\logs\**\error*.log` | search all subfolders |
| `AVTail.exe 1:a.log 2:b.log` | `a.log` in the first, `b.log` in the second view |
| `AVTail.exe --fast-open="Service X"` | open the files of a Fast Open group |
| `AVTail.exe --log --log-level=Dbg app.log` | with a diagnostic log |
| `AVTail.exe --config-file=D:\tools\avtail.toml` | use a configuration file |
| `AVTail.exe --export-config=backup.toml` | export the configuration and exit |

See also: [Globbing](#cheat.globbing), [Command line](#files.command-line).
