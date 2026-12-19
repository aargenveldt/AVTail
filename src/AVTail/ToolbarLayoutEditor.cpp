#include "ToolbarLayoutEditor.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailToolbarLayoutEditor";
constexpr UINT_PTR kSubclassId = 0x544C;  // "TL"

constexpr int kIdPool = 10;
constexpr int kIdAdd = 11;
constexpr int kIdRemove = 12;
constexpr int kIdList = 13;
constexpr int kIdUp = 14;
constexpr int kIdDown = 15;
constexpr int kIdSpring = 16;
constexpr int kIdFixed = 17;
constexpr int kIdWidth = 18;

constexpr int kVisibleItems = 8;

int Scale(HWND hwnd, int px) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return MulDiv(px, dpi, 96);
}

std::wstring WindowText(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(hwnd, text.data(), length + 1);
    text.resize(static_cast<std::size_t>(length));
    return text;
}

int TextWidth(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return size.cx;
}

// Anzeigeart eines Eintrags, wenn er neu in die Leiste kommt: wie im
// Standard, sonst Symbol und Text.
ButtonLabel DefaultLabel(ToolbarItem item) {
    for (const ToolbarEntry& entry : DefaultToolbarLayout()) {
        if (entry.item == item) {
            return entry.label;
        }
    }
    return ButtonLabel::IconAndText;
}

}  // namespace

ToolbarLayoutEditor::~ToolbarLayoutEditor() {
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
}

bool ToolbarLayoutEditor::Create(HWND parent, HINSTANCE instance, HFONT uiFont, int id) {
    instance_ = instance;
    uiFont_ = uiFont;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &ToolbarLayoutEditor::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(WS_EX_CONTROLPARENT, kClassName, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0, 0, parent,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, this);
    if (!hwnd_) {
        return false;
    }
    TEXTMETRICW metrics{};
    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    textHeight_ = metrics.tmHeight;
    itemHeight_ = textHeight_ + Scale(hwnd_, 8);
    labelButtonWidth_ = 0;
    for (ButtonLabel label : {ButtonLabel::Icon, ButtonLabel::Text, ButtonLabel::IconAndText}) {
        labelButtonWidth_ = std::max(labelButtonWidth_, TextWidth(hwnd_, uiFont_, LabelText(label)));
    }
    labelButtonWidth_ += Scale(hwnd_, 16);

    auto control = [this](const wchar_t* className, const std::wstring& text, DWORD style, int controlId,
                          DWORD exStyle = 0) {
        HWND hwnd = CreateWindowExW(exStyle, className, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(controlId)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    poolLabel_ = control(WC_STATICW, LoadStr(IDS_TLE_AVAILABLE), SS_LEFT | SS_NOPREFIX, -1);
    pool_ = control(WC_LISTBOXW, L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, kIdPool,
                    WS_EX_CLIENTEDGE);
    SendMessageW(pool_, LB_SETITEMHEIGHT, 0, itemHeight_);
    add_ = control(WC_BUTTONW, LoadStr(IDS_TLE_ADD), WS_TABSTOP | BS_PUSHBUTTON, kIdAdd);
    remove_ = control(WC_BUTTONW, LoadStr(IDS_TLE_REMOVE), WS_TABSTOP | BS_PUSHBUTTON, kIdRemove);
    listLabel_ = control(WC_STATICW, LoadStr(IDS_TLE_TOOLBAR), SS_LEFT | SS_NOPREFIX, -1);
    list_ = control(WC_LISTBOXW, L"",
                    WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED, kIdList,
                    WS_EX_CLIENTEDGE);
    up_ = control(WC_BUTTONW, LoadStr(IDS_TLE_UP), WS_TABSTOP | BS_PUSHBUTTON, kIdUp);
    down_ = control(WC_BUTTONW, LoadStr(IDS_TLE_DOWN), WS_TABSTOP | BS_PUSHBUTTON, kIdDown);
    pathSpring_ = control(WC_BUTTONW, LoadStr(IDS_TLE_PATH_SPRING), WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON,
                          kIdSpring);
    pathFixed_ = control(WC_BUTTONW, LoadStr(IDS_TLE_PATH_FIXED), BS_AUTORADIOBUTTON, kIdFixed);
    pathWidth_ = control(WC_EDITW, L"", WS_TABSTOP | WS_GROUP | ES_NUMBER | ES_AUTOHSCROLL, kIdWidth,
                         WS_EX_CLIENTEDGE);
    pathUnit_ = control(WC_STATICW, LoadStr(IDS_TLE_PX), SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, -1);
    SetWindowSubclass(list_, &ToolbarLayoutEditor::ListProc, kSubclassId, reinterpret_cast<DWORD_PTR>(this));

    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, instance_, nullptr);
    if (tip_) {
        SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, Scale(hwnd_, 360));
        const std::wstring text = LoadStr(IDS_TLE_LIST_TIP);
        TTTOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = hwnd_;
        info.uId = reinterpret_cast<UINT_PTR>(list_);
        info.lpszText = const_cast<wchar_t*>(text.c_str());
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    }
    FillLists(-1, -1);
    return true;
}

