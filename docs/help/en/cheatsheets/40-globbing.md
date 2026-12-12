## Globbing {#cheat.globbing}

Wildcards in file names on the command line, in the open dialog, in
[Fast Open](#files.fast-open) groups and in the name patterns of
[configuration sets](#config-sets).

| Pattern | Matches |
|---|---|
| `*` | any number of characters, not `\` or `/` |
| `?` | exactly one character, not `\` or `/` |
| `**` | any number of folder levels, also none (as a path part of its own) |
| `[abc]` | one of the characters |
| `[a-z]` | one character of the range |
| `[!abc]` | one character not in the class |
| `[[]` | a literal `[` |

- `\` and `/` both separate folders. Upper and lower case are not
  distinguished.
- Wildcards may appear in every part of the path: `C:\logs\srv*\app.log`.
- Relative patterns start in the current folder (Fast Open: the base folder
  of the group). Environment variables such as `%TEMP%` are replaced first.
- Hidden and system files and folders, and names starting with `.`, are only
  matched when the pattern part is literal or itself starts with `.`.
- Only files are opened, sorted by path with natural number order
  (`app2.log` before `app10.log`). Each file opens only once.
- `**` does not follow links or junctions.
- A name that contains `[` and exists as it is opens directly.
- `--no-glob` on the command line turns the expansion off.

### Examples {#cheat.globbing.examples}

| Pattern | Opens |
|---|---|
| `C:\logs\*.log` | all `.log` files in `C:\logs` |
| `C:\logs\**\*.log` | all `.log` files in `C:\logs` and all subfolders |
| `app-202?-*.log` | `app-2026-12.log`, `app-2025-01.log`, ... |
| `server[12].log` | `server1.log`, `server2.log` |
| `trace[!0-9]*.txt` | `traceA.txt`, but not `trace1.txt` |
| `%TEMP%\setup*.log` | setup logs in the temp folder |
| `D:\logs\{x:DATE}\*.log` | the folder of today (Fast Open macro) |
| `**\*web*.log` | configuration set pattern: any web log |

### Macros {#cheat.globbing.macros}

| Macro | Example result |
|---|---|
| `{x:DATE}` | `2026-12-06` |
| `{x:DATE:-1}` | yesterday |
| `{x:DATE::yyyyMMdd}` | `20261206` |
| `{x:DATE::dd.MM.yyyy}` | `06.12.2026` (with the date separator of the system, e.g. `/` with US settings; `dd\.MM\.yyyy` always writes dots) |
| `{x:TIMESTAMP::yyyyMMdd-HH}` | `20261206-14` |
| `{x:TIMESTAMPUTC:-01:00:00}` | UTC one hour ago |

Details: [Macros](#files.fast-open.macros).
