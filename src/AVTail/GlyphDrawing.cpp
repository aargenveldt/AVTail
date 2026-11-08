#include "GlyphDrawing.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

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

}  // namespace avtail
