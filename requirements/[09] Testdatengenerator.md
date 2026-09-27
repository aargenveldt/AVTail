# AVTail - Testdatengenerator

Dieses Dokument beschreibt die Anforderungen an den Testdatengenerator - ein eigenständiges Kommandozeilenwerkzeug zur Erzeugung und Erweiterung von Testdateien für die manuelle und automatisierte Prüfung von AVTail. Es setzt [00] Prämissen.md voraus, soweit es um Kodierungs- und Dateigrößen-Aspekte geht; es ist kein Bestandteil der ausgelieferten AVTail-Anwendung, sondern ein begleitendes Entwicklungswerkzeug.

## Zweck

* Der Testdatengenerator soll Textdateien erzeugen bzw. erweitern können, mit denen sich für AVTail relevante Szenarien gezielt nachstellen lassen: Dateiwachstum, Rotation, unterschiedliche Kodierungen, unterschiedliche Zeilenlängen und -inhalte.

## Grundfunktion

* Erzeugung einer Textdatei mit einer konfigurierbaren Anzahl von Zeilen bzw. bis zu einer konfigurierbaren Zielgröße, deren Inhalt nach einem vorgegebenen Muster gebildet wird.
* Anschließend fortlaufendes Anhängen weiterer Zeilen an eine bestehende Datei, um ein wachsendes Log zu simulieren.

## Mustersprache

* Das Zeilenmuster kann Platzhalter enthalten für: Zeilennummer (mit konfigurierbarem Startwert und Fortsetzungsverhalten beim Anhängen), Datum/Uhrzeit sowie Zeitstempel (jeweils lokal oder UTC), Thread-Kennung, Log-Level (mit gewichteter Zufallsauswahl zwischen mehreren Leveln) sowie Fülltext variabler, konfigurierbarer Länge.

## Steuerung

* Alle Optionen sind über Kommandozeilenparameter mit Kurz- und Langform steuerbar.
* Zusätzlich können Parameter über eine Kommandodatei vorgegeben werden, deren eigene Zeichenkodierung erkannt bzw. angegeben werden kann; direkt auf der Kommandozeile übergebene Werte überschreiben die Werte aus einer solchen Datei.

## Kodierung der erzeugten Datei

* Die Zeichenkodierung der erzeugten Datei ist konfigurierbar (u.a. UTF-8, UTF-16 und UTF-32 je mit wählbarer Bytereihenfolge, sowie Codepage-basierte Kodierungen), mit optionaler Bytereihenfolgemarke (BOM). Ohne explizite Angabe wird die Kodierung des Systems verwendet.
* Der Zeilenumbruch der erzeugten Datei ist ebenfalls konfigurierbar.

## Verhalten bei vorhandener Zieldatei

* Existiert die Zieldatei bereits, wird vor dem Überschreiben nachgefragt, sofern nicht ausdrücklich das Überschreiben ohne Rückfrage angefordert wurde.

## Kommandozeilenparameter

Jeder Parameter ist in Kurzform (`-x`) und Langform (`--xxxx`) verfügbar, alternativ auch mit `/x`; ein Wert folgt getrennt durch Leerzeichen oder `=` und darf optional in Anführungszeichen stehen. Das erste, nicht mit `-`/`--`/`/` beginnende Argument ist immer der Pfad der Zieldatei.

* **`<Pfad>`** (Pflichtangabe, erstes Argument)
  Pfad der Zieldatei. Existiert sie nicht, wird sie neu erzeugt; existiert sie bereits, wechselt das Werkzeug ohne weitere Angabe direkt in den Anhänge-Modus (siehe `-a`/`--append`), es sei denn, `-o`/`--overwrite` ist gesetzt.
* **`-p`, `--pattern <Muster>`**
  Muster zur Erzeugung jeder Zeile, bestehend aus Literaltext und Platzhaltern in geschweiften Klammern (siehe "Mustersprache"). Standard: `{timestamp} - {llevel} [{thread:5}] - {text:20-200}`.
