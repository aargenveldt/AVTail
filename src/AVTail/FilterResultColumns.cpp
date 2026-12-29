// Spalten der Filteransicht ([16] Filteransicht - Spalten, Zeilennummer,
// Zeitstempel und Regex-Gruppen): Spaltenmodell, Zellen, Ausdrucksnummer im
// Gutter und Tooltips von FilterResultView - eigene Datei, damit
// FilterResultView.cpp bei Navigation und Laden bleibt.
#include <windows.h>
#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdarg>
#include <cwchar>

#include "AppSettings.h"
#include "FilterCellFormat.h"
#include "FilterResultView.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

// Innenabstand einer Zelle links und rechts.
constexpr int kCellPadPx = 4;
// Doppelklick: "optimal" gilt bis optimal + 3 px ([16]).
constexpr int kOptimalTolerancePx = 3;
constexpr int kMinColumnPx = 8;
constexpr wchar_t kEllipsis = static_cast<wchar_t>(0x2026);

const wchar_t kLineKey[] = L"#line";
const wchar_t kTimeKey[] = L"#time";

std::wstring Format(UINT id, ...) {
    const std::wstring format = LoadStr(id);
    wchar_t buffer[2048];
    va_list args;
    va_start(args, id);
    const int written = _vsnwprintf_s(buffer, _countof(buffer), _TRUNCATE, format.c_str(), args);
    va_end(args);
    return written < 0 && buffer[0] == L'\0' ? format : std::wstring(buffer);
}

COLORREF Mix(COLORREF color, COLORREF base, int percent) {
    auto channel = [percent](int c, int b) { return (c * percent + b * (100 - percent) + 50) / 100; };
    return RGB(channel(GetRValue(color), GetRValue(base)), channel(GetGValue(color), GetGValue(base)),
               channel(GetBValue(color), GetBValue(base)));
}

int TextWidth(HDC dc, const std::wstring& text) {
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    return static_cast<int>(size.cx);
}

}  // namespace

// ---------------------------------------------------------------------------
// Modell
// ---------------------------------------------------------------------------

void FilterResultView::SetUiFont(HFONT uiFont) {
    uiFont_ = uiFont;
    SetGutterUiFont(uiFont_);  // [20] Nummern im Gutter: verkleinerte UI-Schrift.
}

void FilterResultView::SetColumnOptions(const ColumnOptions& options) {
    if (options == columnOptions_ && !columns_.empty()) {
        return;
    }
    const bool formatChanged = options.timeOnly != columnOptions_.timeOnly;
    columnOptions_ = options;
    if (formatChanged) {
        ResetCellCache();
    }
    RebuildColumns();
    ApplyInitialWidths();
    ColumnsChanged(/*prefixChanged=*/true);
}

void FilterResultView::SetFilterExpressions(const std::vector<FilterExpression>& filters, FilterGroupScope scope,
                                            std::size_t maxGroupColumns, bool timeTenths) {
    groups_ = std::make_unique<FilterGroupExtractor>(filters, scope, maxGroupColumns);
    timeTenths_ = timeTenths;
    expressionCount_ = static_cast<int>(std::min<std::size_t>(filters.size(), kMaxFilterExpressions));
    ResetCellCache();
    RebuildColumns();
    ApplyInitialWidths();
    RefreshGutter();
    ColumnsChanged(/*prefixChanged=*/true);
}

void FilterResultView::RebuildColumns() {
    columns_.clear();
    columns_.push_back(Column{ColumnKind::Line, 0, kLineKey});
    columns_.push_back(Column{ColumnKind::Time, 0, kTimeKey});
    if (groups_) {
        const auto& layout = groups_->Layout();
        for (std::size_t g = 0; g < layout.columns.size(); ++g) {
            columns_.push_back(Column{ColumnKind::Group, g, layout.columns[g].key});
        }
    }
    visibleColumns_.clear();
    if (columnOptions_.textOnly) {
        return;
    }
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        const ColumnKind kind = columns_[i].kind;
        if ((kind == ColumnKind::Line && columnOptions_.showLine) ||
            (kind == ColumnKind::Time && columnOptions_.showTime) ||
            (kind == ColumnKind::Group && columnOptions_.showGroups)) {
            visibleColumns_.push_back(i);
        }
    }
}

