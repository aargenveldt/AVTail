## Scoped groups {#cheat.scoped-groups}

### Roles {#cheat.scoped-groups.roles}

| Position | Role | Gutter |
|---|---|---|
| first element | **Trigger** - opens a group | ![trigger](avtail:gutter/trigger) |
| middle elements | **General elements** - select lines of an open group; tried in order, first match counts | ![number](avtail:gutter/number) |
| last element (optional) | **Terminator** - closes the group | ![terminator](avtail:gutter/terminator) |

- Minimum: trigger + one general element; at most 127 elements.
- "Last element is the terminator" belongs to the position: after moving
  elements, the one now last is the terminator.
- Invert match is not allowed for trigger and terminator.

### Per line {#cheat.scoped-groups.flow}

```
for each line:
  for each open group (oldest first):
    ├─ terminator matches?   → find "terminator", close the group
    ├─ max. lines reached?   → abort the group
    └─ general element n?    → find "element n", group is confirmed
  trigger matches?           → find "trigger", open a new group
     (not while a group is open with "Only one open group at a time")
```

### What becomes a hit {#cheat.scoped-groups.hits}

```
 line  content                          group A
  10   Request 7 started        ▼ trigger      ┐
  11   [7] step 1 ok                (no match) │ open, undecided
  12   [7] WARN slow disk       ② element      │ → confirmed
  13   [7] step 2 ok                (no match) │
  14   Request 7 finished       ■ terminator   ┘ closed
```

- A group is **confirmed** when a general element matched. Only confirmed
  groups produce hits: their trigger line, element hits and terminator line.
- A group closed or aborted without confirmation produces nothing.
- An aborted, confirmed group keeps its hits (but has no terminator hit).
- Hits are **held back** until all older groups are decided - in the tail,
  hits may appear late (at most "max. lines" lines).
- One line, one hit. If a line is a find for several groups, it shows as:
  general element (lowest number) before terminator before trigger.

### Trigger values {#cheat.scoped-groups.values}

```
Trigger    Request (?<id>\d+) started
Element    \[{x:T:id}\] .*WARN
Terminator Request {x:T:id} finished
```

| Macro | Value |
|---|---|
| `{x:TRIGGER:1}`, `{x:T:1}` | capture group 1 of the trigger match |
| `{x:TRIGGER:id}`, `{x:T:id}` | named group `id` |
| `{x:DATE}`, `{x:TIMESTAMP}` | date / time at the filter start |

- Values are inserted literally (escaped in regular expressions); a group
  that did not take part is empty.
- Allowed in general elements and the terminator only. Unknown group numbers
  or names are reported with their position.

### Failsafes and options {#cheat.scoped-groups.failsafes}

| Setting | Default | Effect |
|---|---|---|
| Max. lines per open group (per group) | 1000 | the group is aborted after so many lines |
| Max. open groups (option) | 20 | a new group aborts the oldest |
| Only one open group at a time (per group) | off | no new trigger while a group is open |
| Report forced closes (option) | on | a notice "n scoped groups aborted" |

- Current File + Tail: the tail part starts after the whole file was
  filtered; rollover, truncation, Stop and Clear discard open groups.
- Resume of a pure tail filter discards open groups (lines of the pause are
  missing).

### Editing dialog {#cheat.scoped-groups.dialog}

| Key | Function |
|---|---|
| <kbd>Ctrl+E</kbd> | open the dialog from the filter input |
| <kbd>Alt+G</kbd> | type "Scoped group" |
| <kbd>Alt+K</kbd>, click on the last role symbol | last element is / is not the terminator |
| <kbd>Alt+X</kbd> / <kbd>Alt+Y</kbd> | max. lines / only one open group |
| <kbd>Alt+A</kbd> <kbd>Alt+P</kbd> <kbd>Alt+D</kbd> | add / update / delete element |
| <kbd>Alt+U</kbd> / <kbd>Alt+N</kbd> | move up / down |

See [Scoped groups](#filter.scoped-groups) for the full description.
