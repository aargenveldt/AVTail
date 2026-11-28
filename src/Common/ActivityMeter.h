#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

namespace avtail {

// Aktivitaetsanzeige eines Tab-Reiters ([12] GUI, Phase 1, "Anzeige in
// Tabs"; docs/Decisions.md #24) - nur die Logik, gezeichnet wird in
// MainWindow. Zeiten werden vom Aufrufer uebergeben (Millisekunden eines
// monotonen Zaehlers, z.B. GetTickCount64()), damit sich das Verhalten
// ohne echte Wartezeiten testen laesst.
//
// Gezaehlt werden neu angehaengte Zeilen. Der Durchsatz ist der
// Durchschnitt ueber die letzten `windowMs` (3 s) und bestimmt, wie viele
// der fuenf Balken leuchten:
//   blau  <= 10 Zeilen/s   -> 1 Balken
//   gruen <= 20 Zeilen/s   -> 2
//   gelb  <= 50 Zeilen/s   -> 3
//   orange<= 100 Zeilen/s  -> 4
//   rot   >  100 Zeilen/s  -> 5
// Ohne Zeilen im Fenster leuchtet keiner. Gab es laenger als `idleMs`
// (10 s) gar keine Aenderung an der Datei, ist die Anzeige grau (Idle).
//
// Festlegungen aus der [12]-Rueckfrage 10:
// - Ein Overload (die Datei waechst schneller, als gelesen wird) zaehlt fuer
//   die Dauer des Fensters direkt als rot.
// - Rotation und Truncate zaehlen als Aenderung (gegen Idle), aber nicht
//   als Zeilen.
// - Das erste Laden einer Datei ist keine Aenderung - ein frisch geoeffneter
//   Tab startet grau.
//
// Speicher: je OnLines()-Aufruf ein Eintrag, aelter als `windowMs`
// werdende Eintraege werden verworfen - begrenzt durch die Ereignisrate
// (FileWatchHandler pollt alle 100 ms), nicht durch die Zeilenzahl.
class ActivityMeter {
public:
    struct Config {
        // Obergrenzen (Zeilen/s) fuer 1..4 leuchtende Balken; darueber 5.
        // Konfigurationskandidaten (docs/ToDo.md).
        double thresholds[4] = {10.0, 20.0, 50.0, 100.0};
        std::int64_t windowMs = 3000;
        std::int64_t idleMs = 10000;
    };

    static constexpr int kBars = 5;
    // Rueckgabe von LitBars(), wenn die Anzeige grau ist.
    static constexpr int kIdle = -1;

    ActivityMeter() = default;
    explicit ActivityMeter(const Config& config) : config_(config) {}
    // Neue Grenzwerte/Zeitfenster ([14] Advanced) - die Messwerte bleiben.
    void SetConfig(const Config& config) { config_ = config; }

    void OnLinesAppended(std::int64_t nowMs, std::size_t lines);
    void OnChange(std::int64_t nowMs);
    void OnOverload(std::int64_t nowMs);

    // kIdle, oder 0..kBars leuchtende Balken (von unten/blau gezaehlt).
    int LitBars(std::int64_t nowMs);
    bool IsIdle(std::int64_t nowMs) const;

private:
    void Prune(std::int64_t nowMs);

    Config config_;
    std::deque<std::pair<std::int64_t, std::size_t>> samples_;  // (Zeitpunkt, Zeilen)
    std::int64_t windowLines_ = 0;
    bool changed_ = false;
    std::int64_t lastChangeMs_ = 0;
    bool overloaded_ = false;
    std::int64_t lastOverloadMs_ = 0;
};

}  // namespace avtail
