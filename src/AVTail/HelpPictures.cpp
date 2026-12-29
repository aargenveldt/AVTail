#include "HelpPictures.h"

#include <commctrl.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <vector>

#include "ActivityMeter.h"
#include "GlyphDrawing.h"
#include "GutterSymbols.h"
#include "HelpDocument.h"
#include "IndicatorDrawing.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr COLORREF kWhite = RGB(255, 255, 255);

// Zeichenflaeche: 32-Bit-DIB, weiss vorbelegt.
class Canvas {
public:
    Canvas(int width, int height) : width_(width), height_(height) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;  // von oben nach unten
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        HDC screen = GetDC(nullptr);
        dc_ = CreateCompatibleDC(screen);
        ReleaseDC(nullptr, screen);
        bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits_), nullptr, 0);
        old_ = SelectObject(dc_, bitmap_);
        RECT all{0, 0, width, height};
        FillSolid(dc_, all, kWhite);
        SetBkMode(dc_, TRANSPARENT);
    }
    ~Canvas() {
        SelectObject(dc_, old_);
        DeleteObject(bitmap_);
        DeleteDC(dc_);
    }
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    HDC Dc() const { return dc_; }
    int Width() const { return width_; }
    int Height() const { return height_; }

    // Bitmap mit vormultipliziertem Alpha (RenderGlyph) auf weiss.
    void Blend(HBITMAP glyph, int x, int y, int size) {
        if (!glyph) {
            return;
        }
        HDC source = CreateCompatibleDC(dc_);
        HGDIOBJ old = SelectObject(source, glyph);
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        AlphaBlend(dc_, x, y, size, size, source, 0, 0, size, size, blend);
        SelectObject(source, old);
        DeleteDC(source);
        DeleteObject(glyph);
    }

    void Icon(HINSTANCE instance, int id, int size) {
        HICON icon =
            static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(id), IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
        if (icon) {
            DrawIconEx(dc_, (width_ - size) / 2, (height_ - size) / 2, icon, size, size, 0, nullptr, DI_NORMAL);
            DestroyIcon(icon);
        }
    }

    // 24-Bit-DIB von unten nach oben.
    std::string Dib() const {
        GdiFlush();
        const int stride = (width_ * 3 + 3) & ~3;
        BITMAPINFOHEADER header{};
        header.biSize = sizeof(header);
        header.biWidth = width_;
        header.biHeight = height_;
        header.biPlanes = 1;
        header.biBitCount = 24;
        header.biCompression = BI_RGB;
        header.biSizeImage = static_cast<DWORD>(stride * height_);
        std::string out(reinterpret_cast<const char*>(&header), sizeof(header));
        std::string row(static_cast<std::size_t>(stride), '\0');
        for (int y = height_ - 1; y >= 0; --y) {
            const std::uint32_t* source = bits_ + static_cast<std::size_t>(y) * width_;
            for (int x = 0; x < width_; ++x) {
                const std::uint32_t pixel = source[x];
                row[static_cast<std::size_t>(x) * 3] = static_cast<char>(pixel & 0xFF);
                row[static_cast<std::size_t>(x) * 3 + 1] = static_cast<char>((pixel >> 8) & 0xFF);
                row[static_cast<std::size_t>(x) * 3 + 2] = static_cast<char>((pixel >> 16) & 0xFF);
            }
            out += row;
        }
        return out;
    }

private:
    int width_;
    int height_;
    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ old_ = nullptr;
    std::uint32_t* bits_ = nullptr;
};

int IconSize(int dpi) {
    return dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
}

int Px(int value, int dpi) {
    return MulDiv(value, dpi, 96);
}

using Painter = std::function<void(Canvas&, HINSTANCE, int dpi)>;

struct PictureDef {
    int width;   // bei 96 DPI
    int height;
    Painter paint;
};

void GlyphPicture(Canvas& canvas, int dpi, COLORREF color, const GlyphDraw& draw) {
    const int size = IconSize(dpi);
    canvas.Blend(RenderGlyph(size, color, draw), (canvas.Width() - size) / 2, (canvas.Height() - size) / 2, size);
}

