#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "FilterResultStore.h"
#include "TextViewBase.h"

namespace avtail {

// Anzeige der Ergebnisliste der Zeilen-Filterung ([11] AVTail - Zeilen
// Filterung.md, Abschnitt "Anzeige"; docs/Decisions.md #23). Erbt Rendering,
// Highlighting, Fonts und Eingabe von TextViewBase (#21) und ersetzt nur die
// vertikale Navigation:
//
// --- Navigation ueber die Position in der Trefferliste ---
// Anders als TextViewControl (Datei-Byte-Offsets, #15) navigiert diese
// Ansicht in "Zeilen" der Ergebnisliste: Zeile 0 ist ggf. der Marker
// "Treffer am Anfang verdraengt", danach folgt je Treffer (bzw. Marker-
// Eintrag der Liste) eine Zeile, am Ende ggf. der Marker "Treffer am Ende
// fehlen". Die Liste liegt komplett im Speicher (LineFilterEngine), deshalb
// ist die Zeilenzahl exakt bekannt - der Rollbalken ist zeilengenau, und
// jede Position ist ohne Suche direkt erreichbar.
//
// --- Fenster statt Gesamtliste ---
// Geladen (also aus der Quelldatei gelesen und dekodiert) wird immer nur ein
// Fenster von hoechstens maxWindowHits_ Treffern bzw. windowTextBudgetBytes_
// Rohtext rund um die sichtbare Position. Naehert sich die Ansicht auf
// weniger als reloadMarginRows_ Zeilen dem Fensterrand, wird ein neues
// Fenster um die Zielposition geladen. Beim Neuladen werden bereits
// geladene Zeilen (gleicher Offset/gleiche Laenge) samt berechnetem
// Highlighting uebernommen - neu gelesen werden nur tatsaechlich neue
// Treffer.
//
// --- Stabiler Anker ---
// Positionen in der Liste verschieben sich (CF fuegt vor den T-Treffern ein,
// Verdraengung entfernt vorne). Der stabile Anker ist - wie bei
// TextViewControl - der Datei-Offset einer Zeile (die Liste ist nach Offset
// sortiert, #20); OnResultsChanged() findet die oberste sichtbare Zeile ueber
// Source::LowerBound() wieder.
//
// --- Folgen ---
// Wie in der Hauptansicht: Scrollen nach oben verlaesst das Folgen, das
// Erreichen des Listenendes (Scrollen, Strg+Ende) nimmt es wieder auf.
// Waehrend des Folgens zeigt jede Aenderung der Liste ihr Ende.
//
// Bewusste Vereinfachung gegenueber [11] ("doppelte Pufferhaltung waehrend
// der manuellen Navigation"): nur EIN Zeilenpuffer. Der Grund fuer die zwei
// Puffer der Hauptansicht - asynchrones Nachladen von der Platte, waehrend
// das Dateiende nicht verloren gehen darf - entfaellt hier: das Listenende
// ist ueber den Index im Speicher jederzeit verlustfrei erreichbar, und die
// wenigen Zeilen eines Fensters werden synchron gelesen.
class FilterResultView : public TextViewBase {
public:
    // Datenquelle - in main.cpp ueber LineFilterEngine + FilterLineReader +
    // FileViewManager (Dekodierung) umgesetzt. Die Ansicht selbst kennt
    // weder Engine noch Datei noch Kodierung (wie TextViewControl, #13).
    // Alle Aufrufe auf dem UI-Thread.
    class Source {
    public:
        virtual ~Source() = default;

        // Ausschnitt der Liste plus Gesamtzahl/Merker aus EINEM Stand.
        struct Window {
            std::size_t first = 0;
            std::vector<FilterResultEntry> hits;
            std::size_t totalCount = 0;
            bool evictedAtStart = false;
            bool missingAtEnd = false;
        };
        virtual Window CopyWindow(std::size_t first, std::size_t count) = 0;
        virtual std::size_t LowerBound(std::int64_t fileOffset) = 0;
        // Dekodierter Text je Treffer (gleiche Reihenfolge, nur echte
        // Treffer - keine Marker).
        virtual std::vector<std::wstring> LoadTexts(const std::vector<FilterResultEntry>& hits) = 0;
    };

    // Fenster-Grenzen ([14] Advanced: Buffers; Standard 600 Treffer,
    // 2 MiB Text, 100 Zeilen Nachladeabstand) - gelten ab dem naechsten
    // Laden.
    void SetWindowConfig(std::size_t maxHits, std::size_t textBudgetBytes, std::size_t reloadMarginRows);

    // Je 20 Zeichen ([11]): Pfeil nach oben = Treffer am Anfang verdraengt;
    // Pfeil nach unten = Treffer am Ende fehlen bzw. CF gestoppt (die
    // fehlenden Treffer liegen unterhalb, #20); Auslassungszeichen = Luecke
    // nach einer T-Pause (#20).
    static constexpr wchar_t kMarkerEvicted = static_cast<wchar_t>(0x2191);  // Pfeil nach oben
    static constexpr wchar_t kMarkerMissing = static_cast<wchar_t>(0x2193);  // Pfeil nach unten
    static constexpr wchar_t kMarkerGap = static_cast<wchar_t>(0x2026);      // Auslassungspunkte (in WGL4, also in jeder Standardschrift)
    static constexpr int kMarkerLength = 20;

    FilterResultView();
    ~FilterResultView() override;

