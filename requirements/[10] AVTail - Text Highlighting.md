# AVTail - Text Highlighting

Globale Rahmenbedingungen und Prämissen, die für das gesamte Projekt gelten, sind in [00] Prämissen.md zusammengefasst und werden hier nicht wiederholt. Dieses Dokument baut inhaltlich auf der Textanzeige ([05] Textanzeige-Steuerelement.md) auf.

## Zweck

Das Text Highlighting ist ein Hauptfeature der AVTail Anwendung. Das Highlighting dient dazu, Textzeilen als ganzes - oder Teile von Textzeilen hervorzuheben. Grundlage der Hervorhebung sind Suchergebnisse an Hand von Suchtexten oder regulären Ausdrücken.

Hinweis: Die Textsuche an Hand von Suchtexten oder regulären Ausdrücken hat auch Relevanz für das - später zu implementierende - Feature der Textfilterung. Ein Unterschied ist, dass für die Textfilterung stets nur der erste Treffer relevant ist während für das Text Highlighting ggf. alle Treffer innerhalb einer Zeile ermittelt werden müssen.

## Ansatz

* Das Text Highlighting erfolgt zum Anzeigezeitpunkt.

* Das Text Highlighting erfolgt zeilenbezogen.

* Highlighting kann die gesamte Zeile betreffen - oder nur Teile davon.

* Dem Highlighting liegt ein Regelwerk zugrunde, das beliebig viele Einträge umfassen kann.

* Sind Regeln enthalten, die sich nur auf Teile einer Zeile beziehen, dann ist es möglich, dass mehrere Regeln Treffer liefern. Zudem müssen in dem Fall alle Treffer in einer Zeile ausgewertet werden.

* Das Highlighting Regelwerk soll zukünftig vom Benutzer konfiguriert werden können.

* Es soll nach übergreifenden Regeln (gültig für alle angezeigten Textdateien) und dateispezifischen Regeln unterschieden werden können.

  D.h. das Regelwerk, dass bei der Anzeige eines bestimmten Dokuments zu berücksichtigen ist, setzt sich aus Regeln für diese Dokument zusammen sowie Referenzen auf globale Regeln. Die Referenzen sind notwendig, weil ansonsten die Priorität der Regeln nicht auf der dateispezifischen Ebene beeinflusst werden kann.

Das Regelwerk soll später zentral verwaltet und konfiguriert werden. Dateispezifische Regeln werden über Masken/Muster für Dateinamen adressiert werden. Es bietet sich an, einen Pool für alle Regeln vorzusehen - und für ein konkretes Dokument eine Liste mit Verweisen auf diesen Pool in der internen Verwaltungsstruktur abzulegen. Diese Verweisliste muss jeweils aktualisiert werden, wenn des Highlighting rekonfiguriert wird.

## Suchmodi und Treffer

1. Regulärer Ausdruck

   Es wird innerhalb einer Zeile an Hand eines regulären Ausdrucks nach Treffern gesucht.

   Es soll pro Regel global vorgegeben werden können, ob die Groß-/Kleinschreibung ignoriert werden soll (Standardwert ist: Nicht ignorieren). Unabhängig davon kann der Benutzer dies auch über die entsprechende Option innerhalb eines regulären Ausdrucks - dort dann ggf. auch nur abschnittsweise - steuern.

   Die Bewertung des regulären Ausdrucks erfolgt standardmäßig im MultiLine Modus (^ und $ zeigen Zeilenanfang buw. -ende an und der Punkt passt auf jedes Zeichen außer \n).

2. Suchtext

   Es wird nach einem einfachen Text gesucht (ohne Muster). Mögliche Optionen sind hier:

   * Groß-/Kleinschreibung ignorieren (standardmäßig aus)

   * Ganzes Wort suchen (standardmäßig aus)

     Ein ganzes Wort wird an Hand einer Liste von Trennzeichen identifiziert. Die Liste der möglichen Trennzeichen soll später vom Benutzer konfiguriert werden können. Hierfür zunächst die folgende Liste als Standardvorgabe berücksichtigen: " \t\n\r\f\v!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~".
     Außerdem Klassen von Zeichen, die der Benutzer zusätzlich global an- oder abwählen kann, vorsehen:

     * Whitespaces (Unicode "\p{Z}")
     * Satzzeichen (Unicode "\p{P}")

     * Steuerzeichen (Unicode "\p{Cc}")

     Alle Klassen sind standardmäßig angewählt. Und: Ja, es gibt Überschneidungen zwischen der Zeichenliste und den Klassen. Es gilt dann: Ist eine Klasse abgewählt aber ein Zeichen explizit in der Zeichenliste vorhanden, dann wird es als Trennzeichen gewertet.

     Anfang und Ende einer Zeile gelten implizit als Trennzeichen.



