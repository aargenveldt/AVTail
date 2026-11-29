#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

#include "FileWindow.h"
#include "TextDecoder.h"

namespace avtail {

// Liest Zeilen direkt aus der Datei ([12] GUI (in Phasen).md, Phase 7;
// docs/Decisions.md #31) - unabhaengig von den Anzeigepuffern, fuer
// - "Copy": markierte Zeilen, die ausserhalb des geladenen Ausschnitts
//   liegen, und
// - "Goto Line": N Zeilen vor oder zurueck zaehlen, ohne den Anzeigepuffer
//   schrittweise nachzuladen (Rueckfrage 6).
// Mit demselben Dekodierer wie die Anzeige (DecoderConfig der Datei), also
// mit denselben Zeilengrenzen und gemaess der aktuellen Kodierung.
//
// Eigenes FileWindow (eigenes Handle, FILE_SHARE_READ|WRITE|DELETE wie alle
// anderen - behindert keinen Schreiber). Blockweise gelesen. Nicht
// thread-sicher; ein Objekt je Aufgabe/Thread. Reine I/O-Logik ohne HWND,
// per Smoke-Test testbar.
class FileLineScanner {
public:
    enum class Status {
        Ok,
        Cancelled,
        Failed,  // Datei nicht lesbar.
    };

    // `blockBytes`: siehe kBlockBytes (kleiner nur fuer Tests).
    // `maxLineBytes`: Zerteilung ueberlanger Zeilen wie im Follow-Decoder
    // (FileViewManager::MaxLineBytes()) - damit Zeilen gleich gezaehlt werden
    // wie bei der Filterung ([16] Zeilennummer).
    FileLineScanner(std::wstring path, DecoderConfig config, std::size_t blockBytes = kBlockBytes,
                    std::size_t maxLineBytes = kDefaultMaxLineBytes);

    // Ruft `visit` fuer jede Zeile ab dem Zeilenanfang `lineStart` in
    // Dateireihenfolge auf, bis `visit` false liefert oder das Dateiende
    // erreicht ist. Die letzte, noch nicht abgeschlossene Zeile der Datei
    // kommt zuletzt, mit TextLine::isLeftover. `cancel` (optional) wird je
    // Block geprueft.
    Status ForEachLine(std::int64_t lineStart, const std::function<bool(TextLine& line)>& visit,
                       const std::atomic<bool>* cancel = nullptr);

    // Anfang der Zeile `delta` Zeilen nach (delta > 0) bzw. vor (delta < 0)
    // der Zeile, die bei `lineStart` beginnt - an der ersten bzw. letzten
    // Zeile der Datei begrenzt ([12]: "maximal bis zur letzten bzw. ersten
    // Zeile"). Die noch nicht abgeschlossene letzte Zeile zaehlt mit.
    Status SeekLines(std::int64_t lineStart, std::int64_t delta, std::int64_t& result,
                     const std::atomic<bool>* cancel = nullptr);

    // Blockgroesse beim Lesen; rueckwaerts waechst sie, solange in einem
    // Block keine Zeilengrenze liegt (sehr lange Zeilen).
    static constexpr std::size_t kBlockBytes = std::size_t{1} << 20;  // 1 MiB.

private:
    bool EnsureOpen();
    Status SeekBackward(std::int64_t lineStart, std::int64_t count, std::int64_t& result,
                        const std::atomic<bool>* cancel);

    std::wstring path_;
    DecoderConfig config_;
    std::size_t blockBytes_;
    std::size_t maxLineBytes_;
    FileWindow window_;
};

}  // namespace avtail
