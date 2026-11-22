#include "HighlightRuleListView.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "GlyphDrawing.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

// Indizes in der Image-Liste - zugleich die Reihenfolge der Symbolplaetze.
enum : int {
    kImgRegex,
    kImgText,
    kImgIgnoreCase,
    kImgWholeWord,
    kImgInvert,
    kImgMatchOnly,
    kImgWholeLine,
    kImgAlways,
};
constexpr int kSymbolSlots = 6;  // Modus, Ignore Case, Whole word, Invert, Art, Always.

// Der Demotext ([12]: "drei Worte"); das mittlere ist der "Treffer".
constexpr const wchar_t* kDemoWords[3] = {L"Lorem ", L"ipsum", L" dolor"};

int FontHeight(HWND hwnd, HFONT font) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(metrics.tmHeight);
}

}  // namespace

HighlightRuleListView::~HighlightRuleListView() {
    if (images_) {
        ImageList_Destroy(images_);
    }
    for (auto& [key, font] : demoFonts_) {
        DeleteObject(font);
    }
}

bool HighlightRuleListView::Create(HWND parent, HINSTANCE instance, int id, HFONT uiFont, HFONT patternFont) {
    patternFont_ = patternFont;
    return CheckListView::Create(parent, instance, id, uiFont);
}

void HighlightRuleListView::OnCreated() {
    BuildImages();
    baseDemoPoints_ = TextViewBase::kDefaultFontPointSize;
    const int demoHeight = FontHeight(hwnd_, DemoFont(HighlightStyle{}));
    standardRowHeight_ =
        std::max({iconSize_, FontHeight(hwnd_, uiFont_), FontHeight(hwnd_, patternFont_), demoHeight}) + 6;
    // Der Demotext in der Standardschrift plus Luft fuer groessere Schriften.
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, DemoFont(HighlightStyle{}));
    SIZE extent{};
    const std::wstring demo = std::wstring(kDemoWords[0]) + kDemoWords[1] + kDemoWords[2];
    GetTextExtentPoint32W(dc, demo.c_str(), static_cast<int>(demo.size()), &extent);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    demoWidth_ = static_cast<int>(extent.cx) * 3 / 2 + 12;
}

void HighlightRuleListView::BuildImages() {
    images_ = ImageList_Create(iconSize_, iconSize_, ILC_COLOR32, 8, 0);
    const COLORREF glyph = RGB(30, 30, 30);
    auto add = [this](HBITMAP bitmap) {
        ImageList_Add(images_, bitmap, nullptr);
        DeleteObject(bitmap);
    };
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L".*"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"Aaa"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"Ab"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphWholeWord(d, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"!"); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphMatchOnly(d, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphWholeLine(d, size); }));
    add(RenderGlyph(iconSize_, glyph, [](HDC d, int size) { DrawGlyphText(d, size, L"\x2200"); }));
}

void HighlightRuleListView::SetEntries(const std::vector<HighlightRuleEntry>& entries, int current,
                                       std::vector<bool> marked) {
    entries_ = entries;
    SetRows(current, std::move(marked));
}

int HighlightRuleListView::ComputeRowHeight(int row) {
    return FontHeight(hwnd_, DemoFont(entries_[static_cast<std::size_t>(row)].rule.style)) + 6;
}

int HighlightRuleListView::SymbolsLeft() const { return ContentLeft() + 4; }

int HighlightRuleListView::PatternLeft() const { return SymbolsLeft() + kSymbolSlots * (iconSize_ + 2) + 2; }

int HighlightRuleListView::DemoLeft(int rowsRight) const {
    return std::max(PatternLeft() + 40, rowsRight - demoWidth_ - 4);
}

std::vector<CheckListView::HeaderColumn> HighlightRuleListView::Columns(int rowsRight) const {
    // Wie die Zeilen: Options, Suchtext/-ausdruck, Demo.
    const int pattern = PatternLeft() - 2;
    const int demo = DemoLeft(rowsRight) - 2;
    return {HeaderColumn{IDS_HL_COL_OPTIONS, ContentLeft(), pattern},
            HeaderColumn{IDS_HL_COL_PATTERN, pattern, demo},
            HeaderColumn{IDS_HL_COL_DEMO, demo, rowsRight}};
}

std::wstring HighlightRuleListView::EmptyHint() const { return LoadStr(IDS_HL_EMPTY_LIST); }

