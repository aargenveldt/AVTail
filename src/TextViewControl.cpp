#include "TextViewControl.h"

#include <algorithm>
#include <cwchar>

namespace avtail {

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailTextView";
constexpr int kDefaultFontPointSize = 10;
constexpr COLORREF kTextColor = RGB(0, 0, 0);
constexpr COLORREF kBackgroundColor = RGB(255, 255, 255);

// Font fallback chain from the feature spec: Cascadia Mono if installed,
// else Consolas, else Courier New. Checked in this order because later
// entries are progressively older/more universally present on Windows.
constexpr const wchar_t* kFontFallbackChain[] = {L"Cascadia Mono", L"Consolas", L"Courier New"};

int CALLBACK RecordFontFound(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    *reinterpret_cast<bool*>(lParam) = true;
    return 0;  // Stop enumeration - one match is enough to know the face exists.
}

bool FontFaceExists(HDC dc, const wchar_t* faceName) {
    LOGFONTW query{};
    query.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(query.lfFaceName, faceName, LF_FACESIZE - 1);
    bool found = false;
    EnumFontFamiliesExW(dc, &query, RecordFontFound, reinterpret_cast<LPARAM>(&found), 0);
    return found;
}

int MeasureTextWidth(HDC dc, const std::wstring& text) {
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    return static_cast<int>(size.cx);
}

}  // namespace

TextViewControl::TextViewControl() = default;

TextViewControl::~TextViewControl() {
    // WM_DESTROY (which releases font_/the back buffer via OnDestroy())
    // normally fires through the owning window's own teardown. If this
    // object outlives that - e.g. it is destroyed without its parent ever
    // having been destroyed - DestroyWindow() here still drives that same
    // path instead of leaving the HWND dangling from this object's view.
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

void TextViewControl::RegisterWindowClass(HINSTANCE instance) {
    static bool registered = false;
    if (registered) {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = StaticWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    // No class background brush: WM_ERASEBKGND is suppressed and WM_PAINT
    // repaints every pixel itself (see the class comment on backBufferDc_).
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&wc);
    registered = true;
}

HWND TextViewControl::Create(HWND parent, HINSTANCE instance, int id, int x, int y, int width,
                              int height) {
    RegisterWindowClass(instance);
    CreateWindowExW(WS_EX_CLIENTEDGE, kWindowClassName, L"",
                     WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP, x, y, width,
                     height, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance,
                     this);
    // hwnd_ is already set by WM_NCCREATE (StaticWndProc) by the time
    // CreateWindowExW returns.
    return hwnd_;
}

LRESULT CALLBACK TextViewControl::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TextViewControl* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<TextViewControl*>(createStruct->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<TextViewControl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        return self->WndProc(msg, wParam, lParam);
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

LRESULT TextViewControl::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            OnCreate();
            return 0;
        case WM_DESTROY:
            OnDestroy();
            return 0;
        case WM_SIZE:
            OnSize(LOWORD(lParam), HIWORD(lParam));
            return 0;
        case WM_PAINT:
            OnPaint();
            return 0;
        case WM_ERASEBKGND:
            return 1;  // WM_PAINT repaints every pixel itself - see class comment.
        case WM_VSCROLL:
            OnVScroll(wParam);
            return 0;
        case WM_HSCROLL:
            OnHScroll(wParam);
            return 0;
        case WM_KEYDOWN:
            OnKeyDown(wParam);
            return 0;
        case WM_MOUSEWHEEL:
            OnMouseWheel(static_cast<short>(HIWORD(wParam)));
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd_);
            return 0;
        case WM_GETDLGCODE:
            // Claim arrow/page/home/end keys so a future dialog-based host
            // (IsDialogMessage) does not intercept them before we see them -
            // harmless today, since main.cpp uses a plain message loop.
            return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        default:
            return DefWindowProc(hwnd_, msg, wParam, lParam);
    }
}

void TextViewControl::OnCreate() {
    EnsureFont();
    backBufferDc_ = CreateCompatibleDC(nullptr);
}

void TextViewControl::OnDestroy() {
    ReleaseBackBuffer();
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
}

