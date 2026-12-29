#include "GlyphDrawing.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>

#include "AppSettings.h"

namespace avtail {

// Mehrere Ebenen uebereinander (z.B. grauer Pfeil + roter Querstrich): jede
// wird schwarz auf weiss gezeichnet, ihre Deckkraft aus der Helligkeit
// gewonnen und in ihrer Farbe ueber die bisherigen gelegt.
HBITMAP RenderGlyphLayers(int size, const std::vector<GlyphLayer>& layers) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;  // von oben nach unten.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC dc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    if (!bitmap || !dc) {
        if (dc) {
            DeleteDC(dc);
        }
        return bitmap;
    }
    const std::size_t count = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    // Ergebnis vormultipliziert, je Pixel B, G, R, A als 0..1.
    std::vector<float> result(count * 4, 0.0f);
    HGDIOBJ old = SelectObject(dc, bitmap);
    auto* pixels = static_cast<std::uint8_t*>(bits);
    for (const GlyphLayer& layer : layers) {
        const RECT all{0, 0, size, size};
        FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0, 0, 0));
        layer.draw(dc, size);
        GdiFlush();
        const float b = GetBValue(layer.color) / 255.0f;
        const float g = GetGValue(layer.color) / 255.0f;
        const float r = GetRValue(layer.color) / 255.0f;
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint8_t* p = pixels + i * 4;
            const float alpha = 1.0f - ((p[0] + p[1] + p[2]) / 3) / 255.0f;
            float* out = result.data() + i * 4;
            out[0] = b * alpha + out[0] * (1.0f - alpha);
            out[1] = g * alpha + out[1] * (1.0f - alpha);
            out[2] = r * alpha + out[2] * (1.0f - alpha);
            out[3] = alpha + out[3] * (1.0f - alpha);
        }
    }
    for (std::size_t i = 0; i < count * 4; ++i) {
        pixels[i] = static_cast<std::uint8_t>(std::lround(std::clamp(result[i], 0.0f, 1.0f) * 255.0f));
    }
    SelectObject(dc, old);
    DeleteDC(dc);
    return bitmap;
}

HBITMAP RenderGlyphSmooth(int size, COLORREF color, const GlyphDraw& draw) {
    constexpr int kFactor = 4;
    const int big = size * kFactor;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = big;
    info.bmiHeader.biHeight = -big;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bigBits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP bigBitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bigBits, nullptr, 0);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC dc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    if (!bigBitmap || !bitmap || !dc) {
        if (dc) {
            DeleteDC(dc);
        }
        if (bigBitmap) {
            DeleteObject(bigBitmap);
        }
        return bitmap;
    }
    HGDIOBJ old = SelectObject(dc, bigBitmap);
    const RECT all{0, 0, big, big};
    FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    draw(dc, big);
    GdiFlush();
    SelectObject(dc, old);
    DeleteDC(dc);
    const auto* source = static_cast<const std::uint8_t*>(bigBits);
    auto* target = static_cast<std::uint8_t*>(bits);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            int coverage = 0;
            for (int dy = 0; dy < kFactor; ++dy) {
                const std::uint8_t* row = source + (static_cast<std::size_t>(y * kFactor + dy) * big + x * kFactor) * 4;
                for (int dx = 0; dx < kFactor; ++dx) {
                    coverage += 255 - (row[dx * 4] + row[dx * 4 + 1] + row[dx * 4 + 2]) / 3;
                }
            }
            const int alpha = coverage / (kFactor * kFactor);
            std::uint8_t* p = target + (static_cast<std::size_t>(y) * size + x) * 4;
            p[0] = static_cast<std::uint8_t>(GetBValue(color) * alpha / 255);
            p[1] = static_cast<std::uint8_t>(GetGValue(color) * alpha / 255);
            p[2] = static_cast<std::uint8_t>(GetRValue(color) * alpha / 255);
            p[3] = static_cast<std::uint8_t>(alpha);
        }
    }
    DeleteObject(bigBitmap);
    return bitmap;
}

namespace {

// Gefuellte Flaeche und dicke Linie in Schwarz (fuer RenderGlyphSmooth).
void FillPolygon(HDC dc, const POINT* points, int count) {
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, points, count);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

void ThickLine(HDC dc, int x1, int y1, int x2, int y2, int width) {
    LOGBRUSH brush{BS_SOLID, RGB(0, 0, 0), 0};
    HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND, std::max(1, width), &brush, 0, nullptr);
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

int Part(int size, double fraction) { return static_cast<int>(std::lround(size * fraction)); }

}  // namespace

void DrawGlyphReference(HDC dc, int size) {
    // Pfeil nach rechts oben: Schaft von links unten, gefuellte Spitze.
    const int margin = Part(size, 0.14);
    const int right = size - margin;
    const int top = margin;
    const int head = Part(size, 0.46);
    const POINT tip[3] = {POINT{right, top}, POINT{right - head, top}, POINT{right, top + head}};
    FillPolygon(dc, tip, 3);
    ThickLine(dc, margin + Part(size, 0.04), size - margin - Part(size, 0.04), right - head / 3, top + head / 3,
              Part(size, 0.14));
}

