# Highlighting {#highlighting}

Highlighting färbt Zeilen oder Teile von Zeilen, die auf einen Suchtext oder
einen regulären Ausdruck passen. Es wird beim Zeichnen des Texts angewendet,
in der Hauptansicht und in der Trefferansicht, und mit **Copy with
Highlighting** mitkopiert.

Die Regeln gehören zu einem [Konfigurationssatz](#config-sets). Jeder Tab
verwendet die Regeln seines Satzes; ein Wechsel des Satzes ändert das
Highlighting sofort.

## Regeln und Priorität {#highlighting.rules}

Eine Regel besteht aus

- der **Suche**: Text oder regulärer Ausdruck mit den Optionen Ignore Case,
  Whole word (nur Text) und Invert match - dieselbe Eingabe wie beim
  [Filter](#filter.input);
- dem **Geltungsbereich**:
  - **whole line** - der Stil gilt für die ganze Zeile,
  - **match only** - der Stil gilt für jeden Treffer in der Zeile;
- dem **Stil**: Vordergrundfarbe, Hintergrundfarbe, Schrift, Größe (absolut
  oder relativ: 10 %, 20 %, 30 % größer oder kleiner), fett, kursiv und die
  Schriftoptionen unterstrichen, durchgestrichen, doppelt durchgestrichen und
  gesperrt. Jeder Teil ist optional; nicht gesetzte Teile ändern nichts.

**Priorität:** Die erste Regel der Liste hat die höchste Priorität.

- Whole-line-Regeln werden nur bis zur ersten passenden ausgewertet.
- Match-only-Regeln **oberhalb** der passenden Whole-line-Regel werden immer
  zusätzlich angewendet.
- Match-only-Regeln **unterhalb** davon werden nur angewendet, wenn ihre
  Option **Always** gesetzt ist.
- Gelten mehrere Regeln für dieselben Zeichen, werden ihre Stile
  geschichtet: die niedrigere Priorität zuerst, jede höhere überschreibt nur,
  was sie selbst setzt. Eine Regel, die nur fett setzt, behält die Farben der
  Regeln darunter.

**Invert match** hebt alles außer den Treffern hervor. Eine Zeile ohne
Treffer bekommt von einer solchen Regel kein Highlighting.

```
Regeln (oben = höchste Priorität)      Zeile: "10:00 ERROR db timeout"
 1  match only  "timeout"  fett         → "timeout" fett
 2  whole line  "ERROR"    rot hinten   → ganze Zeile rot
 3  match only  "db"       blauer Text  → ignoriert (unter Regel 2, Always aus)
 4  match only  "\d+:\d+"  grau, Always → "10:00" grau (Always)
```

Schriftgrößen dürfen innerhalb einer Zeile unterschiedlich sein; die Zeile
wird so hoch wie nötig. Die Option "Alignment of mixed font sizes" auf der
Seite [Display](#options.display) wählt eine gemeinsame Grundlinie oder
vertikale Zentrierung.

## Highlighting-Dialog {#highlighting.dialog}

**View › Highlighting Rules...** (<kbd>Ctrl+H</kbd>) bearbeitet die Regeln
des Konfigurationssatzes des aktiven Tabs. Der Dialog ist nicht modal: Du
kannst ihn offen lassen, während du im Hauptfenster arbeitest, und siehst die
Wirkung sofort.

- **Regelliste:** die Regeln in der Reihenfolge ihrer Priorität. Eine
  gewählte Regel wird in den Bearbeitungsbereich geladen. Die Checkboxen
  markieren Regeln für Delete und Move; die Checkbox im Kopf markiert alle
  oder keine. Ein Symbol in der Spalte **Ref** zeigt eine
  [Referenz](#config-sets.references) auf eine Regel eines anderen Satzes
  oder eine Regel, die andere Sätze verwenden; ein Klick darauf zeigt
  Details.
- **Eingabezeile:** Text oder Ausdruck mit den Options-Buttons Regex /
  Textsearch, Ignore Case, Whole word, Invert match; <kbd>Alt+Down</kbd>
  öffnet den Verlauf.
- **match only / whole line**, **Always** (match only).
- Farben **Foreground / Background** (mit Farbdialog für eigene Farben),
  **Bold**, **Italic**, **Font**, **Size** und **Font options...**.
- **Add**, **Update**, **Delete**, **Clear**, **Move up**, **Move down**;
  <kbd>Enter</kbd> in der Eingabezeile aktualisiert die aktuelle Regel (oder
  fügt eine hinzu).
- **Add References...** übernimmt Regeln eines anderen Konfigurationssatzes
  als Referenzen.

Die Tasten des Dialogs stehen im
[Cheat-Sheet Tastatur](#cheat.keyboard). Die Anfangsgröße der
Bearbeitungsdialoge ist eine Option auf der Seite [General](#options.general).
