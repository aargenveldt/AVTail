# Überblick {#overview}

AVTail ist ein Viewer für Logdateien und andere Textdateien, die wachsen,
während man sie beobachtet. Er zeigt das Ende einer Datei live ("tail"),
lässt dich durch Dateien beliebiger Größe blättern, ohne sie vollständig zu
laden, hebt Zeilen und Wörter nach Regeln hervor und filtert passende Zeilen
in eine eigene Ergebnisliste.

Die wichtigsten Funktionen:

- **Follow Tail** - neue Zeilen erscheinen, sobald sie geschrieben werden;
  die Ansicht bleibt am Ende, bis du scrollst oder etwas markierst.
- **Highlighting** - Regeln mit Farben und Schriften für ganze Zeilen oder
  einzelne Treffer, organisiert in Konfigurationssätzen. Siehe
  [Highlighting](#highlighting).
- **Filter** - die ganze Datei und/oder die später hinzukommenden Zeilen
  durchsuchen, mit einfachem Text oder regulären Ausdrücken, Gruppen von
  Ausdrücken und Scoped groups. Siehe [Filter und Suche](#filter).
- **Favoriten** - Filterausdrücke und Gruppen für später aufheben. Siehe
  [Favoriten](#favorites).
- **Konfigurationssätze** - Bündel aus Highlighting-Regeln, Favoriten und
  Anzeigeeinstellungen, automatisch nach Dateinamen gewählt. Siehe
  [Konfigurationssätze](#config-sets).
- **Fast Open** - eine benannte Gruppe von Dateien (mit Wildcards und
  Datumsmakros) in einem Schritt öffnen. Siehe [Fast Open](#files.fast-open).

> **Tip:** Drücke <kbd>F1</kbd> an beliebiger Stelle in AVTail, um das
> Hilfethema des Bereichs zu öffnen, in dem du gerade arbeitest.
> Mit <kbd>Shift+F1</kbd> klickst du auf ein Element, um sein Thema zu sehen.
> Siehe [Kontexthilfe](#help.context).

## Erste Schritte {#overview.start}

1. Öffne eine Datei mit **File › Open...** (<kbd>Ctrl+O</kbd>), indem du sie
   aus dem Explorer auf das Fenster ziehst, oder über die Kommandozeile
   (`AVTail.exe C:\logs\app.log`).
2. Die Datei öffnet sich in einem neuen Tab. Ist "Follow Tail" an, zeigt die
   Ansicht das Ende der Datei und folgt neuen Zeilen.
3. Scrolle nach oben oder klicke eine Zeile an, um älteren Inhalt
   anzusehen - das Folgen pausiert. <kbd>Ctrl+End</kbd> oder ein Klick auf
   die Hinweisleiste unten nimmt es wieder auf.
4. Drücke <kbd>Shift+F8</kbd>, tippe einen Suchtext und drücke
   <kbd>Enter</kbd>, um die Datei zu filtern. Die passenden Zeilen erscheinen
   in der Trefferansicht unterhalb der Hauptansicht.
5. Drücke <kbd>Ctrl+H</kbd>, um Highlighting-Regeln anzulegen, zum Beispiel
   einen roten Hintergrund für Zeilen mit `ERROR`.

Mehrere Dateien können gleichzeitig offen sein, jede in ihrem eigenen Tab.
Die Einstellungen liegen in der Registry (oder in einer Konfigurationsdatei,
siehe [Wo die Konfiguration gespeichert wird](#options.storage)).

## Fensteraufbau {#overview.layout}

Das Hauptfenster besteht aus Menü, Symbolleiste und einer oder zwei
Ansichten. Eine Ansicht hat eine Reiterleiste und zeigt den aktiven Tab: die
Hauptansicht mit dem Dateiinhalt und darunter den Filterbereich.

```
┌──────────────────────────────────────────────────────────┐
│ File  Edit  View  Tools  Help                            │  Menü
├──────────────────────────────────────────────────────────┤
│ [Open] [Close] [Following] [Filter] ... [Encoding] [Path]│  Symbolleiste
├──────────────────────────────────────────────────────────┤
│ app.log │ server.log │ trace.log                         │  Reiterleiste
├──────────────────────────────────────────────────────────┤
│ 2026-12-06 10:00:01 INFO  Service started                │
│ 2026-12-06 10:00:02 WARN  Slow response (1250 ms)        │  Hauptansicht
│ 2026-12-06 10:00:03 ERROR Connection refused             │
├──────────────────────────────────────────────────────────┤
│ ● Start Pause Stop │ Filter Tail Follow │ [ERROR      ▾] │  Filterkopf
├──────────────────────────────────────────────────────────┤  und Eingabe
│ ● 2026-12-06 10:00:03 ERROR Connection refused           │  Trefferansicht
└──────────────────────────────────────────────────────────┘
```

- **Hauptansicht:** der Inhalt der Datei. Siehe [Hauptansicht](#views.main).
- **Filterbereich:** Kopfzeile mit den Filter-Buttons und Anzeigen, die
  Eingabezeile und die Trefferansicht. Er lässt sich mit <kbd>F8</kbd>
  einklappen. Siehe [Filterbereich](#filter.panel).
- **Hinweise** ("Toasts") erscheinen für einige Sekunden unten rechts im
  Fenster, zum Beispiel wenn ein Muster auf keine Datei passt. Ein Klick
  schließt sie; solange die Maus darauf zeigt, bleiben sie stehen.

## Symbolleiste {#overview.toolbar}

Die Symbolleiste enthält die häufigsten Befehle. Inhalt und Reihenfolge
lassen sich auf der Optionsseite [Toolbar](#options.toolbar) einstellen;
jeder Befehl der Symbolleiste steht auch im Menü.

| Element | Funktion |
|---|---|
| Open, Close | Datei öffnen, aktiven Tab schließen |
| Following / Paused | Follow Tail des aktiven Tabs an oder aus (<kbd>Ctrl+T</kbd>); grün = folgt, bernstein = pausiert |
| Filter | Filterbereich ein- oder ausblenden (<kbd>F8</kbd>) |
| Highlighting, Favorites | [Highlighting-Dialog](#highlighting.dialog) oder [Favoriten-Dialog](#favorites.dialog) öffnen |
| Configuration set | Konfigurationssatz des aktiven Tabs wählen; der letzte Eintrag öffnet den [Dialog der Konfigurationssätze](#config-sets.dialog) |
| Encoding | Kodierung des aktiven Tabs (Auto oder eine feste Kodierung; eine eingetippte Zahl wählt eine Codepage) |
| Word wrap | Zeilenumbruch in der Hauptansicht (<kbd>Alt+Z</kbd>) |
| Special Characters (¶) | Steuerzeichen als Kürzel oder wie in der Schrift zeigen, siehe [Sonderzeichen](#views.special-chars) |
| Font, Size, Font +/-, Spacing +/-, Reset | Darstellung des aktiven Tabs, siehe [Darstellung](#views.display) |
| Path | der vollständige Pfad der Datei im aktiven Tab (schreibgeschützt, kopierbar) |

Zeigt die Maus auf einen Button, erscheinen seine Beschreibung und sein
Tastenkürzel.

## Tabs {#overview.tabs}

Jede offene Datei hat einen Tab. Der Reiter zeigt den Dateinamen und
Anzeigen:

- eine farbige Markierung für Follow Tail (grün: folgt, bernstein:
  pausiert),
- das Symbol für den Filterzustand und die Aktivitätsanzeige (siehe
  [Symbole des Filterbereichs](#cheat.filter-symbols)),
- einen roten Punkt, solange die Filterergebnisse in eine Datei gespoolt
  werden.

| Aktion | Wirkung |
|---|---|
| Klick | Tab aktivieren |
| Mittelklick | Tab schließen (abschaltbar unter [General](#options.general)) |
| Rechtsklick | Kontextmenü: in die andere Ansicht verschieben oder duplizieren, Schließen-Befehle |
| Ziehen | Reihenfolge ändern; auf die andere Ansicht ziehen verschiebt dorthin, mit <kbd>Ctrl</kbd> wird dupliziert |
| Mausrad | Reiter rollen, wenn nicht alle hineinpassen |
| <kbd>Ctrl+Tab</kbd> / <kbd>Ctrl+Shift+Tab</kbd> | nächster / vorheriger Tab |
| <kbd>Ctrl+W</kbd>, <kbd>Ctrl+F4</kbd> | Tab schließen |

Die Position der Reiterleiste (oben, unten, links, rechts) wird unter
**View › Tab Position** eingestellt.

## Zweite Ansicht {#overview.second-view}

**View › Show Second View** teilt das Fenster in zwei Ansichten
nebeneinander, jede mit eigenen Tabs. Das ist nützlich, um zwei Dateien zu
vergleichen oder dieselbe Datei zweimal mit verschiedenen Filtern zu
beobachten.

- Ein Klick in eine Ansicht gibt ihr den Fokus; ein farbiger Rahmen markiert
  sie. Eine Datei öffnet sich in der Ansicht mit dem Fokus.
- Ziehe den Trenner zwischen den Ansichten, um ihre Breiten zu ändern; ein
  Doppelklick setzt ihn auf die Mitte zurück.
- <kbd>Ctrl+Shift+F6</kbd> wechselt in die andere Ansicht.
- **Hide Empty View**, **Close All and Hide View** und **Move All to Other
  View and Hide** im Menü View (und im Kontextmenü einer leeren Ansicht)
  kehren zu einer Ansicht zurück.
- Tabs wechseln per Drag & Drop oder über das Kontextmenü des Reiters
  zwischen den Ansichten. **Duplicate** öffnet dieselbe Datei ein zweites Mal
  mit eigenem Zustand.
