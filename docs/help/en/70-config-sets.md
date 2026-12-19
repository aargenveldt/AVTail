# Configuration sets {#config-sets}

A **configuration set** bundles what belongs to one kind of file:

- the [highlighting rules](#highlighting),
- the [favorites](#favorites) of the filter,
- optionally the display: encoding, font, size, decorations, text and
  background color, and the display of
  [special characters](#views.special-chars).

There is always the set **[default]**; it can be changed but not deleted,
and its display always follows the [options](#options.display). Any number
of further sets can be created.

**Choosing a set:**

- A set can have a **name pattern** (glob or regular expression) for the
  path or file name. When a file is opened, the first set whose pattern
  matches is chosen; otherwise [default].
- The toolbar box **Configuration set** and **View › Configuration Set**
  switch the set of the active tab at any time. Highlighting and display
  change at once.
- Only sets with "Show in selection lists" appear in these lists.

```
Open "D:\logs\web\access-2026-12-06.log"
        │
        ▼
 Set "Web server"   pattern  **\web\*.log      → matches → used
 Set "Database"     pattern  *db*.log
 [default]                                       (if nothing matched)
```

## Configuration sets dialog {#config-sets.dialog}

**View › Configuration Sets...** (<kbd>Ctrl+Shift+K</kbd>) manages the sets.
The dialog is modal; OK saves all changes, Cancel discards them.

- **List of sets** on the left with **New** and **Copy** (and Delete). A lock
  marks [default], an eye the sets shown in selection lists, a sheet with a
  star a set with a name pattern (hover for details).
- **General:** Name, Description, Show in selection lists, **Use the
  pattern** with Glob or Regular expression, the **Pattern** and **Test
  path** to check it against a path.
- **Highlighting:** the rules of the set - the same editor as the
  [highlighting dialog](#highlighting.dialog).
- **Favorites:** the favorites of the set - the same editor as the
  [favorites dialog](#favorites.dialog).
- **Display:** Font, Size, Decoration, Foreground, Background and Encoding,
  and for [special characters](#views.special-chars) Control characters
  (Off / Replacement character / Abbreviations), Replacement character,
  Unicode format characters, Tab arrows and Line ends; each can stay unset (then the
  options apply). A choice in **View › Special Characters** for one tab
  goes before the set until **Reset to Configuration** or **Reset
  Display**.

<kbd>Ctrl+Tab</kbd> / <kbd>Ctrl+Shift+Tab</kbd> switch between the pages.

## References {#config-sets.references}

Rules and favorites can be shared between sets without copying them. A
**reference** in a set points to a rule or favorite defined in another set;
it shows the original and changes with it. Its position in the list still
decides its priority in the referencing set.

- **Add References...** (highlighting dialog, favorites dialog) chooses a
  source set and the entries to reference.
- The column **Ref** shows a symbol at references and at entries that are
  referenced elsewhere; the rows are tinted.
- A click on the symbol (or <kbd>Alt+Down</kbd>) shows the defining set or
  the referencing sets, and offers **Break Reference(s)**: the reference
  becomes an independent copy.
- Deleting an entry that is referenced elsewhere asks first.

Example: define the rule "ERROR = red" once in [default] and reference it
from all other sets; changing the color in [default] changes it everywhere.
