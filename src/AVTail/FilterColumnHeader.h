#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "FilterResultView.h"

namespace avtail {

// Spaltenkopf der Filteransicht ([16] "Spalten"): eigenes Fenster direkt
// ueber der FilterResultView, gleich breit, und rollt waagerecht mit ihr
// (die Lage der Abschnitte kommt aus FilterResultView::HeaderItems()).
//
// - Ziehen eines Trenners aendert die Breite der Spalte links davon,
//   Doppelklick darauf bringt sie auf optimale Breite bzw. minimiert sie.
// - Rechtsklick: Kontextmenue (Spalten ein/aus, "Nur Fundtext", Breiten).
// - Tooltip je Abschnitt.
class FilterColumnHeader {
public:
    explicit FilterColumnHeader(FilterResultView& view);
    ~FilterColumnHeader();

    FilterColumnHeader(const FilterColumnHeader&) = delete;
    FilterColumnHeader& operator=(const FilterColumnHeader&) = delete;

    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont);
    HWND Handle() const { return hwnd_; }
    int HeightPx() const { return heightPx_; }
    // Neu zeichnen (Breiten, Rollen, Spalten geaendert).
    void Refresh();

    // Kontextmenue an `screen` (auch fuer die Tastatur, Shift+F10 im Kopf).
    void ShowContextMenu(POINT screen);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    void OnPaint();
    // Index des Abschnitts, dessen rechter Trenner unter x liegt, sonst -1.
    int DividerAt(int x) const;
    // Index des Abschnitts unter x, sonst -1.
    int ItemAt(int x) const;
    void UpdateTip(int x);
    int ViewOffsetX() const;
    std::vector<FilterResultView::HeaderItem> Items() const;
    int ContentLeft() const;

    FilterResultView& view_;
    HWND hwnd_ = nullptr;
    HWND tip_ = nullptr;
    HFONT uiFont_ = nullptr;
    int heightPx_ = 20;
    int dragItem_ = -1;
    int dragStartX_ = 0;
    int dragStartWidth_ = 0;
    int tipItem_ = -2;
    std::wstring tipText_;
};

}  // namespace avtail