int ToolbarLayoutEditor::PreferredHeight() const {
    const int gap = Scale(hwnd_, 6);
    return textHeight_ + gap / 2 + kVisibleItems * itemHeight_ + Scale(hwnd_, 4) + gap + textHeight_ + Scale(hwnd_, 8);
}

void ToolbarLayoutEditor::Enable(bool enable) {
    enabled_ = enable;
    for (HWND hwnd : {poolLabel_, pool_, listLabel_, list_}) {
        EnableWindow(hwnd, enable);
    }
    UpdateStates();
}

void ToolbarLayoutEditor::SetLayout(const ToolbarLayout& layout) {
    layout_ = layout;
    const int selected = static_cast<int>(SendMessageW(list_, LB_GETCURSEL, 0, 0));
    FillLists(std::min(selected, static_cast<int>(layout_.size()) - 1), -1);
}

std::wstring ToolbarLayoutEditor::ItemName(ToolbarItem item) const {
    if (item == ToolbarItem::Separator) {
        return LoadStr(IDS_TBN_SEPARATOR);
    }
    if (item == ToolbarItem::SpecialChars) {
        return LoadStr(IDS_TBN_SPECIAL_CHARS);  // [24] nach IDS_TBN_SEPARATOR angefuegt.
    }
    return LoadStr(IDS_TBN_OPEN + static_cast<UINT>(item) - static_cast<UINT>(ToolbarItem::Open));
}

std::wstring ToolbarLayoutEditor::LabelText(ButtonLabel label) const {
    switch (label) {
        case ButtonLabel::Icon: return LoadStr(IDS_TLE_LABEL_ICON);
        case ButtonLabel::Text: return LoadStr(IDS_TLE_LABEL_TEXT);
        default: return LoadStr(IDS_TLE_LABEL_BOTH);
    }
}

void ToolbarLayoutEditor::FillLists(int selectLayout, int selectPool) {
    updating_ = true;
    SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list_, LB_RESETCONTENT, 0, 0);
    for (std::size_t i = 0; i < layout_.size(); ++i) {
        SendMessageW(list_, LB_ADDSTRING, 0, static_cast<LPARAM>(i));
    }
    SendMessageW(list_, LB_SETCURSEL, static_cast<WPARAM>(selectLayout), 0);
    SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list_, nullptr, TRUE);

    poolItems_.clear();
    poolItems_.push_back(ToolbarItem::Separator);
    for (ToolbarItem item : ToolbarPool(layout_)) {
        poolItems_.push_back(item);
    }
    SendMessageW(pool_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(pool_, LB_RESETCONTENT, 0, 0);
    for (ToolbarItem item : poolItems_) {
        SendMessageW(pool_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ItemName(item).c_str()));
    }
    if (selectPool >= 0) {
        SendMessageW(pool_, LB_SETCURSEL,
                     static_cast<WPARAM>(std::min(selectPool, static_cast<int>(poolItems_.size()) - 1)), 0);
    }
    SendMessageW(pool_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(pool_, nullptr, TRUE);
    UpdatePathControls();
    updating_ = false;
    UpdateStates();
}

