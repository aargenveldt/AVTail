#include "FontList.h"

#include <commctrl.h>

#include <algorithm>
#include <vector>

#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

bool EqualsIgnoreCase(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                TRUE) == CSTR_EQUAL;
}

bool StartsWithIgnoreCase(const std::wstring& text, const std::wstring& prefix) {
    return text.size() >= prefix.size() &&
           CompareStringOrdinal(text.c_str(), static_cast<int>(prefix.size()), prefix.c_str(),
                                static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL;
}

bool Contains(const std::vector<std::wstring>& faces, const std::wstring& face) {
    return std::any_of(faces.begin(), faces.end(), [&face](const std::wstring& f) { return EqualsIgnoreCase(f, face); });
}

struct FaceInfo {
    bool usable = false;  // nicht nur im SYMBOL_CHARSET.
    bool fixed = false;   // feste Zeichenbreite.
};

// Alle installierten Schriften ausser den vertikalen "@"-Varianten und
// reinen Symbolschriften.
int CALLBACK CollectFontFace(const LOGFONTW* logFont, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    auto* faces = reinterpret_cast<std::map<std::wstring, FaceInfo>*>(lParam);
    const std::wstring face = logFont->lfFaceName;
    if (face.empty() || face[0] == L'@') {
        return 1;
    }
    FaceInfo& info = (*faces)[face];
    if (logFont->lfCharSet != SYMBOL_CHARSET) {
        info.usable = true;
        info.fixed = info.fixed || (logFont->lfPitchAndFamily & 3) == FIXED_PITCH;
    }
    return 1;
}

constexpr UINT_PTR kSubclassId = 0x464C;  // "FL"

}  // namespace

std::wstring ComboItemText(HWND combo, int index) {
    const LRESULT length = SendMessageW(combo, CB_GETLBTEXTLEN, index, 0);
    if (length == CB_ERR) {
        return std::wstring();
    }
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    SendMessageW(combo, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(text.data()));
    text.resize(static_cast<std::size_t>(length));
    return text;
}

FontComboSupport::~FontComboSupport() {
    if (list_ && IsWindow(list_)) {
        RemoveWindowSubclass(list_, &FontComboSupport::ListProc, kSubclassId);
    }
    for (auto& [face, font] : previewFonts_) {
        DeleteObject(font);
    }
    if (headerFont_) {
        DeleteObject(headerFont_);
    }
}

void FontComboSupport::Fill(HWND combo, HFONT uiFont, const std::wstring& leadingEntry, bool lazy) {
    combo_ = combo;
    uiFont_ = uiFont;
    leading_ = leadingEntry;
    std::map<std::wstring, FaceInfo> faces;
    HDC dc = GetDC(combo);
    LOGFONTW query{};
    query.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &query, &CollectFontFace, reinterpret_cast<LPARAM>(&faces), 0);
    ReleaseDC(combo, dc);

    top_.clear();
    const std::wstring& standard = TextViewBase::DefaultFontFace();
    if (!standard.empty()) {
        top_.push_back(standard);
    }
    if (!EqualsIgnoreCase(standard, L"Consolas") && faces.count(L"Consolas") && faces[L"Consolas"].usable) {
        top_.push_back(L"Consolas");
    }
    mono_.clear();
    prop_.clear();
    for (const auto& [face, info] : faces) {
        if (info.usable) {
            (info.fixed ? mono_ : prop_).push_back(face);
        }
    }
    const auto byName = [](const std::wstring& a, const std::wstring& b) {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    };
    std::sort(mono_.begin(), mono_.end(), byName);
    std::sort(prop_.begin(), prop_.end(), byName);

    COMBOBOXINFO info{sizeof(info)};
    if (GetComboBoxInfo(combo, &info) && info.hwndList) {
        list_ = info.hwndList;
        SetWindowSubclass(list_, &FontComboSupport::ListProc, kSubclassId, reinterpret_cast<DWORD_PTR>(this));
    }
    // Die Liste mindestens so breit, dass die Ueberschriften ganz lesbar sind.
    {
        HDC measure = GetDC(combo);
        HGDIOBJ old = SelectObject(measure, HeaderFont());
        int width = 0;
        for (UINT id : {IDS_FONT_GROUP_MONO, IDS_FONT_GROUP_PROP}) {
            const std::wstring label = FormatStr(id, L"9999");
            SIZE extent{};
            GetTextExtentPoint32W(measure, label.c_str(), static_cast<int>(label.size()), &extent);
            TEXTMETRICW metrics{};
            GetTextMetricsW(measure, &metrics);
            // Text, Dreieck (wie in Draw()), Raender, Bildlaufleiste.
            width = std::max(width, static_cast<int>(extent.cx + 3 + 4 + 2 * ((metrics.tmHeight + 6) / 3) + 8 +
                                                     GetSystemMetrics(SM_CXVSCROLL) + 4));
        }
        SelectObject(measure, old);
        ReleaseDC(combo, measure);
        droppedWidth_ = width;
        WidenDropDown(width);
    }
    measured_.clear();
    filled_ = !lazy;
    rows_.clear();
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    Apply();
}

