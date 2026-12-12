## Scoped groups {#cheat.scoped-groups}

### Rollen {#cheat.scoped-groups.roles}

| Position | Rolle | Leiste |
|---|---|---|
| erstes Element | **Trigger** - öffnet eine Gruppe | ![trigger](avtail:gutter/trigger) |
| mittlere Elemente | **Allgemeine Elemente** - wählen Zeilen einer offenen Gruppe; in Reihenfolge versucht, der erste Treffer zählt | ![number](avtail:gutter/number) |
| letztes Element (optional) | **Terminator** - schließt die Gruppe | ![terminator](avtail:gutter/terminator) |

- Minimum: Trigger + ein allgemeines Element; höchstens 127 Elemente.
- "Last element is the terminator" gehört zur Position: Nach dem
  Verschieben von Elementen ist das jetzt letzte der Terminator.
- Invert match ist für Trigger und Terminator nicht erlaubt.

### Je Zeile {#cheat.scoped-groups.flow}

```
für jede Zeile:
  für jede offene Gruppe (älteste zuerst):
    ├─ Terminator passt?       → Fund "Terminator", Gruppe schließen
    ├─ max. Zeilen erreicht?   → Gruppe abbrechen
    └─ allgemeines Element n?  → Fund "Element n", Gruppe ist bestätigt
  Trigger passt?               → Fund "Trigger", neue Gruppe öffnen
     (nicht, solange mit "Only one open group at a time" eine Gruppe offen ist)
```

### Was zum Treffer wird {#cheat.scoped-groups.hits}

```
 Zeile Inhalt                           Gruppe A
  10   Request 7 started        ▼ Trigger      ┐
  11   [7] step 1 ok                (kein Fund)│ offen, unentschieden
  12   [7] WARN slow disk       ② Element      │ → bestätigt
  13   [7] step 2 ok                (kein Fund)│
  14   Request 7 finished       ■ Terminator   ┘ geschlossen
```

- Eine Gruppe ist **bestätigt**, wenn ein allgemeines Element gepasst hat.
  Nur bestätigte Gruppen erzeugen Treffer: ihre Trigger-Zeile, die
  Element-Treffer und die Terminator-Zeile.
- Eine ohne Bestätigung geschlossene oder abgebrochene Gruppe erzeugt nichts.
- Eine abgebrochene, bestätigte Gruppe behält ihre Treffer (hat aber keinen
  Terminator-Treffer).
- Treffer werden **zurückgehalten**, bis alle älteren Gruppen entschieden
  sind - im Tail können Treffer verspätet erscheinen (höchstens "max. lines"
  Zeilen).
- Eine Zeile, ein Treffer. Ist eine Zeile ein Fund für mehrere Gruppen, wird
  sie angezeigt als: allgemeines Element (niedrigste Nummer) vor Terminator
  vor Trigger.

### Trigger-Werte {#cheat.scoped-groups.values}

```
Trigger    Request (?<id>\d+) started
Element    \[{x:T:id}\] .*WARN
Terminator Request {x:T:id} finished
```

| Makro | Wert |
|---|---|
| `{x:TRIGGER:1}`, `{x:T:1}` | Gruppe 1 des Trigger-Treffers |
| `{x:TRIGGER:id}`, `{x:T:id}` | benannte Gruppe `id` |
| `{x:DATE}`, `{x:TIMESTAMP}` | Datum / Uhrzeit beim Start des Filters |

- Werte werden wörtlich eingesetzt (in regulären Ausdrücken maskiert); eine
  Gruppe, die nicht beteiligt war, ist leer.
- Nur in allgemeinen Elementen und im Terminator erlaubt. Unbekannte
  Gruppennummern oder -namen werden mit ihrer Position gemeldet.

### Sicherungen und Optionen {#cheat.scoped-groups.failsafes}

| Einstellung | Standard | Wirkung |
|---|---|---|
| Max. lines per open group (je Gruppe) | 1000 | die Gruppe wird nach so vielen Zeilen abgebrochen |
| Max. open groups (Option) | 20 | eine neue Gruppe bricht die älteste ab |
| Only one open group at a time (je Gruppe) | aus | kein neuer Trigger, solange eine Gruppe offen ist |
| Report forced closes (Option) | an | ein Hinweis "n scoped groups aborted" |

- Current File + Tail: Der Tail-Teil beginnt, nachdem die ganze Datei
  gefiltert wurde; Rollover, Kürzung, Stop und Clear verwerfen offene
  Gruppen.
- Resume eines reinen Tail-Filters verwirft offene Gruppen (die Zeilen
  während der Pause fehlen).

### Bearbeitungsdialog {#cheat.scoped-groups.dialog}

| Taste | Funktion |
|---|---|
| <kbd>Ctrl+E</kbd> | Dialog aus der Filtereingabe öffnen |
| <kbd>Alt+G</kbd> | Typ "Scoped group" |
| <kbd>Alt+K</kbd>, Klick auf das letzte Rollensymbol | letztes Element ist / ist nicht der Terminator |
| <kbd>Alt+X</kbd> / <kbd>Alt+Y</kbd> | max. Zeilen / nur eine offene Gruppe |
| <kbd>Alt+A</kbd> <kbd>Alt+P</kbd> <kbd>Alt+D</kbd> | Element hinzufügen / aktualisieren / löschen |
| <kbd>Alt+U</kbd> / <kbd>Alt+N</kbd> | nach oben / unten |

Die vollständige Beschreibung steht unter [Scoped groups](#filter.scoped-groups).