void ToolbarLayoutEditor::UpdatePathControls() {
    const auto path = std::find_if(layout_.begin(), layout_.end(),
                                   [](const ToolbarEntry& entry) { return entry.item == ToolbarItem::Path; });
    const bool spring = path == layout_.end() || path->spring;
    const int width = path == layout_.end() ? kDefaultPathWidthPx : path->widthPx;
    const bool wasUpdating = updating_;
    updating_ = true;
    CheckRadioButton(hwnd_, kIdSpring, kIdFixed, spring ? kIdSpring : kIdFixed);
    if (WindowText(pathWidth_) != std::to_wstring(width)) {
        SetWindowTextW(pathWidth_, std::to_wstring(width).c_str());
    }
    updating_ = wasUpdating;
}

void ToolbarLayoutEditor::UpdateStates() {
    const int selected = static_cast<int>(SendMessageW(list_, LB_GETCURSEL, 0, 0));
    const int poolSelected = static_cast<int>(SendMessageW(pool_, LB_GETCURSEL, 0, 0));
    const int count = static_cast<int>(layout_.size());
    EnableWindow(add_, enabled_ && poolSelected >= 0);
    EnableWindow(remove_, enabled_ && selected >= 0);
    EnableWindow(up_, enabled_ && selected > 0);
    EnableWindow(down_, enabled_ && selected >= 0 && selected < count - 1);
    const auto path = std::find_if(layout_.begin(), layout_.end(),
                                   [](const ToolbarEntry& entry) { return entry.item == ToolbarItem::Path; });
    const bool hasPath = path != layout_.end();
    EnableWindow(pathSpring_, enabled_ && hasPath);
    EnableWindow(pathFixed_, enabled_ && hasPath);
    EnableWindow(pathWidth_, enabled_ && hasPath && !path->spring);
    EnableWindow(pathUnit_, enabled_ && hasPath && !path->spring);
}

void ToolbarLayoutEditor::Changed() {
    if (!updating_ && changed_) {
        changed_();
    }
}

void ToolbarLayoutEditor::Add() {
    const int poolIndex = static_cast<int>(SendMessageW(pool_, LB_GETCURSEL, 0, 0));
    if (poolIndex < 0 || poolIndex >= static_cast<int>(poolItems_.size())) {
        return;
    }
    ToolbarEntry entry;
    entry.item = poolItems_[static_cast<std::size_t>(poolIndex)];
    entry.label = DefaultLabel(entry.item);
    // Hinter dem gewaehlten Eintrag der Leiste, sonst am Ende.
    const int selected = static_cast<int>(SendMessageW(list_, LB_GETCURSEL, 0, 0));
    const int at = selected >= 0 ? selected + 1 : static_cast<int>(layout_.size());
    layout_.insert(layout_.begin() + at, entry);
    FillLists(at, poolIndex);
    Changed();
}

void ToolbarLayoutEditor::Remove() {
    const int selected = static_cast<int>(SendMessageW(list_, LB_GETCURSEL, 0, 0));
    if (selected < 0 || selected >= static_cast<int>(layout_.size())) {
        return;
    }
    const ToolbarItem item = layout_[static_cast<std::size_t>(selected)].item;
    layout_.erase(layout_.begin() + selected);
    FillLists(-1, -1);
    // Den Eintrag im Pool waehlen (Trenner: der erste), die Leiste behaelt
    // ihre Position.
    for (std::size_t i = 0; i < poolItems_.size(); ++i) {
        if (poolItems_[i] == item) {
            SendMessageW(pool_, LB_SETCURSEL, i, 0);
        }
    }
    SendMessageW(list_, LB_SETCURSEL,
                 static_cast<WPARAM>(std::min(selected, static_cast<int>(layout_.size()) - 1)), 0);
    UpdateStates();
    Changed();
}

