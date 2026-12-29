#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "FilterGroupColumns.h"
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
        // Treffer - keine Marker). [24] Phase 4: mit `lineEnds` auch die Art
        // des Zeilenendes je Treffer.
        virtual std::vector<std::wstring> LoadTexts(const std::vector<FilterResultEntry>& hits,
                                                    std::vector<LineEnd>* lineEnds = nullptr) = 0;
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
    // [22] Find Text: den Treffer `hitIndex` anzeigen - liegt er nicht schon
    // ganz im sichtbaren Bereich, als oberste Zeile.
    void ShowHitAtTop(std::size_t hitIndex);

    // --- Spalten ([16] Filteransicht: Spalten, Zeilennummer, Zeitstempel und
    // Regex-Gruppen) ---
    // Vor dem Fundtext stehen optional die Spalten Zeile, Zeit und je
    // Regex-Gruppe eine; sie rollen waagerecht mit dem Text (LinePrefixPx()).
    // Der Spaltenkopf (FilterColumnHeader) ist ein eigenes Fenster darueber
    // und fragt die Lage hier ab (HeaderItems()).
    enum class InitialColumnWidth { Minimal, Optimal, Pixels };
    struct ColumnOptions {
        bool showLine = true;
        bool showTime = true;
        bool showGroups = true;
        bool textOnly = false;  // "Nur Fundtext": blendet alle Spalten aus, ohne die Auswahl zu aendern.
        bool timeOnly = false;  // Zeitformat: nur Uhrzeit statt Datum und Uhrzeit.
        InitialColumnWidth initialWidth = InitialColumnWidth::Optimal;
        int initialWidthPx = 80;
        bool operator==(const ColumnOptions&) const = default;
    };
    void SetColumnOptions(const ColumnOptions& options);
    const ColumnOptions& GetColumnOptions() const { return columnOptions_; }

    // Schrift des Spaltenkopfs und (verkleinert) der Ausdrucksnummer im
    // Gutter. Muss die Ansicht ueberleben.
    void SetUiFont(HFONT uiFont);

    // Neuer Filterlauf: bestimmt die Gruppenspalten und die Ausdrucksnummern
    // im Gutter ([16] "Die Spalten werden beim Start des Filters [...]
    // bestimmt und gelten fuer diesen Lauf"). timeTenths: Zehntelsekunden
    // anzeigen - folgt dem Zaehlschritt, mit dem der Ergebnisspeicher dieses
    // Laufs rechnet, nicht der aktuellen Option (sonst zeigte ein Wechsel
    // auf 100 ms waehrend des Laufs nur das Zehntel des Ankers).
    // [20] Rollen der Elemente (Symbole im Gutter) - vor SetFilterExpressions().
    void SetGroupShape(const GroupShape& shape) { groupShape_ = shape; }
    void SetFilterExpressions(const std::vector<FilterExpression>& filters, FilterGroupScope scope,
                              std::size_t maxGroupColumns, bool timeTenths);

    // Ein Abschnitt des Spaltenkopfs, x in Client-Koordinaten der Ansicht
    // (gerollt). Der letzte ist immer der Fundtext (bis zum rechten Rand,
    // nicht in der Breite aenderbar).
    struct HeaderItem {
        std::wstring title;
        std::wstring tooltip;
        int left = 0;
        int width = 0;
        bool resizable = false;
    };
    std::vector<HeaderItem> HeaderItems() const;
    // Linker Rand des Textbereichs (rechts vom Gutter) - links davon zeigt
    // der Kopf keine Spalten.
    int ContentLeftPx() const { return TextLeftPx(); }
    // Sichtbare Spalten (ohne Fundtext).
    std::size_t VisibleColumnCount() const { return visibleColumns_.size(); }
    bool HasVisibleColumns() const { return !visibleColumns_.empty(); }
    void SetColumnWidthPx(std::size_t visibleIndex, int width);
    // Doppelklick auf den Trenner bzw. Kontextmenue: kleiner als optimal ->
    // optimal; groesser als optimal + 3 px -> optimal; sonst minimal.
    void ToggleColumnWidth(std::size_t visibleIndex);
    bool ToggleMinimizes(std::size_t visibleIndex) const;
    void SetAllColumnsOptimal();
    void SetAllColumnsMinimal();
    int MinimalColumnWidthPx() const;

    // Spaltenkopf neu zeichnen (Breite, Rollen, Spalten geaendert).
    using ColumnsChangedCallback = std::function<void()>;
    void SetColumnsChangedCallback(ColumnsChangedCallback callback) { columnsChangedCallback_ = std::move(callback); }

    // Zelle (Spalte Line/Time/Gruppe) unter dem Punkt `client` (Client-
    // Koordinaten): Spaltentitel und Inhalt wie angezeigt (Inhalt ggf. leer).
    // nullopt ausserhalb der Spalten (Gutter, Fundtext, Marker, leer).
    struct CellHit {
        std::wstring title;
        std::wstring value;
    };
    std::optional<CellHit> CellAt(POINT client) const;

    // Fuer das Kopieren ([16] "Kopieren"): Ueberschriften und Zelltexte der
    // sichtbaren Spalten (ohne Fundtext), wie angezeigt.
    std::vector<std::wstring> VisibleColumnTitles() const;
    std::vector<std::wstring> VisibleCells(const FilterResultEntry& entry, const std::wstring& text) const;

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
    int LinePrefixPx(const DisplayLine& line) const override;
    void PaintLinePrefix(HDC dc, const DisplayLine& line, int left, int y, int rowHeight, int textY,
                         bool selected) const override;
    std::optional<GutterSymbol> GutterSymbolOf(const DisplayLine& line) const override;
    bool PreviewMessage(UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result) override;
    void OnHorizontalScrolled() override;