void FontComboSupport::EnsureFilled() {
    if (filled_ || !combo_) {
        return;
    }
    filled_ = true;
    Apply();
}

bool FontComboSupport::IsHeader(int index) const {
    if (index < 0 || index >= static_cast<int>(rows_.size())) {
        return false;
    }
    const RowKind kind = rows_[static_cast<std::size_t>(index)].kind;
    return kind == RowKind::MonoHeader || kind == RowKind::PropHeader;
}

std::optional<std::wstring> FontComboSupport::FindFace(const std::wstring& text, bool prefix) const {
    if (text.empty()) {
        return std::nullopt;
    }
    for (const std::vector<std::wstring>* faces : {&top_, &extras_, &mono_, &prop_}) {
        for (const std::wstring& face : *faces) {
            if (prefix ? StartsWithIgnoreCase(face, text) : EqualsIgnoreCase(face, text)) {
                return face;
            }
        }
    }
    return std::nullopt;
}

int FontComboSupport::SelectFace(const std::wstring& face, bool addIfMissing) {
    if (face.empty()) {
        pinned_.reset();
        if (!leading_.empty()) {
            pinned_ = Row{leading_, RowKind::Leading};
        }
    } else if (const std::optional<std::wstring> known = FindFace(face)) {
        pinned_ = Row{*known, RowKind::Face};
    } else if (addIfMissing) {
        // Nicht installiert: trotzdem anzeigen und behalten.
        extras_.push_back(face);
        pinned_ = Row{face, RowKind::Face};
    } else {
        pinned_.reset();
    }
    Apply();
    const int index = pinned_ ? IndexOf(*pinned_) : -1;
    lastIndex_ = index;
    return index;
}

int FontComboSupport::SettleSelection() {
    int index = static_cast<int>(SendMessageW(combo_, CB_GETCURSEL, 0, 0));
    if (index < 0 || index >= static_cast<int>(rows_.size())) {
        return -1;
    }
    if (IsHeader(index)) {
        const int count = static_cast<int>(rows_.size());
        const int step = index >= lastIndex_ ? 1 : -1;
        int target = -1;
        for (int i = index + step; i >= 0 && i < count && target < 0; i += step) {
            target = IsHeader(i) ? -1 : i;
        }
        for (int i = index - step; i >= 0 && i < count && target < 0; i -= step) {
            target = IsHeader(i) ? -1 : i;
        }
        if (target < 0) {
            return -1;
        }
        index = target;
        SendMessageW(combo_, CB_SETCURSEL, static_cast<WPARAM>(index), 0);
    }
    lastIndex_ = index;
    pinned_ = rows_[static_cast<std::size_t>(index)];
    return index;
}