void ToolbarLayoutEditor::Move(int delta) {
    const int selected = static_cast<int>(SendMessageW(list_, LB_GETCURSEL, 0, 0));
    const int target = selected + delta;
    if (selected < 0 || target < 0 || target >= static_cast<int>(layout_.size())) {
        return;
    }
    std::swap(layout_[static_cast<std::size_t>(selected)], layout_[static_cast<std::size_t>(target)]);
    SendMessageW(list_, LB_SETCURSEL, static_cast<WPARAM>(target), 0);
    InvalidateRect(list_, nullptr, TRUE);
    UpdateStates();
    Changed();
}

void ToolbarLayoutEditor::ToggleLabel(int index) {
    if (index < 0 || index >= static_cast<int>(layout_.size())) {
        return;
    }
    ToolbarEntry& entry = layout_[static_cast<std::size_t>(index)];
    if (KindOf(entry.item) != ToolbarItemKind::Button) {
        return;
    }
    entry.label = NextButtonLabel(entry.label);
    RECT rect{};
    SendMessageW(list_, LB_GETITEMRECT, static_cast<WPARAM>(index), reinterpret_cast<LPARAM>(&rect));
    InvalidateRect(list_, &rect, TRUE);
    Changed();
}

void ToolbarLayoutEditor::CommitPathWidth() {
    const auto path = std::find_if(layout_.begin(), layout_.end(),
                                   [](const ToolbarEntry& entry) { return entry.item == ToolbarItem::Path; });
    if (path == layout_.end()) {
        return;
    }
    const std::optional<long long> width = ParseIntInRange(WindowText(pathWidth_), kMinPathWidthPx, kMaxPathWidthPx);
    if (width && *width != path->widthPx) {
        path->widthPx = static_cast<int>(*width);
        InvalidateRect(list_, nullptr, TRUE);
        Changed();
    }
}

RECT ToolbarLayoutEditor::LabelButtonRect(const RECT& item) const {
    const int inset = Scale(hwnd_, 2);
    return RECT{item.right - inset - labelButtonWidth_, item.top + inset, item.right - inset, item.bottom - inset};
}