void FilterResultView::ApplyInitialWidths() {
    for (const Column& column : columns_) {
        if (widthByKey_.count(column.key)) {
            continue;
        }
        switch (columnOptions_.initialWidth) {
            case InitialColumnWidth::Minimal:
                widthByKey_[column.key] = MinimalColumnWidthPx();
                break;
            case InitialColumnWidth::Pixels:
                widthByKey_[column.key] = std::max(kMinColumnPx, columnOptions_.initialWidthPx);
                break;
            case InitialColumnWidth::Optimal:
                widthByKey_[column.key] = OptimalWidthPx(column);
                autoWidthKeys_.insert(column.key);
                break;
        }
    }
}

int FilterResultView::WidthOf(const Column& column) const {
    const auto it = widthByKey_.find(column.key);
    return it != widthByKey_.end() ? it->second : MinimalColumnWidthPx();
}

void FilterResultView::ColumnsChanged(bool prefixChanged) {
    int prefix = 0;
    for (std::size_t index : visibleColumns_) {
        prefix += WidthOf(columns_[index]);
    }
    if (prefix != prefixPx_ || prefixChanged) {
        prefixPx_ = prefix;
        InvalidateLinePrefixes();
    }
    if (columnsChangedCallback_) {
        columnsChangedCallback_();
    }
}

void FilterResultView::GrowAutoWidths(bool relayout) {
    if (autoWidthKeys_.empty() || !hwnd_) {
        return;
    }
    bool changed = false;
    for (std::size_t index : visibleColumns_) {
        const Column& column = columns_[index];
        if (!autoWidthKeys_.count(column.key)) {
            continue;
        }
        const int optimal = OptimalWidthPx(column);
        int& width = widthByKey_[column.key];
        if (optimal > width) {
            width = optimal;
            changed = true;
        }
    }
    if (!changed) {
        return;
    }
    int prefix = 0;
    for (std::size_t index : visibleColumns_) {
        prefix += WidthOf(columns_[index]);
    }
    prefixPx_ = prefix;
    InvalidateLinePrefixes(relayout);
    if (columnsChangedCallback_) {
        columnsChangedCallback_();
    }
}

void FilterResultView::SetColumnWidthPx(std::size_t visibleIndex, int width) {
    if (visibleIndex >= visibleColumns_.size()) {
        return;
    }
    const Column& column = columns_[visibleColumns_[visibleIndex]];
    autoWidthKeys_.erase(column.key);
    widthByKey_[column.key] = std::max(kMinColumnPx, width);
    ColumnsChanged(/*prefixChanged=*/false);
}

bool FilterResultView::ToggleMinimizes(std::size_t visibleIndex) const {
    if (visibleIndex >= visibleColumns_.size()) {
        return false;
    }
    const Column& column = columns_[visibleColumns_[visibleIndex]];
    const int width = WidthOf(column);
    const int optimal = OptimalWidthPx(column);
    return width >= optimal && width <= optimal + kOptimalTolerancePx;
}

void FilterResultView::ToggleColumnWidth(std::size_t visibleIndex) {
    if (visibleIndex >= visibleColumns_.size()) {
        return;
    }
    const Column& column = columns_[visibleColumns_[visibleIndex]];
    SetColumnWidthPx(visibleIndex, ToggleMinimizes(visibleIndex) ? MinimalColumnWidthPx() : OptimalWidthPx(column));
}

void FilterResultView::SetAllColumnsOptimal() {
    for (std::size_t index : visibleColumns_) {
        autoWidthKeys_.erase(columns_[index].key);
        widthByKey_[columns_[index].key] = OptimalWidthPx(columns_[index]);
    }
    ColumnsChanged(/*prefixChanged=*/false);
}

