# Options {#options}

**Tools › Options...** opens the configuration dialog. The pages are listed
on the left; an option can appear on several pages where it fits.

- **Search** (<kbd>Ctrl+F</kbd>) filters the options of all pages by their
  title and description.
- Each option has an **Info** button (a detailed description in its own
  window) and a **Reset** button (the default value, shown in its tooltip).
- **Reset Page**, **Undo Page**, **Reset All** and **Undo All Changes**
  work on many options at once.
- **OK** applies and saves; **Apply** applies without closing; **Cancel**
  asks before discarding changes. <kbd>Enter</kbd> never closes the dialog.

Most options take effect at once. Some apply to new tabs or the next filter
run - the description of each option says when.

Not part of the options: highlighting rules, favorites and display settings
of a set ([configuration sets](#config-sets)) and the
[Fast Open groups](#files.fast-open.dialog).

## General {#options.general}

Tab bar position, maximum file name length on a tab, closing a tab with the
middle mouse button, hiding an empty view automatically, the frame color of
the focused view, the number of recent files and the path length in that
menu, reloading a changed configuration file automatically (and the notice
about it), the initial size of the editing dialogs.

Help: the font size of the help and the cheat sheets, cheat sheets always on
top, and whether <kbd>Esc</kbd> closes them (see [Help window](#help.window)).

## Opening Files {#options.opening}

"Follow Tail" preselected in the open dialog, asking before opening files
that are already open, and the number of files above which a pattern asks
before opening them all (default 50).

## Display {#options.display}

Defaults for all tabs whose configuration set does not define them: font
(Cascadia Mono, Consolas or Courier New), size, extra line spacing, text and
background color. Also: word wrap in the main view and in the filter results
for new tabs, the indent of wrapped lines, tabs (**Tabs**: up to the next
tab stop, the default, or a fixed width; **Tab width**: the distance between
tab stops or the fixed width in spaces, 0-24, default 4; 0 hides tabs). Tab
stops count from the start of the line text, also across wrapped rows, so
tab separated columns line up. Then the display of
[special characters](#views.special-chars) (mode, replacement character,
invisible Unicode characters, tab arrows, line ends), whole-line
highlighting up to the right edge, and the alignment of mixed font sizes
(common baseline or centered).

## Follow Tail {#options.follow-tail}

Colors for "Following" and "Paused", the notice bar in the main view, the
pause marker on the tab, and the initial mode of "Follow Filter Tail".

## Toolbar {#options.toolbar}

The content of the toolbar: two lists, **Available** and **On the toolbar**.
Double-click or use **Add >** / **< Remove** to move items, **Move up** /
**Move down** to order them, and the switch in each entry (or
<kbd>Space</kbd>) to show the button as symbol, text, or both. Separators
can be added any number of times.

Also here: whether the buttons of the filter view show a symbol, text or
both - for each button of the filter header on its own (default: symbol and
text, **Word Wrap** symbol only), and together for the buttons next to the
filter input. **Follow** shows its mode (automatic, always, never) with the
symbol; with text only, the tooltip names it.

## Filter {#options.filter}

- History size, context lines when the main view follows a hit, keeping the
  header of a collapsed filter area, highlighting Restart for a paused filter
  with a changed input, <kbd>F4</kbd> as second key for <kbd>F8</kbd>.
- Maximum size of the hit list (default 8 MiB).
- [Columns](#filter.columns): Line, Time, regex groups, text only, copying
  the line text only, counting lines for Filter Tail, which expressions
  provide group columns, their maximum number, time format and resolution,
  initial column widths.
- [Scoped groups](#filter.scoped-groups): max. lines per open group (default
  1000), max. open groups (20), reporting forced closes.
- [Spool](#filter.export): maximum file size, maximum duration, minimum free
  disk space.
- Word separators for "Whole word".

## Highlighting & Search {#options.highlighting}

Size of the highlighting history, the size of the find cache, the background
of other matches of a marked text and of the match in a found line, whole
line highlighting and alignment (as on [Display](#options.display)).

**Word separators:** the characters that separate words for "Whole word" and
<kbd>Ctrl+Left</kbd>/<kbd>Ctrl+Right</kbd> in the edit mode, plus the
classes whitespace, punctuation and control characters (all on by default).
The start and end of a line always count as separators.

## Encoding & Line Endings {#options.encoding}

Default encoding for new tabs (Auto or a fixed encoding), the fallback when
the detection fails (ANSI or UTF-8), the ANSI code page (0 = system) and the
line endings (CR and LF, only CR+LF, only LF).

## Copy {#options.copy}

The size above which AVTail asks before copying (default 100 MB) and the
maximum size of the HTML version of "Copy with Highlighting" (default 10 MB;
above it only text is copied).

## Diagnostic Logging {#options.logging}

Switches the [diagnostic log](#troubleshooting.logging) on and sets level,
file, kept generations, maximum size, starting a new file on each start, the
kind of notice when the file cannot be opened, and crash dumps.

## Advanced {#options.advanced}

Three pages for technical values, each with a warning: the defaults suit
almost every case.

- **Advanced: Buffers** - how much of a file is read while following,
  scrolling or jumping, the maximum length of one line, how many hits the hit
  view loads at once.
- **Advanced: Timing & Activity** - poll interval, deleted-file detection,
  refresh of indicators, display time of notices, scroll speeds, the time for
  <kbd>Esc</kbd> twice and three times, the levels of the activity meters.
- **Advanced: Colors & Markers** - colors and sizes of the bar at the left
  edge (gutter), the hit, trigger and terminator symbols, notice lines of the
  hit view and the reference symbols, and the abbreviation boxes and tab
  arrows of [special characters](#views.special-chars).

## Export and import {#options.transfer}

**Tools › Export Configuration...** writes the configuration into a TOML
file; **Tools › Import Configuration...** reads one.

- A tree with check boxes chooses what to transfer: options, configuration
  sets (each set with highlighting, favorites, display), Fast Open groups,
  toolbar, history and so on.
- **Export with explanations** adds the description of every option as
  comments.
- On import, configuration sets and Fast Open groups can be **merged** (by
  name; existing entries are updated) or **replaced**.
- `--export-config=<file>` and `--import-config=<file>` do the same from the
  command line.

## Where the configuration is stored {#options.storage}

By default AVTail keeps its configuration in the registry
(`HKEY_CURRENT_USER\Software\Aargenveldt\AVTail`).

- **Tools › Configuration from File...** uses a TOML file instead, for
  example to keep it next to a portable installation or to share it.
  "Remember this file" makes it the default. `--config-file=<file>` chooses
  a file for one run.
- **Tools › Configuration from Registry** returns to the registry (offering
  an export first).
- **Tools › Reload Configuration** reads the configuration again, for example
  after another instance or an editor changed it. A configuration file that
  changes on disk can also be reloaded automatically (option on
  [General](#options.general)).
- **Tools › Clear Configuration from Registry...** deletes all registry
  entries of AVTail after a confirmation (with an offer to export first).