void TextViewControl::EnsureFont() {
    if (font_) {
        return;
    }
    HDC screenDc = GetDC(nullptr);

    const wchar_t* chosenFace = nullptr;
    for (const wchar_t* candidate : kFontFallbackChain) {
        if (FontFaceExists(screenDc, candidate)) {
            chosenFace = candidate;
            break;
        }
    }

    LOGFONTW logFont{};
    logFont.lfHeight = -MulDiv(kDefaultFontPointSize, GetDeviceCaps(screenDc, LOGPIXELSY), 72);
    logFont.lfWeight = FW_NORMAL;
    logFont.lfCharSet = DEFAULT_CHARSET;
    logFont.lfOutPrecision = OUT_TT_PRECIS;
    logFont.lfQuality = CLEARTYPE_QUALITY;
    // FIXED_PITCH|FF_MODERN: if none of the fallback chain's faces are
    // installed, this still steers GDI's own substitution towards some
    // monospace font instead of a proportional default.
    logFont.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    if (chosenFace) {
        wcsncpy_s(logFont.lfFaceName, chosenFace, LF_FACESIZE - 1);
    }
    font_ = CreateFontIndirectW(&logFont);

    HFONT oldFont = static_cast<HFONT>(SelectObject(screenDc, font_));
    TEXTMETRICW metrics{};
    GetTextMetricsW(screenDc, &metrics);
    lineHeightPx_ = metrics.tmHeight + metrics.tmExternalLeading;
    charWidthPx_ = metrics.tmAveCharWidth;
    SelectObject(screenDc, oldFont);

    ReleaseDC(nullptr, screenDc);
}

void TextViewControl::SetLines(std::vector<std::wstring> lines) {
    EnsureFont();
    lines_ = std::move(lines);
    RecomputeMaxLineWidth();
    horizontalScrollPx_ = 0;
    UpdateHorizontalScrollBar();
    // Jump to (and thereby start following) the last line - see the header
    // comment on why this, rather than starting at the top, is the default
    // here. ScrollVerticalTo() itself sets autoScroll_ once it detects the
    // new position is the bottom, so no separate assignment is needed.
    topLine_ = 0;
    ScrollVerticalTo(MaxTopLine());
}

void TextViewControl::AppendLines(std::vector<std::wstring> newLines) {
    if (newLines.empty()) {
        return;
    }
    HDC dc = GetDC(hwnd_);
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    for (auto& line : newLines) {
        maxLineWidthPx_ = std::max(maxLineWidthPx_, MeasureTextWidth(dc, line));
        lines_.push_back(std::move(line));
    }
    SelectObject(dc, oldFont);
    ReleaseDC(hwnd_, dc);

    UpdateHorizontalScrollBar();
    // Auto-scroll follows the new tail; otherwise the current position is
    // left alone (only the scrollbar's range grows) - see header comment.
    ScrollVerticalTo(autoScroll_ ? MaxTopLine() : topLine_);
}

void TextViewControl::SetAutoScroll(bool enabled) {
    autoScroll_ = enabled;
    if (enabled) {
        ScrollVerticalTo(MaxTopLine());
    }
}

void TextViewControl::RecomputeMaxLineWidth() {
    maxLineWidthPx_ = 0;
    if (lines_.empty()) {
        return;
    }
    HDC dc = GetDC(hwnd_);
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    for (const auto& line : lines_) {
        maxLineWidthPx_ = std::max(maxLineWidthPx_, MeasureTextWidth(dc, line));
    }
    SelectObject(dc, oldFont);
    ReleaseDC(hwnd_, dc);
}

int TextViewControl::VisibleLineCount() const {
    if (lineHeightPx_ <= 0) {
        return 1;
    }
    return std::max(1, clientHeightPx_ / lineHeightPx_);
}

int TextViewControl::MaxTopLine() const {
    return std::max(0, static_cast<int>(lines_.size()) - VisibleLineCount());
}

int TextViewControl::MaxHorizontalScroll() const {
    return std::max(0, maxLineWidthPx_ - clientWidthPx_);
}

