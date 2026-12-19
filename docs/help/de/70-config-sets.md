# Konfigurationssätze {#config-sets}

Ein **Konfigurationssatz** bündelt, was zu einer Art von Datei gehört:

- die [Highlighting-Regeln](#highlighting),
- die [Favoriten](#favorites) des Filters,
- optional die Darstellung: Kodierung, Schrift, Größe, Auszeichnung, Text-
  und Hintergrundfarbe sowie die Anzeige von
  [Sonderzeichen](#views.special-chars).

Es gibt immer den Satz **[default]**; er lässt sich ändern, aber nicht
löschen, und seine Darstellung folgt immer den
[Optionen](#options.display). Beliebig viele weitere Sätze lassen sich
anlegen.

**Wahl des Satzes:**

- Ein Satz kann ein **Namensmuster** haben (Glob oder regulärer Ausdruck)
  für den Pfad oder den Dateinamen. Beim Öffnen einer Datei wird der erste
  Satz gewählt, dessen Muster passt; sonst [default].
- Das Feld **Configuration set** der Symbolleiste und **View ›
  Configuration Set** wechseln den Satz des aktiven Tabs jederzeit.
  Highlighting und Darstellung ändern sich sofort.
- Nur Sätze mit "Show in selection lists" erscheinen in diesen Listen.

```
Öffnen "D:\logs\web\access-2026-12-06.log"
        │
        ▼
 Satz "Web server"  Muster  **\web\*.log      → passt → verwendet
 Satz "Database"    Muster  *db*.log
 [default]                                       (wenn nichts gepasst hat)
```

## Dialog der Konfigurationssätze {#config-sets.dialog}

**View › Configuration Sets...** (<kbd>Ctrl+Shift+K</kbd>) verwaltet die
Sätze. Der Dialog ist modal; OK speichert alle Änderungen, Cancel verwirft
sie.

- **Liste der Sätze** links mit **New** und **Copy** (und Delete). Ein
  Schloss markiert [default], ein Auge die Sätze in den Auswahllisten, ein
  Blatt mit Stern einen Satz mit Namensmuster (Tooltips zeigen Details).
- **General:** Name, Description, Show in selection lists, **Use the
  pattern** mit Glob oder Regular expression, das **Pattern** und **Test
  path**, um es gegen einen Pfad zu prüfen.
- **Highlighting:** die Regeln des Satzes - derselbe Editor wie im
  [Highlighting-Dialog](#highlighting.dialog).
- **Favorites:** die Favoriten des Satzes - derselbe Editor wie im
  [Favoriten-Dialog](#favorites.dialog).
- **Display:** Font, Size, Decoration, Foreground, Background und Encoding
  sowie für [Sonderzeichen](#views.special-chars) Control characters
  (Off / Replacement character / Abbreviations), Replacement character,
  Unicode format characters, Tab arrows und Line ends; jedes davon kann ungesetzt
  bleiben (dann gelten die Optionen). Eine Wahl in **View › Special
  Characters** für einen Tab geht dem Satz vor, bis **Reset to
  Configuration** oder **Reset Display**.

<kbd>Ctrl+Tab</kbd> / <kbd>Ctrl+Shift+Tab</kbd> wechseln zwischen den
Seiten.

## Referenzen {#config-sets.references}

Regeln und Favoriten lassen sich zwischen Sätzen teilen, ohne sie zu
kopieren. Eine **Referenz** in einem Satz verweist auf eine Regel oder einen
Favoriten, die in einem anderen Satz definiert sind; sie zeigt das Original
und ändert sich mit ihm. Ihre Position in der Liste bestimmt weiterhin ihre
Priorität im referenzierenden Satz.

- **Add References...** (Highlighting-Dialog, Favoriten-Dialog) wählt einen
  Quellsatz und die zu referenzierenden Einträge.
- Die Spalte **Ref** zeigt ein Symbol bei Referenzen und bei Einträgen, die
  anderswo referenziert werden; die Zeilen sind eingefärbt.
- Ein Klick auf das Symbol (oder <kbd>Alt+Down</kbd>) zeigt den
  definierenden Satz bzw. die referenzierenden Sätze und bietet **Break
  Reference(s)** an: Die Referenz wird zu einer eigenständigen Kopie.
- Das Löschen eines Eintrags, der anderswo referenziert wird, fragt vorher
  nach.

Beispiel: Die Regel "ERROR = rot" einmal in [default] definieren und aus
allen anderen Sätzen referenzieren; eine Änderung der Farbe in [default]
wirkt dann überall.
