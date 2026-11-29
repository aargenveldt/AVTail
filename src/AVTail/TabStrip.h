#pragma once

#include <windows.h>

#include <algorithm>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "FileTab.h"

namespace avtail {

// Die Reiterleiste ([12] GUI (in Phasen).md, Phasen 1-3 und 5;
// docs/Decisions.md #28) - ein komplett selbst gezeichnetes Control. Es
// ersetzt das native Tab-Control, das weder unten (mit Visual Styles falsch
// gezeichnet) noch links/rechts (nur mehrzeilig, gedrehter Text) brauchbar
// ist und kein Umordnen per Drag & Drop kennt.
//
// - Lage oben/unten/links/rechts (SetPosition()). Oben/unten liegen die
//   Reiter nebeneinander, links/rechts untereinander (waagerechter Text);
//   die Leiste ist dann so breit wie der breiteste Reiter.
// - Je Reiter: Name (aktiver Reiter fett, mit Akzentleiste an der
//   Aussenkante), rechts Filtersymbol und Aktivitaetsanzeige (Phase 1),
//   Tooltip mit dem vollstaendigen Pfad (Phase 2).
// - Bei Ueberlauf drei Roll-Buttons am Ende der Leiste: zurueck / aktiven
//   Tab mittig zeigen / vor (Phase 3; Ausgrauen wie dort); das Mausrad rollt
//   ebenfalls.
// - Drag & Drop (Phase 5): Reiter mit der linken Maustaste ziehen, eine
//   Einfuegemarke zeigt das Ziel, am Rand wird automatisch gerollt, Escape
//   bricht ab.
//
// Die Leiste kennt keine FileTabs: das Hauptfenster haelt ihre Reiter in
// derselben Reihenfolge wie seine Tabs und erfaehrt Bedienungen ueber
// Callbacks. Nur auf dem UI-Thread benutzen.
class TabStrip {
public:
    enum class Position { Top, Bottom, Left, Right };

    struct Callbacks {
        std::function<void(int index)> select;        // Linksklick.
        std::function<void(int index)> close;         // Mittelklick.
        std::function<void(int index, POINT screen)> contextMenu;  // Rechtsklick.
        // [17] Rechtsklick auf die freie Flaeche der Leiste (ohne Reiter).
        std::function<void(POINT screen)> emptyContextMenu;
        // [17] Drag & Drop in eine andere Leiste: waehrend des Ziehens
        // ausserhalb dieser Leiste (Bildschirmkoordinaten, Ctrl gehalten?) -
        // true, wenn dort ein Ziel liegt; `drop` = losgelassen (nur dann
        // ausfuehren), `cancel` = abgebrochen (Anzeige des Ziels entfernen).
        std::function<bool(int index, POINT screen, bool copy, bool drop)> dragOutside;
        std::function<void()> dragCancelled;
        // Drag & Drop: Reiter `from` steht jetzt an Index `to` (die Leiste
        // hat ihre eigenen Reiter bereits umgeordnet).
        std::function<void(int from, int to)> moved;
        // Die bevorzugte Dicke hat sich geaendert (links/rechts: Breite nach
        // dem breitesten Reiter) - das Hauptfenster muss neu layouten.
        std::function<void()> layoutChanged;
        // Aktueller Stand der Anzeigen eines Reiters.
        std::function<TabIndicators(int index, std::int64_t nowMs)> indicators;
    };

    TabStrip() = default;
    ~TabStrip();

    TabStrip(const TabStrip&) = delete;
    TabStrip& operator=(const TabStrip&) = delete;

    // `font`/`boldFont`: Schriften fuer die Namen (gehoeren dem Aufrufer).
    bool Create(HWND parent, HINSTANCE instance, HFONT font, HFONT boldFont);
    void SetCallbacks(Callbacks callbacks) { callbacks_ = std::move(callbacks); }
    HWND Handle() const { return hwnd_; }

    void SetPosition(Position position);
    Position GetPosition() const { return position_; }
    bool IsHorizontal() const { return position_ == Position::Top || position_ == Position::Bottom; }

    // Dicke quer zur Leiste: oben/unten die Hoehe, links/rechts die Breite.
    int PreferredThickness() const;
    void SetBounds(const RECT& bounds);

    int Count() const { return static_cast<int>(items_.size()); }
    void InsertItem(int index, const std::wstring& label, const std::wstring& tooltip);
    void RemoveItem(int index);
    void SetItemText(int index, const std::wstring& label, const std::wstring& tooltip);
    // Nur den Tooltip ersetzen - ohne neues Layout ([14]: Folge-Zustand).
    void SetItemTooltip(int index, const std::wstring& tooltip);
    // Breiten neu messen (z.B. Pause-Markierung ein-/ausgeschaltet, [14]).
    void Remeasure();
    // Markiert den aktiven Reiter und rollt ihn - falls noetig - in den
    // sichtbaren Bereich (-1: keiner).
    void SetActive(int index);

    // Zeichnet die Reiter neu, deren Anzeigen sich geaendert haben (Timer).
    void RefreshIndicators();

