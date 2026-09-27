# AVTail - Text-Dekodierung

Dieses Dokument beschreibt, wie die von [02] Datei-Zugriff und Änderungsüberwachung.md gelieferten Rohbytes in anzeigbaren Text überführt werden. Es setzt [00] Prämissen.md voraus.

## Kodierungserkennung

* Die Kodierung einer überwachten Datei wird standardmäßig automatisch erkannt:
  * Zunächst wird am tatsächlichen Dateianfang nach einer Bytereihenfolgemarke (BOM) gesucht. Erkannt werden UTF-8, UTF-16 (Little/Big Endian) und UTF-32 (Little/Big Endian).
  * Wird keine BOM gefunden, wird geprüft, ob der Dateianfang durchgängig als gültiges UTF-8 interpretierbar ist; ist das der Fall, gilt UTF-8, andernfalls eine konfigurierbare Rückfallkodierung (Standard: die codepage-basierte "Ansi"-Kodierung des Systems).
* Alternativ kann eine feste Kodierung vorgegeben werden; in diesem Fall unterbleibt jede Erkennung.
* Unterstützt werden UTF-8, UTF-16 (LE/BE), UTF-32 (LE/BE) sowie Ansi/Codepage-basierte Kodierungen (inklusive der System-Codepage als Vorgabe).

## Verhalten bei Rotation und Verkürzung

* Wird die überwachte Datei rotiert oder an Ort und Stelle verkürzt (siehe [02]), wird die Kodierungserkennung erneut durchgeführt - eine neue Datei kann eine andere Kodierung haben als die vorherige.
* Wird dabei erneut eine BOM gefunden, gilt ab sofort die neu erkannte Kodierung. Wird keine BOM gefunden, bleibt die zuvor erkannte Kodierung unverändert bestehen; die inhaltsbasierte Heuristik wird nur beim allerersten Öffnen der Überwachung angewendet, nicht erneut bei jeder Rotation.

## Laufzeit-Umschaltung durch den Nutzer

* Der Nutzer kann jederzeit eine feste Kodierung vorgeben (auch bindend für künftige Rotationen) oder zur automatischen Erkennung zurückschalten.
* Eine solche Umschaltung führt zu einer sofortigen Neudekodierung des aktuell verfolgten Dateibereichs unter der neuen Kodierung - für die Anzeige ist das Ergebnis nicht von einer frisch geöffneten Datei zu unterscheiden.

## Zeilenende-Erkennung

* Der Zeilenende-Modus ist konfigurierbar: nur LF, nur CR, oder "Automatik" (CR und LF lösen unabhängig voneinander ein Zeilenende aus).
* Unabhängig vom gewählten Modus wird ein CR unmittelbar vor einem auslösenden LF nie als sichtbares Zeichen im Zeileninhalt dargestellt (klassisches Windows-Zeilenende).
* Im Automatik-Modus gilt ein CRLF-Paar als ein einziges Zeilenende - es entsteht dabei weder ein übrig bleibendes CR-Zeichen noch eine zusätzliche leere Zeile.

## Umgang mit fehlerhaften Bytefolgen

* Eine fehlerhafte bzw. ungültige Bytefolge führt nie zum Abbruch der Verarbeitung. Je fehlerhafter Einheit (ungültiges Byte, unpaariges Surrogat, ungültiger Codepoint - je nach Kodierung) wird genau ein Ersatzzeichen angezeigt; der übrige Zeileninhalt bleibt erhalten.

## Zwei Betriebsarten

* **Fortlaufende Dekodierung** eines wachsenden Datenstroms (Verfolgungsmodus): Bereits vollständige Zeilen werden geliefert; der noch nicht abgeschlossene Rest am Ende (die aktuell weiter wachsende letzte Zeile) wird als solcher gekennzeichnet mitgeliefert, damit der Nutzer auch unvollständig bereits sehen kann, was gerade geschrieben wird.
* **Dekodierung eines einzelnen, abgeschlossenen Fensters** (manueller Modus): Sowohl ein möglicherweise unvollständiges führendes Zeilenfragment am Fensteranfang (außer am echten Dateianfang) als auch ein nicht abgeschlossener Rest am Fensterende werden verworfen - ein einzelnes Fenster hat keine Fortsetzung, die diese Ränder je vervollständigen könnte, es wird daher nur der gesicherte, vollständige Teil dazwischen angezeigt.

## Zeichenrepräsentation

* Für die Anzeige liegt dekodierter Text unabhängig von der Quellkodierung einheitlich als Unicode-Text vor.

## Bezug zu weiteren Dokumenten

Dieser Baustein setzt auf den Rohbytes aus [02] Datei-Zugriff und Änderungsüberwachung.md auf und wird von der FileView-Managementebene ([04] FileView-Managementebene.md) verwendet. Die Zuordnung von Fundstellen zu Zeichenpositionen für Highlighting/Suche (siehe [xx] AVTail - Text Highlighting.md) baut auf dieser Dekodierung auf, ist aber nicht Gegenstand dieses Dokuments.