* **`-o`, `--overwrite`**
  Bei bereits vorhandener Zieldatei wird nach Bestätigung gefragt und die Datei bei Zustimmung gelöscht und neu erzeugt. Standard: eine vorhandene Datei wird nie überschrieben.
* **`-f`, `--force`**
  Nur zusammen mit `-o`/`--overwrite` wirksam: überspringt die Bestätigungsrückfrage, als sei sie positiv beantwortet worden.
* **`-s`, `--size <Bytes>`**
  Zielgröße einer neu erzeugten Datei, in Bytes oder mit Einheiten-Suffix (KB/MB/GB als Vielfache von 1024). Die tatsächliche Größe kann diesen Wert geringfügig überschreiten. Der Wert `0` erzeugt eine leere Datei. Standard: 1,0 MB.
* **`-a`, `--append`**
  Nach dem Erzeugen (bzw. bei bereits vorhandener Datei) wird fortlaufend jeweils eine neu generierte Zeile angehängt, mit Wartezeit gemäß `-c`/`--cycletime` dazwischen. Ohne diesen Schalter endet das Programm nach dem Erzeugen bzw. bei einer bereits vorhandenen, nicht überschriebenen Datei ohne weitere Änderung. Ein Tastendruck beendet den Anhänge-Vorgang jederzeit.
* **`-c`, `--cycletime <Zeit>[,<Zeit>]`**
  Wartezeit zwischen angehängten Zeilen. Ein einzelner Wert wird für jeden Zyklus verwendet; zwei durch Komma getrennte Werte (Minimum, Maximum) wählen je Zyklus eine zufällige Wartezeit aus diesem Bereich. Standard: 1,0 s.
* **`-l`, `--lineend <LF|CR|CRLF>`**
  Zeilenumbruch der erzeugten/angehängten Zeilen. Standard: CRLF.
* **`-e`, `--encoding <Name>[+bom]`**
  Zeichenkodierung der Zieldatei (UTF8, UTF16/UTF16BE, UTF32/UTF32BE oder eine numerische Codepage). Der Zusatz `+bom` (nur bei einer UTF-Kodierung zulässig) schreibt bei Neuerzeugung eine Bytereihenfolgemarke; beim Anhängen an eine bestehende Datei wird nie eine BOM geschrieben. Die tatsächlich verwendete Kodierung wird auf der Konsole ausgegeben. Standard: die aktuelle Standard-Codepage des Systems, ersatzweise Windows-1252.
* **`-i`, `--initallinenumber <n>`**
  Startwert für den `{line}`-Platzhalter (auch negativ möglich). Steuert wahlweise die Nummerierung bei der Erzeugung und/oder beim Anhängen, abhängig davon, ob das Muster selbst bereits einen Startwert für `{line}` festlegt (siehe Mustersprache). Standard: 1.
* **`-h`, `-?`, `--help`**
  Zeigt die Hilfe an und beendet das Programm.
* **`@<Pfad>[,<Kodierung>]`, `-@<Pfad>[,<Kodierung>]`, `/@<Pfad>[,<Kodierung>]`**
  Liest weitere Parameter aus einer Kommandodatei (ein Parameter pro Zeile, `//` leitet einen Zeilenkommentar ein). Die erste, nicht kommentierte Zeile der Datei darf ein bloßer Pfad ohne Parameter-Präfix sein und gilt dann als Zieldatei. Kann an beliebiger Position stehen, auch mehrfach kombinierbar mit direkten Kommandozeilenparametern, die stets Vorrang haben. Eine optionale, dem Pfad nachgestellte Kodierungsangabe (gleiche Werte wie bei `-e`/`--encoding`, ohne `+bom`) bestimmt die Kodierung der Kommandodatei selbst; eine in der Datei gefundene BOM hat dabei stets Vorrang. Standard ohne BOM: UTF-8.

## Bezug zu weiteren Dokumenten

Der Testdatengenerator ist ein unabhängiges Werkzeug ohne funktionale Abhängigkeit von den übrigen AVTail-Komponenten; er dient deren Prüfung, insbesondere von [02] Datei-Zugriff und Änderungsüberwachung.md und [03] Text-Dekodierung.md.
