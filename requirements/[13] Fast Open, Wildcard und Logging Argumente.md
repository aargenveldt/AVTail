# AVTail - Fast Open, Wildcard und Logging Argumente

## Fast Open

Der Benutzer kann Gruppen von Dateien definieren, die en bloc geöffnet werden sollen.

* Die Gruppen sind eindeutig benannt (Pflichtangabe)

* Die Gruppen haben optional eine Beschreibung

* Gruppen können explizit deaktiviert werden

  Deaktivierte Gruppen erscheinen nicht in Auswahllisten oder Menüs - weiche Alternative zum Löschen für eine mögliche spätere Reaktivierung.

* Die Gruppen enthalten eine beliebige Anzahl Einträge (aber mindestens einen).

* Ein Eintrag ist ein expliziter Pfad zu einer Datei (auch relativ) - oder ein Muster, das expandiert wird.

  Unterstützt werden Globbing und reguläre Ausdrücke; der Benutzer muss das wie bisher auch explizit angeben. Globbing ist der Standard.

* spezielles Feature: Makroexpansion

  Die Pfadangaben, Glob-Muster oder regulären Ausdrücke können Makros enthalten, die expandiert werden, bevor die Angabe weiter ausgewertet wird.

  Syntax: ``{x:MAKRONAME[:Param][:Format]}``
  
  ``x:`` = statisches Präfix
  
  ``Param`` und ``Format`` sind makrospezifisch
  
  Verfügbare Makros:
  
  * DATE
  
    Das aktuelle Datum (zum Zeitpunkt der Auswertung).
  
    als ``Param`` kann ein Offset in Tagen angegeben werden: Beispiel: ``{x:DATE:-1}`` = das gestrige Datum
  
    als ``Format`` kann ein Formatstring angegeben werden; zulässige Zeichen:
  
    * d = Tag ein- oder zweistellig
    * dd = Tag zweistellig; ggf. links mit 0 aufgefüllt
    * M = Monat ein- oder zweistellig
    * MM = Monat zweistellig; ggf. links mit 0 aufgefüllt
    * MMM = 3-stelliges Monatskürzel (englisch: JAN, FEB, MAR usw.)
    * MMMM = Monatsname (englisch: January, February, March usw.)
    * yy = Jahr zweistellig
    * yyyy = Jahr vierstellig
    * . = Datumstrenner des Betriebssystems
    * \ = Escape - nächstes Zeichen as is
    * alle anderen Zeichen as is
  
  * TIMESTAMP, TIMESTAMPUTC
  
    Analog zu DATE aber vollständiger Zeitstempel mit Uhrzeit (TIMESTAMP=Lokalzeit, TIMESTAMPUTC=UTC)
  
    als ``Param`` kann ein Offset in .NET TimeSpan Notation angegeben werden: ``[+|-][d.]HH:mm:ss[.fff]`` 
  
    als ``Format`` kann ein Formatstring angegeben werden - Syntax wie für benutzerdefinierte Format bei .NET DateTime
  
    

Wird eine Fast Open Gruppe aktiviert, dann wird im Dateisystem nach den betreffenden Dateien gesucht und gefundene Dateien werden in einem Tab geöffnet. Regelwerk bzgl. Expansion und Öffnen der Datei wie unten im Abschnitt "Wildcards beim Öffnen von Dateien" beschrieben - aber: Bereits geöffnete Dateien werden nie nochmals geöffnet (noch erfolgt eine entsprechende Abfrage).

Speicherung im Rahmen der Programmkonfiguration in der Registry.

### Bearbeitungsdialog für Fast Open Gruppen

Der Dialog lehnt sich an den Dialog für die Konfigurationssätze an:

* Links ein Panel mit der Liste der Gruppen

  Nach Name alphabetisch aufsteigend sortiert.

  Buttons "New" (für neuen Eintrag), "Copy" (für Kopie des aktuellen), "Delete" (für Löschen des aktuellen), "Clear" (für alle löschen) - Delete mit Sicherheitsabfrage, wenn mindestens ein Eintrag in der Gruppe definiert ist; Clear immer mit Abfrage wenn etwas zu löschen vorhanden ist.

