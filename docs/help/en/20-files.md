# Opening files {#files}

AVTail opens text files of any size: only the part you look at is read.
A file can be opened while another program is still writing to it.

## Open a file {#files.open}

- **File › Open...** (<kbd>Ctrl+O</kbd>) shows the open dialog. "Follow
  Tail" there decides whether the new tab starts at the end of the file
  and follows it (preselected; see [Opening Files](#options.opening)).
- **Drag and drop:** drag files from the Explorer onto any part of the
  window. Each file opens in its own tab with Follow Tail on. With two views,
  the file opens in the view under the mouse pointer.
- **File › Open Recent Files** lists the files opened last; the digits 0-9
  choose an entry directly.
- **Command line:** see [Command line](#files.command-line).

Paths may contain wildcards (`*`, `?`, `[...]`, `**`); every matching file
opens in its own tab, sorted by name. See the
[Globbing cheat sheet](#cheat.globbing). If a pattern matches more than 50
files, AVTail asks first (the limit is an option). Searching large folder
trees shows a progress window that can be cancelled.

If a file is already open, AVTail opens it only once by default. The option
"Ask before opening files that are already open" offers to open it again
instead.

## Monitoring and rollover {#files.monitoring}

AVTail checks open files for changes about ten times per second.

- **New lines** appear at the end. With Follow Tail on, the view moves along.
- **Rollover:** when a log file is renamed and a new one is created, or the
  file is emptied and written anew, AVTail notices it and starts again at the
  beginning of the new content.
- **Truncation:** a file that becomes shorter is shown from the start again.
- **Deleted file:** the tab stays open and shows the last known content; when
  the file reappears, AVTail continues with it.
- Very long lines are split for display at a maximum length (option
  `MaxLineMiB` on the page [Advanced](#options.advanced)).

## Encoding and line endings {#files.encoding}

The encoding is detected automatically when a file is opened: byte order
marks (UTF-8, UTF-16 LE/BE), otherwise a check of the content (UTF-8 or the
ANSI code page as fallback).

- The **Encoding** box in the toolbar and **View › Encoding** change the
  encoding of the active tab. "Auto" returns to the detection.
- **View › Encoding › Code Page...** sets any Windows code page by number
  (for example 1252 or 850). Typing a number into the toolbar box does the
  same.
- Defaults for new tabs (encoding, fallback, ANSI code page, line endings)
  are set on the page [Encoding & Line Endings](#options.encoding); a
  configuration set can set its own encoding.

Line endings: by default both CR+LF and a single LF (and CR) end a line.

## Fast Open {#files.fast-open}

A **Fast Open group** is a named list of files and patterns that open
together with one command - for example "all logs of today of service X".

- **File › Fast Open › group** opens all files of the group. The submenu
  exists only while at least one group is enabled; its tooltips show name
  and description.
- `--fast-open=<name>` on the command line does the same; it may be given
  several times.
- Files that are already open are not opened again.
- Missing files and patterns without a match are reported together in one
  notice.

An entry of a group is

- a **path** to a file (absolute, or relative to the base folder of the
  group),
- a **glob pattern** such as `D:\logs\{x:DATE}\*.log`, or
- a **regular expression** that is matched against the file names in a
  folder (optionally including subfolders).

Paths, patterns and folders may contain [macros](#files.fast-open.macros)
such as the current date, and environment variables such as `%TEMP%`.

### Fast Open Groups dialog {#files.fast-open.dialog}

**File › Fast Open Groups...** manages the groups. Changes act directly on
the selected group or entry; OK saves them, Cancel discards everything.

- **Groups:** New, Copy, Delete, Clear. Each group has a unique **Name**,
  an optional **Description**, **Enabled** (disabled groups are hidden from
  the menu but kept) and an optional **Base folder** for relative entries
  (empty = the current folder at program start).
- **Entries:** Add, Remove, Move up, Move down - the order of the entries is
  the order of the tabs.
- **Glob / Regex:** the kind of the entry. For a regular expression, enter
  the **Folder** to search and whether to **Include subfolders**; the
  expression is matched (unanchored) against the path relative to the folder.
- **Test path** checks a path against the entry.
- **Preview...** shows the expanded pattern and the files it finds now.
- **Insert macro:** choose a macro, click **Insert** to put it at the cursor
  of the last used field (Pattern, Folder, Base folder). The **i** button
  shows the parameters, format elements and live examples.

### Macros {#files.fast-open.macros}

Macros are written as `{x:NAME[:Param][:Format]}`. Names are not case
sensitive.

| Macro | Value | Param | Default format |
|---|---|---|---|
| `{x:DATE}` | current date | offset in days, e.g. `-1` = yesterday | `yyyy-MM-dd` |
| `{x:TIMESTAMP}` | local date and time | offset as time span `[+-][d.]HH:mm:ss[.fff]` | `yyyyMMdd-HHmmss` |
| `{x:TIMESTAMPUTC}` | UTC date and time | as TIMESTAMP | `yyyyMMdd-HHmmss` |

Format elements for DATE: `d`, `dd` (day), `M`, `MM` (month), `MMM` (JAN,
FEB, ...), `MMMM` (January, ...), `yy`, `yyyy` (year), `.` (date separator of
the system); `\` takes the next character literally. TIMESTAMP accepts the
custom .NET date and time formats (`HH`, `mm`, `ss`, `fff`, `tt` ...), with
English names.

Examples:

| Input | Result (on 6 December 2026) |
|---|---|
| `{x:DATE}` | `2026-12-06` |
| `{x:DATE:-1:yyyyMMdd}` | `20261205` |
| `{x:DATE::MMM}` | `DEC` |
| `app-{x:DATE}*.log` | `app-2026-12-06*.log` |

In a regular expression the expanded value is escaped; in a glob pattern a
`[` from the value is written as `[[]`. The same macros can be used in
[filter expressions](#filter.input) (expanded once when the filter starts).

## Command line {#files.command-line}

```
AVTail.exe [options] [files or patterns ...]
```

- Each file opens in its own tab; wildcards are expanded by AVTail.
- `2:C:\logs\*.log` opens the files in the second view.
- Parameters also work with `/` instead of `--`, values then follow a colon
  (`/log-level:Dbg`).
- `--help` writes the overview to the console, `--help-panel` shows it in a
  window.

All parameters are listed on the [command line cheat sheet](#cheat.command-line).

## Closing tabs {#files.close}

- **File › Close** (<kbd>Ctrl+W</kbd>), the middle mouse button on a tab, or
  the Close button of the toolbar close the active tab.
- **Close other**, **Close right**, **Close left** and **Close all** close
  several tabs of the view with the focus (also in the tab context menu).
- Closing a tab stops its filter and a running spool.