void TextViewControl::UpdateVerticalScrollBar() {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = lines_.empty() ? 0 : static_cast<int>(lines_.size()) - 1;
    si.nPage = static_cast<UINT>(VisibleLineCount());
    si.nPos = topLine_;
    // No SIF_DISABLENOSCROLL: Windows hides the bar on its own whenever
    // nMax - nPage + 1 <= nMin, i.e. whenever all content already fits -
    // exactly the "no scrollbar unless needed" behavior the spec asks for.
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void TextViewControl::UpdateHorizontalScrollBar() {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = maxLineWidthPx_ > 0 ? maxLineWidthPx_ - 1 : 0;
    si.nPage = static_cast<UINT>(clientWidthPx_);
    si.nPos = horizontalScrollPx_;
    SetScrollInfo(hwnd_, SB_HORZ, &si, TRUE);
}

void TextViewControl::ScrollVerticalTo(int newTopLine) {
    const int maxTop = MaxTopLine();
    newTopLine = std::clamp(newTopLine, 0, maxTop);

    // Default policy transitions from the feature spec: scrolling away from
    // the bottom while following leaves auto-scroll ("Automodus verlassen");
    // reaching the bottom by any means re-enables it ("am Dateiende in
    // Automodus wechseln"). Making either transition independently
    // configurable (the spec's respective non-default policy option) is
    // deferred - see docs/Decisions.md #13.
    if (newTopLine < topLine_ && autoScroll_) {
        autoScroll_ = false;
    }
    topLine_ = newTopLine;
    if (topLine_ >= maxTop) {
        autoScroll_ = true;
    }

    UpdateVerticalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewControl::ScrollHorizontalTo(int newLeftPx) {
    newLeftPx = std::clamp(newLeftPx, 0, MaxHorizontalScroll());
    horizontalScrollPx_ = newLeftPx;
    UpdateHorizontalScrollBar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TextViewControl::OnSize(int width, int height) {
    clientWidthPx_ = width;
    clientHeightPx_ = height;
    ResizeBackBuffer(width, height);
    UpdateHorizontalScrollBar();
    // Re-clamps topLine_ to the (possibly changed) range; if following, re-
    // pins to the new bottom so a resize never breaks auto-scroll.
    ScrollVerticalTo(autoScroll_ ? MaxTopLine() : topLine_);
}

void TextViewControl::OnVScroll(WPARAM wParam) {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(hwnd_, SB_VERT, &si);

    int newTop = topLine_;
    switch (LOWORD(wParam)) {
        case SB_LINEUP:
            newTop -= 1;
            break;
        case SB_LINEDOWN:
            newTop += 1;
            break;
        case SB_PAGEUP:
            newTop -= static_cast<int>(si.nPage);
            break;
        case SB_PAGEDOWN:
            newTop += static_cast<int>(si.nPage);
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            newTop = si.nTrackPos;
            break;
        case SB_TOP:
            newTop = 0;
            break;
        case SB_BOTTOM:
            newTop = MaxTopLine();
            break;
        default:
            return;
    }
    ScrollVerticalTo(newTop);
}

void TextViewControl::OnHScroll(WPARAM wParam) {
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(hwnd_, SB_HORZ, &si);

    const int step = std::max(1, charWidthPx_);
    int newLeft = horizontalScrollPx_;
    switch (LOWORD(wParam)) {
        case SB_LINELEFT:
            newLeft -= step;
            break;
        case SB_LINERIGHT:
            newLeft += step;
            break;
        case SB_PAGELEFT:
            newLeft -= static_cast<int>(si.nPage);
            break;
        case SB_PAGERIGHT:
            newLeft += static_cast<int>(si.nPage);
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            newLeft = si.nTrackPos;
            break;
        case SB_LEFT:
            newLeft = 0;
            break;
        case SB_RIGHT:
            newLeft = MaxHorizontalScroll();
            break;
        default:
            return;
    }
    ScrollHorizontalTo(newLeft);
}

void TextViewControl::OnKeyDown(WPARAM key) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const int horizontalStep = std::max(1, charWidthPx_);
    switch (key) {
        case VK_UP:
            ScrollVerticalTo(topLine_ - 1);
            break;
        case VK_DOWN:
            ScrollVerticalTo(topLine_ + 1);
            break;
        case VK_PRIOR:  // Page Up
            ScrollVerticalTo(topLine_ - std::max(1, VisibleLineCount() - 1));
            break;
        case VK_NEXT:  // Page Down
            ScrollVerticalTo(topLine_ + std::max(1, VisibleLineCount() - 1));
            break;
        case VK_HOME:
            if (ctrl) {
                ScrollVerticalTo(0);
            } else {
                ScrollHorizontalTo(0);
            }
            break;
        case VK_END:
            if (ctrl) {
                ScrollVerticalTo(MaxTopLine());
            } else {
                ScrollHorizontalTo(MaxHorizontalScroll());
            }
            break;
        case VK_LEFT:
            ScrollHorizontalTo(horizontalScrollPx_ - horizontalStep);
            break;
        case VK_RIGHT:
            ScrollHorizontalTo(horizontalScrollPx_ + horizontalStep);
            break;
        default:
            break;
    }
}

void TextViewControl::OnMouseWheel(short wheelDelta) {
    UINT linesPerNotch = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &linesPerNotch, 0);
    const int notches = wheelDelta / WHEEL_DELTA;
    ScrollVerticalTo(topLine_ - notches * static_cast<int>(linesPerNotch));
}

void TextViewControl::ResizeBackBuffer(int width, int height) {
    if (width <= 0 || height <= 0) {
        return;
    }
    if (backBufferBitmap_ && width == backBufferWidthPx_ && height == backBufferHeightPx_) {
        return;
    }
    if (backBufferBitmap_) {
        SelectObject(backBufferDc_, backBufferOldBitmap_);
        DeleteObject(backBufferBitmap_);
        backBufferBitmap_ = nullptr;
    }
    HDC screenDc = GetDC(hwnd_);
    backBufferBitmap_ = CreateCompatibleBitmap(screenDc, width, height);
    ReleaseDC(hwnd_, screenDc);
    if (!backBufferBitmap_) {
        backBufferWidthPx_ = 0;
        backBufferHeightPx_ = 0;
        return;
    }
    backBufferOldBitmap_ = static_cast<HBITMAP>(SelectObject(backBufferDc_, backBufferBitmap_));
    backBufferWidthPx_ = width;
    backBufferHeightPx_ = height;
}

void TextViewControl::ReleaseBackBuffer() {
    if (!backBufferDc_) {
        return;
    }
    if (backBufferBitmap_) {
        SelectObject(backBufferDc_, backBufferOldBitmap_);
        DeleteObject(backBufferBitmap_);
        backBufferBitmap_ = nullptr;
    }
    DeleteDC(backBufferDc_);
    backBufferDc_ = nullptr;
    backBufferWidthPx_ = 0;
    backBufferHeightPx_ = 0;
}

void TextViewControl::OnPaint() {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd_, &ps);
    if (backBufferDc_ && backBufferBitmap_) {
        PaintToBackBuffer(backBufferDc_, backBufferWidthPx_, backBufferHeightPx_);
        BitBlt(hdc, 0, 0, backBufferWidthPx_, backBufferHeightPx_, backBufferDc_, 0, 0, SRCCOPY);
    } else {
        // Back buffer allocation failed (e.g. out of GDI resources) - fall
        // back to painting straight onto the window; flicker is preferable
        // to no output at all.
        PaintToBackBuffer(hdc, clientWidthPx_, clientHeightPx_);
    }
    EndPaint(hwnd_, &ps);
}