void DrawGlyphReferenced(HDC dc, int size) {
    // Punkt links, drei Pfeile nach rechts (oben, mitte, unten).
    const int cx = Part(size, 0.19);
    const int cy = size / 2;
    const int radius = Part(size, 0.14);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, cx - radius, cy - radius, cx + radius + 1, cy + radius + 1);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    const int tipX = size - Part(size, 0.05);
    const int length = Part(size, 0.30);
    const int half = Part(size, 0.14);
    for (const double fraction : {0.17, 0.5, 0.83}) {
        const int y = Part(size, fraction);
        const POINT head[3] = {POINT{tipX, y}, POINT{tipX - length, y - half}, POINT{tipX - length, y + half}};
        FillPolygon(dc, head, 3);
        ThickLine(dc, cx, cy, tipX - length + Part(size, 0.04), y, Part(size, 0.10));
    }
}

void DrawGlyphPilcrow(HDC dc, int size) {
    // In Vierundsechzigsteln der Kantenlaenge; oben und unten derselbe
    // Abstand (8). Staemme anderthalb Pixel breit (bei 16 Pixeln): kraeftiger
    // als das Schriftzeichen, ohne die Nachbarsymbole zu erschlagen.
    auto part = [size](int units) { return size * units / 64; };
    const HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    // Gefuellter Bauch links, darueber der Querbalken bis zum rechten Stamm.
    HGDIOBJ oldBrush = SelectObject(dc, black);
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, part(12), part(8), part(38) + 1, part(32) + 1);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    const RECT bar{part(25), part(8), part(52), part(13)};
    const RECT belly{part(25), part(8), part(34), part(32)};
    const RECT leftStem{part(28), part(8), part(34), part(56)};
    const RECT rightStem{part(42), part(8), part(48), part(56)};
    for (const RECT& r : {bar, belly, leftStem, rightStem}) {
        FillRect(dc, &r, black);
    }
}

// Ein von der Anwendung gezeichnetes Symbol ([12] Rueckfrage 10: Text-
// Symbole und Dreiecke): schwarz auf weiss gezeichnet (Schrift mit
// Graustufen-Glaettung), daraus ein vormultiplizierter Alphakanal - so
// erscheint es auf jedem Hintergrund sauber.
HBITMAP RenderGlyph(int size, COLORREF color, const GlyphDraw& draw) {
    return RenderGlyphLayers(size, {GlyphLayer{color, draw}});
}

// "Follow Filter Tail": Dreieck nach unten auf einen waagerechten Strich -
// "ans Ende und dort bleiben". `width`: genutzte Breite von links (Platz
// fuer das "A" der Automatik).
void DrawGlyphFollow(HDC dc, int size, int width) {
    const int inset = std::max(1, size / 8);
    const int left = inset;
    const int right = std::max(left + 4, width - inset);
    const int height = (right - left) / 2 + 1;
    const int bar = std::max(2, size / 7);
    const int gap = std::max(1, size / 16);
    const int top = (size - height - gap - bar) / 2;
    POINT points[3] = {POINT{left, top}, POINT{right, top}, POINT{(left + right) / 2, top + height}};
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(BLACK_PEN));
    Polygon(dc, points, 3);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    const RECT line{left, top + height + gap, right + 1, top + height + gap + bar};
    FillRect(dc, &line, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
}