void GlyphLayersPicture(Canvas& canvas, int dpi, const std::vector<GlyphLayer>& layers) {
    const int size = IconSize(dpi);
    canvas.Blend(RenderGlyphLayers(size, layers), (canvas.Width() - size) / 2, (canvas.Height() - size) / 2, size);
}

void Indicator(Canvas& canvas, TabIndicators::Filter filter, bool idle, std::optional<COLORREF> color = {}) {
    RECT area{1, 1, canvas.Width() - 1, canvas.Height() - 1};
    DrawFilterSymbol(canvas.Dc(), area, filter, idle, color);
}

void Meter(Canvas& canvas, int dpi, int lit) {
    RECT area{Px(2, dpi), Px(1, dpi), canvas.Width() - Px(2, dpi), canvas.Height() - Px(1, dpi)};
    DrawActivityMeter(canvas.Dc(), area, lit);
}

void Gutter(Canvas& canvas, int dpi, GutterSymbolKind kind, int number) {
    static GutterNumberFont numberFont;
    const int height = Px(12, dpi);
    GutterSymbol symbol;
    symbol.kind = kind;
    symbol.number = number;
    PaintGutterSymbol(canvas.Dc(), symbol, canvas.Width() / 2, canvas.Height() / 2, canvas.Width() - 2, height,
                      numberFont.Get(static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)), height));
}