void TextViewControl::PaintToBackBuffer(HDC dc, int width, int height) {
    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font_));
    SetBkColor(dc, kBackgroundColor);
    SetTextColor(dc, kTextColor);
    SetBkMode(dc, OPAQUE);

    int y = 0;
    const int visibleLines = VisibleLineCount();
    for (int i = 0; i < visibleLines; ++i) {
        const int lineIndex = topLine_ + i;
        RECT rowRect{0, y, width, y + lineHeightPx_};
        if (lineIndex >= 0 && lineIndex < static_cast<int>(lines_.size())) {
            const std::wstring& text = lines_[lineIndex];
            // ETO_OPAQUE fills rowRect with the background color before
            // drawing; ETO_CLIPPED keeps text from spilling outside it when
            // horizontalScrollPx_ shifts the draw origin left of the row -
            // together this paints the whole row (background + text) in a
            // single call, whether or not the line is scrolled into view.
            ExtTextOutW(dc, -horizontalScrollPx_, y, ETO_OPAQUE | ETO_CLIPPED, &rowRect, text.c_str(),
                        static_cast<UINT>(text.size()), nullptr);
        } else {
            ExtTextOutW(dc, 0, y, ETO_OPAQUE, &rowRect, nullptr, 0, nullptr);
        }
        y += lineHeightPx_;
    }
    if (y < height) {
        RECT remainder{0, y, width, height};
        ExtTextOutW(dc, 0, y, ETO_OPAQUE, &remainder, nullptr, 0, nullptr);
    }

    SelectObject(dc, oldFont);
}

}  // namespace avtail
