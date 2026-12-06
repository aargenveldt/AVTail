#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <string>
#include <vector>

namespace avtail {

// Gemeinsame Grundlage der selbst gezeichneten Listen der
// Bearbeitungsdialoge ([12] GUI (in Phasen).md, Phase 10A und 11;
// docs/Decisions.md #40, #41): Highlighting-Regeln und Filter-Favoriten.
//
// - Kopf wie bei einer Listenansicht, immer sichtbar (der Rollbalken ist ein
//   eigenes Control darunter), mit den Spaltenueberschriften der
//   abgeleiteten Klasse und links einer dreistufigen Checkbox fuer alle
//   Eintraege (Tooltip: Anzahl der markierten).
// - Je Eintrag links eine Checkbox zum Markieren (fuer Delete, Move up/down).
//   Markieren ist vom aktuellen Eintrag getrennt: ein Klick auf die Checkbox
//   aendert nur die Markierung, ein Klick in den Rest der Zeile waehlt den
//   aktuellen Eintrag; Leertaste markiert den aktuellen Eintrag, Strg+A
//   wirkt wie die Kopf-Checkbox.
// - Tooltips je Abschnitt: ein Tooltip-Tool, dessen Rechteck dem Abschnitt
//   unter der Maus folgt; den Text liefert die abgeleitete Klasse.
// - Optional verstellbare Spalten: Trenner im Kopf, die die abgeleitete
//   Klasse benennt (Ziehen aendert die Breite, Doppelklick stellt die
//   Standardbreite her).
// - Variable Zeilenhoehe (mindestens die Standardhoehe).
//
// Optional die Spalte "Ref" rechts der Checkboxen ([12] Phase 14,
// docs/Decisions.md #43): je Eintrag ein Symbol fuer eine Referenz bzw. ein
// referenziertes Original, das wie ein Button wirkt (Klick oder Alt+Pfeil
// runter melden den Eintrag), dazu eine pastellfarbene Zeile.
class CheckListView {
public:
    using SelectCallback = std::function<void(int index)>;
    // Markierung umschalten: `index` = Eintrag, -1 = Kopf-Checkbox.
    using MarkCallback = std::function<void(int index)>;
    // Symbol der Spalte "Ref" betaetigt: Eintrag und Rechteck des Symbols in
    // Bildschirmkoordinaten (fuer das Klappfeld).
    using ReferenceCallback = std::function<void(int index, const RECT& cell)>;

    enum class ReferenceKind { None, Reference, Referenced };
    struct ReferenceMark {
        ReferenceKind kind = ReferenceKind::None;
        std::wstring tip;
    };

    CheckListView() = default;
    virtual ~CheckListView();

    CheckListView(const CheckListView&) = delete;
    CheckListView& operator=(const CheckListView&) = delete;

    // `uiFont` gehoert dem Aufrufer.
    bool Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont);
    void SetSelectCallback(SelectCallback callback) { onSelect_ = std::move(callback); }
    void SetMarkCallback(MarkCallback callback) { onMark_ = std::move(callback); }
    // Spalte "Ref" einschalten (vor dem ersten SetRows).
    void EnableReferenceColumn();
    void SetReferenceCallback(ReferenceCallback callback) { onReference_ = std::move(callback); }
    // Je Eintrag (fehlende = keine Referenz); gilt bis zum naechsten Aufruf.
    void SetReferenceMarks(std::vector<ReferenceMark> marks);
    // Das Symbol des Eintrags erscheint gedrueckt (Klappfeld offen); -1 = keins.
    void SetReferencePressed(int index);

    HWND Handle() const { return hwnd_; }
    // Standardhoehe eines Eintrags (fuer die Mindestgroesse: zehn Eintraege).
    int StandardRowHeight() const { return standardRowHeight_; }
    // Hoehe des Rahmens (oben + unten) und des Kopfbereichs.
    int FrameHeight() const;

protected:
    // Eine Spalte des Kopfs (ohne die Checkbox-Spalte), [left, right) in
    // Client-Koordinaten. `splitter` >= 0: ihr rechter Rand ist ziehbar und
    // wird unter dieser Nummer an OnSplitterDrag()/OnSplitterReset()
    // gemeldet.
    struct HeaderColumn {
        UINT captionId = 0;
        int left = 0;
        int right = 0;
        int splitter = -1;
    };