    FilterResultView(const FilterResultView&) = delete;
    FilterResultView& operator=(const FilterResultView&) = delete;

    // Muss die Ansicht ueberleben (bzw. vorher per SetSource(nullptr)
    // geloest werden).
    void SetSource(Source* source);

    // Die Ergebnisliste hat sich geaendert (FilterEvent der Engine, auf den
    // UI-Thread uebergeben). `listReset` (Start/Rollover/Abloeschen): Liste
    // komplett neu - zurueck ans Ende, Folgen an.
    void OnResultsChanged(bool listReset);

    // Liest den Text aller geladenen Treffer neu aus der Datei (nichts wird
    // wiederverwendet) - nach einem Kodierungswechsel ([12] GUI, Phase 4).
    // Die sichtbare Position bzw. das Folgen bleibt.
    void ReloadTexts();

    bool IsFollowing() const { return following_; }

    // Ob und wie die Ansicht dem Ende der Liste folgt ([12] Phase 9,
    // "Follow Filter Tail"):
    // - Never: nie - beim Start bleibt sie am Anfang der Ergebnisse, auch
    //   Rollen ans Ende nimmt das Folgen nicht auf (ohne Tail-Filterung immer
    //   so).
    // - Auto: wie in der Hauptansicht - das Erreichen des Endes nimmt das
    //   Folgen auf, Rollen nach oben und der Edit-Modus beenden es.
    // - Always: springt ans Ende und folgt; neue Treffer holen die Ansicht
    //   immer wieder ans Ende.
    enum class FollowPolicy { Never, Auto, Always };
    void SetFollowPolicy(FollowPolicy policy);
    // Ans Ende springen und (ausser bei Never) folgen - fuer ein vom
    // Benutzer zugeschaltetes Tail.
    void ShowEnd() { JumpToEnd(); }

    // "Goto Line" ([12] Phase 7): den Treffer mit dem Listenindex `hitIndex`
    // anzeigen - liegt er nicht schon ganz im sichtbaren Bereich, moeglichst
    // senkrecht mittig.
    void ShowHitCentered(std::size_t hitIndex);

protected:
    const std::vector<DisplayLine>& ActiveLines() const override { return lines_; }
    void OnSelectionStarted() override;
    void ScrollVerticalTo(ScrollPos target) override;
    void UpdateVerticalScrollBar() override;
    void JumpToStart() override;
    void JumpToEnd() override;
    void OnVerticalThumb(int trackPos) override;
    void ForEachLineBuffer(const std::function<void(std::vector<DisplayLine>&)>& visit) override;
    void OnLayoutChanged() override;

private:
    // Zeilenmodell (siehe Klassenkommentar): Zeile eines Treffers h =
    // TopRows() + h.
    std::size_t TopRows() const { return evictedAtStart_ ? 1 : 0; }
    std::size_t TotalRows() const;
    std::size_t WindowFirstRow() const;
    bool WindowReachesEnd() const;
    std::size_t CurrentTopRow() const { return WindowFirstRow() + static_cast<std::size_t>(topLineIndex_); }
    // Position in der ganzen Liste: Zeile und (mit Umbruch) deren Teilzeile -
    // fuer die Frage "nach oben gerollt?" der Folge-Policy.
    using ListPos = std::pair<std::size_t, int>;
    ListPos CurrentListPos() const { return {CurrentTopRow(), topRow_}; }

    // Laedt Treffer [hitFirst, hitFirst + count) (auf die Liste geklemmt,
    // ggf. per Byte-Budget um `focusHit` herum verkleinert) samt Markern.
    void LoadHits(std::size_t hitFirst, std::size_t count, std::size_t focusHit);
    void LoadAroundRow(std::size_t row);
    void LoadEndWindow();

    // Setzt die Position (geklemmt), aktualisiert das Folgen gemaess der
    // Standard-Policy (nach oben -> Folgen aus; Ende erreicht -> Folgen an),
    // Rollbalken und Neuzeichnen.
    void ApplyTop(ScrollPos newTop, ListPos previous);

    static DisplayLine MakeMarkerLine(std::int64_t offset, wchar_t symbol);
    static wchar_t MarkerSymbol(const FilterResultEntry& hit);

    Source* source_ = nullptr;

    std::vector<DisplayLine> lines_;
    // Die Listeneintraege hinter lines_ (ohne die synthetischen
    // Anfangs-/Ende-Marker) und ihre Position in der Liste.
    std::vector<FilterResultEntry> windowHits_;
    std::size_t windowHitFirst_ = 0;
    bool hasTopMarker_ = false;
    bool hasBottomMarker_ = false;

    // Stand der Liste beim letzten CopyWindow().
    std::size_t totalCount_ = 0;
    bool evictedAtStart_ = false;
    bool missingAtEnd_ = false;

    bool following_ = true;
    FollowPolicy followPolicy_ = FollowPolicy::Auto;
    // SCROLLINFO-Felder sind int - bei (nur theoretisch, mit sehr grosser
    // konfigurierter Listen-Maximalgroesse) mehr als kMaxScrollRange Zeilen
    // wird skaliert.
    std::size_t scrollScale_ = 1;
    std::size_t maxWindowHits_ = 600;
    std::size_t windowTextBudgetBytes_ = std::size_t{2} << 20;
    std::size_t reloadMarginRows_ = 100;
};

}  // namespace avtail