void FilterResultView::SetAllColumnsMinimal() {
    for (std::size_t index : visibleColumns_) {
        autoWidthKeys_.erase(columns_[index].key);
        widthByKey_[columns_[index].key] = MinimalColumnWidthPx();
    }
    ColumnsChanged(/*prefixChanged=*/false);
}

int FilterResultView::MinimalColumnWidthPx() const {
    // 3 x "W" plus Platz fuer eine End-Ellipse ([16]).
    if (!hwnd_ || !TextFont()) {
        return 40;
    }
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, TextFont());
    const int width = TextWidth(dc, L"WWW") + TextWidth(dc, std::wstring(1, kEllipsis)) + 2 * kCellPadPx;
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return width;
}

int FilterResultView::OptimalWidthPx(const Column& column) const {
    // "Optimal heisst: Der Inhalt kann gerade komplett angezeigt werden" -
    // gemessen ueber die geladenen Zeilen (das Fenster um die Anzeige).
    const int minimal = MinimalColumnWidthPx();
    if (!hwnd_ || !TextFont()) {
        return minimal;
    }
    const auto columnIndex = static_cast<std::size_t>(&column - columns_.data());
    if (columnIndex >= columns_.size()) {
        return minimal;
    }
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, TextFont());
    int widest = 0;
    for (const DisplayLine& line : lines_) {
        if (const std::vector<std::wstring>* cells = CachedCells(line); cells && columnIndex < cells->size()) {
            const std::wstring& cell = (*cells)[columnIndex];
            widest = std::max(widest, PieceWidth(dc, cell.c_str(), cell.size()));  // [24] Phase 5
        }
    }
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return widest > 0 ? std::max(minimal, widest + 2 * kCellPadPx) : minimal;
}

// ---------------------------------------------------------------------------
// Zellen
// ---------------------------------------------------------------------------

std::vector<std::wstring> FilterResultView::FormatCells(const FilterResultEntry& entry,
                                                        const std::wstring& text) const {
    std::vector<std::wstring> cells;
    cells.reserve(columns_.size());
    std::vector<std::wstring> groupCells;
    for (const Column& column : columns_) {
        switch (column.kind) {
            case ColumnKind::Line:
                cells.push_back(FormatFilterLineNumber(entry));
                break;
            case ColumnKind::Time:
                cells.push_back(FormatFilterTime(entry, columnOptions_.timeOnly, timeTenths_));
                break;
            case ColumnKind::Group:
                if (groupCells.empty() && groups_) {
                    groupCells = groups_->Extract(entry.filterIndex, text);
                }
                cells.push_back(column.group < groupCells.size() ? groupCells[column.group] : std::wstring());
                break;
        }
    }
    return cells;
}

const FilterResultEntry* FilterResultView::EntryOf(const DisplayLine& line) const {
    if (lines_.empty() || &line < lines_.data() || &line >= lines_.data() + lines_.size() || !line.selectable) {
        return nullptr;
    }
    const auto index = static_cast<std::size_t>(&line - lines_.data());
    const std::size_t base = hasTopMarker_ ? 1 : 0;
    if (index < base || index - base >= windowHits_.size()) {
        return nullptr;
    }
    const FilterResultEntry& entry = windowHits_[index - base];
    return entry.IsMarker() ? nullptr : &entry;
}

const std::vector<std::wstring>* FilterResultView::CachedCells(const DisplayLine& line) const {
    const FilterResultEntry* entry = EntryOf(line);
    if (!entry) {
        return nullptr;
    }
    auto it = cellCache_.find(entry->fileOffset);
    if (it == cellCache_.end()) {
        it = cellCache_.emplace(entry->fileOffset, FormatCells(*entry, line.text)).first;
    }
    return &it->second;
}

