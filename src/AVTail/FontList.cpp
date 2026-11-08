#include "FontList.h"

#include <algorithm>
#include <vector>

#include "TextViewBase.h"

namespace avtail {

namespace {

bool EqualsIgnoreCase(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                TRUE) == CSTR_EQUAL;
}

// Alle installierten Schriften ausser den vertikalen "@"-Varianten und
// reinen Symbolschriften (die nur im SYMBOL_CHARSET vorkommen).
int CALLBACK CollectFontFace(const LOGFONTW* logFont, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    auto* faces = reinterpret_cast<std::map<std::wstring, bool>*>(lParam);
    const std::wstring face = logFont->lfFaceName;
    if (face.empty() || face[0] == L'@') {
        return 1;
    }
    bool& usable = (*faces)[face];
    usable = usable || logFont->lfCharSet != SYMBOL_CHARSET;
    return 1;
}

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
    for (auto& [face, font] : previewFonts_) {
        DeleteObject(font);
    }
}

void FontComboSupport::Fill(HWND combo, HFONT uiFont, const std::wstring& leadingEntry) {
    uiFont_ = uiFont;
    if (!leadingEntry.empty()) {
        leadingIndex_ = static_cast<int>(
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(leadingEntry.c_str())));
    }
    std::map<std::wstring, bool> faces;
    HDC dc = GetDC(combo);
    LOGFONTW query{};
    query.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &query, &CollectFontFace, reinterpret_cast<LPARAM>(&faces), 0);
    ReleaseDC(combo, dc);

    std::vector<std::wstring> top;
    const std::wstring& standard = TextViewBase::DefaultFontFace();
    if (!standard.empty()) {
        top.push_back(standard);
    }
    if (!EqualsIgnoreCase(standard, L"Consolas") && faces.count(L"Consolas") && faces[L"Consolas"]) {
        top.push_back(L"Consolas");
    }
    std::vector<std::wstring> rest;
    for (const auto& [face, usable] : faces) {
        const bool isTop = std::any_of(top.begin(), top.end(),
                                       [&face](const std::wstring& t) { return EqualsIgnoreCase(t, face); });
        if (usable && !isTop) {
            rest.push_back(face);
        }
    }
    std::sort(rest.begin(), rest.end(), [](const std::wstring& a, const std::wstring& b) {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    for (const std::wstring& face : top) {
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(face.c_str()));
    }
    if (!top.empty()) {
        separatorIndex_ = static_cast<int>(SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"")));
    }
    for (const std::wstring& face : rest) {
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(face.c_str()));
    }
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
    LOGFONTW logFont{};
    GetObjectW(uiFont_, sizeof(logFont), &logFont);
    wcsncpy_s(logFont.lfFaceName, face.c_str(), LF_FACESIZE - 1);
    logFont.lfCharSet = DEFAULT_CHARSET;
    HFONT font = CreateFontIndirectW(&logFont);
    previewFonts_[face] = font;
    return font;
}

void FontComboSupport::Draw(const DRAWITEMSTRUCT& item) {
    if (item.itemID == static_cast<UINT>(-1)) {
        return;
    }
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const int index = static_cast<int>(item.itemID);
    if (index == separatorIndex_) {
        FillRect(dc, &rect, GetSysColorBrush(COLOR_WINDOW));
        const int y = (rect.top + rect.bottom) / 2;
        RECT line{rect.left + 2, y, rect.right - 2, y + 1};
        FillRect(dc, &line, GetSysColorBrush(COLOR_GRAYTEXT));
        return;
    }
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected && !disabled ? COLOR_HIGHLIGHT
                                         : disabled             ? COLOR_BTNFACE
                                                                : COLOR_WINDOW));
    SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    SetBkMode(dc, TRANSPARENT);
    const std::wstring face = ComboItemText(item.hwndItem, index);
    HGDIOBJ old = SelectObject(dc, index == leadingIndex_ ? uiFont_ : PreviewFont(face));
    rect.left += 3;
    DrawTextW(dc, face.c_str(), -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

}  // namespace avtail
