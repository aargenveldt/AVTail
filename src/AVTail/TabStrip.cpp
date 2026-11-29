#include "TabStrip.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "AppSettings.h"
#include "IndicatorDrawing.h"
#include "TabStripModel.h"

namespace avtail {

namespace {

bool HighContrastOn() {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

}  // namespace

namespace {

constexpr wchar_t kClassName[] = L"AVTailTabStrip";
constexpr UINT_PTR kAutoScrollTimerId = 1;

COLORREF Blend(COLORREF a, COLORREF b) {
    return RGB((GetRValue(a) + GetRValue(b)) / 2, (GetGValue(a) + GetGValue(b)) / 2,
               (GetBValue(a) + GetBValue(b)) / 2);
}

// a nach b um den Anteil part/whole verschoben.
COLORREF Mix(COLORREF a, COLORREF b, int part, int whole) {
    auto channel = [&](int x, int y) { return x + (y - x) * part / whole; };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
               channel(GetBValue(a), GetBValue(b)));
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
    DestroyGhost();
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

int TabStrip::MeasureNaturalWidth(const std::wstring& label, bool spool) const {
    HDC dc = GetDC(hwnd_);
    const int textWidth = TextWidth(dc, boldFont_, label);  // fett: so breit wie der aktive Reiter.
    ReleaseDC(hwnd_, dc);
    // [14]: Platz fuer die Pause-Markierung vor dem Namen - immer, solange sie
    // eingeschaltet ist, damit der Reiter beim Umschalten nicht springt.
    const int pause = CurrentSettings().pausedTabMarker ? PauseMarkerWidth() + gap_ / 2 : 0;
    // [18] Ein laufender Spool: roter Punkt rechts neben der Aktivitaetsanzeige
    // - der Reiter wird dafuer breiter, solange der Spool laeuft.
    const int spoolDot = spool ? gap_ / 3 + SpoolDotSize() : 0;
    return paddingX_ + pause + textWidth + gap_ + symbolWidth_ + gap_ / 3 + meterWidth_ + spoolDot + paddingX_;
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
            // Mittelklick schliesst den Reiter ([12]-Rueckfrage 5 zu Phase 1;
            // [14] abschaltbar).
            const int index = HitItem(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            if (index >= 0 && callbacks_.close && CurrentSettings().middleClickClosesTab) {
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
            } else if (index < 0 && HitButton(point) == kButtonNone && callbacks_.emptyContextMenu) {
                ClientToScreen(hwnd_, &point);
                callbacks_.emptyContextMenu(point);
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
            if (wParam == VK_CONTROL && dragging_) {
                // [17] Verschieben/Duplizieren wechselt mit Ctrl.
                const POINT cursor = lastDragPoint_;
                UpdateOutsideDrag(cursor, false);
                MoveGhost(cursor);
                return 0;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_KEYUP:
            if (wParam == VK_CONTROL && dragging_) {
                const POINT cursor = lastDragPoint_;
                UpdateOutsideDrag(cursor, false);
                MoveGhost(cursor);
                return 0;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_SETCURSOR:
            if (dragging_) {
                UpdateDragCursor();
                return TRUE;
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
    item.naturalWidth = MeasureNaturalWidth(label, item.spoolSpace);
    if (PreferredThickness() != thickness && callbacks_.layoutChanged) {
        callbacks_.layoutChanged();
    }
    UpdateLayout();
}

void TabStrip::SetItemTooltip(int index, const std::wstring& tooltip) {
    if (index >= 0 && index < Count()) {
        items_[static_cast<std::size_t>(index)].tooltip = tooltip;
    }
}

void TabStrip::Remeasure() {
    const int thickness = PreferredThickness();
    for (Item& item : items_) {
        item.naturalWidth = MeasureNaturalWidth(item.label, item.spoolSpace);
    }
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
    // [18] Spool begonnen/beendet: der Reiter braucht mehr bzw. weniger Platz.
    const int thickness = PreferredThickness();
    bool remeasured = false;
    for (int i = 0; i < Count(); ++i) {
        Item& item = items_[static_cast<std::size_t>(i)];
        const bool spool = callbacks_.indicators(i, now).spool;
        if (spool != item.spoolSpace) {
            item.spoolSpace = spool;
            item.naturalWidth = MeasureNaturalWidth(item.label, spool);
            remeasured = true;
        }
    }
    if (remeasured) {
        if (PreferredThickness() != thickness && callbacks_.layoutChanged) {
            callbacks_.layoutChanged();
        }
        UpdateLayout();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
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

void TabStrip::SetDimmed(bool dimmed) {
    if (dimmed != dimmed_) {
        dimmed_ = dimmed;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

bool TabStrip::ContainsScreenPoint(POINT screen) const {
    if (!hwnd_ || !IsWindowVisible(hwnd_)) {
        return false;
    }
    RECT window{};
    GetWindowRect(hwnd_, &window);
    return PtInRect(&window, screen) != FALSE;
}

int TabStrip::ShowExternalDropMark(POINT screen) {
    if (!ContainsScreenPoint(screen)) {
        HideExternalDropMark();
        return -1;
    }
    POINT point = screen;
    ScreenToClient(hwnd_, &point);
    const int position = std::clamp(AxisPosition(point), 0, std::max(0, AvailableLength() - 1));
    const int slot = tabstrip::InsertionSlot(Extents(), first_, position);
    if (slot != externalSlot_) {
        externalSlot_ = slot;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    return slot;
}

void TabStrip::ShowExternalDropSlot(int slot) {
    slot = std::clamp(slot, 0, Count());
    if (slot != externalSlot_) {
        externalSlot_ = slot;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void TabStrip::HideExternalDropMark() {
    if (externalSlot_ >= 0) {
        externalSlot_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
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
    // Einfuegemarke beim Drag & Drop (auch fuer einen Reiter aus einer
    // anderen Leiste, [17]).
    const int markSlot = dragging_ && dropSlot_ >= 0 ? dropSlot_ : externalSlot_;
    if (markSlot >= 0) {
        const int width = std::max(2, accent_ - 1);
        int position = tabstrip::Offset(Extents(), first_, markSlot);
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
    // [17] Abgeschwaecht (Ansicht nicht fokussiert): nur leicht heller als
    // die Leiste, graue Schrift, schmale graue Akzentleiste - deutlich anders
    // als der aktive Reiter der fokussierten Ansicht (hell, kraeftige
    // Akzentleiste) und als die Hover-Hervorhebung.
    const COLORREF activeFill = dimmed_ ? Mix(face, window, 1, 4) : window;
    FillSolid(dc, rect, active ? activeFill : (index == hot_ ? Blend(face, window) : face));
    if (active) {
        // Rahmen an den Seiten (nicht zur Innenkante): hebt den Reiter ab.
        const COLORREF edge = GetSysColor(COLOR_3DSHADOW);
        if (IsHorizontal()) {
            FillSolid(dc, RECT{rect.left, rect.top, rect.left + 1, rect.bottom}, edge);
            FillSolid(dc, RECT{rect.right - 1, rect.top, rect.right, rect.bottom}, edge);
        } else {
            FillSolid(dc, RECT{rect.left, rect.top, rect.right, rect.top + 1}, edge);
            FillSolid(dc, RECT{rect.left, rect.bottom - 1, rect.right, rect.bottom}, edge);
        }
    }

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
    // [18] Laufender Spool: roter Punkt ganz rechts, vertikal mittig - die
    // Aktivitaetsanzeige rueckt nach links (MeasureNaturalWidth() hat den
    // Platz eingerechnet).
    if (indicators.spool) {
        const int dot = SpoolDotSize();
        const int right = static_cast<int>(content.right);
        const int top = (static_cast<int>(rect.top) + static_cast<int>(rect.bottom) - dot) / 2;
        const COLORREF red = HighContrastOn() ? GetSysColor(COLOR_HIGHLIGHT) : RGB(220, 0, 0);
        HPEN pen = CreatePen(PS_SOLID, 1, red);
        HBRUSH brush = CreateSolidBrush(red);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        Ellipse(dc, right - dot, top, right, top + dot);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(brush);
        DeleteObject(pen);
        content.right -= dot + gap_ / 3;
    }
    const RECT meter{content.right - meterWidth_, rect.top + symbolPadding, content.right, rect.bottom - symbolPadding};
    DrawActivityMeter(dc, meter, indicators.litBars);
    const int symbolRight = meter.left - gap_ / 3;
    const RECT symbol{symbolRight - symbolWidth_, meter.top, symbolRight, meter.bottom};
    DrawFilterSymbol(dc, symbol, indicators.filter, indicators.litBars == ActivityMeter::kIdle);

    // [14] Pause-Markierung vor dem Namen: zwei Balken, selbst gezeichnet
    // (auch unter Windows 7 ohne passendes Schriftzeichen).
    int textLeft = content.left;
    if (CurrentSettings().pausedTabMarker) {
        if (indicators.paused) {
            const int width = PauseMarkerWidth();
            const int height = std::max(6, rowHeight_ / 2 - 1);
            const int top = (rect.top + rect.bottom - height) / 2;
            const int bar = std::max(2, width * 2 / 5);
            const COLORREF color = HighContrastOn() ? GetSysColor(COLOR_BTNTEXT) : RGB(GetRValue(CurrentSettings().pausedColor) * 3 / 5, GetGValue(CurrentSettings().pausedColor) * 3 / 5, GetBValue(CurrentSettings().pausedColor) * 3 / 5);
            FillSolid(dc, RECT{content.left, top, content.left + bar, top + height}, color);
            FillSolid(dc, RECT{content.left + width - bar, top, content.left + width, top + height}, color);
        }
        textLeft += PauseMarkerWidth() + gap_ / 2;
    }
    RECT textRect{textLeft, rect.top, symbol.left - gap_, rect.bottom};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(active && dimmed_ ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
    HGDIOBJ oldFont = SelectObject(dc, active ? boldFont_ : font_);
    DrawTextW(dc, item.label.c_str(), -1, &textRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, oldFont);

    // Akzentleiste des aktiven Reiters an der Aussenkante der Leiste.
    if (active) {
        // [17] Fokussiert kraeftiger (eineinhalbfach), abgeschwaecht schmal.
        const int thickness = dimmed_ ? std::max(1, accent_ / 2) : accent_ + accent_ / 2;
        RECT accent = rect;
        switch (position_) {
            case Position::Top: accent.bottom = accent.top + thickness; break;
            case Position::Bottom: accent.top = accent.bottom - thickness; break;
            case Position::Left: accent.right = accent.left + thickness; break;
            case Position::Right: accent.left = accent.right - thickness; break;
        }
        FillSolid(dc, accent, GetSysColor(dimmed_ ? COLOR_3DSHADOW : COLOR_HIGHLIGHT));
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
        lastDragPoint_ = point;
        // Fuer Escape braucht die Leiste den Tastaturfokus; danach geht er
        // zurueck an die Ansicht.
        focusBeforeDrag_ = GetFocus();
        SetFocus(hwnd_);
        SetTimer(hwnd_, kAutoScrollTimerId, static_cast<UINT>(CurrentSettings().tabDragScrollMs), nullptr);
        ShowGhost();
    }
    lastDragPoint_ = point;
    const bool outside = UpdateOutsideDrag(point, false);
    MoveGhost(point);
    if (outside) {
        return;
    }
    const int position = std::clamp(AxisPosition(point), 0, std::max(0, AvailableLength() - 1));
    const int slot = tabstrip::InsertionSlot(Extents(), first_, position);
    if (slot != dropSlot_) {
        dropSlot_ = slot;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

namespace {

// 32-Bit-DIB (von oben nach unten) fuer Bilder mit Alphakanal.
HBITMAP CreateArgbBitmap(int width, int height, std::uint32_t*& bits) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* raw = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &raw, nullptr, 0);
    bits = static_cast<std::uint32_t*>(raw);
    return bitmap;
}

// Kaestchen mit "+" (schwarzer Rand, weiss gefuellt, schwarzes Kreuz) in ein
// ARGB-Bild (nicht vormultipliziert, Alpha 255).
void DrawPlusBox(std::uint32_t* bits, int stride, int left, int top, int box) {
    const int mid = box / 2;
    const int arm = std::max(2, box / 2 - 2);
    for (int y = 0; y < box; ++y) {
        for (int x = 0; x < box; ++x) {
            const bool border = x == 0 || y == 0 || x == box - 1 || y == box - 1;
            const bool cross = (y == mid && std::abs(x - mid) <= arm) || (x == mid && std::abs(y - mid) <= arm);
            bits[(top + y) * stride + left + x] = border || cross ? 0xFF000000u : 0xFFFFFFFFu;
        }
    }
}

// [17] Mauszeiger "Pfeil mit +" fuer das Duplizieren per Drag & Drop - aus
// dem Standardpfeil gezeichnet. Der Pfeil wird einmal auf Schwarz und einmal
// auf Weiss gezeichnet; aus dem Unterschied ergibt sich die Deckkraft je
// Pixel. So entsteht ein Zeiger mit Alphakanal - gleich, ob der Systempfeil
// selbst einen hat (ab Windows Vista) oder nur eine Maske (auch Windows 7).
// Hinweis: Ein Farbbild mit Alphakanal ohne passende Alphawerte ueberall
// zeigt Windows nur teilweise an (das Kaestchen fehlte dann ganz).
HCURSOR DragCopyCursor() {
    static HCURSOR cursor = nullptr;
    if (cursor) {
        return cursor;
    }
    HCURSOR arrow = LoadCursorW(nullptr, IDC_ARROW);
    ICONINFO arrowInfo{};
    if (!GetIconInfo(arrow, &arrowInfo)) {
        return arrow;
    }
    int width = GetSystemMetrics(SM_CXCURSOR);
    int height = GetSystemMetrics(SM_CYCURSOR);
    BITMAP shape{};
    if (arrowInfo.hbmColor && GetObjectW(arrowInfo.hbmColor, sizeof(shape), &shape)) {
        width = shape.bmWidth;
        height = shape.bmHeight;
    } else if (arrowInfo.hbmMask && GetObjectW(arrowInfo.hbmMask, sizeof(shape), &shape)) {
        width = shape.bmWidth;
        height = shape.bmHeight / 2;  // Maske: AND- ueber XOR-Bild.
    }
    if (arrowInfo.hbmColor) {
        DeleteObject(arrowInfo.hbmColor);
    }
    if (arrowInfo.hbmMask) {
        DeleteObject(arrowInfo.hbmMask);
    }
    std::uint32_t* onBlack = nullptr;
    std::uint32_t* onWhite = nullptr;
    std::uint32_t* pixels = nullptr;
    HBITMAP black = CreateArgbBitmap(width, height, onBlack);
    HBITMAP white = CreateArgbBitmap(width, height, onWhite);
    HBITMAP color = CreateArgbBitmap(width, height, pixels);
    std::vector<WORD> maskBits(static_cast<std::size_t>(((width + 15) / 16) * height), 0);
    HBITMAP mask = CreateBitmap(width, height, 1, 1, maskBits.data());
    if (black && white && color && mask) {
        const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        HDC dc = CreateCompatibleDC(nullptr);
        HGDIOBJ old = SelectObject(dc, black);
        std::fill(onBlack, onBlack + count, 0x00000000u);
        DrawIconEx(dc, 0, 0, arrow, width, height, 0, nullptr, DI_NORMAL);
        SelectObject(dc, white);
        std::fill(onWhite, onWhite + count, 0x00FFFFFFu);
        DrawIconEx(dc, 0, 0, arrow, width, height, 0, nullptr, DI_NORMAL);
        SelectObject(dc, old);
        DeleteDC(dc);
        GdiFlush();
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t b = onBlack[i];
            const std::uint32_t w = onWhite[i];
            int coverage = 0;  // groesster Unterschied der Kanaele = Durchsicht.
            for (int shift = 0; shift <= 16; shift += 8) {
                const int diff = static_cast<int>((w >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF);
                coverage = std::max(coverage, diff);
            }
            const int alpha = std::clamp(255 - coverage, 0, 255);
            std::uint32_t value = 0;
            if (alpha > 0) {
                // Auf Schwarz gezeichnet = vormultipliziert; zurueckrechnen.
                for (int shift = 0; shift <= 16; shift += 8) {
                    const int channel = std::min(255, static_cast<int>((b >> shift) & 0xFF) * 255 / alpha);
                    value |= static_cast<std::uint32_t>(channel) << shift;
                }
                value |= static_cast<std::uint32_t>(alpha) << 24;
            }
            pixels[i] = value;
        }
        // Kaestchen rechts unter der Spitze.
        const int box = std::max(9, width * 11 / 32) | 1;
        DrawPlusBox(pixels, width, std::min(width - box, width / 2), std::min(height - box, height / 2), box);
        ICONINFO info{};
        info.fIcon = FALSE;
        info.xHotspot = arrowInfo.xHotspot;
        info.yHotspot = arrowInfo.yHotspot;
        info.hbmMask = mask;
        info.hbmColor = color;
        cursor = CreateIconIndirect(&info);
    }
    for (HBITMAP bitmap : {black, white, color, mask}) {
        if (bitmap) {
            DeleteObject(bitmap);
        }
    }
    if (!cursor) {
        cursor = arrow;
    }
    return cursor;
}

constexpr wchar_t kGhostClassName[] = L"AVTailTabGhost";
constexpr BYTE kGhostAlpha = 190;

// Das Geisterbild zeichnet nur sein Bitmap (GWLP_USERDATA).
LRESULT CALLBACK GhostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            if (HBITMAP bitmap = reinterpret_cast<HBITMAP>(GetWindowLongPtrW(hwnd, GWLP_USERDATA))) {
                HDC source = CreateCompatibleDC(dc);
                HGDIOBJ old = SelectObject(source, bitmap);
                RECT client{};
                GetClientRect(hwnd, &client);
                BitBlt(dc, 0, 0, client.right, client.bottom, source, 0, 0, SRCCOPY);
                SelectObject(source, old);
                DeleteDC(source);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

bool ControlDown() { return (GetKeyState(VK_CONTROL) & 0x8000) != 0; }

}  // namespace

// [17] Ziehen ausserhalb der Leiste: fragt das Hauptfenster nach einem Ziel
// in einer anderen Leiste bzw. Ansicht. true = die Maus ist ausserhalb (die
// eigene Einfuegemarke ist dann aus).
bool TabStrip::UpdateOutsideDrag(POINT client, bool drop) {
    RECT rect{};
    GetClientRect(hwnd_, &rect);
    POINT screen = client;
    ClientToScreen(hwnd_, &screen);
    const bool outside = !PtInRect(&rect, client) && callbacks_.dragOutside;
    if (!outside) {
        if (outsideTarget_ && callbacks_.dragCancelled) {
            callbacks_.dragCancelled();
        }
        outsideTarget_ = false;
        UpdateDragCursor();
        return false;
    }
    // Ohne Ziel dort bleibt es beim Umsortieren in dieser Leiste (wie bisher:
    // Marke am naechsten Platz).
    outsideTarget_ = callbacks_.dragOutside(pressIndex_, screen, ControlDown(), drop);
    if (outsideTarget_ && dropSlot_ >= 0) {
        dropSlot_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    UpdateDragCursor();
    return outsideTarget_;
}

void TabStrip::UpdateDragCursor() {
    if (dragging_ && outsideTarget_ && ControlDown()) {
        SetCursor(DragCopyCursor());
    } else {
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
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
    const bool outside = outsideTarget_;
    outsideTarget_ = false;
    dropSlot_ = -1;
    pressIndex_ = -1;
    DestroyGhost();
    if (GetCapture() == hwnd_) {
        ReleaseCapture();
    }
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    if (focusBeforeDrag_ && IsWindow(focusBeforeDrag_)) {
        SetFocus(focusBeforeDrag_);
    }
    focusBeforeDrag_ = nullptr;

    // [17] Ziel in einer anderen Leiste: dort ausfuehren (bzw. abbrechen).
    if (outside) {
        if (commit && from >= 0 && callbacks_.dragOutside) {
            // Die letzte Mausposition des Ziehens (nicht GetCursorPos: die
            // Nachricht kann spaeter verarbeitet werden).
            POINT cursor = lastDragPoint_;
            ClientToScreen(hwnd_, &cursor);
            callbacks_.dragOutside(from, cursor, ControlDown(), /*drop=*/true);
        } else if (callbacks_.dragCancelled) {
            callbacks_.dragCancelled();
        }
        UpdateLayout();
        return;
    }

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
    RECT inside{};
    GetClientRect(hwnd_, &inside);
    if (outsideTarget_ && !PtInRect(&inside, cursor)) {
        return;  // [17] ausserhalb: Ziel in einer anderen Ansicht.
    }
    const int position = AxisPosition(cursor);
    const int margin = std::max(8, rowHeight_ / 2);
    const int before = first_;
    if (position < margin) {
        ScrollTo(first_ - 1);
    } else if (position > AvailableLength() - margin) {
        ScrollTo(first_ + 1);
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    if (first_ != before && PtInRect(&client, cursor)) {
        const int clamped = std::clamp(position, 0, std::max(0, AvailableLength() - 1));
        dropSlot_ = tabstrip::InsertionSlot(Extents(), first_, clamped);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

// --- [17] Geisterbild beim Ziehen ------------------------------------------

void TabStrip::ShowGhost() {
    DestroyGhost();
    if (pressIndex_ < 0 || pressIndex_ >= Count()) {
        return;
    }
    static bool registered = false;
    HINSTANCE instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE));
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = GhostWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kGhostClassName;
        registered = RegisterClassExW(&wc) != 0;
    }
    const RECT rect = ItemRect(pressIndex_);
    ghostSize_ = SIZE{rect.right - rect.left, rect.bottom - rect.top};
    if (ghostSize_.cx <= 0 || ghostSize_.cy <= 0) {
        return;
    }
    ghostOffset_ = POINT{pressPoint_.x - rect.left, pressPoint_.y - rect.top};
    ghost_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                             kGhostClassName, L"", WS_POPUP, 0, 0, ghostSize_.cx, ghostSize_.cy, hwnd_, nullptr,
                             instance, nullptr);
    if (!ghost_) {
        return;
    }
    SetLayeredWindowAttributes(ghost_, 0, kGhostAlpha, LWA_ALPHA);
    UpdateGhostImage(ControlDown() && outsideTarget_);
    MoveGhost(lastDragPoint_);
    ShowWindow(ghost_, SW_SHOWNOACTIVATE);
}

void TabStrip::UpdateGhostImage(bool copy) {
    if (!ghost_ || pressIndex_ < 0 || pressIndex_ >= Count()) {
        return;
    }
    HDC screen = GetDC(hwnd_);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, ghostSize_.cx, ghostSize_.cy);
    HDC dc = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(dc, bitmap);
    // Der Reiter wie aktiv und fokussiert gezeichnet, verschoben nach 0,0.
    const RECT rect = ItemRect(pressIndex_);
    const int savedActive = active_;
    const int savedHot = hot_;
    const bool savedDimmed = dimmed_;
    active_ = pressIndex_;
    hot_ = -1;
    dimmed_ = false;
    SetViewportOrgEx(dc, -rect.left, -rect.top, nullptr);
    PaintItem(dc, pressIndex_, static_cast<std::int64_t>(GetTickCount64()));
    SetViewportOrgEx(dc, 0, 0, nullptr);
    active_ = savedActive;
    hot_ = savedHot;
    dimmed_ = savedDimmed;
    const RECT all{0, 0, ghostSize_.cx, ghostSize_.cy};
    FrameRect(dc, &all, GetSysColorBrush(COLOR_3DDKSHADOW));
    if (copy) {
        // "+" in der rechten unteren Ecke, wie am Mauszeiger.
        const int box = std::max(9, static_cast<int>(ghostSize_.cy) / 2) | 1;
        const int left = std::max(0, static_cast<int>(ghostSize_.cx) - box - 2);
        const int top = std::max(0, static_cast<int>(ghostSize_.cy) - box - 2);
        const RECT outer{left, top, left + box, top + box};
        FillRect(dc, &outer, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        const RECT inner{left + 1, top + 1, left + box - 1, top + box - 1};
        FillRect(dc, &inner, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        const int mid = box / 2;
        const int arm = std::max(2, box / 2 - 2);
        const RECT across{left + mid - arm, top + mid, left + mid + arm + 1, top + mid + 1};
        const RECT down{left + mid, top + mid - arm, left + mid + 1, top + mid + arm + 1};
        FillRect(dc, &across, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        FillRect(dc, &down, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    }
    SelectObject(dc, old);
    DeleteDC(dc);
    ReleaseDC(hwnd_, screen);
    if (ghostBitmap_) {
        DeleteObject(ghostBitmap_);
    }
    ghostBitmap_ = bitmap;
    ghostCopy_ = copy;
    SetWindowLongPtrW(ghost_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ghostBitmap_));
    InvalidateRect(ghost_, nullptr, FALSE);
}

void TabStrip::MoveGhost(POINT client) {
    if (!ghost_) {
        return;
    }
    POINT screen{client.x - ghostOffset_.x, client.y - ghostOffset_.y};
    ClientToScreen(hwnd_, &screen);
    SetWindowPos(ghost_, HWND_TOPMOST, screen.x, screen.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    const bool copy = ControlDown() && outsideTarget_;
    if (copy != ghostCopy_) {
        UpdateGhostImage(copy);
    }
}

void TabStrip::DestroyGhost() {
    if (ghost_) {
        DestroyWindow(ghost_);
        ghost_ = nullptr;
    }
    if (ghostBitmap_) {
        DeleteObject(ghostBitmap_);
        ghostBitmap_ = nullptr;
    }
    ghostCopy_ = false;
}

}  // namespace avtail
