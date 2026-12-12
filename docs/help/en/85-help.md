# Using the help {#help}

The help describes AVTail in topics; the cheat sheets summarize keys,
expressions and symbols on a page each. Both open in their own windows next
to the main window and can stay open while you work.

## Help window {#help.window}

**Help › Contents** (<kbd>F1</kbd>) opens the help window;
**Help › Search the Help...** opens it with the cursor in the search field.

- **Left:** the search field with Match case, Whole word and Regex, and
  below it either the **Contents** (all topics as a tree) or the **Search
  Results**.
- **Right:** the text of the topic; links lead to other topics. Below the
  text of a topic, its subtopics are listed as links.
- **Buttons:** Back, Forward, Home (this overview), Sync (selects the shown
  topic in the contents), Print, Export and Copy.

**Search:** enter any text and press <kbd>Enter</kbd>. The results list
every topic that contains it - topics with a match in the title first, then
by the number of matches - with its location and the text around the first
match. All matches are highlighted in the shown topic; <kbd>F3</kbd> and
<kbd>Shift+F3</kbd> go to the next and previous one.

**Copy, print, export:**

- <kbd>Ctrl+C</kbd> copies the selection with its formatting;
  <kbd>Ctrl+Shift+C</kbd> copies the Markdown source of the selected
  paragraphs; **Copy as HTML** is in the Copy menu and the context menu.
- **Print** (<kbd>Ctrl+P</kbd>) prints the current topic, the topic with its
  subtopics, or the entire help, with page numbers. To create a PDF, choose
  the printer "Microsoft Print to PDF".
- **Export** (<kbd>Ctrl+S</kbd>) saves the same choice as Markdown, HTML (a
  single file with the symbols embedded) or RTF (for Word).

| Key | Function |
|---|---|
| <kbd>Ctrl+F</kbd> | search field |
| <kbd>F3</kbd> / <kbd>Shift+F3</kbd> | next / previous match in the text |
| <kbd>Alt+Left</kbd> / <kbd>Alt+Right</kbd>, <kbd>Backspace</kbd> | back / forward |
| <kbd>F6</kbd> | switch between contents (or results) and text |
| <kbd>Ctrl+Plus</kbd> / <kbd>Ctrl+Minus</kbd> / <kbd>Ctrl+0</kbd>, <kbd>Ctrl</kbd>+mouse wheel | larger / smaller / normal text |
| <kbd>Ctrl+A</kbd> | select all |
| <kbd>Esc</kbd> | close the window (can be switched off) |

The mouse buttons "back" and "forward" also move through the history. The
text size, cheat sheets always on top and the <kbd>Esc</kbd> behavior are
options on the page [General](#options.general).

> **Note:** On a system where the formatted display is not available, the
> help shows plain text. Contents, search, print and export still work.

## Context help {#help.context}

- <kbd>F1</kbd> opens the topic of the area that has the focus: the main
  view, the filter input, the hit view, a dialog and so on - also while a
  dialog is open.
- <kbd>F1</kbd> while a menu is open shows the topic of the highlighted menu
  command.
- <kbd>Shift+F1</kbd> (**Help › Context Help**) switches to the help mode:
  the mouse pointer gets a question mark, and the next click on a window,
  button, toolbar item or menu shows its topic instead of executing it.
  <kbd>Esc</kbd> or a right click cancels the help mode.

## Cheat sheets {#help.cheat-sheets}

**Help › Cheat Sheets** opens a short summary in its own compact window.
Several cheat sheets can be open at the same time; choosing an open one
again brings it to the front.

- **Find** (<kbd>Ctrl+F</kbd>): type a text and press <kbd>Enter</kbd>;
  <kbd>F3</kbd> / <kbd>Shift+F3</kbd> go to the next / previous match.
- **Open in Help** shows the same content in the help window.
- **Print**, **Export** and **Copy** work as in the help window.
- **Always on top** keeps the window in front of all others (default is an
  option on the page [General](#options.general)).

The cheat sheets are listed under [Cheat sheets](#cheatsheets).
