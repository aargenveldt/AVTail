## Regular expressions {#cheat.regex}

AVTail uses PCRE2 (Perl compatible). Each line is matched on its own: `^`
and `$` are the start and end of the line. Switch the input to **Regex**
with <kbd>Alt+R</kbd>; **Ignore Case** (<kbd>Alt+C</kbd>) applies to the
whole expression. **Whole word** works for text search only - use `\b` in a
regular expression.

### Characters and classes {#cheat.regex.classes}

| Pattern | Matches |
|---|---|
| `.` | any character |
| `\d` `\D` | digit / not a digit |
| `\w` `\W` | word character (letter, digit, `_`) / other |
| `\s` `\S` | whitespace / other |
| `[abc]` `[a-z]` | one of the characters / a range |
| `[^abc]` | any character except these |
| `\.` `\(` `\[` `\\` | the character itself (escaped) |
| `\t` | tab |
| `\x{263A}` | a character by its code |
| `\p{L}` `\p{Lu}` | any letter / upper-case letter (Unicode) |

### Anchors {#cheat.regex.anchors}

| Pattern | Matches |
|---|---|
| `^` `$` | start / end of the line |
| `\b` `\B` | word boundary / no word boundary |

### Quantifiers {#cheat.regex.quantifiers}

| Greedy | Lazy | Repeats |
|---|---|---|
| `*` | `*?` | 0 or more |
| `+` | `+?` | 1 or more |
| `?` | `??` | 0 or 1 |
| `{n}` | | exactly n |
| `{n,}` | `{n,}?` | n or more |
| `{n,m}` | `{n,m}?` | n to m |

Greedy takes as much as possible, lazy as little as possible:
on `<a><b>`, `<.+>` matches `<a><b>`, `<.+?>` matches `<a>`.

### Groups and alternatives {#cheat.regex.groups}

```
(abc)              capture group 1
(?<name>abc)       named group
(?:abc)            group without capture
cat|dog            alternative: cat or dog
(ERROR|FATAL)      one of the words, captured
\1  \k<name>       the text of a group again
```

Capture groups appear as **columns** in the hit view (see
[Columns](#filter.columns)); named groups use their name as column title.
In a [scoped group](#filter.scoped-groups) the other elements can use them
with `{x:T:1}` or `{x:T:name}`.

### Lookaround and flags {#cheat.regex.lookaround}

```
foo(?=bar)         foo, followed by bar
foo(?!bar)         foo, not followed by bar
(?<=id=)\d+        digits after "id=" (lookbehind: fixed length)
(?<!x)y            y, not after x
(?i)error          case-insensitive from here on
(?i:error) Fail    only "error" case-insensitive
```

### Log examples {#cheat.regex.examples}

```
\b(ERROR|FATAL)\b                         log levels as whole words
^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}      ISO time stamp at the line start
\b(?:\d{1,3}\.){3}\d{1,3}\b               IPv4 address
took (\d{4,}) ms                          durations of 1000 ms and more
user=(?<user>\w+)                         user name as column "user"
^(?!.*DEBUG)                              lines without DEBUG
Exception|Caused by|^\s+at                Java stack traces
\[(?<thread>[^\]]+)\]                     thread name in brackets
```

> **Tip:** Text search is faster and needs no escaping. Use it unless you
> need patterns; for several plain texts use a
> [list of expressions](#filter.groups).
