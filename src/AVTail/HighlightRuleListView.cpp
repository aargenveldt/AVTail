#include "HighlightRuleListView.h"

#include <algorithm>
#include <cmath>

#include "GlyphDrawing.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailHighlightRuleList";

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

constexpr COLORREF kInactiveSelection = RGB(204, 228, 247);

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
    instance_ = instance;
    uiFont_ = uiFont;
    patternFont_ = patternFont;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &HighlightRuleListView::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(WS_EX_CLIENTEDGE, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL, 0, 0, 0, 0,
                    parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, this);
    if (!hwnd_) {
        return false;
    }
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
    UpdateScrollBar();
    return true;
}

void HighlightRuleListView::BuildImages() {
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    iconSize_ = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;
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

int HighlightRuleListView::FrameHeight() const { return 2 * GetSystemMetrics(SM_CYEDGE); }

void HighlightRuleListView::SetEntries(const std::vector<HighlightRuleEntry>& entries, int current) {
    entries_ = entries;
    rowHeights_.assign(entries_.size(), -1);
    current_ = current >= 0 && current < static_cast<int>(entries_.size()) ? current : -1;
    first_ = std::min(first_, std::max(0, static_cast<int>(entries_.size()) - 1));
    if (current_ >= 0) {
        EnsureVisible(current_);
    }
    UpdateScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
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

int HighlightRuleListView::RowHeight(std::size_t index) {
    if (rowHeights_[index] < 0) {
        const int demo = FontHeight(hwnd_, DemoFont(entries_[index].rule.style)) + 6;
        rowHeights_[index] = std::max(standardRowHeight_, demo);
    }
    return rowHeights_[index];
}

int HighlightRuleListView::VisibleRowCount(int fromRow) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    int y = 0;
    int count = 0;
    for (int i = std::max(0, fromRow); i < static_cast<int>(entries_.size()); ++i) {
        y += RowHeight(static_cast<std::size_t>(i));
        if (y > client.bottom) {
            break;
        }
        ++count;
    }
    return std::max(1, count);
}

int HighlightRuleListView::RowAt(int y) {
    int top = 0;
    for (int i = first_; i < static_cast<int>(entries_.size()); ++i) {
        const int height = RowHeight(static_cast<std::size_t>(i));
        if (y >= top && y < top + height) {
            return i;
        }
        top += height;
    }
    return -1;
}

void HighlightRuleListView::EnsureVisible(int index) {
    if (index < 0) {
        return;
    }
    if (index < first_) {
        first_ = index;
    } else {
        while (first_ < index && index >= first_ + VisibleRowCount(first_)) {
            ++first_;
        }
    }
}

void HighlightRuleListView::UpdateScrollBar() {
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    info.nMin = 0;
    info.nMax = std::max(0, static_cast<int>(entries_.size()) - 1);
    info.nPage = entries_.empty() ? 1 : static_cast<UINT>(VisibleRowCount(first_));
    info.nPos = first_;
    SetScrollInfo(hwnd_, SB_VERT, &info, TRUE);
}

void HighlightRuleListView::Select(int index, bool notify) {
    if (entries_.empty()) {
        return;
    }
    index = std::clamp(index, 0, static_cast<int>(entries_.size()) - 1);
    current_ = index;
    EnsureVisible(index);
    UpdateScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (notify && onSelect_) {
        onSelect_(index);
    }
}

void HighlightRuleListView::Paint(HDC dc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    FillRect(dc, &client, GetSysColorBrush(COLOR_WINDOW));
    if (entries_.empty()) {
        // Hinweis in der leeren Liste.
        HGDIOBJ old = SelectObject(dc, uiFont_);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
        RECT text = client;
        InflateRect(&text, -8, -8);
        const std::wstring hint = LoadStr(IDS_HL_EMPTY_LIST);
        DrawTextW(dc, hint.c_str(), -1, &text, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        return;
    }
    int y = 0;
    for (int i = first_; i < static_cast<int>(entries_.size()) && y < client.bottom; ++i) {
        const int height = RowHeight(static_cast<std::size_t>(i));
        const RECT row{0, y, client.right, y + height};
        PaintRow(dc, row, entries_[static_cast<std::size_t>(i)], i == current_);
        y += height;
    }
}

void HighlightRuleListView::PaintRow(HDC dc, const RECT& rect, const HighlightRuleEntry& entry, bool selected) {
    const HighlightRule& rule = entry.rule;
    const bool focused = GetFocus() == hwnd_;
    const int demoLeft = std::max(static_cast<int>(rect.left) + 40, static_cast<int>(rect.right) - demoWidth_ - 4);
    RECT left{rect.left, rect.top, demoLeft - 2, rect.bottom - 1};
    if (selected && !focused) {
        // Ohne Fokus hellblau (wie der Explorer) - grau waere auf dem weissen
        // Grund kaum zu sehen.
        HBRUSH brush = CreateSolidBrush(kInactiveSelection);
        FillRect(dc, &left, brush);
        DeleteObject(brush);
    } else {
        FillRect(dc, &left, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    }
    // Trennlinie unter jedem Eintrag.
    const RECT line{rect.left, rect.bottom - 1, rect.right, rect.bottom};
    FillRect(dc, &line, GetSysColorBrush(COLOR_3DLIGHT));
    const RECT right{demoLeft - 2, rect.top, rect.right, rect.bottom - 1};
    FillRect(dc, &right, GetSysColorBrush(COLOR_WINDOW));

    // Symbole - stellungsgebunden.
    const int iconTop = rect.top + (rect.bottom - rect.top - iconSize_) / 2;
    auto slot = [&](int index, int image) {
        ImageList_Draw(images_, image, dc, rect.left + 4 + index * (iconSize_ + 2), iconTop, ILD_TRANSPARENT);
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
    const int textLeft = rect.left + 4 + kSymbolSlots * (iconSize_ + 2) + 6;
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

LRESULT CALLBACK HighlightRuleListView::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<HighlightRuleListView*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<HighlightRuleListView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT HighlightRuleListView::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            RECT client{};
            GetClientRect(hwnd_, &client);
            const int width = std::max(1, static_cast<int>(client.right));
            const int height = std::max(1, static_cast<int>(client.bottom));
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
            HGDIOBJ old = SelectObject(memory, bitmap);
            Paint(memory);
            BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
            SelectObject(memory, old);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_GETDLGCODE:
            return DLGC_WANTARROWS;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            SetFocus(hwnd_);
            const int row = RowAt(static_cast<short>(HIWORD(lParam)));
            if (row >= 0) {
                Select(row, true);
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (entries_.empty()) {
                return 0;
            }
            const int last = static_cast<int>(entries_.size()) - 1;
            const int page = VisibleRowCount(first_);
            switch (wParam) {
                case VK_UP: Select(current_ < 0 ? 0 : current_ - 1, true); return 0;
                case VK_DOWN: Select(current_ < 0 ? 0 : current_ + 1, true); return 0;
                case VK_PRIOR: Select(current_ < 0 ? 0 : current_ - page, true); return 0;
                case VK_NEXT: Select(current_ < 0 ? 0 : current_ + page, true); return 0;
                case VK_HOME: Select(0, true); return 0;
                case VK_END: Select(last, true); return 0;
                default: break;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        }
        case WM_VSCROLL: {
            const int last = std::max(0, static_cast<int>(entries_.size()) - 1);
            int target = first_;
            switch (LOWORD(wParam)) {
                case SB_LINEUP: --target; break;
                case SB_LINEDOWN: ++target; break;
                case SB_PAGEUP: target -= VisibleRowCount(first_); break;
                case SB_PAGEDOWN: target += VisibleRowCount(first_); break;
                case SB_TOP: target = 0; break;
                case SB_BOTTOM: target = last; break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: {
                    SCROLLINFO info{};
                    info.cbSize = sizeof(info);
                    info.fMask = SIF_TRACKPOS;
                    GetScrollInfo(hwnd_, SB_VERT, &info);
                    target = info.nTrackPos;
                    break;
                }
                default: break;
            }
            first_ = std::clamp(target, 0, last);
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            wheelRemainder_ += GET_WHEEL_DELTA_WPARAM(wParam);
            const int notches = wheelRemainder_ / WHEEL_DELTA;
            wheelRemainder_ %= WHEEL_DELTA;
            if (notches != 0) {
                const int last = std::max(0, static_cast<int>(entries_.size()) - 1);
                first_ = std::clamp(first_ - 3 * notches, 0, last);
                UpdateScrollBar();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