* Zusatzoption: Fund invertieren (standardmäßig aus) [für beide Suchmodi]

  Bei Anwahl der Option wird weiter nach dem regulären Ausdruck bzw. Suchtext gesucht - aber der Treffer umfasst dann den gesamten Zeileninhalt außer der (oder den) Fundstelle(n).

  Kommt das Suchmuster in einer Zeile gar nicht vor, gibt es keine Fundstelle(n), die invertiert werden könnten - die Regel liefert für diese Zeile dann keinen Treffer (nicht etwa einen Treffer über die gesamte Zeile).

## Anzeigemodi

Eine Regel kann sich auf die Zeile als ganzes beziehen - oder auf einzelne Suchtreffer innerhalb einer Zeile. Im ersten Falle (ganze Zeile) wird das Highlighting auf die ganze Zeile angewendet - die Suche kann dann auch nach dem ersten Treffer abgebrochen werden. Im zweiten Fall wird das Highlighting nur auf die Fundstellen innerhalb der Zeile angewendet (z.B., um Wörter hervorzuheben). In dem Fall werden dann alle Suchtreffer innerhalb einer Zeile benötigt, da das Highlighting für alle Fundstellen erfolgen soll.

Die Bewertung des Regelwerks:

* Die Position einer Regel in der Liste bestimmt die Priorität. Der erste Eintrag hat die höchste Priorität.

* Regeln, die sich auf eine Zeile als Ganzes (G) beziehen, müssen nur bis zum ersten Treffer berücksichtigt werden.

* Regeln, die sich nur auf die Fundstellen (F) innerhalb einer Zeile beziehen, sind komplexer:

  * Liefern F-Regeln, die vor einer G-Regel mit einem Treffer liegen, Fundstellen, dann werden diese in jedem Fall angewendet (also erst das Highlighting für die gesamte Zeile - dann zusätzlich das Highlighting für die Fundstellen).

  * Liefern F-Regeln, die nach einer G-Regel mit einem Treffer liegen, Fundstellen, dann hängt es von der Option "HighlightAlways" ab, die pro Regel festgelegt werden kann, ob sie zusätzlich berücksichtig werden:

    * "HighlightAlways" = False &rarr; die Regel wird ignoriert.
    * "HighlightAlways" = True &rarr; die Regel wird trotz G-Treffer weiter herangezogen und wenn sie Treffer liefert, gehen diese in das Highlighting ein.

    Standardmäßig ist "HighlightAlways" je Regel auf False.

  * Auch hier gilt: F-Regeln, die weiter vorne in der Liste stehen, haben Vorrang. Liefern also zwei F-Regeln Treffer, die sich überschneiden, dann werden beide Highlightings berücksichtigt. Aber für den Überschneidungsbereich gewinnt die Regel mit der höheren Priorität (= dem vorderen Listenplatz).

## Optionen für das Highlighting

* Vordergrundfarbe (= Farbe der Schrift)
* Hintergrundfarbe
* Schriftart
* Schriftgröße (entweder absolute Angabe in Punkt oder relativ zur Standardschriftgröße in drei Abstufungen je Richtung: 10%, 20%, 30% größer bzw. kleiner)
* Auszeichnung (fett, kursiv, unterstrichen, durchstrichen, doppelt durchstrichen, gesperrt)

Da auch die Schriftgröße (und -art) variiert werden kann, ist es möglich, dass die Zeilenhöhe aufgrund einer Fundstelle im Text variiert. Die Zeilenhöhe wird dabei vom höchsten vertikalen Platzbedarf bestimmt. Die Ausgabe soll dann entweder auf einer gemeinsamen Grundlinie erfolgen - oder auf die Zeile bezogen vertikal zentriert. Dies ist eine Konfigurationsoption für die Anwendung. Standard ist die Ausgabe auf einer gemeinsamen Grundlinie.

### Auflösung mehrerer zutreffender Regeln (Stil-Layering)

Jede der oben genannten Optionen (Vordergrundfarbe, Hintergrundfarbe, Schriftart, Schriftgröße, Auszeichnung) ist pro Regel einzeln optional - eine Regel muss nicht alle Optionen festlegen, nicht gesetzte Optionen bleiben ohne Wirkung.

Treffen für einen Textbereich mehrere Regeln zu, werden ihre Formatierungen wie Ebenen übereinandergelegt: Ausgehend von den globalen Standardeinstellungen werden die zutreffenden Regeln in aufsteigender Prioritätsreihenfolge (niedrigste Priorität zuerst, höchste zuletzt) angewendet. Jede Regel überschreibt dabei nur die von ihr selbst explizit gesetzten Optionen; nicht gesetzte Optionen lassen den bis dahin akkumulierten Stil unverändert. Das gilt sowohl für das Verhältnis zwischen einer G-Regel (ganze Zeile) und einer zusätzlich zutreffenden F-Regel als auch für mehrere überlappende F-Regeln untereinander (siehe Abschnitt "Anzeigemodi").

Liefert keine der konfigurierten Regeln einen Treffer für eine Zeile, wird diese (implizit) ausschließlich mit den globalen Standardeinstellungen dargestellt.