* rechts der Bearbeitungsbereich für die aktuell gewählte Gruppe (angelehnt an General Tab)

  Eingabe für Name, Beschreibung - sowie Checkbox für (De-)Aktivierung (Standard: aktiviert).

  Bearbeitungsfelder für Glob Muster oder regulären Ausdruck mit Testpfad und Syntaxrückmeldung wie im General Tab des Konfigurationssatzdialogs

  Liste der Gruppeneinträge hinzufügen. Symbol für Glob oder regulären Ausdruck voranstellen; Symbole:

  * ``*?`` für Glob
  * ``.*`` für regulären Ausdruck

  Tooltips vorsehen

### Kommandozeilenparameter für Fast Open

* ``--fast-open=<Name der Fast Open Gruppe>``

  Beinhaltet der Name der Fast Open Gruppe Leer- oder Sonderzeichen, dann einfassen in doppelte Anführungszeichen.

  Eine deaktivierte Fast Open Gruppe kann nicht angesprochen werden. Die Angabe wird ignoriert. Logausgabe vorsehen.

  Eine unbekannte Fast Open Gruppe wird ignoriert. Logausgabe vorsehen.

### Fast Open Menü

Im File Menü ein "Fast Open" Menü a la "Recent Files" vorsehen, wenn mindestens eine Fast Open Gruppe definiert und aktiv ist. Die aktiven Fast Open Gruppen erscheinen dort als Untermenüeinträge alphabetisch aufsteigend sortiert. Eine Auswahl dort aktiviert die Fast Open Gruppe instantan und führt zum Laden der betreffenden Dateien.

Als Tooltip erscheint der Name der Fast Open Gruppe ergänzt um den Beschreibungstext (falls vorhanden).

Ein weiterer Menüpunkt ruft den Verwaltungsdialog für Fast Open auf.



## Aktivierung des Diagnose-Loggings

Das Modul für das Diagnose-Logging (`avtail::log`, siehe [08] Diagnose-Logging.md) ist umgesetzt, wird von AVTail aber bisher nicht aktiviert. Es soll auf zwei Wegen eingeschaltet werden können: über Kommandozeilenparameter und über einen Eintrag in der Registry.

Diskussion: Mehrere parallel laufende Instanzen von AVTail mit aktivem Logging.

### Allgemein

* Ohne Kommandozeilenparameter und ohne Eintrag in der Registry wird nicht geloggt (Standard).
* Kommandozeilenparameter haben Vorrang vor der Registry und gelten nur für den einen Programmlauf. Der Eintrag in der Registry wird dabei nicht verändert.
* Das Logging wird ganz am Anfang des Programms eingeschaltet, vor dem Anlegen des Hauptfensters und vor dem Öffnen von Dateien. So werden auch Meldungen beim Laden der Konfiguration erfasst, etwa entfernte Referenzen ohne Original oder neu vergebene Kennungen.
* Die Log-Level heißen wie im Logging-Modul: `Err`, `Wrn`, `Inf`, `Dbg`, `Trc`, `Vbs` (aufsteigende Detailtiefe). Groß-/Kleinschreibung spielt keine Rolle. Ausgeschriebene Namen (`Error`, `Warning`, `Info`, `Debug`, `Trace`, `Verbose`) werden ebenfalls akzeptiert.
* Standard-Level bei eingeschaltetem Logging ohne Level-Angabe: `Inf`
* Standard-Pfad ohne Pfadangabe: `%LOCALAPPDATA%\Aargenveldt\AVTail\AVTail.log`. Fehlende Verzeichnisse werden angelegt.
* Relative Pfade beziehen sich auf das aktuelle Verzeichnis beim Programmstart. Umgebungsvariablen in der Pfadangabe (z.B. `%TEMP%`) werden expandiert.
* Die Logdatei wird standardmäßig fortgeschrieben (angehängt), nicht überschrieben - Überschreiben ist eine Option. Beim Start wird eine Kopfzeile mit Programmversion, Plattform (x86/x64), Prozess-Id und der Quelle der Aktivierung (Kommandozeile oder Registry) geschrieben.
* Kann die Logdatei nicht geöffnet werden (ungültiger Pfad, keine Schreibrechte, gesperrt), läuft AVTail ohne Logging weiter. Es erscheint ein Hinweis mit dem Pfad und der Fehlerursache: nicht-modaler on top Hinweisdialog und nur einmal je Programmlauf.
* Standardmäßig Begrenzung der Dateigröße mit Rotation (`AVTail.log` → `AVTail.1.log`).
  Standardwerte sind: 10MB max. Dateigröße, 3 Generationen (also max. 4 Logdateien gleichzeitig)

### Kommandozeilenparameter

