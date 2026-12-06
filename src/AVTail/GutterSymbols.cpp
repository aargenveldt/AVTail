#include "GutterSymbols.h"

#include <algorithm>

#include "AppSettings.h"

namespace avtail {

namespace {

// Schwarze oder weisse Schrift - je nachdem, was auf der Fuellung besser
// lesbar ist.
COLORREF TextColorOn(COLORREF fill) {
    const int luminance = (GetRValue(fill) * 299 + GetGValue(fill) * 587 + GetBValue(fill) * 114) / 1000;
    return luminance >= 150 ? RGB(0, 0, 0) : RGB(255, 255, 255);
}

}  // namespace

GroupShape ShapeOf(const FilterProgram& program) {
    GroupShape shape;
    shape.kind = program.kind;
    shape.count = program.expressions.size();
    shape.hasTerminator = program.hasTerminator;
    return shape;
}

GutterSymbol SymbolForElement(const GroupShape& shape, int filterIndex) {
    GutterSymbol symbol;
    if (filterIndex < 0) {
        return symbol;
    }
    const std::size_t index = static_cast<std::size_t>(filterIndex);
    if (!shape.IsScoped()) {
        if (shape.count <= 1) {
            symbol.kind = GutterSymbolKind::Circle;
        } else {
            symbol.kind = GutterSymbolKind::Number;
            symbol.number = filterIndex + 1;
        }
        return symbol;
    }
    switch (ScopedRoleOf(index, shape.count, shape.hasTerminator)) {
        case ScopedRole::Trigger:
            symbol.kind = GutterSymbolKind::Trigger;
            break;
        case ScopedRole::Terminator:
            symbol.kind = GutterSymbolKind::Terminator;
            break;
        case ScopedRole::General:
            if (ScopedGeneralCount(shape.count, shape.hasTerminator) <= 1) {
                symbol.kind = GutterSymbolKind::Circle;
            } else {
                symbol.kind = GutterSymbolKind::Number;
                symbol.number = filterIndex;  // laufende Nummer der allgemeinen Elemente.
            }
            break;
    }
    return symbol;
}

std::wstring RoleLabel(const GroupShape& shape, int filterIndex) {
    const GutterSymbol symbol = SymbolForElement(shape, filterIndex);
    switch (symbol.kind) {
        case GutterSymbolKind::Trigger: return L"Trigger";
        case GutterSymbolKind::Terminator: return L"Terminator";
        case GutterSymbolKind::Number: return L"Expression " + std::to_wstring(symbol.number);
        default: return L"Expression";
    }
}

void PaintGutterSymbol(HDC dc, const GutterSymbol& symbol, int centerX, int centerY, int maxWidth, int height,
                       HFONT numberFont) {
    const AppSettings& settings = CurrentSettings();
    COLORREF fill = settings.hitSymbolColor;
    switch (symbol.kind) {
        case GutterSymbolKind::LineStart: fill = settings.markerFillColor; break;
        case GutterSymbolKind::Trigger: fill = settings.triggerSymbolColor; break;
        case GutterSymbolKind::Terminator: fill = settings.terminatorSymbolColor; break;
        default: break;
    }
    maxWidth = std::max(2, maxWidth);
    height = std::max(2, height);
    const int side = std::min(height, maxWidth);  // Kreis, Dreieck, Quadrat.

    HPEN pen = CreatePen(PS_SOLID, 1, settings.markerBorderColor);
    HBRUSH brush = CreateSolidBrush(fill);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    switch (symbol.kind) {
        case GutterSymbolKind::LineStart:
        case GutterSymbolKind::Circle: {
            const int left = centerX - side / 2;
            const int top = centerY - side / 2;
            Ellipse(dc, left, top, left + side, top + side);
            break;
        }
        case GutterSymbolKind::Trigger: {
            const int left = centerX - side / 2;
            const int top = centerY - side / 2;
            const POINT points[3] = {{left, top}, {left + side - 1, top}, {left + (side - 1) / 2, top + side - 1}};
            Polygon(dc, points, 3);
            break;
        }
        case GutterSymbolKind::Terminator: {
            const int square = std::max(2, side - 1);
            const int left = centerX - square / 2;
            const int top = centerY - square / 2;
            Rectangle(dc, left, top, left + square, top + square);
            break;
        }
        case GutterSymbolKind::Number: {
            // Liegendes Rechteck ueber die Breite (1 px Luft zum Rand).
            const int width = std::max(4, maxWidth - 2);
            const int left = centerX - width / 2;
            const int top = centerY - height / 2;
            RoundRect(dc, left, top, left + width, top + height, 5, 5);
            if (numberFont) {
                const std::wstring number = std::to_wstring(symbol.number);
                // Innerhalb der Haarlinie; was nicht passt, wird abgeschnitten.
                RECT rect{left + 1, top + 1, left + width - 1, top + height - 1};
                HGDIOBJ oldFont = SelectObject(dc, numberFont);
                const int oldMode = SetBkMode(dc, TRANSPARENT);
                const COLORREF oldColor = SetTextColor(dc, TextColorOn(fill));
                DrawTextW(dc, number.c_str(), static_cast<int>(number.size()), &rect,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SetTextColor(dc, oldColor);
                SetBkMode(dc, oldMode);
                SelectObject(dc, oldFont);
            }
            break;
        }
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

GutterNumberFont::~GutterNumberFont() {
    if (font_) {
        DeleteObject(font_);
    }
}

HFONT GutterNumberFont::Get(HFONT uiFont, int symbolHeight) {
    if (!uiFont) {
        return nullptr;
    }
    if (font_ && uiFont == uiFont_ && symbolHeight == height_) {
        return font_;
    }
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
    LOGFONTW font{};
    GetObjectW(uiFont, sizeof(font), &font);
    // Zellenhoehe = Symbolhoehe ohne die Haarlinien: Ziffern fuellen das
    // Symbol, ohne es zu sprengen.
    font.lfHeight = std::max(6, symbolHeight - 2);
    font.lfWidth = 0;
    font_ = CreateFontIndirectW(&font);
    uiFont_ = uiFont;
    height_ = symbolHeight;
    return font_;
}

}  // namespace avtail