    // Nach dem Anlegen des Fensters (Bilder, Schriften, Standardhoehe).
    virtual void OnCreated() {}
    virtual int RowCount() const = 0;
    // Hoehe eines Eintrags - wird zwischengespeichert, bis SetRows() kommt.
    virtual int ComputeRowHeight(int /*row*/) { return standardRowHeight_; }
    // Spalten bis zur rechten Kante der Zeilen `rowsRight`; die letzte
    // reicht im Kopf ueber den Rollbalken bis an den Rand.
    virtual std::vector<HeaderColumn> Columns(int rowsRight) const = 0;
    // Zeichnet den Eintrag in `rect` (ohne die Checkbox; die zeichnet die
    // Basis danach in die Checkbox-Spalte).
    virtual void PaintRow(HDC dc, const RECT& rect, int row, bool selected, bool focused) = 0;
    // Tooltip fuer den Abschnitt von `row` unter `x` (Zeile `top`..`bottom`):
    // Text und Rechteck des Abschnitts; leerer Text = kein Tooltip.
    virtual std::wstring CellTip(int row, int x, int top, int bottom, RECT& part) = 0;
    // Hinweis in der leeren Liste.
    virtual std::wstring EmptyHint() const { return {}; }
    virtual void OnSplitterDrag(int /*splitter*/, int /*x*/) {}
    virtual void OnSplitterReset(int /*splitter*/) {}
    // Klick in den Inhalt der Zeile `row` bei `x` (nachdem sie aktuell
    // wurde) - z.B. ein Symbol, das wie ein Button wirkt ([20]).
    virtual void OnCellClicked(int /*row*/, int /*x*/) {}

    // Neuer Inhalt: Anzahl ueber RowCount(), aktueller Eintrag (-1 = keiner)
    // und Markierungen; haelt den aktuellen Eintrag sichtbar.
    void SetRows(int current, std::vector<bool> marked);
    // Nach einer Aenderung der Spaltenbreiten.
    void Relayout();
    // Hintergrund einer Zeile (aktueller Eintrag: Markierungsfarbe, ohne
    // Fokus hellblau; Referenzen und referenzierte Eintraege pastellfarben).
    void FillRowBackground(HDC dc, const RECT& rect, int row, bool selected, bool focused) const;
    int Scale(int px) const { return MulDiv(px, dpi_, 96); }
    // Rechte Kante der Zeilen (links vom Rollbalken).
    int RowsRight() const;
    // Erste Spalte der abgeleiteten Klasse (rechts von Checkbox und "Ref").
    int ContentLeft() const { return checkColumn_ + refColumn_; }

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    HFONT uiFont_ = nullptr;
    int dpi_ = 96;
    int iconSize_ = 16;
    int standardRowHeight_ = 20;
    int current_ = -1;

private:
    enum class Part { None, MarkAll, Mark, Cell, Reference, ReferenceHeader };
    struct Hit {
        Part part = Part::None;
        int row = -1;
        RECT rect{};
        std::wstring text;
        bool operator==(const Hit& other) const {
            return part == other.part && row == other.row && rect.left == other.rect.left &&
                   rect.top == other.rect.top && rect.right == other.rect.right;
        }
    };

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void Paint(HDC dc);
    void PaintHeader(HDC dc, const RECT& rect);
    void DrawCheckBox(HDC dc, int x, int top, int bottom, int state);  // 0 aus, 1 an, 2 gemischt.
    int RowHeight(int row);
    int RowAt(int y);
    int VisibleRowCount(int fromRow);
    void Select(int index, bool notify);
    void EnsureVisible(int index);
    void UpdateScrollBar();
    void LayoutScrollBar();
    Hit HitTest(int x, int y);
    void UpdateTip(LPARAM point);
    void RelayToTip(UINT msg, WPARAM wParam, LPARAM lParam);
    std::wstring MarkAllTip() const;
    // Trenner im Kopf unter `x` (+-4 Pixel), -1 = keiner.
    int SplitterAt(int x, int y) const;
    ReferenceKind ReferenceOf(int row) const;
    void PaintReferenceCell(HDC dc, const RECT& cell, int row);
    // Oberkante der Zeile `row` (sichtbar oder nicht).
    int RowTop(int row);
    void FireReference(int row);
    void SetHotReference(int row);

    HWND tip_ = nullptr;
    HWND scroll_ = nullptr;
    Hit tipHit_;
    std::wstring tipText_;
    SelectCallback onSelect_;
    MarkCallback onMark_;
    ReferenceCallback onReference_;
    std::vector<ReferenceMark> references_;
    HIMAGELIST referenceImages_ = nullptr;
    int refColumn_ = 0;  // Breite der Spalte "Ref"; 0 = keine.
    int hotReference_ = -1;
    int pressedReference_ = -1;
    bool trackingLeave_ = false;
    int checkSize_ = 13;
    int checkColumn_ = 20;
    int headerHeight_ = 20;
    std::vector<int> rowHeights_;  // -1 = noch nicht berechnet.
    std::vector<bool> marked_;
    int first_ = 0;  // oberste sichtbare Zeile.
    int wheelRemainder_ = 0;
    int dragSplitter_ = -1;  // gezogener Trenner.
    int dragOffset_ = 0;     // Abstand der Maus zum Trenner beim Greifen.
};

}  // namespace avtail
