#include "TabStrip.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdlib>

#include "TabStripModel.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailTabStrip";
constexpr UINT_PTR kAutoScrollTimerId = 1;
constexpr UINT kAutoScrollMs = 150;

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
constexpr COLORREF kIdleColor = RGB(170, 170, 170);
constexpr COLORREF kTailSymbolColor = RGB(0, 210, 0);        // "leuchtend gruen"
constexpr COLORREF kCurrentFileTailColor = RGB(0, 170, 0);   // CF + T: gruen
constexpr COLORREF kCurrentFileOnlyColor = RGB(200, 0, 200); // CF ohne T: magenta

void FillSolid(HDC dc, const RECT& rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

COLORREF Blend(COLORREF a, COLORREF b) {
    return RGB((GetRValue(a) + GetRValue(b)) / 2, (GetGValue(a) + GetGValue(b)) / 2,
               (GetBValue(a) + GetBValue(b)) / 2);
}

// Fuenf waagerechte Balken uebereinander in `area`, unten blau, oben rot.
void DrawActivityMeter(HDC dc, const RECT& area, int litBars) {
    const int height = area.bottom - area.top;
    const int gap = 1;
    const int barHeight = std::max(1, (height - (ActivityMeter::kBars - 1) * gap) / ActivityMeter::kBars);
    const int used = ActivityMeter::kBars * barHeight + (ActivityMeter::kBars - 1) * gap;
    int bottom = area.bottom - (height - used) / 2;
    for (int bar = 0; bar < ActivityMeter::kBars; ++bar) {
        const RECT rect{area.left, bottom - barHeight, area.right, bottom};
        const COLORREF color = litBars == ActivityMeter::kIdle ? kIdleColor
                               : bar < litBars                 ? kMeterColors[bar].lit
                                                               : kMeterColors[bar].dark;
        FillSolid(dc, rect, color);
        bottom -= barHeight + gap;
    }
}

// Nach unten weisendes Dreieck ([12]); fuer eine laufende CF-Suche darueber
// zwei Querstriche, der untere doppelt so stark wie der obere. Das Dreieck
// hat in allen Varianten dieselbe Groesse und Lage (deckungsgleich), Zeile
// fuer Zeile gezeichnet - pixelgenau und symmetrisch.
void DrawFilterSymbol(HDC dc, const RECT& area, TabIndicators::Filter filter, bool idle) {
    if (filter == TabIndicators::Filter::None) {
        return;
    }
    COLORREF color = kTailSymbolColor;
    if (filter == TabIndicators::Filter::Tail && idle) {
        color = kIdleColor;
    } else if (filter == TabIndicators::Filter::CurrentFileWithTail) {
        color = kCurrentFileTailColor;
    } else if (filter == TabIndicators::Filter::CurrentFileOnly) {
        color = kCurrentFileOnlyColor;
    }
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

// Gleichschenkliges Dreieck mit der Spitze in Richtung `direction`
// (0 links, 1 rechts, 2 oben, 3 unten), `size` lang, mittig um (cx, cy).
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

int TextWidth(HDC dc, HFONT font, const std::wstring& text) {
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    return static_cast<int>(size.cx);
}

}  // namespace

TabStrip::~TabStrip() {
    if (tooltip_) {
        DestroyWindow(tooltip_);
    }
}

bool TabStrip::Create(HWND parent, HINSTANCE instance, HFONT font, HFONT boldFont) {
    font_ = font;
    boldFont_ = boldFont ? boldFont : font;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &TabStrip::StaticWndProc;
        wc.hInstance = instance;
        wc.lpszClassName = kClassName;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;  // WM_PAINT zeichnet alles selbst (doppelt gepuffert).
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    ComputeMetrics();
    // Tooltip mit dem vollstaendigen Pfad (Phase 2). Ohne maximale Breite
    // bricht das Tooltip-Control nicht um - lange Pfade sollen notfalls an
    // Leerzeichen umbrechen statt aus dem Bildschirm zu ragen.
    tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance,
                               nullptr);
    SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, GetSystemMetrics(SM_CXSCREEN) / 2);
    return true;
}