std::vector<std::wstring> FilterResultView::VisibleColumnTitles() const {
    std::vector<std::wstring> titles;
    for (std::size_t index : visibleColumns_) {
        titles.push_back(TitleOf(columns_[index]));
    }
    return titles;
}

std::vector<std::wstring> FilterResultView::VisibleCells(const FilterResultEntry& entry,
                                                         const std::wstring& text) const {
    const std::vector<std::wstring> all = FormatCells(entry, text);
    std::vector<std::wstring> cells;
    for (std::size_t index : visibleColumns_) {
        cells.push_back(index < all.size() ? all[index] : std::wstring());
    }
    return cells;
}

std::wstring FilterResultView::TitleOf(const Column& column) const {
    switch (column.kind) {
        case ColumnKind::Line: return LoadStr(IDS_FC_LINE);
        case ColumnKind::Time: return LoadStr(IDS_FC_TIME);
        case ColumnKind::Group: return column.key;
    }
    return {};
}

std::wstring FilterResultView::TooltipOf(const Column& column) const {
    switch (column.kind) {
        case ColumnKind::Line: return LoadStr(IDS_FC_TIP_LINE);
        case ColumnKind::Time: return LoadStr(IDS_FC_TIP_TIME);
        case ColumnKind::Group: break;
    }
    if (!groups_ || column.group >= groups_->Layout().columns.size()) {
        return column.key;
    }
    const FilterGroupColumn& group = groups_->Layout().columns[column.group];
    std::wstring tip = Format(IDS_FC_TIP_GROUP, group.key.c_str());
    for (const FilterGroupSource& source : group.sources) {
        tip += L"\n" + Format(IDS_FC_TIP_GROUP_SOURCE, source.expression + 1, source.group,
                              groups_->ExpressionPattern(source.expression).c_str());
    }
    if (groups_->Layout().omittedColumns > 0) {
        tip += L"\n\n" + Format(IDS_FC_TIP_OMITTED, static_cast<int>(groups_->Layout().omittedColumns));
    }
    return tip;
}

std::vector<FilterResultView::HeaderItem> FilterResultView::HeaderItems() const {
    std::vector<HeaderItem> items;
    int x = TextLeftPx() - HorizontalScrollPx();
    for (std::size_t index : visibleColumns_) {
        const Column& column = columns_[index];
        HeaderItem item;
        item.title = TitleOf(column);
        item.tooltip = TooltipOf(column);
        item.left = x;
        item.width = WidthOf(column);
        item.resizable = true;
        x += item.width;
        items.push_back(std::move(item));
    }
    HeaderItem text;
    text.title = LoadStr(IDS_FC_TEXT);
    text.tooltip = LoadStr(IDS_FC_TIP_TEXT);
    text.left = x;
    text.width = std::max(0, std::max(ClientWidthPx(), x + maxLineWidthPx_) - x);
    items.push_back(std::move(text));
    return items;
}

// ---------------------------------------------------------------------------
// Zeichnen
// ---------------------------------------------------------------------------

std::optional<GutterSymbol> FilterResultView::GutterSymbolOf(const DisplayLine& line) const {
    const FilterResultEntry* entry = EntryOf(line);
    if (!entry || entry->IsMarker()) {
        return std::nullopt;
    }
    // [20]: Symbol je Rolle - konstante Breite, kein Verbreitern nach der
    // Ziffernzahl mehr.
    return SymbolForElement(groupShape_, entry->filterIndex);
}

int FilterResultView::LinePrefixPx(const DisplayLine& line) const {
    // Marker-Eintraege belegen weiterhin die ganze Zeile ([16]).
    return line.selectable ? prefixPx_ : 0;
}

