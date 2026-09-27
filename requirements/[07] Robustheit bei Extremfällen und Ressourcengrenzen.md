# AVTail - Robustheit bei Extremfällen und Ressourcengrenzen

Dieses Dokument beschreibt Anforderungen, die sicherstellen, dass AVTail auch bei ungewöhnlichen Eingabedaten (z.B. extrem lange oder nie terminierte Zeilen) nicht unbegrenzt Ressourcen verbraucht oder in einen funktionsunfähigen Zustand gerät. Es setzt [00] Prämissen.md voraus (insbesondere die Vorgabe, dass der Speicherverbrauch nicht unbegrenzt akkumulieren darf) und ergänzt [04] FileView-Managementebene.md sowie [06] Manuelle Navigation und dateigrößenorientierter Rollbalken.md um Grenzfallverhalten.

## Verfolgungsmodus - Obergrenze je Zeile

* Eine einzelne, noch nicht terminierte Zeile darf im Verfolgungsstrom (Automatikmodus) nicht unbegrenzt wachsen.
* Überschreitet eine solche Zeile eine konfigurierbare Obergrenze (Standard: 8 MiB), wird sie in Blöcke dieser Größe zerteilt und als gekürzt gekennzeichnet weitergegeben, statt den internen Puffer weiter wachsen zu lassen. Der Speicherverbrauch bleibt dadurch auch bei einer Datei, die aus einer einzigen, endlos wachsenden Zeile besteht, konstant.

## Manueller Modus - Abbruch bei aussichtslosem Nachladen

* Führt wiederholtes Nachladen während der manuellen Navigation (siehe [06]) mehrfach in Folge zu keinem verwertbaren Ergebnis - etwa weil eine einzelne Zeile größer ist als das gesamte Anzeigefenster -, wird nach einer konfigurierbaren Anzahl erfolgloser Versuche (Standard: 5) das automatische Nachladen eingestellt.
* Das automatische Nachladen wird erst wieder aufgenommen, sobald der Nutzer aktiv eine neue Zielposition ansteuert. Dieses Verhalten verhindert ein endloses, ergebnisloses Wandern der Anzeige in Richtung Dateianfang.

## Status und Diagnose

* Beide oben genannten Grenzfälle sollen als abrufbarer Zustand zur Verfügung stehen und sich über ein Ereignis bei Änderung erkennen lassen:
  * ob die aktuell verfolgte Zeile gekürzt wird, sowie die bisher größte beobachtete Zeilenlänge;
  * ob das automatische Nachladen im manuellen Modus derzeit eingestellt ist.
* Diese Zustände sind dafür vorgesehen, künftig in einer Statuszeile o.ä. sichtbar angezeigt zu werden. Eine solche sichtbare Anzeige selbst ist nicht Gegenstand dieses Dokuments.

## Erwarteter Speicherbedarf

* Als grobe Zielgrößenordnung gilt: ca. 10 MB Prozessspeicher im Automatikmodus, zusätzlich ca. 16-20 MB bei aktiver manueller Navigation (abhängig von Fenstergrößen und Bildschirmauflösung) - jeweils unabhängig von der tatsächlichen Größe der überwachten Datei.
* Der Hauptunterschied zwischen den beiden Werten ergibt sich daraus, dass der Verfolgungspuffer auch während aktiver manueller Navigation im Hintergrund weitergeführt wird, damit die Rückkehr in den Automatikmodus ohne Verzögerung möglich ist (siehe [06]).

## Bezug zu weiteren Dokumenten

Dieses Dokument ergänzt [04] FileView-Managementebene.md und [06] Manuelle Navigation und dateigrößenorientierter Rollbalken.md um Verhalten in Extremfällen; die grundsätzliche Ressourcenvorgabe stammt aus [00] Prämissen.md.