void TabStrip::ComputeMetrics() {
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, font_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    const int fontHeight = static_cast<int>(metrics.tmHeight);
    const int charWidth = static_cast<int>(metrics.tmAveCharWidth);
    gap_ = TextWidth(dc, font_, L"W");
    ReleaseDC(hwnd_, dc);
    // Etwas hoeher als die Schrift, damit die fuenf Balken der
    // Aktivitaetsanzeige unterscheidbar bleiben (wie zuvor mit TCM_SETPADDING).
    rowHeight_ = fontHeight + 2 * std::max(5, fontHeight / 3);
    paddingX_ = std::max(6, charWidth);
    symbolWidth_ = std::max(7, fontHeight * 2 / 3) | 1;  // ungerade: symmetrische Spitze.
    meterWidth_ = std::max(6, fontHeight / 2);
    buttonSize_ = rowHeight_;
    accent_ = std::max(3, GetSystemMetrics(SM_CYEDGE) + 1);
    minVerticalWidth_ = 12 * charWidth;
}

int TabStrip::MeasureNaturalWidth(const std::wstring& label) const {
    HDC dc = GetDC(hwnd_);
    const int textWidth = TextWidth(dc, boldFont_, label);  // fett: so breit wie der aktive Reiter.
    ReleaseDC(hwnd_, dc);
    return paddingX_ + textWidth + gap_ + symbolWidth_ + gap_ / 3 + meterWidth_ + paddingX_;
}