void FilterResultView::PaintLinePrefix(HDC dc, const DisplayLine& line, int left, int y, int rowHeight, int textY,
                                       bool selected) const {
    const std::vector<std::wstring>* cells = CachedCells(line);
    if (!cells) {
        return;
    }
    const bool focused = GetFocus() == hwnd_;
    const COLORREF background = selected ? SelectedBackground(focused, BackgroundColor()) : BackgroundColor();
    const COLORREF text = selected ? SelectedText(focused, TextColor()) : TextColor();
    HGDIOBJ oldFont = SelectObject(dc, TextFont());
    const int oldMode = SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, text);
    SetBkColor(dc, background);  // [24] Phase 5: Zellen der Kuerzel-Kaestchen.
    HPEN pen = CreatePen(PS_SOLID, 1, Mix(TextColor(), background, 25));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    const int ellipsisWidth = TextWidth(dc, std::wstring(1, kEllipsis));
    int x = left;
    for (std::size_t index : visibleColumns_) {
        const Column& column = columns_[index];
        const int width = WidthOf(column);
        const std::wstring& value = index < cells->size() ? (*cells)[index] : std::wstring();
        RECT rect{x + kCellPadPx, textY, x + width - kCellPadPx, y + rowHeight};
        if (!value.empty() && rect.right > rect.left) {
            // [24] Phase 5: Sonderzeichen wie im Text (PieceWidth()/
            // DrawPiece()); zu lang: Auslassungszeichen, ohne ein Ersatzpaar
            // zu zerteilen.
            const int available = rect.right - rect.left;
            auto width = [&](std::size_t from, std::size_t count) {
                return PieceWidth(dc, value.c_str() + from, count);
            };
            auto isLowSurrogate = [&](std::size_t i) {
                return i < value.size() && value[i] >= 0xDC00 && value[i] <= 0xDFFF;
            };
            const bool fits = width(0, value.size()) <= available;
            if (column.kind == ColumnKind::Time) {
                // Rechtsbuendig mit Start-Ellipse ([16]).
                std::size_t skip = 0;
                if (!fits) {
                    skip = 1;
                    while (skip < value.size() &&
                           (isLowSurrogate(skip) || width(skip, value.size() - skip) + ellipsisWidth > available)) {
                        ++skip;
                    }
                }
                const int shownWidth = width(skip, value.size() - skip) + (fits ? 0 : ellipsisWidth);
                int drawX = rect.right - shownWidth;
                if (!fits) {
                    ExtTextOutW(dc, drawX, rect.top, 0, nullptr, &kEllipsis, 1, nullptr);
                    drawX += ellipsisWidth;
                }
                DrawPiece(dc, drawX, rect.top, 0, nullptr, value.c_str() + skip, value.size() - skip,
                          /*selectionColors=*/selected);
            } else {
                std::size_t count = value.size();
                if (!fits) {
                    // Laengster Anfang, hinter den das Auslassungszeichen passt.
                    std::size_t low = 0;
                    std::size_t high = value.size();
                    while (low < high) {
                        const std::size_t mid = (low + high + 1) / 2;
                        if (width(0, mid) + ellipsisWidth <= available) {
                            low = mid;
                        } else {
                            high = mid - 1;
                        }
                    }
                    count = isLowSurrogate(low) && low > 0 ? low - 1 : low;
                }
                DrawPiece(dc, rect.left, rect.top, ETO_CLIPPED, &rect, value.c_str(), count,
                          /*selectionColors=*/selected);
                if (!fits) {
                    ExtTextOutW(dc, rect.left + width(0, count), rect.top, ETO_CLIPPED, &rect, &kEllipsis, 1,
                                nullptr);
                }
            }
        }
        MoveToEx(dc, x + width - 1, y, nullptr);
        LineTo(dc, x + width - 1, y + rowHeight);
        x += width;
    }
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    SetBkMode(dc, oldMode);
    SelectObject(dc, oldFont);
}

void FilterResultView::OnHorizontalScrolled() {
    if (columnsChangedCallback_) {
        columnsChangedCallback_();
    }
}

// ---------------------------------------------------------------------------
// Tooltips: Ausdruck auf der Nummer im Gutter, voller Inhalt abgeschnittener
// Zellen
// ---------------------------------------------------------------------------

