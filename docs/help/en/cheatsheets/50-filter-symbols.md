## Filter area symbols {#cheat.filter-symbols}

### Filter state (tab and filter header) {#cheat.filter-symbols.state}

| Symbol | Meaning |
|---|---|
| ![tail](avtail:indicator/tail) | filter running, Filter Tail on (new lines are filtered) |
| ![cf-tail](avtail:indicator/cf-tail) | whole file is being searched, then Filter Tail continues |
| ![cf](avtail:indicator/cf) | whole file without Filter Tail (magenta) |
| ![paused](avtail:indicator/paused) | filter paused |
| ![none](avtail:indicator/none) | no filter running |
| ![spool](avtail:indicator/spool) | the results are spooled into a file (red dot on the tab) |

### Activity meter {#cheat.filter-symbols.activity}

| Symbol | Meaning |
|---|---|
| ![idle](avtail:meter/idle) | no hits (or no new lines on the tab) for a while - gray after 10 s |
| ![low](avtail:meter/low) | some hits per second during the last 3 s |
| ![full](avtail:meter/full) | 100 or more hits per second |

On the tab, the meter counts new lines of the file; in the filter header, it
counts hits. The levels are options on the page
[Advanced](#options.advanced).

### Header buttons {#cheat.filter-symbols.buttons}

| Button | Function | Key |
|---|---|---|
| ![start](avtail:button/start) | Start | <kbd>F9</kbd> |
| ![restart](avtail:button/restart) | Restart (input or configuration changed) | <kbd>F9</kbd> |
| ![pause](avtail:button/pause) | Pause / Resume | <kbd>Ctrl+F9</kbd> |
| ![stop](avtail:button/stop) | Stop | <kbd>Shift+F9</kbd> |
| ![clear](avtail:button/clear) | Clear the results | <kbd>Ctrl+Shift+F9</kbd> |
| ![auto](avtail:button/follow-auto) | Follow Filter Tail: automatic | <kbd>Shift+F7</kbd> |
| ![always](avtail:button/follow-always) | Follow Filter Tail: always | <kbd>Shift+F7</kbd> |
| ![never](avtail:button/follow-never) | Follow Filter Tail: never | <kbd>Shift+F7</kbd> |
| ![favorites](avtail:button/favorites) | favorites dialog | <kbd>Ctrl+Shift+D</kbd> |
| ![add](avtail:button/add) | add the input to the favorites | <kbd>Ctrl+D</kbd> |
| ![collapse](avtail:button/collapse) ![expand](avtail:button/expand) | collapse / expand the hit view | <kbd>F8</kbd> |
| ![wrap](avtail:button/word-wrap) | word wrap in the hit view | |

### Input line {#cheat.filter-symbols.input}

| Symbol | Meaning | Key |
|---|---|---|
| ![regex](avtail:input/regex) | regular expression | <kbd>Alt+R</kbd> |
| ![text](avtail:input/text) | plain text | <kbd>Alt+T</kbd> |
| ![case](avtail:input/ignore-case) | Ignore Case | <kbd>Alt+C</kbd> |
| ![word](avtail:input/whole-word) | Whole word (text only) | <kbd>Alt+W</kbd> |
| ![invert](avtail:input/invert) | Invert match | <kbd>Alt+I</kbd> |
| ![list](avtail:input/list) | list of favorites and history | <kbd>Alt+Down</kbd> |
| ![edit](avtail:input/edit-group) | edit group | <kbd>Ctrl+E</kbd> |
| ![group](avtail:input/group-list) | entry is a list of expressions | |
| ![scoped](avtail:input/group-scoped) | entry is a scoped group | |
| ![favorite](avtail:input/favorite) | entry of the list is a favorite | |

An invalid expression makes the input blink; the header shows the error.

### Gutter of the hit view {#cheat.filter-symbols.gutter}

| Symbol | Meaning |
|---|---|
| ![hit](avtail:gutter/hit) | hit of a single expression (or the only general element of a scoped group) |
| ![number](avtail:gutter/number) | hit of element n of a list of expressions / general element n of a scoped group |
| ![trigger](avtail:gutter/trigger) | trigger of a scoped group |
| ![terminator](avtail:gutter/terminator) | terminator of a scoped group |
| ![line start](avtail:gutter/line-start) | start of a line (main view; continuation rows of wrapped lines have none) |

Hover over a symbol for the role and the expression.

### Notice lines in the hit view {#cheat.filter-symbols.notices}

| Line | Meaning |
|---|---|
| `↑ ↑ ↑` | the oldest hits were dropped - the hit list reached its maximum size |
| `↓ ↓ ↓` | hits may be missing at the end, e.g. after Stop |
| `…` | a gap in the results |