* Parameter beginnen mit `--` oder `/`. Alles andere wird wie bisher als zu öffnende Datei behandelt.
* `--log` (bzw. `/log`): schaltet das Logging mit Standard-Level und Standard-Pfad ein.
* `--log-level=<Level>`: setzt den Mindest-Level und schaltet das Logging damit ebenfalls ein.
* `--log-file=<Pfad>`: setzt die Logdatei und schaltet das Logging damit ebenfalls ein. Pfade mit Leerzeichen werden in Anführungszeichen übergeben (`--log-file="C:\Temp\Mein Log.log"`).
* ``--log-generations=<Anzahl>``: setzt die Anzahl der Generationen, die per Rotation entstehen (also Anzahl Generationen + aktive Logdatei); 0 schaltet die Rotation ab; Standardwert ist 3; ungültige Angaben (z.B. negative Werte) führen zur Verwendung des Standardwerts; Angaben >100 werden auf 100 begrenzt.
* ``--log-maxsize=<Dateigröße>``: Maximale Größe der Logdatei; Angabe mit Einheit möglich (B=Byte, KB=KiB, MB=MiB, GB=GiB); Angabe als Fließkommazahl ist möglich (es wird natürlich immer auf ganze Byte aufgerundet) - z.B. 1.5MB 1e3KB; Groß-/Kleinschreibung spielt bei der Einheit keine Rolle; ohne Einheit wird B angenommen; Standardwert ist 10MB
* `--no-log`: schaltet das Logging für diesen Lauf aus, auch wenn es in der Registry eingeschaltet ist.
* Unbekannte Parameter (beginnend mit `--` oder `/`) führen zu einer Meldung mit der Liste der gültigen Parameter. Die übrigen Argumente werden trotzdem verarbeitet.
* Ein ungültiger Level führt zu einer Meldung. Das Logging läuft dann mit dem Standard-Level.
* `--help` bzw. `/?` zeigt eine kurze Übersicht der Parameter in einem Dialog. Das Programm startet danach nicht.
* Eine Datei, deren Name tatsächlich mit `--` beginnt, kann über den Parameter `--` geöffnet werden: Alle Argumente danach gelten als Dateinamen.

### Eintrag in der Registry (Teil der Anwendungskonfiguration)

* Ort: `HKCU\Software\Aargenveldt\AVTail\Logging`
  * `Enabled` (REG_DWORD, 0/1)
  * `Level` (REG_SZ, Level-Name wie oben)
  * `File` (REG_SZ, Pfad; leer bzw. fehlend = Standard-Pfad; Umgebungsvariablen erlaubt, alternativ REG_EXPAND_SZ)
  * ``Generations`` (REG_DWORD; ungültig oder fehlend = Standard (3))
  * ``MaxSize`` (REG_SZ; Größenangabe mit Einheit; ungültig, leer oder fehlen = Standard (10MB))
* Fehlende oder ungültige Werte werden durch die Standards ersetzt. Ein ungültiger Wert wird, sobald das Logging läuft, als Warnung ins Log geschrieben.
* Die Werte sind Teil der noch ausstehenden Anwendungskonfiguration durch den Benutzer. Im späteren Konfigurationsdialog erscheint ein Bereich „Diagnose-Logging“ mit:
  * Checkbox „Diagnose-Logging einschalten“
  * Combobox für den Level (mit Klartext und Kurzbeschreibung je Level)
  * Eingabefeld für die Logdatei mit „…“-Button (Speichern-Dialog) und einem Button „Ordner öffnen“
  * Numerisches Eingabefeld für Generationen (0..100)
  * Eingabefeld für Fließkommaangabe (Standardvorgabe 10.0), Combobox mit Einheit (Standardvorgabe MB)
  * Bei Aktivierung bekommt der Benutzer die Wahl, ob das Logging sofort aktiviert wird oder erst beim nächsten Start; Abschaltung wird sofort umgesetzt.
* Bis der Konfigurationsdialog existiert, wird der Eintrag von Hand oder per .reg-Datei gesetzt. Ein Beispiel dafür kommt ins README.

## Wildcards beim Öffnen von Dateien (Glob-Syntax)

Windows expandiert Wildcards auf der Kommandozeile nicht. AVTail soll das selbst tun, sowohl für Argumente der Kommandozeile als auch für Pfade, die über Drag & Drop oder den Öffnen-Dialog kommen, falls diese Wildcards enthalten.

### Erkennung

