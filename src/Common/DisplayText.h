#pragma once

#include <cstdint>
#include <string>

namespace avtail {

// Reine Text-Formatierungsfunktionen fuer die GUI ([12] GUI (in Phasen).md,
// Phase 1) - ohne Win32-Fensterbezug, damit sie in AVTailSmokeTests
// geprueft werden koennen (siehe RunDisplayTextSmokeTest()).

// Dateigroesse fuer Titelzeile u.a.: unter 1 KiB in Bytes ("512 B"), sonst
// in der groessten passenden Einheit KiB/MiB/GiB mit genau einer
// Nachkommastelle und Punkt als Dezimaltrenner ("80.3 MiB"). GiB ist die
// groesste Einheit ([12]) - groessere Dateien werden als z.B. "2048.0 GiB"
// angezeigt. Rundet ein Wert auf 1024.0 der aktuellen Einheit, wird die
// naechste genommen ("1.0 MiB" statt "1024.0 KiB"). Negative Werte (sollte
// es nicht geben) werden als 0 behandelt.
std::wstring FormatFileSize(std::int64_t bytes);

// Der Dateiname-Anteil eines Pfads (alles nach dem letzten '\' oder '/');
// der ganze String, wenn er keinen Trenner enthaelt.
std::wstring FileNameOf(const std::wstring& path);

// Der Verzeichnisanteil eines Pfads ohne abschliessenden Trenner
// ("C:\logs\app.log" -> "C:\logs") - ausser beim Laufwerks-Stamm, der seinen
// Trenner behaelt ("C:\app.log" -> "C:\"). Leer, wenn der Pfad keinen
// Trenner enthaelt.
std::wstring FolderOf(const std::wstring& path);

// Tab-Reiter ([12] "Anzeige in Tabs"): ein Dateiname laenger als
// `maxChars` (mindestens 20 - kleinere Werte werden auf 20 angehoben) wird
// auf genau `maxChars` Zeichen gekuerzt: Anfang des Namens + "..." + die
// letzten 10 Zeichen vor der Extension + Extension, z.B. bei 30:
// "averyveryl...0251025_01.log". Ist die Extension so lang, dass dafuer kein
// Platz bleibt, wird einfach hinten abgeschnitten ("...").
std::wstring AbbreviateFileName(const std::wstring& name, int maxChars);

// "Open Recent Files" ([12]): ein Pfad laenger als `maxChars` wird in der
// Mitte gekuerzt. Erhalten bleiben
// - der Anfang: die Laufwerksangabe ("C:\") bzw. bei anderen Pfaden (UNC
//   "\\host\...") die ersten fuenf Zeichen,
// - der Dateiname vollstaendig, sofern das in `maxChars` passt - sonst als
//   "erste 10 Zeichen...10 Zeichen vor der Extension.ext" (dann taucht
//   "..." ggf. zweimal auf),
// - vom Verzeichnisanteil so viele ganze Verzeichnisse von hinten, wie noch
//   Platz ist ("C:\...\logs\app.log").
// Das Ergebnis kann laenger als `maxChars` bleiben, wenn schon Anfang +
// gekuerzter Dateiname nicht hineinpassen.
std::wstring AbbreviatePath(const std::wstring& path, int maxChars);

}  // namespace avtail