    // [17] Die Ansicht der Leiste ist nicht fokussiert: der aktive Reiter
    // wird abgeschwaecht gezeichnet (wie ein inaktiver Fensterrahmen).
    void SetDimmed(bool dimmed);
    bool IsDimmed() const { return dimmed_; }

    // [17] Einfuegemarke fuer einen Reiter, der aus einer anderen Leiste
    // gezogen wird: `screen` ueber der Leiste liefert den Einfuegeplatz
    // (0..Count()) und zeigt die Marke; ausserhalb -1 ohne Marke.
    int ShowExternalDropMark(POINT screen);
    // Marke an einem festen Platz (0..Count(), z.B. am Ende fuer eine
    // Ablage auf der Flaeche der Ansicht).
    void ShowExternalDropSlot(int slot);
    void HideExternalDropMark();
    // Liegt `screen` auf der Leiste?
    bool ContainsScreenPoint(POINT screen) const;

private:
    struct Item {
        std::wstring label;
        std::wstring tooltip;
        TabIndicators drawn;
        int naturalWidth = 0;  // waagerecht benoetigte Breite.
        bool spoolSpace = false;  // [18] Platz fuer den Spool-Punkt eingerechnet.
    };
    enum Button { kButtonBack = 0, kButtonCenter = 1, kButtonForward = 2, kButtonNone = -1 };

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void ComputeMetrics();
    // Breite der Pause-Markierung ([14]).
    int PauseMarkerWidth() const { return std::max(5, rowHeight_ * 2 / 5); }
    // `spool`: zusaetzlich Platz fuer den Spool-Punkt rechts ([18]).
    int MeasureNaturalWidth(const std::wstring& label, bool spool = false) const;
    // [18] Durchmesser des Spool-Punkts (ungerade: symmetrisch).
    int SpoolDotSize() const { return std::max(5, rowHeight_ / 4) | 1; }
    std::vector<int> Extents() const;
    int AxisLength() const;      // Laenge der Leiste entlang der Hauptachse.
    int AvailableLength() const; // davon fuer Reiter (ohne Buttons).
    bool Overflows() const;
    void UpdateLayout();         // Rollposition klemmen, Tooltips, neu zeichnen.
    void ScrollTo(int first);
    RECT ItemRect(int index) const;
    RECT ButtonRect(int button) const;
    RECT ItemArea() const;       // Bereich, in dem Reiter gezeichnet werden.
    int HitItem(POINT point) const;
    int HitButton(POINT point) const;
    bool ButtonEnabled(int button) const;
    int AxisPosition(POINT point) const;
    void UpdateTooltips();

    void Paint(HDC dc);
    void PaintItem(HDC dc, int index, std::int64_t now);
    void PaintButton(HDC dc, int button);

    void OnLeftDown(POINT point);
    void OnMouseMove(POINT point, bool leftDown);
    void OnLeftUp(POINT point);
    void EndDrag(bool commit);
    void AutoScrollWhileDragging();

    HWND hwnd_ = nullptr;
    HWND tooltip_ = nullptr;
    HFONT font_ = nullptr;
    HFONT boldFont_ = nullptr;
    Callbacks callbacks_;
    Position position_ = Position::Top;
    bool dimmed_ = false;
    int externalSlot_ = -1;  // [17] Marke fuer einen Reiter aus einer anderen Leiste.
    // [17] Ziehen ausserhalb der Leiste: ein Ziel in einer anderen Leiste.
    bool outsideTarget_ = false;
    bool UpdateOutsideDrag(POINT client, bool drop);
    void UpdateDragCursor();
    // [17] Geisterbild des gezogenen Reiters am Mauszeiger (halb
    // durchsichtiges Popup, klickdurchlaessig), bei Ctrl mit "+".
    void ShowGhost();
    void MoveGhost(POINT client);
    void UpdateGhostImage(bool copy);
    void DestroyGhost();
    HWND ghost_ = nullptr;
    HBITMAP ghostBitmap_ = nullptr;
    SIZE ghostSize_{};
    POINT ghostOffset_{};    // Griffpunkt relativ zur linken oberen Ecke.
    bool ghostCopy_ = false;  // Bild zeigt das "+".

    std::vector<Item> items_;
    int active_ = -1;
    int first_ = 0;
    int hot_ = -1;
    int toolCount_ = 0;

    // Metriken aus der Schrift (skalieren mit der DPI).
    int rowHeight_ = 0;
    int paddingX_ = 0;
    int gap_ = 0;            // [12]: "Platzbedarf fuer einen Grossbuchstaben W".
    int symbolWidth_ = 0;
    int meterWidth_ = 0;
    int buttonSize_ = 0;
    int accent_ = 0;
    int minVerticalWidth_ = 0;

    // Roll-Buttons.
    int pressedButton_ = kButtonNone;

    // Drag & Drop.
    int pressIndex_ = -1;
    POINT pressPoint_{};
    POINT lastDragPoint_{};  // [17] letzte Mausposition beim Ziehen (Client).
    bool dragging_ = false;
    int dropSlot_ = -1;
    HWND focusBeforeDrag_ = nullptr;
};

}  // namespace avtail