* Ein Argument gilt als Muster, wenn es eines der Zeichen `*`, `?` oder `[` enthält. Diese Zeichen sind in Windows-Dateinamen nicht erlaubt (`[` schon, siehe nächster Punkt), es entsteht also keine Mehrdeutigkeit mit echten Dateinamen.
* `[` ist in Dateinamen erlaubt. Existiert eine Datei mit genau diesem Namen, wird sie direkt geöffnet und das Argument nicht als Muster behandelt.
* Argumente ohne Wildcard werden wie bisher unverändert geöffnet. Existiert die Datei nicht, erscheint wie bisher die Fehlermeldung.
* In Anführungszeichen übergebene Argumente werden genauso behandelt. Ein Abschalten der Expansion ist über den Parameter `--no-glob` möglich.

### Syntax

Es gilt dieselbe Glob-Syntax wie bei den Namensmustern der Konfigurationssätze (Phase 13), ergänzt um Zeichenklassen:

* `*` passt auf beliebig viele Zeichen außer einem Pfadtrennzeichen.
* `?` passt auf genau ein Zeichen außer einem Pfadtrennzeichen.
* `**` als eigener Pfadbestandteil passt auf beliebig viele Verzeichnisebenen, auch keine (`C:\logs\**\*.log`).
* `[abc]`, `[a-z]` passen auf ein Zeichen der Klasse, `[!abc]` auf ein Zeichen außerhalb der Klasse.
* `\` und `/` gelten als Pfadtrennzeichen und als gleichwertig.
* Groß-/Kleinschreibung wird nicht unterschieden.
* Wildcards sind in allen Pfadbestandteilen erlaubt, nicht nur im Dateinamen (`C:\logs\srv*\app.log`).
* Relative Muster beziehen sich auf das aktuelle Verzeichnis beim Programmstart. Umgebungsvariablen (`%TEMP%\*.log`) werden vor der Expansion ersetzt.
* Die Implementierung des Musterabgleichs aus Phase 13 wird wiederverwendet bzw. gemeinsam genutzt (eine Glob-Implementierung im Programm).

### Ergebnis

* Es werden nur Dateien geöffnet, keine Verzeichnisse.

* Versteckte und Systemdateien werden nur geöffnet, wenn das Muster sie ausdrücklich trifft (z.B. ein Muster, das mit `.` beginnt).

* Reihenfolge der Tabs je Muster: alphabetisch nach vollem Pfad, ohne Groß-/Kleinschreibung, mit natürlicher Sortierung von Zahlen (`app2.log` vor `app10.log`). Mehrere Argumente werden in der Reihenfolge der Kommandozeile abgearbeitet.

* Dubletten (dieselbe Datei aus mehreren Mustern oder Argumenten) werden nur einmal geöffnet.

* Konfigurationsoption: Für bereits geöffnete Dateien gilt dieselbe Rückfrage wie beim normalen Öffnen (zweite Ansicht ja/nein). Bei mehreren solchen Dateien gibt es eine gemeinsame Rückfrage statt einer je Datei.

  Standardverhalten: Jede Datei wird höchstens einmal geöffnet - Dubletten werden ignoriert, es erfolgt keine Meldung oder Rückfrage (Dubletten als Verbose Meldung ins Log).

* Trifft ein Muster keine Datei, erscheint ein Hinweis mit dem Muster. Bei mehreren Mustern ohne Treffer gibt es einen gemeinsamen Hinweis.

* Schutz vor versehentlich großen Mengen: Trifft die Expansion mehr als 50 Dateien [Grenzwert als Konfigurationsoption], fragt AVTail mit der Anzahl nach, ob alle geöffnet werden sollen (Ja / Nein / nur die ersten 50).

* `**` durchsucht Unterverzeichnisse rekursiv. Verknüpfungen und Junctions werden nicht verfolgt, damit keine Endlosschleifen entstehen. Die Suche läuft mit Wartecursor und lässt sich ab einer spürbaren Dauer abbrechen.

* Nicht lesbare Verzeichnisse (keine Rechte) werden übersprungen und, falls aktiv, im Log als Warnung vermerkt.

* Lange Pfade (> MAX_PATH) werden wie beim normalen Öffnen unterstützt.

* Die Recent-Liste erhält die tatsächlich geöffneten Dateien, nicht das Muster.

### Abgrenzung

* Die Expansion erfolgt einmalig beim Öffnen. Später neu entstehende Dateien, die zum Muster passen würden, werden nicht automatisch geöffnet (eine Überwachung von Verzeichnissen bzw. ein „Folgen“ von Mustern wäre eine eigene, spätere Funktion).
* Bei der Übergabe an eine bereits laufende Instanz (Einzelinstanz, falls künftig umgesetzt) wird das Muster in der aufrufenden Instanz expandiert, relativ zu deren aktuellem Verzeichnis.


## Ergänzungen und Festlegungen (Rückfragen vor der Umsetzung)

### Diagnose-Logging

* **Mehrere Instanzen (Diskussionspunkt):** Alle Instanzen schreiben in dieselbe Logdatei. Jede Zeile wird am Stück angehängt (`FILE_APPEND_DATA`, Freigabe für Lesen/Schreiben/Löschen). Jede Zeile enthält zusätzlich die Prozess-Id: `Zeit | Level | PID | TID | Klasse | Methode | Text`. Ein benannter Mutex je Logpfad koordiniert Schreiben, Größenprüfung und Rotation. Hat eine andere Instanz rotiert, öffnet eine Instanz die Datei neu, statt selbst zu rotieren. Vor dem Löschen der ältesten Generation wird sie umbenannt (Windows 7 blockiert sonst den Namen, solange eine andere Instanz sie noch offen hat).
* **Generationen = 0:** Erreicht die Datei die Maximalgröße, wird sie geleert und neu begonnen.
* **Überschreiben:** Parameter `--log-overwrite`, Registry-Wert `Overwrite` (REG_DWORD, 0/1). Die Datei wird beim Start nur geleert, wenn keine andere Instanz sie geöffnet hat; sonst wird angehängt und das in der Kopfzeile vermerkt.
* **Vorrang:** Jeder Wert wird einzeln bestimmt: Kommandozeile vor Registry vor Standard. `--no-log` schlägt alles, auch ein gleichzeitiges `--log`.
* **Kopfzeile:** wird unabhängig vom Level immer geschrieben.
* **Logdatei nicht öffenbar:** Standard ist der nicht-modale Hinweisdialog im Vordergrund. Konfigurationsoption: Dialog oder Toast (Registry-Wert `Logging\OpenErrorNotice`, `Dialog`/`Toast`).

### Kommandozeile

* Werte werden mit `=` angehängt, in der `/`-Form auch mit `:`.
* Ein Argument `/xyz` gilt nur als Parameter, wenn danach kein weiteres `\` oder `/` folgt (`/pfad/datei.log` bleibt eine Datei).
* Meldungen zur Kommandozeile (unbekannte Parameter, ungültige Angaben) erscheinen gesammelt in einer Meldung.
* `--fast-open` darf mehrfach vorkommen. Gruppen und Dateiargumente werden gemeinsam in der Reihenfolge der Kommandozeile abgearbeitet (gemeinsame Dubletten-Erkennung). Gruppennamen ohne Groß-/Kleinschreibung.
* Unbekannte oder deaktivierte Gruppen: nur Logausgabe (Warnung), kein Dialog.

### Wildcards

* **Zeichenklassen:** Die gemeinsame Glob-Implementierung gilt auch für die Namensmuster der Konfigurationssätze. Bestehende Muster werden nicht umgeschrieben; ein wörtliches `[` schreibt man als `[[]`. Eine nicht geschlossene Klasse (`[abc`) ist ein Syntaxfehler.
* **Versteckte Dateien:** Als versteckt gelten Dateien und Ordner mit dem Attribut Hidden oder System sowie Namen, die mit `.` beginnen. Sie werden nur einbezogen, wenn der zugehörige Musterbestandteil wörtlich ist (ohne Wildcard) oder selbst mit `.` beginnt. Das gilt auch für Ordner, die `**` durchläuft.
* **Dauer der Suche:** Wartecursor sofort, nach etwa 1 s ein Fortschrittsdialog mit Zähler und „Abbrechen".
* **Öffnen-Dialog und Drag & Drop** liefern praktisch nie Wildcards; die Pfade laufen trotzdem durch dieselbe Verarbeitung.
* **Konfigurationsoptionen** (Registry `HKCU\Software\Aargenveldt\AVTail\Open`): `AskForDuplicates` (REG_DWORD, Standard 0), `ConfirmThreshold` (REG_DWORD, Standard 50).
* **Hinweis bei Mustern ohne Treffer:** als Toast (siehe unten), zusätzlich als Warnung im Log.

### Toast

* Eigenes kleines Popup-Fenster unten rechts im Hauptfenster; nimmt nie den Fokus.
* Blendet sich nach etwa 6 s aus; steht still, solange die Maus darauf zeigt; ein Klick schließt ihn.
* Es gibt immer nur einen Toast; ein neuer Hinweis ersetzt den alten.
* Bei vielen Einträgen werden die ersten 5 gezeigt, dann „… und n weitere".
* Keine Windows-Benachrichtigungen (WinRT): sie brauchen eine AppUserModelID und laufen nicht unter Windows 7.

### Makros

* `Param` wird nach der Grammatik des jeweiligen Makros gelesen (der TimeSpan von TIMESTAMP enthält also Doppelpunkte). `Format` ist der Rest bis zum ersten `}` ohne vorangestelltes `\`. Leerer Param ist erlaubt: `{x:DATE::yyyyMMdd}`.
* Makronamen ohne Groß-/Kleinschreibung. Unbekannte Makros und nicht unterstützte Formatangaben (z.B. `ddd`, `yyy` bei DATE) sind Syntaxfehler mit Position.
* Standardformate: DATE `yyyy-MM-dd`, TIMESTAMP/TIMESTAMPUTC `yyyyMMdd-HHmmss`.
* TIMESTAMP-Formate: Teilmenge der benutzerdefinierten .NET-Formate, Invariant Culture (englische Namen; `:` und `/` werden wörtlich ausgegeben).
* Im Regex-Modus wird der expandierte Wert escaped, im Glob-Modus wird ein `[` aus dem Wert zu `[[]`.

### Fast Open

* Eine Gruppe hat zusätzlich einen optionalen **Basisordner** (Makros und Umgebungsvariablen erlaubt). Relative Einträge beziehen sich auf ihn; leer = aktuelles Verzeichnis beim Programmstart.
* **Regex-Einträge** haben ein eigenes Feld „Ordner" (Makros und Umgebungsvariablen erlaubt, keine Wildcards) und eine Checkbox „Unterordner einbeziehen". Der Regex wird unverankert gegen den Pfad relativ zum Ordner geprüft (ohne Unterordner also gegen den Dateinamen).
* Die Reihenfolge der Einträge ist änderbar (Auf/Ab) und bestimmt die Reihenfolge der Tabs.
* Fehlende Dateien und Muster ohne Treffer: gemeinsamer Hinweis als Toast. Die Grenze für die Rückfrage gilt pro Aktivierung.
* Button „Preview" im Dialog: zeigt das expandierte Muster und die aktuell gefundenen Dateien.
* **Menü:** Das Untermenü „Fast Open" erscheint nur bei aktiven Gruppen. Der Verwaltungsdialog („Fast Open Groups…") steht immer im File-Menü. Tooltips im Untermenü werden selbst gezeichnet (Win32-Menüs haben keine).



## Überarbeitungen

### Makrohilfe im Bearbeitungsdialog

Im "Fast Open" Bearbeitungsdialog eine Hilfsfunktion für Makros ergänzen:

* Eine ausklappbare Listbox (Combobox) listet alle verfügbaren Makros auf.
* Ein Button rechts daneben fügt das ausgewählte Makro an der aktuellen Cursorposition in der Eingabezeile ein. 
* Ein Tooltip zeigt Informationen zum Makro:
  * Die möglichen Parameterangaben zum Makro
  * Beispiele zu den Parametern
  * bei Formatangaben eine kurze Zusammenfassung der möglichen Formatelemente
  * direkt rechts neben der Combobox (also zwischen Combobox und Button) wird ein Info Button (Symbol: "i" in einem Kreis) angzeigt. Dessen Tooltip zeigt dieselbe Information wie der Tooltip auf der Combobox (also spezifisch für den ausgewählten Makroeintrag) - und bei Betätigung öffnet sich ein einfacher, nicht modaler Dialog (stets im Vordergrund zum AVtail Hauptfenster), der dieselben Informationen wie im Tooltip in einer mehrzeiligen Textbox anzeigt.

Umgesetzt 2026-11-28 (Details und Festlegungen: `docs/Decisions.md` §44 „Makrohilfe im Fast-Open-Dialog“): Insert fügt in das zuletzt benutzte Makrofeld (Pattern, Folder, Base folder) ein; die Beispiele erscheinen mit ihrem aktuellen Wert; das Infofenster gehört dem Fast-Open-Dialog (bleibt vor ihm und dem Hauptfenster und schließt mit ihm).