std::vector<FontComboSupport::Row> FontComboSupport::BuildRows() const {
    std::vector<Row> rows;
    if (!leading_.empty()) {
        rows.push_back(Row{leading_, RowKind::Leading});
    }
    for (const std::wstring& face : top_) {
        rows.push_back(Row{face, RowKind::Face});
    }
    for (const std::wstring& face : extras_) {
        rows.push_back(Row{face, RowKind::Face});
    }
    const bool pinnedFace = pinned_ && pinned_->kind == RowKind::Face && !Contains(top_, pinned_->text) &&
                            !Contains(extras_, pinned_->text);
    if (!filled_) {
        // Vor dem Auffuellen steht eine Auswahl ausserhalb des Kopfes vorlaeufig
        // dort.
        if (pinnedFace) {
            rows.push_back(*pinned_);
        }
        return rows;
    }
    const auto addGroup = [&](RowKind header, const std::vector<std::wstring>& faces, bool expanded) {
        rows.push_back(Row{std::wstring(), header});
        for (const std::wstring& face : faces) {
            // Eingeklappt bleibt die gewaehlte Schrift sichtbar.
            if (expanded || (pinnedFace && EqualsIgnoreCase(face, pinned_->text))) {
                rows.push_back(Row{face, RowKind::Face});
            }
        }
    };
    addGroup(RowKind::MonoHeader, mono_, monoExpanded_);
    addGroup(RowKind::PropHeader, prop_, propExpanded_);
    return rows;
}