// "Paused" ([14]): zwei senkrechte Balken.
void DrawGlyphPause(HDC dc, int size) {
    const int inset = std::max(2, size / 5);
    const int bar = std::max(2, (size - 2 * inset) / 3);
    const int gap = std::max(2, size - 2 * inset - 2 * bar);
    const int left = (size - 2 * bar - gap) / 2;
    const RECT first{left, inset, left + bar, size - inset};
    const RECT second{left + bar + gap, inset, left + 2 * bar + gap, size - inset};
    FillRect(dc, &first, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    FillRect(dc, &second, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
}

// Text so gross wie moeglich in die Symbolflaeche (fett), mittig.
void DrawGlyphText(HDC dc, int size, const wchar_t* text, int top, int bottom) {
    if (bottom < 0) {
        bottom = size;
    }
    int height = bottom - top;
    HFONT font = nullptr;
    SIZE extent{};
    for (; height > 4; --height) {
        font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                           CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HGDIOBJ old = SelectObject(dc, font);
        GetTextExtentPoint32W(dc, text, static_cast<int>(wcslen(text)), &extent);
        SelectObject(dc, old);
        if (extent.cx <= size) {
            break;
        }
        DeleteObject(font);
        font = nullptr;
    }
    if (!font) {
        return;
    }
    HGDIOBJ old = SelectObject(dc, font);
    RECT box{0, top, size, bottom};
    DrawTextW(dc, text, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
}

void DrawGlyphTriangle(HDC dc, int size, bool up, int inset) {
    const int left = inset;
    const int right = size - inset;
    const int height = (right - left) / 2 + 1;
    const int top = (size - height) / 2;
    POINT points[3];
    if (up) {
        points[0] = POINT{left, top + height};
        points[1] = POINT{right, top + height};
        points[2] = POINT{(left + right) / 2, top};
    } else {
        points[0] = POINT{left, top};
        points[1] = POINT{right, top};
        points[2] = POINT{(left + right) / 2, top + height};
    }
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(BLACK_PEN));
    Polygon(dc, points, 3);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

// "ab" mit darunterliegender eckiger Klammer ([12]: ganzes Wort).
void DrawGlyphWholeWord(HDC dc, int size) {
    const int bracket = std::max(2, size / 6);
    DrawGlyphText(dc, size, L"ab", 0, size - bracket - 1);
    const int line = std::max(1, size / 16);
    const RECT bottom{1, size - line - 1, size - 1, size - 1};
    const RECT left{1, size - bracket - 1, 1 + line, size - 1};
    const RECT right{size - 1 - line, size - bracket - 1, size - 1, size - 1};
    for (const RECT& r : {bottom, left, right}) {
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    }
}

void DrawGlyphMatchOnly(HDC dc, int size) {
    const HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    const int line = std::max(1, size / 12);
    const int box = size / 2;
    const int boxLeft = (size - box) / 2;
    const int boxTop = (size - box) / 2;
    const int baseline = boxTop + box;  // die Striche auf Hoehe der Kaestchen-Unterkante.
    const RECT left{1, baseline - line, boxLeft, baseline};
    const RECT right{boxLeft + box, baseline - line, size - 1, baseline};
    FillRect(dc, &left, black);
    FillRect(dc, &right, black);
    const RECT frame{boxLeft, boxTop, boxLeft + box, boxTop + box};
    FrameRect(dc, &frame, black);
    if (line > 1) {
        const RECT inner{frame.left + 1, frame.top + 1, frame.right - 1, frame.bottom - 1};
        FrameRect(dc, &inner, black);
    }
}

void DrawGlyphWholeLine(HDC dc, int size) {
    const HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    const int box = size / 2;
    const int top = (size - box) / 2;
    const RECT frame{1, top, size - 1, top + box};
    FrameRect(dc, &frame, black);
    if (size >= 24) {
        const RECT inner{frame.left + 1, frame.top + 1, frame.right - 1, frame.bottom - 1};
        FrameRect(dc, &inner, black);
    }
}

void DrawGlyphPieSlice(HDC dc, int size, int slice) {
    const double pi = 3.14159265358979;
    const double from = slice * pi / 3.0;
    const double to = (slice + 1) * pi / 3.0;
    const int c = size / 2;
    const int r = size / 2 - 1;
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(BLACK_PEN));
    Pie(dc, c - r, c - r, c + r + 1, c + r + 1, c + static_cast<int>(r * 2 * std::cos(from)),
        c - static_cast<int>(r * 2 * std::sin(from)), c + static_cast<int>(r * 2 * std::cos(to)),
        c - static_cast<int>(r * 2 * std::sin(to)));
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

COLORREF ReferenceGlyphColor() {
    return CurrentSettings().referenceSymbolColor;
}

COLORREF ReferencedGlyphColor() {
    return CurrentSettings().referencedSymbolColor;
}

COLORREF ReferenceTint() {
    return CurrentSettings().referenceTint;
}

COLORREF ReferencedTint() {
    return CurrentSettings().referencedTint;
}

HBRUSH ReferenceTintBrush(bool referenced) {
    static HBRUSH brushes[2] = {};
    static COLORREF colors[2] = {};
    const int index = referenced ? 1 : 0;
    const COLORREF color = referenced ? ReferencedTint() : ReferenceTint();
    if (!brushes[index] || colors[index] != color) {
        if (brushes[index]) {
            DeleteObject(brushes[index]);
        }
        brushes[index] = CreateSolidBrush(color);
        colors[index] = color;
    }
    return brushes[index];
}

// Aus FilterPanel.cpp hierher verschoben ([23]: auch fuer die Laufzeitbilder der Hilfe).
// Kleines "A" (Automatik) unten rechts.
void DrawGlyphAutoMark(HDC dc, int size) {
    LOGFONTW font{};
    font.lfHeight = -std::max(8, size * 5 / 8);
    font.lfWeight = FW_BOLD;
    font.lfQuality = ANTIALIASED_QUALITY;
    wcscpy_s(font.lfFaceName, L"Segoe UI");
    HFONT handle = CreateFontIndirectW(&font);
    HGDIOBJ old = SelectObject(dc, handle);
    RECT area{size / 2, 0, size + 1, size + 1};
    DrawTextW(dc, L"A", 1, &area, DT_RIGHT | DT_BOTTOM | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(handle);
}

// Roter Querstrich von links oben nach rechts unten ("nie").
void DrawGlyphSlash(HDC dc, int size) {
    HPEN pen = CreatePen(PS_SOLID, std::max(2, size / 8), RGB(0, 0, 0));
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, 2, 2, nullptr);
    LineTo(dc, size - 2, size - 2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

}  // namespace avtail