void FilterResultView::EnsureTip() {
    if (tip_ || !hwnd_) {
        return;
    }
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, nullptr, nullptr);
    if (!tip_) {
        return;
    }
    TTTOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    tool.uId = 1;
    tool.lpszText = LPSTR_TEXTCALLBACKW;
    SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, 600);
    if (uiFont_) {
        SendMessageW(tip_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    }
}

std::wstring FilterResultView::TooltipAt(int x, int y, RECT& rect) const {
    const int index = LineIndexAtY(y);
    if (index < 0 || index >= static_cast<int>(lines_.size())) {
        return {};
    }
    const DisplayLine& line = lines_[static_cast<std::size_t>(index)];
    const FilterResultEntry* entry = EntryOf(line);
    if (!entry) {
        return {};
    }
    const int top = LineTopY(index);
    const int bottom = index + 1 < static_cast<int>(lines_.size()) ? LineTopY(index + 1) : ClientHeightPx();
    if (y < top || y >= bottom) {
        return {};
    }
    const int gutter = GutterWidthPx();
    if (x < gutter) {
        if (!groups_ || entry->IsMarker()) {
            return {};
        }
        rect = RECT{0, top, gutter, bottom};
        // [20]: Rolle und vollstaendiger Ausdruck des Elements.
        return Format(IDS_FC_TIP_ELEMENT, RoleLabel(groupShape_, entry->filterIndex).c_str(),
                      groups_->ExpressionPattern(entry->filterIndex).c_str());
    }
    const int textLeft = TextLeftPx();
    if (x < textLeft || visibleColumns_.empty()) {
        return {};
    }
    const std::vector<std::wstring>* cells = CachedCells(line);
    if (!cells) {
        return {};
    }
    int left = textLeft - HorizontalScrollPx();
    for (std::size_t index2 : visibleColumns_) {
        const int width = WidthOf(columns_[index2]);
        if (x >= left && x < left + width) {
            const std::wstring& value = index2 < cells->size() ? (*cells)[index2] : std::wstring();
            if (value.empty()) {
                return {};
            }
            HDC dc = GetDC(hwnd_);
            HGDIOBJ old = SelectObject(dc, TextFont());
            const bool truncated = PieceWidth(dc, value.c_str(), value.size()) > width - 2 * kCellPadPx;
            SelectObject(dc, old);
            ReleaseDC(hwnd_, dc);
            if (!truncated) {
                return {};
            }
            rect = RECT{std::max(left, textLeft), top, left + width, bottom};
            return value;
        }
        left += width;
    }
    return {};
}

std::optional<FilterResultView::CellHit> FilterResultView::CellAt(POINT client) const {
    const int index = LineIndexAtY(client.y);
    if (index < 0 || index >= static_cast<int>(lines_.size()) || visibleColumns_.empty()) {
        return std::nullopt;
    }
    const DisplayLine& line = lines_[static_cast<std::size_t>(index)];
    const int top = LineTopY(index);
    const int bottom = index + 1 < static_cast<int>(lines_.size()) ? LineTopY(index + 1) : ClientHeightPx();
    // Links vom Textbereich liegt der Gutter (gerollte Spalten verschwinden
    // darunter).
    if (client.y < top || client.y >= bottom || client.x < TextLeftPx()) {
        return std::nullopt;
    }
    const std::vector<std::wstring>* cells = CachedCells(line);
    if (!cells) {
        return std::nullopt;  // Marker oder kein Treffer.
    }
    int left = TextLeftPx() - HorizontalScrollPx();
    for (std::size_t column : visibleColumns_) {
        const int width = WidthOf(columns_[column]);
        if (client.x >= left && client.x < left + width) {
            return CellHit{TitleOf(columns_[column]), column < cells->size() ? (*cells)[column] : std::wstring()};
        }
        left += width;
    }
    return std::nullopt;  // im Fundtext.
}