int FontComboSupport::IndexOf(const Row& row) const {
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i].kind == row.kind && EqualsIgnoreCase(rows_[i].text, row.text)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void FontComboSupport::Apply() {
    if (!combo_) {
        return;
    }
    const std::vector<Row> rows = BuildRows();
    // Nur den geaenderten Mittelteil ersetzen: Ein-/Ausklappen und Auffuellen
    // betreffen einen zusammenhaengenden Block.
    std::size_t head = 0;
    while (head < rows.size() && head < rows_.size() && rows[head] == rows_[head]) {
        ++head;
    }
    std::size_t tail = 0;
    while (tail < rows.size() - head && tail < rows_.size() - head &&
           rows[rows.size() - 1 - tail] == rows_[rows_.size() - 1 - tail]) {
        ++tail;
    }
    const bool editable = (GetWindowLongW(combo_, GWL_STYLE) & 3) == CBS_DROPDOWN;
    std::wstring editText;
    if (editable) {
        const int length = GetWindowTextLengthW(combo_);
        editText.assign(static_cast<std::size_t>(length) + 1, L'\0');
        GetWindowTextW(combo_, editText.data(), length + 1);
        editText.resize(static_cast<std::size_t>(length));
    }
    const int topIndex = list_ ? static_cast<int>(SendMessageW(list_, LB_GETTOPINDEX, 0, 0)) : 0;
    const bool dropped = SendMessageW(combo_, CB_GETDROPPEDSTATE, 0, 0) != 0;

    // Ohne Neuzeichnen je Eintrag - sonst ein Vielfaches der Zeit (bei einigen
    // hundert Schriften spuerbar).
    SendMessageW(combo_, WM_SETREDRAW, FALSE, 0);
    if (list_) {
        SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
    }
    for (std::size_t i = rows_.size() - tail; i > head; --i) {
        SendMessageW(combo_, CB_DELETESTRING, i - 1, 0);
    }
    const std::size_t inserted = rows.size() - tail - head;
    if (inserted > 50) {
        SendMessageW(combo_, CB_INITSTORAGE, inserted, inserted * 32 * sizeof(wchar_t));
    }
    const bool append = tail == 0;
    for (std::size_t i = head; i < rows.size() - tail; ++i) {
        const LRESULT index =
            SendMessageW(combo_, append ? CB_ADDSTRING : CB_INSERTSTRING, append ? 0 : i,
                         reinterpret_cast<LPARAM>(rows[i].text.c_str()));
        if (index >= 0) {
            SendMessageW(combo_, CB_SETITEMDATA, static_cast<WPARAM>(index), static_cast<LPARAM>(rows[i].kind));
        }
    }
    rows_ = rows;
    MeasureNewRows();

    const int selected = pinned_ ? IndexOf(*pinned_) : -1;
    SendMessageW(combo_, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
    if (selected < 0 && editable) {
        SetWindowTextW(combo_, editText.c_str());
    }
    if (dropped && list_) {
        // Beim Umklappen bei offener Liste nicht springen.
        SendMessageW(list_, LB_SETTOPINDEX, static_cast<WPARAM>(std::max(0, topIndex)), 0);
    }
    if (list_) {
        SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(list_, nullptr, TRUE);
    }
    SendMessageW(combo_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(combo_, nullptr, TRUE);
}

void FontComboSupport::WidenDropDown(int width) {
    // [19] Obergrenze: die halbe Breite des Arbeitsbereichs.
    MONITORINFO monitor{sizeof(monitor)};
    if (GetMonitorInfoW(MonitorFromWindow(combo_, MONITOR_DEFAULTTONEAREST), &monitor)) {
        width = std::min(width, static_cast<int>((monitor.rcWork.right - monitor.rcWork.left) / 2));
    }
    const int current = static_cast<int>(SendMessageW(combo_, CB_GETDROPPEDWIDTH, 0, 0));
    if (width > current) {
        SendMessageW(combo_, CB_SETDROPPEDWIDTH, static_cast<WPARAM>(width), 0);
    }
}

void FontComboSupport::MeasureNewRows() {
    // [19]: Jeder Name einmal, in seiner Vorschauschrift, sobald er in der
    // Liste steht - die Liste wird so breit, dass er ganz lesbar ist.
    HDC dc = nullptr;
    HGDIOBJ old = nullptr;
    int widest = 0;
    for (const Row& row : rows_) {
        if (row.kind != RowKind::Face && row.kind != RowKind::Leading) {
            continue;
        }
        if (!measured_.insert(row.text).second) {
            continue;
        }
        if (!dc) {
            dc = GetDC(combo_);
            old = SelectObject(dc, uiFont_);
        }
        // Eine noch nicht gezeichnete Schrift nur voruebergehend anlegen -
        // sonst hielte jede Liste hunderte GDI-Schriften.
        HFONT temporary = nullptr;
        HFONT font = uiFont_;
        if (row.kind == RowKind::Face) {
            if (auto it = previewFonts_.find(row.text); it != previewFonts_.end()) {
                font = it->second;
            } else {
                temporary = CreatePreviewFont(row.text);
                font = temporary;
            }
        }
        SelectObject(dc, font);
        SIZE extent{};
        GetTextExtentPoint32W(dc, row.text.c_str(), static_cast<int>(row.text.size()), &extent);
        widest = std::max(widest, static_cast<int>(extent.cx));
        if (temporary) {
            SelectObject(dc, uiFont_);
            DeleteObject(temporary);
        }
    }
    if (!dc) {
        return;
    }
    SelectObject(dc, old);
    ReleaseDC(combo_, dc);
    // Rand links (Draw()), rechts etwas Luft, Bildlaufleiste, Rahmen.
    const int width = widest + 3 + 8 + GetSystemMetrics(SM_CXVSCROLL) + 2 * GetSystemMetrics(SM_CXEDGE);
    if (width > droppedWidth_) {
        droppedWidth_ = width;
        WidenDropDown(width);
    }
}

void FontComboSupport::Toggle(int index) {
    if (!IsHeader(index)) {
        return;
    }
    bool& expanded = rows_[static_cast<std::size_t>(index)].kind == RowKind::MonoHeader ? monoExpanded_ : propExpanded_;
    expanded = !expanded;
    Apply();
}

LRESULT CALLBACK FontComboSupport::ListProc(HWND list, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                            DWORD_PTR data) {
    auto* self = reinterpret_cast<FontComboSupport*>(data);
    switch (message) {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            // Klick auf eine Ueberschrift: Gruppe umklappen, Liste bleibt offen.
            const LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, lParam);
            if (hit != LB_ERR && HIWORD(hit) == 0 && self->IsHeader(LOWORD(hit))) {
                self->swallowButtonUp_ = true;
                self->Toggle(LOWORD(hit));
                return 0;
            }
            break;
        }
        case WM_LBUTTONUP:
            if (self->swallowButtonUp_) {
                self->swallowButtonUp_ = false;
                return 0;
            }
            break;
        case WM_NCDESTROY:
            RemoveWindowSubclass(list, &FontComboSupport::ListProc, kSubclassId);
            self->list_ = nullptr;
            break;
        default:
            break;
    }
    return DefSubclassProc(list, message, wParam, lParam);
}

