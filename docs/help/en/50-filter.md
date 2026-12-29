# Filter and search {#filter}

The filter collects the lines of a file that match a search text or a
regular expression into a separate result list, the **hit view**. It can
search the whole file, follow new lines, or both. Each tab has its own
filter.

A filter input can be a single expression or a **group**:

- a [list of expressions](#filter.groups) - a line is a hit if any of the
  expressions matches;
- a [scoped group](#filter.scoped-groups) - a trigger opens a group of
  lines, further expressions select lines within it, a terminator closes it.

To search for a single occurrence instead of collecting all hits, use
[Find](#views.find) (<kbd>Ctrl+F</kbd>).

## Filter area {#filter.panel}

The filter area is below the main view. <kbd>F8</kbd> (or the toolbar button
**Filter**) shows and hides it; <kbd>Shift+F8</kbd> puts the cursor into the
input line. Drag the separator to change the height.

**Header:**

| Element | Function |
|---|---|
| ![state](avtail:indicator/cf-tail) state symbol | green: running with Filter Tail, magenta: whole file without tail, gray: paused or idle |
| ![activity](avtail:meter/low) activity meter | hits per second during the last 3 seconds |
| ![start](avtail:button/start) Start / ![restart](avtail:button/restart) Restart | filter with the current input (<kbd>F9</kbd>, <kbd>Enter</kbd> in the input line) |
| ![pause](avtail:button/pause) Pause / Resume | pause or continue (<kbd>Ctrl+F9</kbd>) |
| ![stop](avtail:button/stop) Stop | end the filter, keep the results (<kbd>Shift+F9</kbd>) |
| ![clear](avtail:button/clear) Clear | discard the results; a running filter continues (<kbd>Ctrl+Shift+F9</kbd>) |
| Filter Tail | also filter the lines appended later (<kbd>F7</kbd>) |
| Follow | Follow Filter Tail: automatic, always, never (<kbd>Shift+F7</kbd>) |
| ![wrap](avtail:button/word-wrap) Word Wrap | word wrap in the hit view (also **View › Word Wrap in Filter Results**) |
| ![collapse](avtail:button/collapse) | collapse or expand the hit view (<kbd>F8</kbd>) |

The header also shows the state of a running spool and the error text of an
invalid expression. All symbols are explained on the
[filter area symbols cheat sheet](#cheat.filter-symbols).

Whether a header button shows a symbol, text or both is set for each button
on the page [Toolbar](#options.toolbar).

## Filter input {#filter.input}

The input line takes the search text or expression. The buttons next to it
set its options:

| Button | Option | Key |
|---|---|---|
| ![regex](avtail:input/regex) | Regex: the input is a regular expression (PCRE2) | <kbd>Alt+R</kbd> |
| ![text](avtail:input/text) | Textsearch: the input is plain text | <kbd>Alt+T</kbd> |
| ![case](avtail:input/ignore-case) | Ignore Case | <kbd>Alt+C</kbd> |
| ![word](avtail:input/whole-word) | Whole word (text search only) | <kbd>Alt+W</kbd> |
| ![invert](avtail:input/invert) | Invert match: lines that do **not** match | <kbd>Alt+I</kbd> |
| ![list](avtail:input/list) | list of favorites and history | <kbd>Alt+Down</kbd> |
| ![edit](avtail:input/edit-group) | edit the input as a group | <kbd>Ctrl+E</kbd> |

- An invalid regular expression makes the input blink and shows the error
  in the header.
- **The list** shows the favorites (a section that <kbd>Ctrl+Space</kbd>
  collapses) and the history of filter inputs. Groups are marked with
  ![group](avtail:input/group-list) (list of expressions) or
  ![scoped](avtail:input/group-scoped) (scoped group).
- When a group is chosen, the input line shows its name and becomes
  read-only; <kbd>Esc</kbd> leaves the group, <kbd>Ctrl+E</kbd> edits it.
- <kbd>Ctrl+D</kbd> adds the current input to the [favorites](#favorites).
- <kbd>Esc</kbd> three times quickly restores the input as it was when you
  started editing.
- Macros such as `{x:DATE}` are expanded once when the filter starts (see
  [Macros](#files.fast-open.macros)).

**Word boundaries** for "Whole word" are configurable on the page
[Highlighting & Search](#options.highlighting).

## Filter modes {#filter.modes}

| Mode | How to start | Searches |
|---|---|---|
| Current File (CF) | Start with Filter Tail off | the file from the start to the current end |
| Tail | Filter Tail on during a run, or Resume of a tail filter | only lines appended from now on |
| Current File + Tail | Start with Filter Tail on | the whole file, then continues with new lines |

- The end of the file is a moving target: lines written while the search
  runs are included.
- **Rollover** of the file starts the tail filter again at the beginning of
  the new file.
- **Follow Filter Tail** controls the hit view: *automatic* follows the
  newest hits when you are at the end of the list, *always* jumps to new
  hits, *never* leaves the list where it is. The default for new tabs is an
  option on the page [Follow Tail](#options.follow-tail).
- When the input is changed while the filter is paused, Resume still uses
  the old input; Restart uses the new one.

## Hit view {#filter.results}

The hit view lists the matching lines in file order. It behaves like the
[main view](#views.navigation): select, copy, find (<kbd>Ctrl+F</kbd>),
edit mode. Selecting a hit shows the same line in the main view.

The **gutter** on the left marks each hit with a symbol for the expression
that matched:

| Symbol | Meaning |
|---|---|
| ![hit](avtail:gutter/hit) | hit of a single expression |
| ![number](avtail:gutter/number) | hit of element n of a list of expressions (or a general element of a scoped group) |
| ![trigger](avtail:gutter/trigger) | trigger of a scoped group |
| ![terminator](avtail:gutter/terminator) | terminator of a scoped group |

Hover over a symbol to see the expression. Gray notice lines stand in for
missing parts: **↑** the oldest hits were dropped (the list reached its
maximum size), **↓** hits may be missing at the end (e.g. after Stop),
**…** a gap in the results.

The maximum size of the hit list (default 8 MiB) is an option on the page
[Filter](#options.filter). With a tail filter the oldest hits are dropped;
a Current File filter stops when the list is full.

## Columns {#filter.columns}

The hit view can show columns before the line text:

- **Line** - the line number in the file (counted while filtering; for a
  pure tail filter only if "Count the lines for Filter Tail" is on),
- **Time** - when the hit was found,
- **Groups** - the values of the capture groups of the regular expression,
  one column per group (named groups show their name). Control characters
  in a value appear as in the text ([special characters](#views.special-chars)).

Right-click the column header to switch columns on and off, to fit or
minimize them; <kbd>Ctrl+L</kbd> toggles **text only** (hides all columns).
Drag a separator to change a width, double-click it to fit. The defaults are
options on the page [Filter](#options.filter).

## Save and spool the results {#filter.export}

- **File › Save Filter Results...** (<kbd>Ctrl+S</kbd>) writes the hit view
  into a file. The dialog chooses the format (*Text only*, *All columns,
  TAB separated*, *JSON Lines*), the encoding, and "Append if the file
  exists".
- **File › Start Spooling...** (<kbd>Ctrl+Shift+S</kbd>) writes new hits
  continuously into a file, optionally after the current results ("Write
  current results first"). The tab shows a red dot
  ![spool](avtail:indicator/spool) and the header the spool state; the same
  command stops it.
- A spool stops at its limits: maximum file size, maximum duration, minimum
  free disk space (page [Filter](#options.filter)), on a write error or when
  the tab is closed. A notice names the reason.
- Both commands are also in the context menu of the hit view.

## Search groups {#filter.groups}

A **list of expressions** combines several search texts or expressions. A
line is a hit when one of them matches; they are tried in list order and
the first match counts. The gutter shows the number of the matching element.

Each element has its own options (Regex/Text, Ignore Case, Whole word,
Invert match) and an optional description. The group can have a name and a
description and can be saved as a [favorite](#favorites).

Example - all problems of a service:

```
1  Regex     \b(ERROR|FATAL)\b
2  Text      Connection refused       Ignore Case
3  Regex     took \d{4,} ms
```

Groups are created and changed in the [group editing dialog](#filter.groups.dialog).

### Group editing dialog {#filter.groups.dialog}

<kbd>Ctrl+E</kbd> or the pencil button next to the filter input open the
dialog for the current input; **Edit group...** in the favorites dialog
opens it for a favorite.

- **Type:** List of expressions or Scoped group (<kbd>Alt+L</kbd> /
  <kbd>Alt+G</kbd>); **New** (<kbd>Ctrl+N</kbd>) starts an empty group.
- **Name** and **Description** of the group.
- **Element list:** role symbol, options, expression, description. Select an
  element to edit it in the input line below.
- **Add**, **Update**, **Delete**, **Clear**, **Move up**, **Move down**;
  <kbd>Enter</kbd> in the input line updates the current element or adds a
  new one after it.
- **Macro help:** choose a macro, **Insert** puts it at the cursor; the
  **i** button explains it. For scoped groups this includes the trigger
  values `{x:TRIGGER:...}`.
- **Scoped group:** "Last element is the terminator" (<kbd>Alt+K</kbd>, or
  click the role symbol of the last element), **Max. lines per open group**,
  **Only one open group at a time**.
- **Save as favorite** / **Update favorite**, **Save as new**, **OK**,
  **Cancel**.

OK checks the group; if an element is invalid, the dialog stays open and the
status line names the problem. Opened from the filter area the dialog is not
modal and belongs to its tab: the main window can still be used, and OK
starts the filter with the group.

## Scoped groups {#filter.scoped-groups}

Some hits can only be recognized together with other lines - for example
all lines of one request, identified by an ID in its first line. A
**scoped group** does this:

- the **trigger** (first element) opens a group,
- the **general elements** select lines while the group is open,
- the optional **terminator** (last element) closes it.

```
Trigger      Request (?<id>\d+) started
Element 1    \[{x:T:id}\] .*(WARN|ERROR)
Terminator   Request {x:T:id} finished
```

A group is only reported when it is **confirmed**: at least one general
element matched. Then its trigger line, all element hits and the terminator
line are hits. Unconfirmed groups leave no trace. Therefore hits of an open,
undecided group are held back until it is decided.

- Values captured by a regular-expression trigger are used in the other
  elements with `{x:TRIGGER:n}` or `{x:TRIGGER:name}` (short `{x:T:...}`).
  They are inserted literally (escaped in regular expressions).
- Several groups can be open at once (each with its own trigger values),
  unless **Only one open group at a time** is set.
- **Failsafes:** a group is closed by force after "Max. lines per open
  group" lines (default 1000); with more than "max. open groups" (default 20)
  the oldest is closed. Forced closes are reported in a notice.
- "Invert match" is not allowed for trigger and terminator.
- In mode Current File + Tail, the tail part starts only after the whole
  file was filtered, so that the groups see every line in order.

The [scoped groups cheat sheet](#cheat.scoped-groups) shows the evaluation
per line, the precedence rules and the gutter symbols.
