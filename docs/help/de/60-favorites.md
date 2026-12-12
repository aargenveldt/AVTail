# Favoriten {#favorites}

Favoriten heben Filtereingaben für später auf: einzelne Ausdrücke mit ihren
Optionen ebenso wie [Gruppen](#filter.groups) und
[Scoped groups](#filter.scoped-groups). Sie gehören zu einem
[Konfigurationssatz](#config-sets), so kann jede Art von Logdatei ihre
eigenen Favoriten haben.

- **Favorit hinzufügen:** <kbd>Ctrl+D</kbd> oder der Button
  ![add](avtail:button/add) neben der Filtereingabe fügt die aktuelle Eingabe
  hinzu. **Save as favorite** im
  [Dialog zum Bearbeiten von Gruppen](#filter.groups.dialog) fügt eine Gruppe
  hinzu.
- **Favorit verwenden:** die Liste der Filtereingabe öffnen
  (<kbd>Alt+Down</kbd> oder ![list](avtail:input/list)); die Favoriten
  stehen vorn, markiert mit ![favorite](avtail:input/favorite), danach folgt
  der Verlauf. Die Auswahl übernimmt Ausdruck und Optionen (bzw. die Gruppe).
- **Tooltips** in der Liste zeigen den vollständigen Ausdruck und bei einem
  Favoriten mit Name oder Beschreibung "Name: Beschreibung". Bei einer Gruppe
  listen sie die Elemente mit ihren Rollen und Optionen.
- Ein Favorit, der einem vorhandenen gleicht (gleiche Elemente, Optionen und
  Gruppeneinstellungen), wird nicht doppelt angelegt.

Der Verlauf der Filtereingaben ist von den Favoriten getrennt; seine Größe
ist eine Option auf der Seite [Filter](#options.filter).

## Favoriten-Dialog {#favorites.dialog}

**View › Filter Favorites...** (<kbd>Ctrl+Shift+D</kbd>) oder der Button
![favorites](avtail:button/favorites) der Filter-Kopfzeile öffnen den Dialog
für den Konfigurationssatz des aktiven Tabs. Er ist nicht modal.

- **Liste:** Name, Suchtext, Beschreibung; eine Gruppe zeigt ihr Symbol und
  ihren Namen. Die Checkboxen markieren Einträge für Delete und Move; die
  Spalte **Ref** zeigt [Referenzen](#config-sets.references).
- **Eingabezeile** mit den Options-Buttons, **Name** und **Description**.
  <kbd>Enter</kbd> aktualisiert den aktuellen Favoriten (oder fügt einen
  neuen hinzu).
- **Add**, **Update**, **Delete**, **Clear**, **Move up**, **Move down** -
  die Reihenfolge ist die Reihenfolge in der Liste der Filtereingabe.
- **Edit group...** öffnet den
  [Dialog zum Bearbeiten von Gruppen](#filter.groups.dialog) für den
  aktuellen Eintrag.
- **Add References...** übernimmt Favoriten eines anderen
  Konfigurationssatzes.

Durch Ziehen der Trenner im Listenkopf verbreiterst du Name oder
Beschreibung; ein Doppelklick stellt die Standardbreite wieder her.