const std::map<std::wstring, PictureDef>& Pictures() {
    const COLORREF glyph = RGB(30, 30, 30);
    const COLORREF tailColor = RGB(0, 170, 0);
    const COLORREF offColor = RGB(150, 150, 150);
    const COLORREF slashColor = RGB(210, 30, 30);
    static const std::map<std::wstring, PictureDef> kPictures = {
        {L"indicator/tail", {14, 16, [](Canvas& c, HINSTANCE, int) { Indicator(c, TabIndicators::Filter::Tail, false); }}},
        {L"indicator/cf-tail",
         {14, 16, [](Canvas& c, HINSTANCE, int) { Indicator(c, TabIndicators::Filter::CurrentFileWithTail, false); }}},
        {L"indicator/cf",
         {14, 16, [](Canvas& c, HINSTANCE, int) { Indicator(c, TabIndicators::Filter::CurrentFileOnly, false); }}},
        {L"indicator/paused",
         {14, 16, [](Canvas& c, HINSTANCE, int) {
              Indicator(c, TabIndicators::Filter::Tail, false, kIndicatorIdleColor);
          }}},
        {L"indicator/none",
         {14, 16, [](Canvas& c, HINSTANCE, int) {
              RECT area{1, 1, c.Width() - 1, c.Height() - 1};
              DrawIdleCircle(c.Dc(), area);
          }}},
        {L"indicator/spool",
         {10, 16, [](Canvas& c, HINSTANCE, int dpi) {
              const int d = Px(6, dpi);
              const int x = (c.Width() - d) / 2;
              const int y = (c.Height() - d) / 2;
              HBRUSH brush = CreateSolidBrush(RGB(220, 0, 0));
              HGDIOBJ oldBrush = SelectObject(c.Dc(), brush);
              HGDIOBJ oldPen = SelectObject(c.Dc(), GetStockObject(NULL_PEN));
              Ellipse(c.Dc(), x, y, x + d + 1, y + d + 1);
              SelectObject(c.Dc(), oldPen);
              SelectObject(c.Dc(), oldBrush);
              DeleteObject(brush);
          }}},
        {L"meter/idle", {10, 16, [](Canvas& c, HINSTANCE, int dpi) { Meter(c, dpi, ActivityMeter::kIdle); }}},
        {L"meter/low", {10, 16, [](Canvas& c, HINSTANCE, int dpi) { Meter(c, dpi, 2); }}},
        {L"meter/full", {10, 16, [](Canvas& c, HINSTANCE, int dpi) { Meter(c, dpi, 5); }}},
        {L"button/start", {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FILTER_START, IconSize(dpi)); }}},
        {L"button/pause", {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FILTER_PAUSE, IconSize(dpi)); }}},
        {L"button/stop", {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FILTER_STOP, IconSize(dpi)); }}},
        {L"button/restart",
         {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FILTER_RESTART, IconSize(dpi)); }}},
        {L"button/clear", {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FILTER_CLEAR, IconSize(dpi)); }}},
        {L"button/favorites", {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FAVORITES, IconSize(dpi)); }}},
        {L"button/add", {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FAVORITE_ADD, IconSize(dpi)); }}},
        {L"button/word-wrap",
         {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_WORD_WRAP, IconSize(dpi)); }}},
        {L"button/collapse",
         {18, 18, [](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, RGB(0, 0, 0), [](HDC dc, int size) { DrawGlyphTriangle(dc, size, false, size / 5); });
          }}},
        {L"button/expand",
         {18, 18, [](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, RGB(0, 0, 0), [](HDC dc, int size) { DrawGlyphTriangle(dc, size, true, size / 5); });
          }}},
        {L"button/follow-always",
         {18, 18, [](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, kFollowGlyphColor, [](HDC dc, int size) { DrawGlyphFollow(dc, size, size); });
          }}},
        {L"button/follow-auto",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphLayersPicture(
                  c, dpi,
                  {GlyphLayer{kFollowGlyphColor, [](HDC dc, int size) { DrawGlyphFollow(dc, size, size * 5 / 8); }},
                   GlyphLayer{glyph, [](HDC dc, int size) { DrawGlyphAutoMark(dc, size); }}});
          }}},
        {L"button/follow-never",
         {18, 18, [offColor, slashColor](Canvas& c, HINSTANCE, int dpi) {
              GlyphLayersPicture(c, dpi,
                                 {GlyphLayer{offColor, [](HDC dc, int size) { DrawGlyphFollow(dc, size, size); }},
                                  GlyphLayer{slashColor, [](HDC dc, int size) { DrawGlyphSlash(dc, size); }}});
          }}},
        {L"input/regex",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L".*"); });
          }}},
        {L"input/text",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"Aaa"); });
          }}},
        {L"input/ignore-case",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"Ab"); });
          }}},
        {L"input/whole-word",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, glyph, [](HDC dc, int size) { DrawGlyphWholeWord(dc, size); });
          }}},
        {L"input/invert",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"!"); });
          }}},
        {L"input/list",
         {18, 18, [](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, RGB(0, 0, 0), [](HDC dc, int size) { DrawGlyphTriangle(dc, size, false, size / 3); });
          }}},
        {L"input/group-list",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"{\x2261"); });
          }}},
        {L"input/group-scoped",
         {18, 18, [glyph](Canvas& c, HINSTANCE, int dpi) {
              GlyphPicture(c, dpi, glyph, [](HDC dc, int size) { DrawGlyphText(dc, size, L"{\x2699"); });
          }}},
        {L"input/edit-group", {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_EDIT_GROUP, IconSize(dpi)); }}},
        {L"input/favorite",
         {18, 18, [](Canvas& c, HINSTANCE i, int dpi) { c.Icon(i, IDI_TB_FAVORITE_MARK, IconSize(dpi)); }}},
        {L"gutter/hit", {14, 14, [](Canvas& c, HINSTANCE, int dpi) { Gutter(c, dpi, GutterSymbolKind::Circle, 0); }}},
        {L"gutter/number", {14, 14, [](Canvas& c, HINSTANCE, int dpi) { Gutter(c, dpi, GutterSymbolKind::Number, 2); }}},
        {L"gutter/trigger", {14, 14, [](Canvas& c, HINSTANCE, int dpi) { Gutter(c, dpi, GutterSymbolKind::Trigger, 0); }}},
        {L"gutter/terminator",
         {14, 14, [](Canvas& c, HINSTANCE, int dpi) { Gutter(c, dpi, GutterSymbolKind::Terminator, 0); }}},
        {L"gutter/line-start",
         {14, 14, [](Canvas& c, HINSTANCE, int dpi) { Gutter(c, dpi, GutterSymbolKind::LineStart, 0); }}},
    };
    (void)tailColor;
    return kPictures;
}

}  // namespace