std::wstring HighlightRuleListView::CellTip(int row, int x, int top, int bottom, RECT& part) {
    const HighlightRule& rule = entries_[static_cast<std::size_t>(row)].rule;
    const int symbolsRight = PatternLeft() - 2;  // Spaltengrenze wie im Kopf.
    const int demoLeft = DemoLeft(RowsRight());
    if (x >= SymbolsLeft() && x < symbolsRight) {
        const int slot = std::min(kSymbolSlots - 1, (x - SymbolsLeft()) / (iconSize_ + 2));
        const int left = SymbolsLeft() + slot * (iconSize_ + 2);
        part = RECT{left, top, left + iconSize_ + 2, bottom};
        const bool regex = rule.mode == SearchMode::Regex;
        const bool matches = rule.scope == RuleScope::Matches;
        UINT id = 0;
        switch (slot) {
            case 0: id = regex ? IDS_HL_TIP_REGEX : IDS_HL_TIP_TEXT; break;
            case 1: id = rule.caseInsensitive ? IDS_HL_TIP_IGNORE_CASE : IDS_HL_TIP_MATCH_CASE; break;
            case 2:
                id = regex ? IDS_HL_TIP_WHOLE_WORD_NA
                           : rule.wholeWord ? IDS_HL_TIP_WHOLE_WORD : IDS_HL_TIP_NOT_WHOLE_WORD;
                break;
            case 3: id = rule.invert ? IDS_HL_TIP_INVERT : IDS_HL_TIP_NOT_INVERT; break;
            case 4: id = matches ? IDS_HL_TIP_SCOPE_MATCH : IDS_HL_TIP_SCOPE_LINE; break;
            case 5:
                id = !matches ? IDS_HL_TIP_ALWAYS_NA
                              : rule.highlightAlways ? IDS_HL_TIP_ALWAYS : IDS_HL_TIP_NOT_ALWAYS;
                break;
            default: break;
        }
        return id ? LoadStr(id) : std::wstring();
    }
    if (x >= symbolsRight && x < demoLeft - 2) {
        part = RECT{symbolsRight, top, demoLeft - 2, bottom};
        return rule.pattern;
    }
    return {};  // Demotext: kein Tooltip ([12]).
}

