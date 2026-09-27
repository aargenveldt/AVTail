# AVTail - FileView-Managementebene

Dieses Dokument beschreibt die Management-Ebene, die die Änderungsüberwachung ([02] Datei-Zugriff und Änderungsüberwachung.md) mit der Text-Dekodierung ([03] Text-Dekodierung.md) zu einer für Clients (insbesondere die Anzeige) nutzbaren Infrastruktur verbindet. Es setzt [00] Prämissen.md voraus.

## Zweck

* Die FileView-Managementebene ist die Schnittstelle, über die ein Client (typischerweise die Textanzeige) Rohbytes einer überwachten Datei bereits als Textzeilen erhält - ohne selbst mit Datei-Handles, Hintergrund-Threads oder Kodierungsdetails umgehen zu müssen.
* Such- und Filteroperationen (siehe [01] AVTail - Beschreibung.md) sind bewusst nicht Teil dieser Ebene, sondern künftige, eigenständige Konsumenten derselben Bausteine.

## Ereignismodell

* Ein Client wird über neu erkannte Zeilen inkrementell informiert: Ein Ereignis enthält ausschließlich die seit dem letzten Ereignis neu hinzugekommenen Zeilen, keine gehaltene Gesamthistorie. Ein Client, der eine Historie (Scrollback) benötigt, führt sie selbst fort.
* Zustandsänderungen aus [02] werden wie folgt auf Zeilenereignisse abgebildet:
  * **Erstmaliges Laden, Rotation, Verkürzung an Ort und Stelle:** der komplette aktuelle Verfolgungsbereich wird vollständig neu dekodiert und geliefert - für die Anzeige nicht unterscheidbar von einer frisch geöffneten Datei.
  * **Anhängen:** nur die tatsächlich neuen Zeilen werden geliefert.
  * **Keine Änderung:** das Ereignis feuert weiterhin regelmäßig (Lebenszeichen), jedoch ohne neue Zeilen.
* Die aktuell noch nicht abgeschlossene, weiter wachsende letzte Zeile (siehe [03]) wird bei jedem Ereignis zusätzlich, aber getrennt von den bereits vollständigen neuen Zeilen mitgeliefert.

## Manuelles Anzeigefenster

* Ein Client kann unabhängig vom Verfolgungsstrom ein Anzeigefenster um eine beliebige Dateiposition anfordern und dessen aktuell geladenen, dekodierten Inhalt abrufen.
* Diese Anforderung ist von der laufenden Verfolgung der Datei völlig unabhängig - beide können gleichzeitig aktiv sein, ohne sich gegenseitig zu beeinflussen (siehe [02]).

## Kodierungssteuerung

* Über diese Ebene kann ein Client die in [03] Text-Dekodierung.md beschriebene Kodierungsumschaltung (feste Kodierung setzen bzw. auf automatische Erkennung zurückschalten) auslösen.

## Callback-Verhalten

* Sämtliche Ereignisse, die ein Client über eine FileView-Instanz erhält, erreichen ihn über denselben Ausführungskontext (z.B. einen einzelnen Hintergrund-Thread) - ein Client muss nie mit mehreren unterschiedlichen Kontexten für denselben Ereignisstrom umgehen. Die Übergabe an einen GUI-Thread ist Sache des Clients selbst.

## Wiederverwendbarkeit

* Die zugrunde liegende Rohbytes-zu-Text-Logik ([03]) ist so gehalten, dass sie später auch von einem unabhängigen, sequenziellen Gesamtdatei-Durchlauf (für die künftige Such-/Filterfunktion, siehe [01] AVTail - Beschreibung.md) genutzt werden kann, ohne ein zweites Mal gebaut werden zu müssen.

## Bezug zu weiteren Dokumenten

Diese Ebene ist die Datenquelle für die Textanzeige ([05] Textanzeige-Steuerelement.md) sowie für die manuelle Navigation ([06] Manuelle Navigation und dateigrößenorientierter Rollbalken.md). Sie baut auf [02] Datei-Zugriff und Änderungsüberwachung.md und [03] Text-Dekodierung.md auf.
