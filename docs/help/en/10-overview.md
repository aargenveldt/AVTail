# Overview {#overview}

AVTail is a viewer for log files and other text files that grow while you
watch them. It shows the end of a file live ("tail"), lets you scroll
through files of any size without loading them completely, highlights lines
and words by rules, and filters matching lines into a separate result list.

Main features:

- **Follow Tail** - new lines appear as soon as they are written; the view
  stays at the end until you scroll or select something.
- **Highlighting** - rules with colors and fonts for whole lines or single
  matches, organized in configuration sets. See [Highlighting](#highlighting).
- **Filter** - search the whole file and/or the lines that arrive later, with
  plain text or regular expressions, groups of expressions and scoped groups.
  See [Filter and search](#filter).
- **Favorites** - keep filter expressions and groups for later use. See
  [Favorites](#favorites).
- **Configuration sets** - bundles of highlighting rules, favorites and
  display settings, chosen automatically by file name. See
  [Configuration sets](#config-sets).
- **Fast Open** - open a named group of files (with wildcards and date
  macros) in one step. See [Fast Open](#files.fast-open).

> **Tip:** Press <kbd>F1</kbd> anywhere in AVTail to open the help topic of
> the area you are working in. <kbd>Shift+F1</kbd> lets you click on an
> element to get its topic. See [Context help](#help.context).

## Getting started {#overview.start}

1. Open a file with **File › Open...** (<kbd>Ctrl+O</kbd>), by dragging it
   from the Explorer onto the window, or from the command line
   (`AVTail.exe C:\logs\app.log`).
2. The file opens in a new tab. With "Follow Tail" on, the view shows the
   end of the file and follows new lines.
3. Scroll up or click a line to look at older content - following pauses.
   <kbd>Ctrl+End</kbd> or a click on the notice bar at the bottom resumes it.
4. Press <kbd>Shift+F8</kbd>, type a search text and press <kbd>Enter</kbd>
   to filter the file. The matching lines appear in the hit view below the
   main view.
5. Press <kbd>Ctrl+H</kbd> to add highlighting rules, for example red
   background for lines containing `ERROR`.

Several files can be open at once, each in its own tab. Settings are kept
in the registry (or in a configuration file, see
[Where the configuration is stored](#options.storage)).

## Window layout {#overview.layout}

The main window consists of the menu, the toolbar and one or two views. A
view has a tab bar and shows the active tab: the main view with the file
content and, below it, the filter area.

```
┌──────────────────────────────────────────────────────────┐
│ File  Edit  View  Tools  Help                            │  menu
├──────────────────────────────────────────────────────────┤
│ [Open] [Close] [Following] [Filter] ... [Encoding] [Path]│  toolbar
├──────────────────────────────────────────────────────────┤
│ app.log │ server.log │ trace.log                         │  tab bar
├──────────────────────────────────────────────────────────┤
│ 2026-12-06 10:00:01 INFO  Service started                │
│ 2026-12-06 10:00:02 WARN  Slow response (1250 ms)        │  main view
│ 2026-12-06 10:00:03 ERROR Connection refused             │
├──────────────────────────────────────────────────────────┤
│ ● Start Pause Stop │ Filter Tail Follow │ [ERROR      ▾] │  filter header
├──────────────────────────────────────────────────────────┤  and input
│ ● 2026-12-06 10:00:03 ERROR Connection refused           │  hit view
└──────────────────────────────────────────────────────────┘
```

- **Main view:** the content of the file. See [Main view](#views.main).
- **Filter area:** header with the filter buttons and indicators, the input
  line and the hit view. It can be collapsed with <kbd>F8</kbd>. See
  [Filter area](#filter.panel).
- **Notices** ("toasts") appear for a few seconds at the bottom right of the
  window, for example when a pattern matched no file. A click closes them;
  they stay while the mouse points at them.

## Toolbar {#overview.toolbar}

The toolbar holds the most common commands. Its content and order are
configurable on the options page [Toolbar](#options.toolbar); every toolbar
command also exists in the menu.

| Item | Function |
|---|---|
| Open, Close | open a file, close the active tab |
| Following / Paused | Follow Tail of the active tab on or off (<kbd>Ctrl+T</kbd>); green = following, amber = paused |
| Filter | show or hide the filter area (<kbd>F8</kbd>) |
| Highlighting, Favorites | open the [highlighting dialog](#highlighting.dialog) or the [favorites dialog](#favorites.dialog) |
| Configuration set | choose the configuration set of the active tab; the last entry opens the [configuration sets dialog](#config-sets.dialog) |
| Encoding | encoding of the active tab (Auto or a fixed encoding; typing a number selects a code page) |
| Word wrap | word wrap in the main view (<kbd>Alt+Z</kbd>) |
| Special Characters (¶) | show control characters as abbreviations or as the font does, see [Special characters](#views.special-chars) |
| Font, Size, Font +/-, Spacing +/-, Reset | display of the active tab, see [Display](#views.display) |
| Path | the full path of the file in the active tab (read-only, can be copied) |

Hover over a button to see its description and keyboard shortcut.

## Tabs {#overview.tabs}

Every open file has a tab. The tab shows the file name and indicators:

- a colored mark for Follow Tail (green: following, amber: paused),
- the filter state symbol and activity meter (see
  [Filter area symbols](#cheat.filter-symbols)),
- a red dot while the filter results are spooled to a file.

| Action | Effect |
|---|---|
| Click | activate the tab |
| Middle click | close the tab (can be switched off in [General](#options.general)) |
| Right click | context menu: move or duplicate to the other view, close commands |
| Drag | reorder; drag onto the other view to move it there, with <kbd>Ctrl</kbd> to duplicate |
| Mouse wheel | scroll the tabs when not all fit |
| <kbd>Ctrl+Tab</kbd> / <kbd>Ctrl+Shift+Tab</kbd> | next / previous tab |
| <kbd>Ctrl+W</kbd>, <kbd>Ctrl+F4</kbd> | close the tab |

The position of the tab bar (top, bottom, left, right) is set in
**View › Tab Position**.

## Second view {#overview.second-view}

**View › Show Second View** splits the window into two views side by side,
each with its own tabs. This is useful to compare two files or to watch the
same file twice with different filters.

- A click into a view gives it the focus; a colored frame marks it. Opening
  a file uses the view with the focus.
- Drag the separator between the views to change their widths; a double
  click resets it to the middle.
- <kbd>Ctrl+Shift+F6</kbd> switches to the other view.
- **Hide Empty View**, **Close All and Hide View** and **Move All to Other
  View and Hide** in the View menu (and in the context menu of an empty view)
  return to one view.
- Tabs move between the views by drag and drop or with the tab context menu.
  **Duplicate** opens the same file a second time with its own state.