void FilterResultView::UpdateTip(int x, int y) {
    EnsureTip();
    if (!tip_) {
        return;
    }
    RECT rect{};
    std::wstring text = TooltipAt(x, y, rect);
    if (text == tipText_ && EqualRect(&rect, &tipRect_)) {
        return;
    }
    tipText_ = std::move(text);
    tipRect_ = tipText_.empty() ? RECT{} : rect;
    SendMessageW(tip_, TTM_POP, 0, 0);
    TTTOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = hwnd_;
    tool.uId = 1;
    tool.rect = tipRect_;
    SendMessageW(tip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tool));
}

// Schmaler Streifen ueber der ersten Zeile (kTopPaddingPx): ausserhalb des
// Client-Bereichs, damit Rollen, Treffertest und Caret unveraendert bei y = 0
// beginnen. Gezeichnet wie die Ansicht darunter, samt linker Leiste.
void FilterResultView::PaintTopPadding() const {
    RECT client{};
    RECT window{};
    GetClientRect(hwnd_, &client);
    GetWindowRect(hwnd_, &window);
    POINT origin{0, 0};
    ClientToScreen(hwnd_, &origin);
    const int left = origin.x - window.left;
    const int bottom = origin.y - window.top;
    HDC dc = GetWindowDC(hwnd_);
    if (!dc) {
        return;
    }
    // Bis zum rechten Rahmen (so breit wie der linke) - ueber dem
    // Bildlaufbalken zeichnet Windows den Streifen nicht.
    const int width = window.right - window.left - 2 * left;
    auto fill = [&](int from, int to, COLORREF color) {
        const RECT rect{left + from, bottom - kTopPaddingPx, left + std::min(to, width), bottom};
        if (rect.right > rect.left) {
            SetBkColor(dc, color);
            ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &rect, nullptr, 0, nullptr);
        }
    };
    const AppSettings& settings = CurrentSettings();
    const int gutterWidth = GutterWidthPx();
    fill(0, client.right, BackgroundColor());
    fill(client.right, width, GetSysColor(COLOR_BTNFACE));
    fill(0, gutterWidth, settings.gutterColor);
    fill(gutterWidth, gutterWidth + kGutterLinePx, settings.gutterLineColor);
    ReleaseDC(hwnd_, dc);
}

bool FilterResultView::PreviewMessage(UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result) {
    switch (msg) {
        case WM_NCCALCSIZE: {
            result = DefWindowProcW(hwnd_, msg, wParam, lParam);
            // Beide Formen beginnen mit dem Rechteck des Client-Bereichs.
            RECT& client = *reinterpret_cast<RECT*>(lParam);
            client.top = std::min(client.top + kTopPaddingPx, client.bottom);
            return true;
        }
        case WM_NCPAINT:
            result = DefWindowProcW(hwnd_, msg, wParam, lParam);
            PaintTopPadding();
            return true;
        case WM_PAINT:
            // Farben und Breite der Leiste koennen sich geaendert haben.
            PaintTopPadding();
            return false;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            if (msg == WM_MOUSEMOVE) {
                UpdateTip(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            }
            if (tip_) {
                MSG relay{hwnd_, msg, wParam, lParam, 0, {}};
                SendMessageW(tip_, TTM_RELAYEVENT, 0, reinterpret_cast<LPARAM>(&relay));
            }
            return false;
        case WM_MOUSEWHEEL:
        case WM_VSCROLL:
        case WM_HSCROLL:
            if (tip_) {
                SendMessageW(tip_, TTM_POP, 0, 0);
                tipText_.clear();
                tipRect_ = RECT{};
            }
            return false;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (tip_ && header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                info->lpszText = tipText_.empty() ? nullptr : tipText_.data();
                info->szText[0] = L'\0';
                result = 0;
                return true;
            }
            return false;
        }
        case WM_DESTROY:
            if (tip_) {
                DestroyWindow(tip_);
                tip_ = nullptr;
            }
            return false;
        default:
            return false;
    }
}

}  // namespace avtail