void HighlightRuleListView::PaintRow(HDC dc, const RECT& rect, int row, bool selected, bool focused) {
    const HighlightRule& rule = entries_[static_cast<std::size_t>(row)].rule;
    const int demoLeft = static_cast<int>(rect.left) + DemoLeft(static_cast<int>(rect.right - rect.left));
    FillRowBackground(dc, RECT{rect.left, rect.top, demoLeft - 2, rect.bottom - 1}, row, selected, focused);
    // Trennlinie unter jedem Eintrag.
    const RECT line{rect.left, rect.bottom - 1, rect.right, rect.bottom};
    FillRect(dc, &line, GetSysColorBrush(COLOR_3DLIGHT));
    const RECT right{demoLeft - 2, rect.top, rect.right, rect.bottom - 1};
    FillRect(dc, &right, GetSysColorBrush(COLOR_WINDOW));
    // Symbole - stellungsgebunden.
    const int iconTop = rect.top + (rect.bottom - rect.top - iconSize_) / 2;
    auto slot = [&](int index, int image) {
        ImageList_Draw(images_, image, dc, rect.left + SymbolsLeft() + index * (iconSize_ + 2), iconTop,
                       ILD_TRANSPARENT);
    };
    slot(0, rule.mode == SearchMode::Regex ? kImgRegex : kImgText);
    if (rule.caseInsensitive) {
        slot(1, kImgIgnoreCase);
    }
    if (rule.wholeWord && rule.mode == SearchMode::PlainText) {
        slot(2, kImgWholeWord);
    }
    if (rule.invert) {
        slot(3, kImgInvert);
    }
    slot(4, rule.scope == RuleScope::Matches ? kImgMatchOnly : kImgWholeLine);
    if (rule.highlightAlways && rule.scope == RuleScope::Matches) {
        slot(5, kImgAlways);
    }

    // Suchtext/-ausdruck, "..." wenn zu lang.
    const int textLeft = rect.left + PatternLeft() + 4;
    RECT text{textLeft, rect.top, demoLeft - 8, rect.bottom - 1};
    if (text.right > text.left) {
        HGDIOBJ old = SelectObject(dc, patternFont_);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(selected && focused ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
        DrawTextW(dc, rule.pattern.c_str(), static_cast<int>(rule.pattern.size()), &text,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, old);
    }

    // Demotext.
    RECT demo{demoLeft, rect.top + 2, rect.right - 4, rect.bottom - 3};
    PaintDemo(dc, demo, rule);
    if (selected) {
        RECT frame{demoLeft - 1, rect.top + 1, rect.right - 3, rect.bottom - 2};
        FrameRect(dc, &frame, GetSysColorBrush(COLOR_HIGHLIGHT));
    }
}

HFONT HighlightRuleListView::DemoFont(const HighlightStyle& style) {
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    double points = baseDemoPoints_;
    if (style.fontSize) {
        points = style.fontSize->kind == FontSizeSpec::Kind::Absolute
                     ? style.fontSize->absolutePoints
                     : baseDemoPoints_ * (1.0 + 0.1 * style.fontSize->relativeSteps);
    }
    const int height = std::max(1, static_cast<int>(std::lround(points * dpi / 72.0)));
    const Decoration decoration = style.decoration.value_or(Decoration::None);
    const std::wstring face = style.fontFamily ? *style.fontFamily : TextViewBase::DefaultFontFace();
    const FontKey key{face, height, HasDecoration(decoration, Decoration::Bold),
                      HasDecoration(decoration, Decoration::Italic), HasDecoration(decoration, Decoration::Underline),
                      HasDecoration(decoration, Decoration::Strikethrough)};
    if (auto it = demoFonts_.find(key); it != demoFonts_.end()) {
        return it->second;
    }
    LOGFONTW logFont{};
    logFont.lfHeight = -height;
    logFont.lfWeight = std::get<2>(key) ? FW_BOLD : FW_NORMAL;
    logFont.lfItalic = std::get<3>(key);
    logFont.lfUnderline = std::get<4>(key);
    logFont.lfStrikeOut = std::get<5>(key);
    logFont.lfCharSet = DEFAULT_CHARSET;
    logFont.lfQuality = CLEARTYPE_QUALITY;
    logFont.lfPitchAndFamily = style.fontFamily ? DEFAULT_PITCH : FIXED_PITCH | FF_MODERN;
    wcsncpy_s(logFont.lfFaceName, face.c_str(), LF_FACESIZE - 1);
    HFONT font = CreateFontIndirectW(&logFont);
    demoFonts_[key] = font;
    return font;
}

void HighlightRuleListView::PaintDemo(HDC dc, const RECT& rect, const HighlightRule& rule) {
    const HighlightStyle& style = rule.style;
    const bool wholeLine = rule.scope == RuleScope::WholeLine;
    const COLORREF defaultText = GetSysColor(COLOR_WINDOWTEXT);
    const COLORREF defaultBack = GetSysColor(COLOR_WINDOW);
    const COLORREF text = style.foreground.value_or(defaultText);
    const COLORREF back = style.background.value_or(defaultBack);
    const Decoration decoration = style.decoration.value_or(Decoration::None);
    HFONT plain = DemoFont(HighlightStyle{});
    HFONT styled = DemoFont(style);

    const int saved = SaveDC(dc);
    IntersectClipRect(dc, rect.left, rect.top, rect.right, rect.bottom);
    HBRUSH backBrush = CreateSolidBrush(wholeLine ? back : defaultBack);
    FillRect(dc, &rect, backBrush);
    DeleteObject(backBrush);

    // Gemeinsame Grundlinie ([10]): groesster Ober- und Unterlaengenbedarf.
    TEXTMETRICW plainMetrics{};
    TEXTMETRICW styledMetrics{};
    SelectObject(dc, plain);
    GetTextMetricsW(dc, &plainMetrics);
    SelectObject(dc, styled);
    GetTextMetricsW(dc, &styledMetrics);
    const int ascent = std::max(plainMetrics.tmAscent, styledMetrics.tmAscent);
    const int descent = std::max(plainMetrics.tmDescent, styledMetrics.tmDescent);
    const int baseline = rect.top + (rect.bottom - rect.top - ascent - descent) / 2 + ascent;
    // "gesperrt": etwas Abstand zwischen den Zeichen.
    const int spacing = HasDecoration(decoration, Decoration::LetterSpaced)
                            ? std::max(1, static_cast<int>(styledMetrics.tmAveCharWidth) / 3)
                            : 0;

    SetBkMode(dc, TRANSPARENT);
    SetTextAlign(dc, TA_BASELINE | TA_LEFT);
    int x = rect.left + 4;
    for (int word = 0; word < 3; ++word) {
        const bool isStyled = wholeLine || word == 1;
        SelectObject(dc, isStyled ? styled : plain);
        SetTextCharacterExtra(dc, isStyled ? spacing : 0);
        const wchar_t* w = kDemoWords[word];
        const int length = static_cast<int>(wcslen(w));
        SIZE extent{};
        GetTextExtentPoint32W(dc, w, length, &extent);
        if (isStyled && !wholeLine) {
            HBRUSH brush = CreateSolidBrush(back);
            const RECT box{x, baseline - ascent, x + static_cast<int>(extent.cx), baseline + descent};
            FillRect(dc, &box, brush);
            DeleteObject(brush);
        }
        SetTextColor(dc, isStyled ? text : defaultText);
        TextOutW(dc, x, baseline, w, length);
        if (isStyled && HasDecoration(decoration, Decoration::DoubleStrikethrough)) {
            // Zwei Linien statt einer (GDI kennt nur die einfache).
            const int thickness = std::max(1, static_cast<int>(styledMetrics.tmHeight) / 16);
            const int middle = baseline - static_cast<int>(styledMetrics.tmAscent) / 3;
            HBRUSH brush = CreateSolidBrush(text);
            const RECT upper{x, middle - 2 * thickness, x + static_cast<int>(extent.cx), middle - thickness};
            const RECT lower{x, middle + thickness, x + static_cast<int>(extent.cx), middle + 2 * thickness};
            FillRect(dc, &upper, brush);
            FillRect(dc, &lower, brush);
            DeleteObject(brush);
        }
        x += extent.cx;
    }
    RestoreDC(dc, saved);
}

}  // namespace avtail
