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

}  // namespace avtail