std::string RenderHelpPictureDib(HINSTANCE instance, const std::wstring& name, int dpi) {
    const auto& pictures = Pictures();
    const auto it = pictures.find(name);
    if (it == pictures.end()) {
        return {};
    }
    Canvas canvas(Px(it->second.width, dpi), Px(it->second.height, dpi));
    it->second.paint(canvas, instance, dpi);
    return canvas.Dib();
}

std::string HelpPictureRtf(HINSTANCE instance, const std::wstring& name, int dpi) {
    const std::string dib = RenderHelpPictureDib(instance, name, dpi);
    if (dib.size() < sizeof(BITMAPINFOHEADER)) {
        return {};
    }
    const auto* header = reinterpret_cast<const BITMAPINFOHEADER*>(dib.data());
    const int width = header->biWidth;
    const int height = header->biHeight;
    // Als EMF (\emfblip): RichEdit zeigt \dibitmap nicht an. Die Bildpunkte
    // werden mit StretchDIBits in eine Metafile gelegt.
    const RECT frame{0, 0, MulDiv(width, 2540, dpi), MulDiv(height, 2540, dpi)};  // 0,01 mm
    HDC dc = CreateEnhMetaFileW(nullptr, nullptr, &frame, nullptr);
    if (!dc) {
        return {};
    }
    BITMAPINFO info{};
    info.bmiHeader = *header;
    StretchDIBits(dc, 0, 0, width, height, 0, 0, width, height, dib.data() + sizeof(BITMAPINFOHEADER), &info,
                  DIB_RGB_COLORS, SRCCOPY);
    HENHMETAFILE metafile = CloseEnhMetaFile(dc);
    if (!metafile) {
        return {};
    }
    const UINT size = GetEnhMetaFileBits(metafile, 0, nullptr);
    std::string bytes(size, '\0');
    if (size == 0 || GetEnhMetaFileBits(metafile, size, reinterpret_cast<BYTE*>(bytes.data())) != size) {
        DeleteEnhMetaFile(metafile);
        return {};
    }
    DeleteEnhMetaFile(metafile);
    // Anzeigegroesse in twips: Bildpunkte bei `dpi`.
    const int widthTwips = MulDiv(width, 1440, dpi);
    const int heightTwips = MulDiv(height, 1440, dpi);
    std::string out = "{\\pict\\emfblip\\picw" + std::to_string(frame.right) + "\\pich" +
                      std::to_string(frame.bottom) + "\\picwgoal" + std::to_string(widthTwips) + "\\pichgoal" +
                      std::to_string(heightTwips) + "\n";
    static const char kHex[] = "0123456789abcdef";
    out.reserve(out.size() + bytes.size() * 2 + bytes.size() / 64 + 4);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto byte = static_cast<unsigned char>(bytes[i]);
        out += kHex[byte >> 4];
        out += kHex[byte & 15];
        if (i % 64 == 63) {
            out += '\n';
        }
    }
    out += "}";
    return out;
}

std::wstring HelpPictureHtml(HINSTANCE instance, const std::wstring& name, const std::wstring& alt) {
    const std::string dib = RenderHelpPictureDib(instance, name, 96);
    if (dib.size() < sizeof(BITMAPINFOHEADER)) {
        return {};
    }
    BITMAPFILEHEADER file{};
    file.bfType = 0x4D42;  // "BM"
    file.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    file.bfSize = static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + dib.size());
    const std::string bmp = std::string(reinterpret_cast<const char*>(&file), sizeof(file)) + dib;
    std::wstring escapedAlt;
    for (wchar_t c : alt) {
        escapedAlt += c == L'"' ? std::wstring(L"&quot;") : c == L'<' ? std::wstring(L"&lt;") : std::wstring(1, c);
    }
    return L"<img alt=\"" + escapedAlt + L"\" src=\"data:image/bmp;base64," + help::Base64(bmp) + L"\">";
}

}  // namespace avtail