private:
    // Alle moeglichen Spalten vor dem Fundtext: Zeile, Zeit, Gruppen.
    enum class ColumnKind { Line, Time, Group };
    struct Column {
        ColumnKind kind = ColumnKind::Line;
        std::size_t group = 0;  // Index in FilterGroupLayout::columns.
        std::wstring key;       // Schluessel der Breite.
    };
    // Abstand ueber der ersten Zeile (rein optisch).
    static constexpr int kTopPaddingPx = 1;
    void PaintTopPadding() const;
    void RebuildColumns();
    int WidthOf(const Column& column) const;
    std::wstring TitleOf(const Column& column) const;
    std::wstring TooltipOf(const Column& column) const;
    // Zelltexte ALLER Spalten (columns_) eines Treffers.
    std::vector<std::wstring> FormatCells(const FilterResultEntry& entry, const std::wstring& text) const;
    const FilterResultEntry* EntryOf(const DisplayLine& line) const;
    const std::vector<std::wstring>* CachedCells(const DisplayLine& line) const;
    int OptimalWidthPx(const Column& column) const;
    int MeasureUi(HDC dc, const std::wstring& text) const;
    void ColumnsChanged(bool prefixChanged);
    // Spalten im Modus "optimal" an den Inhalt der geladenen Zeilen anpassen.
    void GrowAutoWidths(bool relayout);
    void ApplyInitialWidths();
    std::wstring TooltipAt(int x, int y, RECT& rect) const;
    void UpdateTip(int x, int y);
    void EnsureTip();
    void ResetCellCache() { cellCache_.clear(); }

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

    // --- Spalten ---
    ColumnOptions columnOptions_;
    HFONT uiFont_ = nullptr;
    std::unique_ptr<FilterGroupExtractor> groups_;
    int expressionCount_ = 0;
    GroupShape groupShape_;  // [20] Rollen der Elemente des Laufs.
    bool timeTenths_ = false;  // Zaehlschritt des laufenden Filters: 100 ms.
    std::vector<Column> columns_;
    std::vector<std::size_t> visibleColumns_;  // Indizes in columns_.
    int prefixPx_ = 0;                         // Summe der sichtbaren Breiten.
    std::map<std::wstring, int> widthByKey_;   // gilt fuer diesen Tab, ueber Laeufe hinweg.
    // Spalten im Modus "optimal zu Beginn", die der Benutzer noch nicht
    // geaendert hat: wachsen mit dem Inhalt der geladenen Zeilen mit.
    std::set<std::wstring> autoWidthKeys_;
    mutable std::map<std::int64_t, std::vector<std::wstring>> cellCache_;
    ColumnsChangedCallback columnsChangedCallback_;
    HWND tip_ = nullptr;
    std::wstring tipText_;
    RECT tipRect_{};
};

}  // namespace avtail
