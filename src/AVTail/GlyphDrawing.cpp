#include "GlyphDrawing.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>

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

}  // namespace avtail
