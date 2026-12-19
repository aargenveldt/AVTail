#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "FileWindow.h"
#include "FilterResultStore.h"

namespace avtail {

// Liest den Rohtext einzelner Trefferzeilen der Zeilen-Filterung anhand von
// FilterResultEntry::fileOffset/lineLength aus der Quelldatei ([11] "Anzeige",
// docs/Decisions.md #23). Reine I/O-Logik ohne Thread/HWND, per Smoke-Test
// testbar.
//
// Optimierung aus [11]: "Direkt aufeinander folgende Zeilen in der
// Ergebnismenge in einem Vorgang einlesen" - aufeinanderfolgende Treffer,
// zwischen denen hoechstens kMaxGapBytes nicht benoetigte Bytes liegen
// (typisch: nur der Zeilenterminator, oder ein paar nicht getroffene
// Zeilen), werden zu einem einzigen Lesevorgang zusammengefasst, solange der
// Block kMaxRunBytes nicht ueberschreitet.
//
// Eigenes FileWindow (eigenes Handle, nie mit Follow-/Display-/CF-Fenster
// geteilt) - oeffnet die Datei wie alle anderen mit FILE_SHARE_READ|WRITE|
// DELETE, behindert also keinen Schreiber ([00] Praemissen). Nicht
// thread-sicher (wie FileWindow).
class FilterLineReader {
public:
    static constexpr std::size_t kMaxGapBytes = 4096;
    static constexpr std::size_t kMaxRunBytes = std::size_t{1} << 20;  // 1 MiB

    explicit FilterLineReader(std::wstring path);

    // Rohbytes je Treffer, in derselben Reihenfolge wie `hits` (die nach
    // fileOffset aufsteigend sortiert sein muessen - wie jede Ergebnisliste).
    // Marker-Eintraege (FilterResultEntry::IsMarker()) liefern einen leeren Eintrag.
    // Laesst sich eine Zeile nicht (vollstaendig) lesen - Datei inzwischen
    // kuerzer, gerade nicht zugreifbar -, ist ihr Eintrag leer bzw. gekuerzt
    // und `incomplete` wird gesetzt; kein Abbruch.
    // [24] Phase 4: mit tailBytes > 0 zusaetzlich bis zu so viele Bytes
    // hinter jeder Zeile (fuer DetectLineEnd()) in `tails`; dann werden auch
    // leere Zeilen gelesen.
    struct Result {
        std::vector<std::vector<std::byte>> lines;
        std::vector<std::vector<std::byte>> tails;
        bool incomplete = false;
        std::size_t readCalls = 0;  // Diagnose/Tests: Anzahl tatsaechlicher Lesevorgaenge.
    };
    Result Read(const std::vector<FilterResultEntry>& hits, std::size_t tailBytes = 0);

private:
    bool EnsureOpen();

    std::wstring path_;
    FileWindow window_;
};

}  // namespace avtail