LRESULT CALLBACK TabStrip::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* created = reinterpret_cast<TabStrip*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        created->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<TabStrip*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT TabStrip::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            UpdateLayout();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            Paint(dc);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
            OnLeftDown(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_MOUSEMOVE:
            OnMouseMove(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}, (wParam & MK_LBUTTON) != 0);
            return 0;
        case WM_LBUTTONUP:
            OnLeftUp(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_MOUSELEAVE:
            if (hot_ != -1) {
                hot_ = -1;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_MBUTTONUP: {
            // Mittelklick schliesst den Reiter ([12]-Rueckfrage 5 zu Phase 1).
            const int index = HitItem(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            if (index >= 0 && callbacks_.close) {
                callbacks_.close(index);
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            // Kontextmenue (Phase 2) - fuer den angeklickten Reiter.
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const int index = HitItem(point);
            if (index >= 0 && callbacks_.contextMenu) {
                ClientToScreen(hwnd_, &point);
                callbacks_.contextMenu(index, point);
            }
            return 0;
        }
        case WM_MOUSEWHEEL:
            if (Overflows()) {
                ScrollTo(first_ + (GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1));
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE && dragging_) {
                EndDrag(false);  // Drag & Drop abbrechen.
                return 0;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_TIMER:
            if (wParam == kAutoScrollTimerId) {
                AutoScrollWhileDragging();
            }
            return 0;
        case WM_CAPTURECHANGED:
            // Fokus/Maus anderweitig entzogen (z.B. Alt+Tab): abbrechen.
            if (dragging_) {
                EndDrag(false);
            }
            if (pressedButton_ != kButtonNone) {
                pressedButton_ = kButtonNone;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            pressIndex_ = -1;
            return 0;
        case WM_NOTIFY: {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header->hwndFrom == tooltip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                const std::size_t index = static_cast<std::size_t>(header->idFrom);
                if (index < items_.size()) {
                    info->lpszText = items_[index].tooltip.data();
                }
            }
            return 0;
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

// --- Lage, Groesse, Reiter ---------------------------------------------------

void TabStrip::SetPosition(Position position) {
    if (position == position_) {
        return;
    }
    position_ = position;
    first_ = 0;
    if (callbacks_.layoutChanged) {
        callbacks_.layoutChanged();
    }
    UpdateLayout();
}

int TabStrip::PreferredThickness() const {
    if (IsHorizontal()) {
        return rowHeight_ + 1;  // + Trennlinie zum Inhalt.
    }
    int width = minVerticalWidth_;
    for (const Item& item : items_) {
        width = std::max(width, item.naturalWidth);
    }
    return width + 1;
}

void TabStrip::SetBounds(const RECT& bounds) {
    // SWP_NOCOPYBITS: die Leiste zeichnet sich ohnehin komplett neu; ohne
    // das kopiert Windows beim Verschieben (Lagewechsel) den alten Inhalt an
    // die neue Stelle.
    SetWindowPos(hwnd_, nullptr, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    UpdateLayout();
}

void TabStrip::InsertItem(int index, const std::wstring& label, const std::wstring& tooltip) {
    const int thickness = PreferredThickness();
    index = std::clamp(index, 0, Count());
    Item item;
    item.label = label;
    item.tooltip = tooltip;
    item.naturalWidth = MeasureNaturalWidth(label);
    items_.insert(items_.begin() + index, std::move(item));
    if (active_ >= index) {
        ++active_;
    }
    hot_ = -1;
    if (PreferredThickness() != thickness && callbacks_.layoutChanged) {
        callbacks_.layoutChanged();
    }
    UpdateLayout();
}

void TabStrip::RemoveItem(int index) {
    if (index < 0 || index >= Count()) {
        return;
    }
    const int thickness = PreferredThickness();
    items_.erase(items_.begin() + index);
    if (active_ == index) {
        active_ = -1;
    } else if (active_ > index) {
        --active_;
    }
    hot_ = -1;
    if (PreferredThickness() != thickness && callbacks_.layoutChanged) {
        callbacks_.layoutChanged();
    }
    UpdateLayout();
}

void TabStrip::SetItemText(int index, const std::wstring& label, const std::wstring& tooltip) {
    if (index < 0 || index >= Count()) {
        return;
    }
    const int thickness = PreferredThickness();
    Item& item = items_[static_cast<std::size_t>(index)];
    item.label = label;
    item.tooltip = tooltip;
    item.naturalWidth = MeasureNaturalWidth(label);
    if (PreferredThickness() != thickness && callbacks_.layoutChanged) {
        callbacks_.layoutChanged();
    }
    UpdateLayout();
}

void TabStrip::SetActive(int index) {
    active_ = index >= 0 && index < Count() ? index : -1;
    if (active_ >= 0 && Overflows()) {
        first_ = tabstrip::EnsureVisible(Extents(), first_, active_, AvailableLength());
    }
    UpdateLayout();
}

void TabStrip::RefreshIndicators() {
    if (!callbacks_.indicators) {
        return;
    }
    const std::int64_t now = static_cast<std::int64_t>(GetTickCount64());
    const RECT area = ItemArea();
    for (int i = 0; i < Count(); ++i) {
        if (callbacks_.indicators(i, now) != items_[static_cast<std::size_t>(i)].drawn) {
            RECT rect = ItemRect(i);
            RECT visible{};
            if (IntersectRect(&visible, &rect, &area)) {
                InvalidateRect(hwnd_, &visible, FALSE);
            }
        }
    }
}

// --- Geometrie ---------------------------------------------------------------

std::vector<int> TabStrip::Extents() const {
    std::vector<int> extents;
    extents.reserve(items_.size());
    for (const Item& item : items_) {
        extents.push_back(IsHorizontal() ? item.naturalWidth : rowHeight_);
    }
    return extents;
}

int TabStrip::AxisLength() const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    return IsHorizontal() ? client.right : client.bottom;
}

bool TabStrip::Overflows() const {
    return tabstrip::TotalExtent(Extents()) > AxisLength();
}

int TabStrip::AvailableLength() const {
    return std::max(0, AxisLength() - (Overflows() ? 3 * buttonSize_ : 0));
}

// Bereich quer zur Leiste, in dem Reiter und Buttons liegen - ohne die
// Trennlinie zum Inhalt, die an der Innenkante verlaeuft.
RECT TabStrip::ItemArea() const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    RECT area = client;
    switch (position_) {
        case Position::Top: area.bottom -= 1; break;
        case Position::Bottom: area.top += 1; break;
        case Position::Left: area.right -= 1; break;
        case Position::Right: area.left += 1; break;
    }
    if (IsHorizontal()) {
        area.right = std::min(area.right, static_cast<LONG>(AvailableLength()));
    } else {
        area.bottom = std::min(area.bottom, static_cast<LONG>(AvailableLength()));
    }
    return area;
}

RECT TabStrip::ItemRect(int index) const {
    RECT area = ItemArea();
    const std::vector<int> extents = Extents();
    const int start = tabstrip::Offset(extents, first_, index);
    const int extent = extents[static_cast<std::size_t>(index)];
    if (IsHorizontal()) {
        return RECT{start, area.top, start + extent, area.bottom};
    }
    return RECT{area.left, start, area.right, start + extent};
}

RECT TabStrip::ButtonRect(int button) const {
    RECT area = ItemArea();
    const int start = AvailableLength() + button * buttonSize_;
    if (IsHorizontal()) {
        return RECT{start, area.top, start + buttonSize_, area.bottom};
    }
    return RECT{area.left, start, area.right, start + buttonSize_};
}

int TabStrip::AxisPosition(POINT point) const {
    return IsHorizontal() ? point.x : point.y;
}

int TabStrip::HitItem(POINT point) const {
    const RECT area = ItemArea();
    if (!PtInRect(&area, point)) {
        return -1;
    }
    for (int i = 0; i < Count(); ++i) {
        const RECT rect = ItemRect(i);
        if (PtInRect(&rect, point)) {
            return i;
        }
    }
    return -1;
}

int TabStrip::HitButton(POINT point) const {
    if (!Overflows()) {
        return kButtonNone;
    }
    for (int button = 0; button < 3; ++button) {
        const RECT rect = ButtonRect(button);
        if (PtInRect(&rect, point)) {
            return button;
        }
    }
    return kButtonNone;
}

// Ausgrauen nach [12] Phase 3: zurueck/vor, wenn dort keine herausgerollten
// Reiter liegen; Mitte, wenn der aktive Tab schon ganz sichtbar ist.
bool TabStrip::ButtonEnabled(int button) const {
    const std::vector<int> extents = Extents();
    const int available = AvailableLength();
    switch (button) {
        case kButtonBack:
            return first_ > 0;
        case kButtonForward:
            return Count() > 0 && !tabstrip::IsFullyVisible(extents, first_, Count() - 1, available);
        case kButtonCenter:
            return active_ >= 0 && !tabstrip::IsFullyVisible(extents, first_, active_, available);
        default:
            return false;
    }
}

void TabStrip::UpdateLayout() {
    if (!hwnd_) {
        return;
    }
    const int maxFirst = Overflows() ? tabstrip::MaxFirst(Extents(), AvailableLength()) : 0;
    first_ = std::clamp(first_, 0, maxFirst);
    UpdateTooltips();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void TabStrip::ScrollTo(int first) {
    const int maxFirst = Overflows() ? tabstrip::MaxFirst(Extents(), AvailableLength()) : 0;
    first = std::clamp(first, 0, maxFirst);
    if (first != first_) {
        first_ = first;
        UpdateTooltips();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

// Je sichtbarem Reiter ein Tooltip-Werkzeug (Text per Rueckfrage,
// TTN_GETDISPINFOW) - nach jedem Rollen/Umordnen neu.
void TabStrip::UpdateTooltips() {
    if (!tooltip_) {
        return;
    }
    for (int i = 0; i < toolCount_; ++i) {
        TOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.hwnd = hwnd_;
        tool.uId = static_cast<UINT_PTR>(i);
        SendMessageW(tooltip_, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    }
    toolCount_ = Count();
    const RECT area = ItemArea();
    for (int i = 0; i < Count(); ++i) {
        RECT rect = ItemRect(i);
        RECT visible{};
        if (!IntersectRect(&visible, &rect, &area)) {
            continue;
        }
        TOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.uFlags = TTF_SUBCLASS;
        tool.hwnd = hwnd_;
        tool.uId = static_cast<UINT_PTR>(i);
        tool.rect = visible;
        tool.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    }
}

// --- Zeichnen ----------------------------------------------------------------

void TabStrip::Paint(HDC target) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    if (client.right <= 0 || client.bottom <= 0) {
        return;
    }
    // Doppelt gepuffert - die Leiste ist klein, ein Puffer je WM_PAINT genuegt.
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, client.right, client.bottom);
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);

    FillSolid(dc, client, GetSysColor(COLOR_BTNFACE));
    // Trennlinie zum Inhalt an der Innenkante.
    RECT line = client;
    switch (position_) {
        case Position::Top: line.top = line.bottom - 1; break;
        case Position::Bottom: line.bottom = line.top + 1; break;
        case Position::Left: line.left = line.right - 1; break;
        case Position::Right: line.right = line.left + 1; break;
    }
    FillSolid(dc, line, GetSysColor(COLOR_3DSHADOW));

    const RECT area = ItemArea();
    const std::int64_t now = static_cast<std::int64_t>(GetTickCount64());
    SaveDC(dc);
    IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
    for (int i = 0; i < Count(); ++i) {
        RECT rect = ItemRect(i);
        RECT visible{};
        if (IntersectRect(&visible, &rect, &area)) {
            PaintItem(dc, i, now);
        }
    }
    // Einfuegemarke beim Drag & Drop.
    if (dragging_ && dropSlot_ >= 0) {
        const int width = std::max(2, accent_ - 1);
        int position = tabstrip::Offset(Extents(), first_, dropSlot_);
        const int available = AvailableLength();
        position = std::clamp(position - width / 2, 0, std::max(0, available - width));
        const RECT marker = IsHorizontal() ? RECT{position, area.top, position + width, area.bottom}
                                           : RECT{area.left, position, area.right, position + width};
        FillSolid(dc, marker, GetSysColor(COLOR_HIGHLIGHT));
    }
    RestoreDC(dc, -1);

    if (Overflows()) {
        for (int button = 0; button < 3; ++button) {
            PaintButton(dc, button);
        }
    }

    BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

// Ein Reiter: Hintergrund (aktiv hell, unter der Maus halb hell), Trennstrich
// zum Nachbarn, Name (aktiv fett), Filtersymbol und Aktivitaetsanzeige, beim
// aktiven Reiter die Akzentleiste an der Aussenkante.
void TabStrip::PaintItem(HDC dc, int index, std::int64_t now) {
    Item& item = items_[static_cast<std::size_t>(index)];
    const TabIndicators indicators = callbacks_.indicators ? callbacks_.indicators(index, now) : TabIndicators{};
    item.drawn = indicators;

    const RECT rect = ItemRect(index);
    const bool active = index == active_;
    const COLORREF face = GetSysColor(COLOR_BTNFACE);
    const COLORREF window = GetSysColor(COLOR_WINDOW);
    FillSolid(dc, rect, active ? window : (index == hot_ ? Blend(face, window) : face));

    // Trennstrich zum naechsten Reiter.
    const COLORREF shadow = GetSysColor(COLOR_3DSHADOW);
    if (IsHorizontal()) {
        const int inset = std::max(3, rowHeight_ / 6);
        FillSolid(dc, RECT{rect.right - 1, rect.top + inset, rect.right, rect.bottom - inset}, shadow);
    } else {
        FillSolid(dc, RECT{rect.left + paddingX_ / 2, rect.bottom - 1, rect.right - paddingX_ / 2, rect.bottom},
                  shadow);
    }

    // Inhalt: links der Name, rechts Filtersymbol und Aktivitaetsanzeige.
    const int symbolPadding = std::max(3, rowHeight_ / 6);
    RECT content{rect.left + paddingX_, rect.top, rect.right - paddingX_, rect.bottom};
    const RECT meter{content.right - meterWidth_, rect.top + symbolPadding, content.right, rect.bottom - symbolPadding};
    DrawActivityMeter(dc, meter, indicators.litBars);
    const int symbolRight = meter.left - gap_ / 3;
    const RECT symbol{symbolRight - symbolWidth_, meter.top, symbolRight, meter.bottom};
    DrawFilterSymbol(dc, symbol, indicators.filter, indicators.litBars == ActivityMeter::kIdle);

    RECT textRect{content.left, rect.top, symbol.left - gap_, rect.bottom};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    HGDIOBJ oldFont = SelectObject(dc, active ? boldFont_ : font_);
    DrawTextW(dc, item.label.c_str(), -1, &textRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, oldFont);

    // Akzentleiste des aktiven Reiters an der Aussenkante der Leiste.
    if (active) {
        RECT accent = rect;
        switch (position_) {
            case Position::Top: accent.bottom = accent.top + accent_; break;
            case Position::Bottom: accent.top = accent.bottom - accent_; break;
            case Position::Left: accent.right = accent.left + accent_; break;
            case Position::Right: accent.left = accent.right - accent_; break;
        }
        FillSolid(dc, accent, GetSysColor(COLOR_HIGHLIGHT));
    }
}

void TabStrip::PaintButton(HDC dc, int button) {
    const RECT rect = ButtonRect(button);
    const bool enabled = ButtonEnabled(button);
    const bool pressed = button == pressedButton_ && enabled;
    FillSolid(dc, rect, GetSysColor(pressed ? COLOR_3DSHADOW : COLOR_BTNFACE));
    HBRUSH border = CreateSolidBrush(GetSysColor(COLOR_3DSHADOW));
    FrameRect(dc, &rect, border);
    DeleteObject(border);

    const COLORREF color = GetSysColor(enabled ? COLOR_BTNTEXT : COLOR_GRAYTEXT);
    const int centerX = (rect.left + rect.right) / 2;
    const int centerY = (rect.top + rect.bottom) / 2;
    if (button == kButtonCenter) {
        // Bullet Point.
        const int radius = std::max(2, symbolWidth_ / 4);
        HBRUSH brush = CreateSolidBrush(color);
        HPEN pen = CreatePen(PS_SOLID, 1, color);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        Ellipse(dc, centerX - radius, centerY - radius, centerX + radius + 1, centerY + radius + 1);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(brush);
        DeleteObject(pen);
        return;
    }
    // Oben/unten: links/rechts; links/rechts: hoch/runter (Phase 5).
    const int direction = IsHorizontal() ? (button == kButtonBack ? 0 : 1) : (button == kButtonBack ? 2 : 3);
    DrawArrow(dc, centerX, centerY, symbolWidth_, direction, color);
}

// --- Maus: Auswahl, Roll-Buttons, Drag & Drop --------------------------------

void TabStrip::OnLeftDown(POINT point) {
    const int button = HitButton(point);
    if (button != kButtonNone) {
        if (ButtonEnabled(button)) {
            pressedButton_ = button;
            SetCapture(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return;
    }
    const int index = HitItem(point);
    if (index < 0) {
        return;
    }
    pressIndex_ = index;
    pressPoint_ = point;
    SetCapture(hwnd_);
    if (callbacks_.select) {
        callbacks_.select(index);  // ein Klick aktiviert wie bisher - auch vor einem Ziehen.
    }
}

void TabStrip::OnMouseMove(POINT point, bool leftDown) {
    // Hover-Hervorhebung (und Benachrichtigung beim Verlassen anfordern).
    const int hot = HitItem(point);
    if (hot != hot_) {
        hot_ = hot;
        InvalidateRect(hwnd_, nullptr, FALSE);
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = hwnd_;
        TrackMouseEvent(&track);
    }
    if (pressIndex_ < 0 || !leftDown) {
        return;
    }
    if (!dragging_) {
        // Erst ab ein paar Pixeln Bewegung wird gezogen - ein normaler Klick
        // bleibt ein Klick.
        if (std::abs(point.x - pressPoint_.x) < GetSystemMetrics(SM_CXDRAG) &&
            std::abs(point.y - pressPoint_.y) < GetSystemMetrics(SM_CYDRAG)) {
            return;
        }
        dragging_ = true;
        // Fuer Escape braucht die Leiste den Tastaturfokus; danach geht er
        // zurueck an die Ansicht.
        focusBeforeDrag_ = GetFocus();
        SetFocus(hwnd_);
        SetTimer(hwnd_, kAutoScrollTimerId, kAutoScrollMs, nullptr);
    }
    const int position = std::clamp(AxisPosition(point), 0, std::max(0, AvailableLength() - 1));
    const int slot = tabstrip::InsertionSlot(Extents(), first_, position);
    if (slot != dropSlot_) {
        dropSlot_ = slot;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TabStrip::OnLeftUp(POINT point) {
    if (pressedButton_ != kButtonNone) {
        const int button = pressedButton_;
        pressedButton_ = kButtonNone;
        ReleaseCapture();
        if (HitButton(point) == button && ButtonEnabled(button)) {
            if (button == kButtonBack) {
                ScrollTo(first_ - 1);
            } else if (button == kButtonForward) {
                ScrollTo(first_ + 1);
            } else if (active_ >= 0) {
                ScrollTo(tabstrip::CenterFirst(Extents(), active_, AvailableLength()));
            }
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (dragging_) {
        EndDrag(true);
    }
    pressIndex_ = -1;
    if (GetCapture() == hwnd_) {
        ReleaseCapture();
    }
}

void TabStrip::EndDrag(bool commit) {
    if (!dragging_) {
        return;
    }
    dragging_ = false;  // zuerst - ReleaseCapture() unten loest WM_CAPTURECHANGED aus.
    KillTimer(hwnd_, kAutoScrollTimerId);
    const int from = pressIndex_;
    const int slot = dropSlot_;
    dropSlot_ = -1;
    pressIndex_ = -1;
    if (GetCapture() == hwnd_) {
        ReleaseCapture();
    }
    if (focusBeforeDrag_ && IsWindow(focusBeforeDrag_)) {
        SetFocus(focusBeforeDrag_);
    }
    focusBeforeDrag_ = nullptr;

    if (commit && from >= 0 && slot >= 0) {
        const int to = tabstrip::MoveTarget(from, slot);
        if (to != from) {
            Item moved = std::move(items_[static_cast<std::size_t>(from)]);
            items_.erase(items_.begin() + from);
            items_.insert(items_.begin() + to, std::move(moved));
            if (active_ == from) {
                active_ = to;
            } else if (from < active_ && to >= active_) {
                --active_;
            } else if (from > active_ && to <= active_) {
                ++active_;
            }
            hot_ = -1;
            if (callbacks_.moved) {
                callbacks_.moved(from, to);
            }
        }
    }
    UpdateLayout();
}

// Steht die Maus beim Ziehen am Anfang/Ende des Reiterbereichs (oder
// dahinter), rollt die Leiste weiter - so erreicht man auch herausgerollte
// Ziele.
void TabStrip::AutoScrollWhileDragging() {
    if (!dragging_ || !Overflows()) {
        return;
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    ScreenToClient(hwnd_, &cursor);
    const int position = AxisPosition(cursor);
    const int margin = std::max(8, rowHeight_ / 2);
    const int before = first_;
    if (position < margin) {
        ScrollTo(first_ - 1);
    } else if (position > AvailableLength() - margin) {
        ScrollTo(first_ + 1);
    }
    if (first_ != before) {
        const int clamped = std::clamp(position, 0, std::max(0, AvailableLength() - 1));
        dropSlot_ = tabstrip::InsertionSlot(Extents(), first_, clamped);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

}  // namespace avtail