void ToolbarLayoutEditor::DrawLayoutItem(const DRAWITEMSTRUCT& item) const {
    if (item.itemID == static_cast<UINT>(-1) || item.itemID >= layout_.size()) {
        return;
    }
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const ToolbarEntry& entry = layout_[item.itemID];
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const bool disabled = !enabled_;
    FillRect(dc, &rect, GetSysColorBrush(selected && !disabled ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    const COLORREF ink = GetSysColor(disabled ? COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
    SetTextColor(dc, ink);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, uiFont_);
    const int padding = Scale(hwnd_, 4);
    if (entry.item == ToolbarItem::Separator) {
        // Trenner: eine durchgezogene Linie ([14]).
        const int y = (rect.top + rect.bottom) / 2;
        const int thickness = std::max(1, Scale(hwnd_, 2));
        RECT line{rect.left + padding, y - thickness / 2, rect.right - padding, y - thickness / 2 + thickness};
        HBRUSH brush = CreateSolidBrush(ink);
        FillRect(dc, &line, brush);
        DeleteObject(brush);
    } else {
        std::wstring text = ItemName(entry.item);
        if (entry.item == ToolbarItem::Path) {
            text += L"  (" +
                    (entry.spring ? LoadStr(IDS_TLE_PATH_SPRING_SHORT)
                                  : std::to_wstring(entry.widthPx) + L" " + LoadStr(IDS_SETUNIT_PX)) +
                    L")";
        }
        RECT textRect = rect;
        textRect.left += padding;
        const bool button = KindOf(entry.item) == ToolbarItemKind::Button;
        const RECT labelRect = LabelButtonRect(rect);
        if (button) {
            textRect.right = labelRect.left - padding;
        }
        DrawTextW(dc, text.c_str(), -1, &textRect,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (button) {
            // Schalter der Anzeigeart, gezeichnet wie ein Button.
            RECT face = labelRect;
            DrawFrameControl(dc, &face, DFC_BUTTON, DFCS_BUTTONPUSH | (disabled ? DFCS_INACTIVE : 0));
            SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
            const std::wstring label = LabelText(entry.label);
            RECT labelText = labelRect;
            DrawTextW(dc, label.c_str(), -1, &labelText, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }
    SelectObject(dc, oldFont);
    if ((item.itemState & ODS_FOCUS) != 0) {
        DrawFocusRect(dc, &rect);
    }
}

void ToolbarLayoutEditor::LayoutControls() {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int gap = Scale(hwnd_, 6);
    const int buttonHeight = textHeight_ + Scale(hwnd_, 10);
    int middleWidth = std::max(TextWidth(hwnd_, uiFont_, WindowText(add_)),
                               TextWidth(hwnd_, uiFont_, WindowText(remove_))) +
                      Scale(hwnd_, 24);
    int sideWidth = std::max(TextWidth(hwnd_, uiFont_, WindowText(up_)), TextWidth(hwnd_, uiFont_, WindowText(down_))) +
                    Scale(hwnd_, 24);
    const int listsWidth = std::max(0, static_cast<int>(client.right) - middleWidth - sideWidth - 3 * gap);
    const int poolWidth = listsWidth * 2 / 5;
    const int listWidth = listsWidth - poolWidth;
    const int pathRowHeight = textHeight_ + Scale(hwnd_, 8);
    const int listTop = textHeight_ + gap / 2;
    const int listHeight = std::max(0, static_cast<int>(client.bottom) - listTop - gap - pathRowHeight);
    const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;

    int x = 0;
    SetWindowPos(poolLabel_, nullptr, x, 0, poolWidth, textHeight_, flags);
    SetWindowPos(pool_, nullptr, x, listTop, poolWidth, listHeight, flags);
    x += poolWidth + gap;
    const int middleTop = listTop + std::max(0, listHeight / 2 - buttonHeight - gap / 2);
    SetWindowPos(add_, nullptr, x, middleTop, middleWidth, buttonHeight, flags);
    SetWindowPos(remove_, nullptr, x, middleTop + buttonHeight + gap, middleWidth, buttonHeight, flags);
    x += middleWidth + gap;
    SetWindowPos(listLabel_, nullptr, x, 0, listWidth, textHeight_, flags);
    SetWindowPos(list_, nullptr, x, listTop, listWidth, listHeight, flags);
    x += listWidth + gap;
    SetWindowPos(up_, nullptr, x, listTop, sideWidth, buttonHeight, flags);
    SetWindowPos(down_, nullptr, x, listTop + buttonHeight + gap, sideWidth, buttonHeight, flags);

    // Unter den Listen: Breite des Pfadfelds.
    const int pathTop = listTop + listHeight + gap;
    const int check = GetSystemMetrics(SM_CXMENUCHECK) + Scale(hwnd_, 8);
    const int springWidth = TextWidth(hwnd_, uiFont_, WindowText(pathSpring_)) + check;
    const int fixedWidth = TextWidth(hwnd_, uiFont_, WindowText(pathFixed_)) + check;
    int px = 0;
    SetWindowPos(pathSpring_, nullptr, px, pathTop, springWidth, pathRowHeight, flags);
    px += springWidth + gap * 2;
    SetWindowPos(pathFixed_, nullptr, px, pathTop, fixedWidth, pathRowHeight, flags);
    px += fixedWidth;
    const int editWidth = TextWidth(hwnd_, uiFont_, L"00000") + Scale(hwnd_, 12);
    SetWindowPos(pathWidth_, nullptr, px, pathTop, editWidth, pathRowHeight, flags);
    px += editWidth + gap / 2;
    SetWindowPos(pathUnit_, nullptr, px, pathTop, TextWidth(hwnd_, uiFont_, WindowText(pathUnit_)) + Scale(hwnd_, 4),
                 pathRowHeight, flags);
}

LRESULT CALLBACK ToolbarLayoutEditor::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ToolbarLayoutEditor* self = nullptr;
    if (msg == WM_NCCREATE) {
        self = static_cast<ToolbarLayoutEditor*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ToolbarLayoutEditor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        const LRESULT result = self->WndProc(msg, wParam, lParam);
        if (msg == WM_NCDESTROY) {
            self->hwnd_ = nullptr;
        }
        return result;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ToolbarLayoutEditor::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            LayoutControls();
            return 0;
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            item->itemHeight = static_cast<UINT>(itemHeight_);
            return TRUE;
        }
        case WM_DRAWITEM:
            DrawLayoutItem(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        case WM_COMMAND: {
            const int code = HIWORD(wParam);
            switch (LOWORD(wParam)) {
                case kIdPool:
                    if (code == LBN_DBLCLK) {
                        Add();
                    } else if (code == LBN_SELCHANGE) {
                        UpdateStates();
                    }
                    return 0;
                case kIdList:
                    if (code == LBN_DBLCLK) {
                        Remove();
                    } else if (code == LBN_SELCHANGE) {
                        UpdateStates();
                    }
                    return 0;
                case kIdAdd: Add(); return 0;
                case kIdRemove: Remove(); return 0;
                case kIdUp: Move(-1); return 0;
                case kIdDown: Move(1); return 0;
                case kIdSpring:
                case kIdFixed:
                    if (code == BN_CLICKED && !updating_) {
                        const bool spring = LOWORD(wParam) == kIdSpring;
                        for (ToolbarEntry& entry : layout_) {
                            if (entry.item == ToolbarItem::Path && entry.spring != spring) {
                                entry.spring = spring;
                                InvalidateRect(list_, nullptr, TRUE);
                                UpdateStates();
                                Changed();
                            }
                        }
                    }
                    return 0;
                case kIdWidth:
                    if (code == EN_CHANGE && !updating_) {
                        CommitPathWidth();
                    } else if (code == EN_KILLFOCUS) {
                        UpdatePathControls();  // ungueltige Eingabe: wieder der Wert.
                    }
                    return 0;
                default:
                    break;
            }
            break;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            // Durchreichen wie ein Dialog (Fehlerfarben usw. kennt der Elter).
            return SendMessageW(GetParent(hwnd_), msg, wParam, lParam);
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

LRESULT CALLBACK ToolbarLayoutEditor::ListProc(HWND list, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                               DWORD_PTR data) {
    auto* self = reinterpret_cast<ToolbarLayoutEditor*>(data);
    switch (message) {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            // Klick auf den Schalter der Anzeigeart: weiterschalten (auch beim
            // Doppelklick - der entfernt den Eintrag dort nicht).
            const LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, lParam);
            if (hit != LB_ERR && HIWORD(hit) == 0) {
                const int index = LOWORD(hit);
                RECT rect{};
                SendMessageW(list, LB_GETITEMRECT, static_cast<WPARAM>(index), reinterpret_cast<LPARAM>(&rect));
                const RECT button = self->LabelButtonRect(rect);
                const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                if (index < static_cast<int>(self->layout_.size()) &&
                    KindOf(self->layout_[static_cast<std::size_t>(index)].item) == ToolbarItemKind::Button &&
                    PtInRect(&button, point)) {
                    SetFocus(list);
                    SendMessageW(list, LB_SETCURSEL, static_cast<WPARAM>(index), 0);
                    self->UpdateStates();
                    self->ToggleLabel(index);
                    return 0;
                }
            }
            break;
        }
        case WM_KEYDOWN:
            if (wParam == VK_SPACE) {
                self->ToggleLabel(static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0)));
                return 0;
            }
            if (wParam == VK_DELETE) {
                self->Remove();
                return 0;
            }
            break;
        case WM_GETDLGCODE:
            return DefSubclassProc(list, message, wParam, lParam) | DLGC_WANTCHARS;
        case WM_NCDESTROY:
            RemoveWindowSubclass(list, &ToolbarLayoutEditor::ListProc, kSubclassId);
            break;
        default:
            break;
    }
    return DefSubclassProc(list, message, wParam, lParam);
}

}  // namespace avtail
