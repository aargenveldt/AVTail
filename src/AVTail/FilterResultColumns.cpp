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

std::wstring FormatLineNumber(const FilterResultEntry& entry) {
    if (entry.lineOverflow) {
        return L">4G";
    }
    if (entry.lineNumber == 0) {
        return {};
    }
    return (entry.lineRelative ? L"+" : L"") + std::to_wstring(entry.lineNumber);
}

std::wstring FormatTime(const FilterResultEntry& entry, bool timeOnly, bool tenths) {
    if (entry.timeUtc == 0) {
        return {};
    }
    FILETIME utc{};
    utc.dwLowDateTime = static_cast<DWORD>(entry.timeUtc & 0xFFFFFFFFu);
    utc.dwHighDateTime = static_cast<DWORD>(entry.timeUtc >> 32);
    SYSTEMTIME utcTime{};
    SYSTEMTIME local{};
    // Gespeichert UTC, angezeigt Ortszeit - mit der Sommerzeitregel des
    // jeweiligen Datums (nicht der aktuellen, wie FileTimeToLocalFileTime).
    if (!FileTimeToSystemTime(&utc, &utcTime) || !SystemTimeToTzSpecificLocalTime(nullptr, &utcTime, &local)) {
        return {};
    }
    wchar_t buffer[64];
    if (timeOnly) {
        swprintf_s(buffer, L"%02u:%02u:%02u", local.wHour, local.wMinute, local.wSecond);
    } else {
        swprintf_s(buffer, L"%04u-%02u-%02u %02u:%02u:%02u", local.wYear, local.wMonth, local.wDay, local.wHour,
                   local.wMinute, local.wSecond);
    }
    std::wstring text = buffer;
    if (tenths) {
        text += L"." + std::to_wstring(local.wMilliseconds / 100);
    }
    return text;
}

}  // namespace

// ---------------------------------------------------------------------------
// Modell
// ---------------------------------------------------------------------------

void FilterResultView::SetUiFont(HFONT uiFont) {
    uiFont_ = uiFont;
    if (gutterFont_) {
        DeleteObject(gutterFont_);
        gutterFont_ = nullptr;
    }
    if (uiFont_) {
        LOGFONTW font{};
        GetObjectW(uiFont_, sizeof(font), &font);
        // "passend verkleinerte UI-Schrift" ([16]): vier Fuenftel.
        font.lfHeight = font.lfHeight < 0 ? std::min(-6L, font.lfHeight * 4 / 5) : std::max(6L, font.lfHeight * 4 / 5);
        gutterFont_ = CreateFontIndirectW(&font);
    }
    RefreshGutter();
}

void FilterResultView::SetColumnOptions(const ColumnOptions& options) {
    if (options == columnOptions_ && !columns_.empty()) {
        return;
    }
    const bool formatChanged =
        options.timeOnly != columnOptions_.timeOnly || options.tenths != columnOptions_.tenths;
    columnOptions_ = options;
    if (formatChanged) {
        ResetCellCache();
    }
    RebuildColumns();
    ApplyInitialWidths();
    ColumnsChanged(/*prefixChanged=*/true);
}

void FilterResultView::SetFilterExpressions(const std::vector<FilterExpression>& filters, FilterGroupScope scope,
                                            std::size_t maxGroupColumns) {
    groups_ = std::make_unique<FilterGroupExtractor>(filters, scope, maxGroupColumns);
    expressionCount_ = static_cast<int>(std::min<std::size_t>(filters.size(), kMaxFilterExpressions));
    ResetCellCache();
    RebuildColumns();
    ApplyInitialWidths();
    RefreshGutter();  // Breite der Randspalte nach der Ziffernzahl.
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
            widest = std::max(widest, TextWidth(dc, (*cells)[columnIndex]));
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
                cells.push_back(FormatLineNumber(entry));
                break;
            case ColumnKind::Time:
                cells.push_back(FormatTime(entry, columnOptions_.timeOnly, columnOptions_.tenths));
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

int FilterResultView::GutterWidthPx() const {
    const int standard = TextViewBase::GutterWidthPx();
    if (expressionCount_ <= 1 || !gutterFont_ || !hwnd_) {
        return standard;
    }
    // Konstante Breite nach der Ziffernzahl der hoechsten Nummer.
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, gutterFont_);
    const int digits = static_cast<int>(std::to_wstring(expressionCount_).size());
    const int box = TextWidth(dc, std::wstring(static_cast<std::size_t>(digits), L'0')) + 6;
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    return std::max(standard, box + 4);
}

bool FilterResultView::PaintGutterMarker(HDC dc, const DisplayLine& line, int centerY, int gutterWidth) const {
    if (expressionCount_ <= 1 || !gutterFont_) {
        return false;  // ein Ausdruck: es bleibt beim Kreis.
    }
    const FilterResultEntry* entry = EntryOf(line);
    if (!entry) {
        return false;
    }
    const AppSettings& settings = CurrentSettings();
    HGDIOBJ oldFont = SelectObject(dc, gutterFont_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    const int digits = static_cast<int>(std::to_wstring(expressionCount_).size());
    const int boxWidth = TextWidth(dc, std::wstring(static_cast<std::size_t>(digits), L'0')) + 6;
    const int boxHeight = static_cast<int>(metrics.tmHeight) + 2;
    const int left = (gutterWidth - boxWidth) / 2;
    const int top = centerY - boxHeight / 2;
    HPEN pen = CreatePen(PS_SOLID, 1, settings.markerBorderColor);
    HBRUSH brush = CreateSolidBrush(settings.markerFillColor);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    RoundRect(dc, left, top, left + boxWidth, top + boxHeight, 5, 5);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
    const std::wstring number = std::to_wstring(entry->filterIndex + 1);
    RECT rect{left, top, left + boxWidth, top + boxHeight};
    const int oldMode = SetBkMode(dc, TRANSPARENT);
    const COLORREF oldColor = SetTextColor(dc, settings.markerBorderColor);
    DrawTextW(dc, number.c_str(), static_cast<int>(number.size()), &rect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(dc, oldColor);
    SetBkMode(dc, oldMode);
    SelectObject(dc, oldFont);
    return true;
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
            if (column.kind == ColumnKind::Time) {
                // Rechtsbuendig mit Start-Ellipse ([16]).
                const int available = rect.right - rect.left;
                std::wstring shown = value;
                if (TextWidth(dc, value) > available) {
                    std::size_t skip = 1;
                    while (skip < value.size() &&
                           TextWidth(dc, value.substr(skip)) + ellipsisWidth > available) {
                        ++skip;
                    }
                    shown = std::wstring(1, kEllipsis) + value.substr(std::min(skip, value.size()));
                }
                DrawTextW(dc, shown.c_str(), static_cast<int>(shown.size()), &rect,
                          DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);
            } else {
                DrawTextW(dc, value.c_str(), static_cast<int>(value.size()), &rect,
                          DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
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
        if (expressionCount_ <= 1 || !groups_) {
            return {};
        }
        rect = RECT{0, top, gutter, bottom};
        return Format(IDS_FC_TIP_EXPRESSION, entry->filterIndex + 1,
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
            const bool truncated = TextWidth(dc, value) > width - 2 * kCellPadPx;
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

bool FilterResultView::PreviewMessage(UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result) {
    switch (msg) {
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
