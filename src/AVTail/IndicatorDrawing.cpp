#include "IndicatorDrawing.h"

#include <algorithm>

namespace avtail {

namespace {

// Farben der Aktivitaetsanzeige ([12]): je Balken hell (erreicht) und dunkel
// (nicht erreicht), von unten (blau, <= 10 Zeilen/s) nach oben (rot,
// > 100 Zeilen/s); grau, wenn laenger keine Aenderung.
struct MeterColors {
    COLORREF lit;
    COLORREF dark;
};
constexpr MeterColors kMeterColors[ActivityMeter::kBars] = {
    {RGB(40, 120, 255), RGB(20, 45, 90)},   // blau
    {RGB(40, 200, 40), RGB(20, 70, 20)},    // gruen
    {RGB(245, 220, 0), RGB(90, 80, 10)},    // gelb
    {RGB(255, 140, 0), RGB(95, 55, 10)},    // orange
    {RGB(235, 30, 30), RGB(90, 20, 20)},    // rot
};
constexpr COLORREF kTailSymbolColor = RGB(0, 210, 0);        // "leuchtend gruen"
constexpr COLORREF kCurrentFileTailColor = RGB(0, 170, 0);   // CF + T: gruen
constexpr COLORREF kCurrentFileOnlyColor = RGB(200, 0, 200); // CF ohne T: magenta

}  // namespace

void FillSolid(HDC dc, const RECT& rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void DrawActivityMeter(HDC dc, const RECT& area, int litBars) {
    const int height = area.bottom - area.top;
    const int gap = 1;
    const int barHeight = std::max(1, (height - (ActivityMeter::kBars - 1) * gap) / ActivityMeter::kBars);
    const int used = ActivityMeter::kBars * barHeight + (ActivityMeter::kBars - 1) * gap;
    int bottom = area.bottom - (height - used) / 2;
    for (int bar = 0; bar < ActivityMeter::kBars; ++bar) {
        const RECT rect{area.left, bottom - barHeight, area.right, bottom};
        const COLORREF color = litBars == ActivityMeter::kIdle ? kIndicatorIdleColor
                               : bar < litBars                 ? kMeterColors[bar].lit
                                                               : kMeterColors[bar].dark;
        FillSolid(dc, rect, color);
        bottom -= barHeight + gap;
    }
}

// Das Dreieck hat in allen Varianten dieselbe Groesse und Lage
// (deckungsgleich), Zeile fuer Zeile gezeichnet - pixelgenau und symmetrisch.
void DrawFilterSymbol(HDC dc, const RECT& area, TabIndicators::Filter filter, bool idle,
                      std::optional<COLORREF> overrideColor) {
    if (filter == TabIndicators::Filter::None) {
        return;
    }
    COLORREF color = kTailSymbolColor;
    if (filter == TabIndicators::Filter::Tail && idle) {
        color = kIndicatorIdleColor;
    } else if (filter == TabIndicators::Filter::CurrentFileWithTail) {
        color = kCurrentFileTailColor;
    } else if (filter == TabIndicators::Filter::CurrentFileOnly) {
        color = kCurrentFileOnlyColor;
    }
    color = overrideColor.value_or(color);
    const int width = area.right - area.left;
    const int thinBar = std::max(1, (width + 4) / 10);
    const int thickBar = 2 * thinBar;
    const int gap = thinBar;
    const int triangleHeight = (width + 1) / 2;
    const int stackHeight = thinBar + gap + thickBar + gap + triangleHeight;
    const int stackTop = area.top + std::max(0, (static_cast<int>(area.bottom - area.top) - stackHeight) / 2);
    const int triangleTop = stackTop + thinBar + gap + thickBar + gap;
    if (filter != TabIndicators::Filter::Tail) {
        FillSolid(dc, RECT{area.left, stackTop, area.right, stackTop + thinBar}, color);
        const int thickTop = stackTop + thinBar + gap;
        FillSolid(dc, RECT{area.left, thickTop, area.right, thickTop + thickBar}, color);
    }
    for (int row = 0; row < triangleHeight; ++row) {
        FillSolid(dc, RECT{area.left + row, triangleTop + row, area.right - row, triangleTop + row + 1}, color);
    }
}

void DrawIdleCircle(HDC dc, const RECT& area) {
    // Um den Mittelpunkt symmetrisch: Ellipse() laesst den rechten/unteren
    // Rand aus, daher + 1 - sonst sitzt der Kreis einen halben Pixel zu hoch.
    const int radius = std::max(1, static_cast<int>(std::min(area.right - area.left, area.bottom - area.top)) * 3 / 8);
    const int cx = area.left + (area.right - area.left) / 2;
    const int cy = area.top + (area.bottom - area.top) / 2;
    HBRUSH brush = CreateSolidBrush(kIndicatorIdleColor);
    HPEN pen = CreatePen(PS_SOLID, 1, kIndicatorIdleColor);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    Ellipse(dc, cx - radius, cy - radius, cx + radius + 1, cy + radius + 1);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void DrawArrow(HDC dc, int cx, int cy, int size, int direction, COLORREF color) {
    const int depth = (size + 1) / 2;
    for (int step = 0; step < depth; ++step) {
        // Von der Spitze aus: 1, 3, 5, ... Pixel breit.
        switch (direction) {
            case 0: {
                const int x = cx - depth / 2 + step;
                FillSolid(dc, RECT{x, cy - step, x + 1, cy + step + 1}, color);
                break;
            }
            case 1: {
                const int x = cx + depth / 2 - step;
                FillSolid(dc, RECT{x, cy - step, x + 1, cy + step + 1}, color);
                break;
            }
            case 2: {
                const int y = cy - depth / 2 + step;
                FillSolid(dc, RECT{cx - step, y, cx + step + 1, y + 1}, color);
                break;
            }
            default: {
                const int y = cy + depth / 2 - step;
                FillSolid(dc, RECT{cx - step, y, cx + step + 1, y + 1}, color);
                break;
            }
        }
    }
}

}  // namespace avtail
