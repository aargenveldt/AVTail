# Favorites {#favorites}

Favorites keep filter inputs for later use: single expressions with their
options as well as [groups](#filter.groups) and
[scoped groups](#filter.scoped-groups). They belong to a
[configuration set](#config-sets), so each kind of log file can have its own
favorites.

- **Add a favorite:** <kbd>Ctrl+D</kbd> or the button ![add](avtail:button/add)
  next to the filter input adds the current input. **Save as favorite** in
  the [group editing dialog](#filter.groups.dialog) adds a group.
- **Use a favorite:** open the list of the filter input (<kbd>Alt+Down</kbd>
  or ![list](avtail:input/list)); the favorites come first, marked with
  ![favorite](avtail:input/favorite), followed by the history. Choosing one
  takes over its expression and options (or the group).
- **Tooltips** in the list show the complete expression, and for a favorite
  with a name or description "Name: Description". For a group they list the
  elements with their roles and options.
- A favorite that is equal to an existing one (same elements, options and
  group settings) is not added twice.

The history of filter inputs is separate from the favorites; its size is an
option on the page [Filter](#options.filter).

## Favorites dialog {#favorites.dialog}

**View › Filter Favorites...** (<kbd>Ctrl+Shift+D</kbd>) or the button
![favorites](avtail:button/favorites) of the filter header open the dialog
for the configuration set of the active tab. It is not modal.

- **List:** name, search text, description; a group shows its symbol and
  name. The check boxes mark entries for Delete and Move; the column **Ref**
  shows [references](#config-sets.references).
- **Input line** with the option buttons, **Name** and **Description**.
  <kbd>Enter</kbd> updates the current favorite (or adds a new one).
- **Add**, **Update**, **Delete**, **Clear**, **Move up**, **Move down** -
  the order is the order in the list of the filter input.
- **Edit group...** opens the [group editing dialog](#filter.groups.dialog)
  for the current entry.
- **Add References...** takes over favorites of another configuration set.

Drag the separators in the list header to widen name or description; a
double click restores the default width.
