## Reguläre Ausdrücke {#cheat.regex}

AVTail verwendet PCRE2 (Perl-kompatibel). Jede Zeile wird für sich geprüft:
`^` und `$` sind Anfang und Ende der Zeile. Mit <kbd>Alt+R</kbd> schaltest
du die Eingabe auf **Regex**; **Ignore Case** (<kbd>Alt+C</kbd>) gilt für den
ganzen Ausdruck. **Whole word** wirkt nur bei der Textsuche - in einem
regulären Ausdruck `\b` verwenden.

### Zeichen und Klassen {#cheat.regex.classes}

| Muster | Passt auf |
|---|---|
| `.` | ein beliebiges Zeichen |
| `\d` `\D` | Ziffer / keine Ziffer |
| `\w` `\W` | Wortzeichen (Buchstabe, Ziffer, `_`) / anderes |
| `\s` `\S` | Leerraum / anderes |
| `[abc]` `[a-z]` | eines der Zeichen / ein Bereich |
| `[^abc]` | jedes Zeichen außer diesen |
| `\.` `\(` `\[` `\\` | das Zeichen selbst (maskiert) |
| `\t` | Tabulator |
| `\x{263A}` | ein Zeichen über seinen Code |
| `\p{L}` `\p{Lu}` | ein beliebiger Buchstabe / Großbuchstabe (Unicode) |

### Anker {#cheat.regex.anchors}

| Muster | Passt auf |
|---|---|
| `^` `$` | Anfang / Ende der Zeile |
| `\b` `\B` | Wortgrenze / keine Wortgrenze |

### Quantoren {#cheat.regex.quantifiers}

| Gierig | Genügsam | Wiederholungen |
|---|---|---|
| `*` | `*?` | 0 oder mehr |
| `+` | `+?` | 1 oder mehr |
| `?` | `??` | 0 oder 1 |
| `{n}` | | genau n |
| `{n,}` | `{n,}?` | n oder mehr |
| `{n,m}` | `{n,m}?` | n bis m |

Gierig nimmt so viel wie möglich, genügsam so wenig wie möglich:
auf `<a><b>` passt `<.+>` auf `<a><b>`, `<.+?>` auf `<a>`.

### Gruppen und Alternativen {#cheat.regex.groups}

```
(abc)              Gruppe 1 (Capture group)
(?<name>abc)       benannte Gruppe
(?:abc)            Gruppe ohne Erfassung
cat|dog            Alternative: cat oder dog
(ERROR|FATAL)      eines der Wörter, erfasst
\1  \k<name>       der Text einer Gruppe noch einmal
```

Gruppen erscheinen als **Spalten** in der Trefferansicht (siehe
[Spalten](#filter.columns)); benannte Gruppen verwenden ihren Namen als
Spaltentitel. In einer [Scoped group](#filter.scoped-groups) können die
anderen Elemente sie mit `{x:T:1}` oder `{x:T:name}` verwenden.

### Lookaround und Flags {#cheat.regex.lookaround}

```
foo(?=bar)         foo, gefolgt von bar
foo(?!bar)         foo, nicht gefolgt von bar
(?<=id=)\d+        Ziffern nach "id=" (Lookbehind: feste Länge)
(?<!x)y            y, nicht nach x
(?i)error          ab hier ohne Groß-/Kleinschreibung
(?i:error) Fail    nur "error" ohne Groß-/Kleinschreibung
```

### Beispiele für Logs {#cheat.regex.examples}

```
\b(ERROR|FATAL)\b                         Log-Level als ganze Wörter
^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}      ISO-Zeitstempel am Zeilenanfang
\b(?:\d{1,3}\.){3}\d{1,3}\b               IPv4-Adresse
took (\d{4,}) ms                          Dauern ab 1000 ms
user=(?<user>\w+)                         Benutzername als Spalte "user"
^(?!.*DEBUG)                              Zeilen ohne DEBUG
Exception|Caused by|^\s+at                Java-Stacktraces
\[(?<thread>[^\]]+)\]                     Thread-Name in eckigen Klammern
```

> **Tip:** Die Textsuche ist schneller und braucht keine Maskierung.
> Verwende sie, wenn du keine Muster brauchst; für mehrere einfache Texte
> eine [Liste von Ausdrücken](#filter.groups).
