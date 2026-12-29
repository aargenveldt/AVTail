# Views and navigation {#views}

The main view shows the file, the hit view of the filter area shows the
filter results. Both behave alike: the same keys move, select and copy.

## Main view {#views.main}

The main view shows the content of the file in the font and colors of the
configuration set, with the [highlighting rules](#highlighting) applied.
A narrow bar at the left edge marks the start of each line (useful with word
wrap) and the lines that are filter hits.

- The vertical scroll bar represents the file size, not the line count; drag
  it to jump anywhere in a large file.
- **Word wrap** (<kbd>Alt+Z</kbd>) wraps long lines; continuation lines are
  indented. The button **Word Wrap** of the toolbar does the same; the filter
  results have their own switch (**View › Word Wrap in Filter Results** or
  the same button in the [filter header](#filter.panel)).
- Only the area around the visible part is read. Jumping to the middle of a
  file of several gigabytes takes no noticeable time.

## Navigation and selection {#views.navigation}

| Key | Function |
|---|---|
| <kbd>Up</kbd> / <kbd>Down</kbd> | move the current line (the only selected line) |
| <kbd>Page Up</kbd> / <kbd>Page Down</kbd> | move the current line by a page |
| <kbd>Shift</kbd> + the keys above | extend the selection from the anchor |
| <kbd>Ctrl+Shift</kbd> + the keys above | extend and keep other selected ranges |
| <kbd>Ctrl+Up</kbd> / <kbd>Ctrl+Down</kbd>, <kbd>Ctrl+Page Up/Down</kbd> | scroll only |
| <kbd>Ctrl+Home</kbd> / <kbd>Ctrl+End</kbd> | start / end of the file; <kbd>Ctrl+End</kbd> resumes following |
| <kbd>Home</kbd> / <kbd>End</kbd>, <kbd>Left</kbd> / <kbd>Right</kbd> | scroll horizontally |
| <kbd>F6</kbd> | switch between the main view and the hit view |
| <kbd>Esc</kbd> twice | discard the selection |
| <kbd>Shift+F10</kbd>, context menu key | context menu |

With the mouse: a click selects a line, <kbd>Shift</kbd>+click a range,
<kbd>Ctrl</kbd>+click adds or removes a line, dragging selects and scrolls at
the edge. A double click starts the [edit mode](#views.edit-mode).

Selecting a line in the hit view also selects that line in the main view and
brings it into sight (with a few lines of context above it).

## Follow Tail {#views.follow-tail}

With **Follow Tail** on, the main view stays at the end of the file and shows
new lines as they arrive.

- <kbd>Ctrl+T</kbd>, **View › Follow Tail** or the **Following/Paused**
  button of the toolbar switch it on and off.
- Scrolling up, selecting a line or starting the edit mode **pauses**
  following. A notice bar "Follow Tail paused" appears at the bottom of the
  main view and the tab gets an amber mark.
- A click on the notice bar or <kbd>Ctrl+End</kbd> resumes following.

The colors and the notice bar can be changed on the page
[Follow Tail](#options.follow-tail). The hit view has its own
**Follow Filter Tail**, see [Filter modes](#filter.modes).

## Goto Line {#views.goto}

**Edit › Goto Line...** (<kbd>Ctrl+G</kbd>) moves the current line by a
number of lines in the target view (the view with the focus).

- Enter a relative number such as `100` or `-20`. The last value is
  preselected, so <kbd>Enter</kbd> jumps again by the same amount.
- **Select range** (or <kbd>Ctrl+Enter</kbd>) extends the selection instead
  of moving it.
- In a large file the jump may take a moment (wait cursor); <kbd>Esc</kbd>
  cancels it.

## Edit mode {#views.edit-mode}

The edit mode puts a caret into one line so that you can select and copy
parts of it. The line itself is never changed.

- Start it with <kbd>F2</kbd> or a double click; <kbd>Esc</kbd> ends it.
- <kbd>Left</kbd>/<kbd>Right</kbd> move by a character,
  <kbd>Ctrl+Left</kbd>/<kbd>Ctrl+Right</kbd> by a word, <kbd>Home</kbd>/
  <kbd>End</kbd> to the start or end. <kbd>Shift</kbd> selects.
- A double click selects a word, a triple click a run of non-space characters
  (a path or URL). With <kbd>Ctrl</kbd> the word is added as another range.
- When exactly one range is selected, all other occurrences of the same text
  in the view get a light green-yellow background.
- <kbd>Ctrl+C</kbd> copies the selected characters.

## Find {#views.find}

**Edit › Find...** (<kbd>Ctrl+F</kbd>) searches the main view or the hit
view (the title of the dialog names it) for a text or regular expression.

- The input works like the [filter input](#filter.input) (Regex/Textsearch,
  Ignore Case, Whole word, Invert match, history), but takes a single
  expression.
- **Forward / Backward** search from the current line; **From the start /
  From the end** search the whole file.
- While a search runs, an activity indicator at the top right of the view
  shows the progress and a **Cancel** button (<kbd>Esc</kbd>).
- <kbd>F3</kbd> / <kbd>Shift+F3</kbd> continue the last search. Matches found
  before come from a cache, so going back and forth is fast.
- The found line becomes the current line; the matches in it get an orange
  background.

## Copy {#views.copy}

| Command | Result |
|---|---|
| **Edit › Copy** (<kbd>Ctrl+C</kbd>) | the selected lines as text |
| **Copy with Highlighting** (<kbd>Ctrl+Shift+C</kbd>) | text plus an HTML version with the colors and fonts of the highlighting (paste into Word or an e-mail) |
| **Select All** (<kbd>Ctrl+A</kbd>) | all lines of the target view (in the hit view: all hits) |
| **Copy Full Path** | the full path of the file |

In the hit view with columns, copying puts the visible columns before the
line text, separated by tabs; **Copy Text Only** copies just the lines.
Right-clicking a cell (line number, time or a group) offers **Copy Cell**,
which copies just the content of that cell, whatever is selected.
For very large selections AVTail asks before copying (see
[Copy](#options.copy)).

## Display {#views.display}

Font, size, line spacing, colors and encoding are set per tab:

- **View › Font**: Larger / Smaller (<kbd>Ctrl+Plus</kbd> /
  <kbd>Ctrl+Minus</kbd>), Font Size, Font..., Line Spacing Larger / Smaller.
- The **Font...** dialog chooses font and size and the decorations
  (underline, strikethrough, double strikethrough, letter-spaced).
- **View › Reset Display** returns to the defaults of the configuration set.
- The same commands are on the toolbar.

Defaults come from the configuration set (page Display of the
[configuration sets dialog](#config-sets.dialog)) and, where the set does
not define them, from the page [Display](#options.display) of the options.

## Special characters {#views.special-chars}

Logs sometimes contain control characters, for example when protocol data is
logged. AVTail shows them in a defined way instead of leaving it to the font:

- **Abbreviations** (default): the usual short name in a small box with
  rounded corners, for example `ESC`, `STX`, `NUL`, `CR` or `DEL`. The box has
  the text color of the surrounding text and the abbreviation its background
  color, so it stays readable in highlighted and selected text.
- **Replacement character**: one fixed character, `¿` by default.
- **Off**: as the font draws them.

Covered are the control characters C0, DEL and C1 and, unless switched off,
invisible Unicode characters: bidirectional controls (`LRM`, `RLO`, ...),
zero width characters (`ZWSP`, `ZWJ`, ...), a byte order mark inside the
text (`BOM`), soft hyphens (`SHY`) and tag characters (`TAG A`). Shown as
boxes, bidirectional controls no longer reorder the line: it appears in the
order it is stored in the file.

A tab is as wide as the configured number of spaces; **Tab Arrows** draws an
arrow across it.

**Line Ends** shows behind each line how it ended in the file: `CR` `LF`,
`LF` or `CR`, always as boxes. A line without an end (the last line while it
is still being written) has no marker. The markers appear in the main view
and in the filter view; they cannot be selected or copied.

Only the display changes: selecting, copying, finding, filtering and the
highlighting rules still see the original characters (a rule like
`\x1B\[[0-9;]*m` still matches, and its format also applies to the box).

**View › Special Characters** switches the mode, the Unicode format
characters, the tab arrows and the line ends for the active tab (main and filter view
together); **Reset to Configuration** and **View › Reset Display** return
to the values of the configuration set and the options. The toolbar button
**Special Characters** (¶) switches between Abbreviations and Off.