void FontComboSupport::Measure(MEASUREITEMSTRUCT& item, HWND combo) const {
    TEXTMETRICW metrics{};
    HDC dc = GetDC(combo);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(combo, dc);
    // Eintraege etwas hoeher als die UI-Schrift, damit Vorschauen mit grossen
    // Ober-/Unterlaengen Luft haben; das Auswahlfeld (itemID -1) normal.
    item.itemHeight = static_cast<UINT>(metrics.tmHeight + (item.itemID == static_cast<UINT>(-1) ? 2 : 6));
}

HFONT FontComboSupport::PreviewFont(const std::wstring& face) {
    if (auto it = previewFonts_.find(face); it != previewFonts_.end()) {
        return it->second;
    }
    HFONT font = CreatePreviewFont(face);
    previewFonts_[face] = font;
    return font;
}

HFONT FontComboSupport::CreatePreviewFont(const std::wstring& face) const {
    LOGFONTW logFont{};
    GetObjectW(uiFont_, sizeof(logFont), &logFont);
    wcsncpy_s(logFont.lfFaceName, face.c_str(), LF_FACESIZE - 1);
    logFont.lfCharSet = DEFAULT_CHARSET;
    return CreateFontIndirectW(&logFont);
}

HFONT FontComboSupport::HeaderFont() {
    if (!headerFont_) {
        LOGFONTW logFont{};
        GetObjectW(uiFont_, sizeof(logFont), &logFont);
        logFont.lfWeight = FW_BOLD;
        headerFont_ = CreateFontIndirectW(&logFont);
    }
    return headerFont_;
}

void FontComboSupport::Draw(const DRAWITEMSTRUCT& item) {
    if (item.itemID == static_cast<UINT>(-1)) {
        return;
    }
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const int index = static_cast<int>(item.itemID);
    if (index >= static_cast<int>(rows_.size())) {
        return;
    }
    const Row& row = rows_[static_cast<std::size_t>(index)];
    SetBkMode(dc, TRANSPARENT);
    if (IsHeader(index)) {
        // Zwischenueberschrift: abgesetzt, mit Anzahl und Dreieck rechts
        // (unten: ausgeklappt, rechts: eingeklappt).
        const bool mono = row.kind == RowKind::MonoHeader;
        const bool expanded = mono ? monoExpanded_ : propExpanded_;
        FillRect(dc, &rect, GetSysColorBrush(COLOR_BTNFACE));
        const COLORREF ink = GetSysColor(COLOR_BTNTEXT);
        SetTextColor(dc, ink);
        const std::wstring label = FormatStr(mono ? IDS_FONT_GROUP_MONO : IDS_FONT_GROUP_PROP,
                                             std::to_wstring((mono ? mono_ : prop_).size()));
        const int size = std::max(5, static_cast<int>((rect.bottom - rect.top) / 3));
        const int cx = rect.right - 6 - size;
        const int cy = (rect.top + rect.bottom) / 2;
        POINT points[3];
        if (expanded) {
            points[0] = {cx - size, cy - size / 2};
            points[1] = {cx + size, cy - size / 2};
            points[2] = {cx, cy + size / 2 + 1};
        } else {
            points[0] = {cx - size / 2, cy - size};
            points[1] = {cx - size / 2, cy + size};
            points[2] = {cx + size / 2 + 1, cy};
        }
        HGDIOBJ oldBrush = SelectObject(dc, GetSysColorBrush(COLOR_BTNTEXT));
        HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, points, 3);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        HGDIOBJ old = SelectObject(dc, HeaderFont());
        RECT text = rect;
        text.left += 3;
        text.right = cx - size - 4;
        DrawTextW(dc, label.c_str(), -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, old);
        if ((item.itemState & ODS_FOCUS) != 0) {
            DrawFocusRect(dc, &rect);
        }
        return;
    }
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected && !disabled ? COLOR_HIGHLIGHT
                                         : disabled             ? COLOR_BTNFACE
                                                                : COLOR_WINDOW));
    SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    HGDIOBJ old = SelectObject(dc, row.kind == RowKind::Leading ? uiFont_ : PreviewFont(row.text));
    rect.left += 3;
    DrawTextW(dc, row.text.c_str(), -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

}  // namespace avtail
