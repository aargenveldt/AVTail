# Highlighting {#highlighting}

Highlighting colors lines or parts of lines that match a search text or a
regular expression. It is applied while the text is drawn, in the main view
and in the hit view, and it is copied along with **Copy with Highlighting**.

The rules belong to a [configuration set](#config-sets). Each tab uses the
rules of its set; changing the set changes the highlighting at once.

## Rules and priority {#highlighting.rules}

A rule consists of

- the **search**: text or regular expression, with the options Ignore Case,
  Whole word (text only) and Invert match - the same input as the
  [filter](#filter.input);
- the **scope**:
  - **whole line** - the style applies to the complete line,
  - **match only** - the style applies to each match in the line;
- the **style**: foreground color, background color, font, size (absolute
  or relative: 10 %, 20 %, 30 % larger or smaller), bold, italic and the
  font options underline, strikethrough, double strikethrough and
  letter-spaced. Every part is optional; unset parts do not change anything.

**Priority:** the first rule in the list has the highest priority.

- Whole-line rules are evaluated only until the first one matches.
- Match-only rules **above** the matching whole-line rule are always
  applied on top of it.
- Match-only rules **below** it are applied only if their option
  **Always** is set.
- Where several rules apply to the same characters, their styles are
  layered: the lower priority first, each higher one overwrites only what it
  sets itself. A rule that only sets bold keeps the colors of the rules
  below.

**Invert match** highlights everything except the matches. A line without a
match gets no highlighting from such a rule.

```
Rules (top = highest priority)          Line: "10:00 ERROR db timeout"
 1  match only  "timeout"  bold          → "timeout" bold
 2  whole line  "ERROR"    red back      → whole line red
 3  match only  "db"       blue text     → ignored (below rule 2, Always off)
 4  match only  "\d+:\d+"  gray, Always  → "10:00" gray (Always)
```

Font sizes may differ within a line; the line becomes as high as needed.
The option "Alignment of mixed font sizes" on the page
[Display](#options.display) chooses a common baseline or vertical centering.

## Highlighting dialog {#highlighting.dialog}

**View › Highlighting Rules...** (<kbd>Ctrl+H</kbd>) edits the rules of the
configuration set of the active tab. The dialog is not modal: you can keep
it open while working in the main window and see the effect immediately.

- **Rule list:** the rules in priority order. Select a rule to load it into
  the editing area. The check boxes mark rules for Delete and Move; the
  header check box marks all or none. A symbol in the column **Ref** shows a
  [reference](#config-sets.references) to a rule of another set or a rule
  used by other sets; click it for details.
- **Input line:** text or expression with the option buttons Regex /
  Textsearch, Ignore Case, Whole word, Invert match; <kbd>Alt+Down</kbd>
  opens the history.
- **match only / whole line**, **Always** (match only).
- **Foreground / Background** colors (with a color dialog for custom
  colors), **Bold**, **Italic**, **Font**, **Size** and **Font options...**.
- **Add**, **Update**, **Delete**, **Clear**, **Move up**, **Move down**;
  <kbd>Enter</kbd> in the input line updates the current rule (or adds one).
- **Add References...** takes over rules of another configuration set as
  references.

The keys of the dialog are listed on the
[keyboard cheat sheet](#cheat.keyboard). The default size of the editing
dialogs is an option on the page [General](#options.general).
