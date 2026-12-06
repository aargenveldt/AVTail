#include "HelpWindow.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <map>
#include <memory>
#include <vector>

#include "AppSettings.h"
#include "ContextHelp.h"
#include "HelpActions.h"
#include "HelpContent.h"
#include "HelpTextView.h"
#include "Logging.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kHelpClass[] = L"AVTailHelpWindow";
constexpr wchar_t kCheatClass[] = L"AVTailCheatSheet";

enum ControlId : int {
    kIdView = 100,
    kIdSearch,
    kIdFind,
    kIdMatchCase,
    kIdWholeWord,
    kIdRegex,
    kIdTabs,
    kIdTree,
    kIdList,
    kIdBack,
    kIdForward,
    kIdHome,
    kIdSync,
    kIdPrint,
    kIdExport,
    kIdCopy,
    kIdStatus,
    kIdOpenHelp,
    kIdOnTop,
};

enum CopyCommand : UINT { kCopyFormatted = 1, kCopyMarkdown, kCopyHtml, kSelectAll };

HINSTANCE g_instance = nullptr;
HWND g_owner = nullptr;
HFONT g_font = nullptr;

int SystemDpi() {
    HDC dc = GetDC(nullptr);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);
    return dpi > 0 ? dpi : 96;
}

bool CtrlDown() { return (GetKeyState(VK_CONTROL) & 0x8000) != 0; }
bool ShiftDown() { return (GetKeyState(VK_SHIFT) & 0x8000) != 0; }

bool IsEditClass(HWND hwnd) {
    wchar_t name[16] = {};
    GetClassNameW(hwnd, name, static_cast<int>(std::size(name)));
    return _wcsicmp(name, L"Edit") == 0;
}

// --- Gemeinsame Basis -------------------------------------------------------

class HelpFrame {
public:
    virtual ~HelpFrame() = default;
    HWND Handle() const { return hwnd_; }

protected:
    int Scale(int value) const { return MulDiv(value, dpi_, 96); }

    bool CreateFrame(const wchar_t* className, const std::wstring& title, RECT rect, DWORD exStyle) {
        dpi_ = SystemDpi();
        hwnd_ = CreateWindowExW(exStyle, className, title.c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, rect.left,
                                rect.top, rect.right - rect.left, rect.bottom - rect.top, g_owner, nullptr,
                                g_instance, this);
        if (!hwnd_) {
            return false;
        }
        tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                   CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr,
                                   g_instance, nullptr);
        if (tooltip_) {
            SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, Scale(400));
        }
        return true;
    }

    HWND MakeControl(const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0) {
        HWND control = CreateWindowExW(exStyle, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd_,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance, nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), FALSE);
        SetWindowSubclass(control, &HelpFrame::ChildProc, 1, reinterpret_cast<DWORD_PTR>(this));
        if ((style & WS_TABSTOP) != 0) {
            tabOrder_.push_back(control);
        }
        return control;
    }

    HWND MakeButton(UINT text, int id, UINT tip = 0) {
        HWND button = MakeControl(L"BUTTON", LoadStr(text), WS_TABSTOP | BS_PUSHBUTTON, id);
        AddTip(button, tip);
        return button;
    }

    void AddTip(HWND control, UINT tip) {
        if (!tooltip_ || tip == 0) {
            return;
        }
        tipTexts_.push_back(std::make_unique<std::wstring>(LoadStr(tip)));
        TOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = hwnd_;
        info.uId = reinterpret_cast<UINT_PTR>(control);
        info.lpszText = tipTexts_.back()->data();
        SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    }

    bool CreateView() {
        if (!view_.Create(hwnd_, g_instance, kIdView)) {
            return false;
        }
        tabOrder_.push_back(view_.Handle());
        view_.onKey = [this](UINT msg, WPARAM key) { return HandleKey(msg, key); };
        view_.onLink = [this](const std::wstring& target) { OnLink(target); };
        view_.onContextMenu = [this](POINT point) { ShowCopyMenu(point, true); };
        zoom_ = std::clamp(CurrentSettings().helpZoomPercent, 50, 300);
        return true;
    }

    void ApplyZoom(int percent) {
        zoom_ = std::clamp(percent, 50, 300);
        view_.SetZoom(zoom_);
    }

    // Tasten fuer beide Fenster. true = verarbeitet.
    bool CommonKey(UINT msg, WPARAM key) {
        const HWND focus = GetFocus();
        const bool inEdit = IsEditClass(focus);
        if (msg == WM_KEYDOWN && key == VK_TAB && !CtrlDown()) {
            MoveFocus(!ShiftDown());
            return true;
        }
        if (msg == WM_KEYDOWN && key == VK_ESCAPE) {
            if (CurrentSettings().helpEscCloses) {
                PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            }
            return true;
        }
        if (msg != WM_KEYDOWN || !CtrlDown()) {
            return false;
        }
        switch (key) {
            case 'C':
                if (ShiftDown()) {
                    CopyMarkdown();
                    return true;
                }
                if (inEdit) {
                    return false;
                }
                view_.Copy();
                return true;
            case 'A':
                if (inEdit) {
                    SendMessageW(focus, EM_SETSEL, 0, -1);
                    return true;
                }
                view_.SelectAll();
                return true;
            case 'P':
                ChoosePrint();
                return true;
            case 'S':
                ChooseExport();
                return true;
            case VK_OEM_PLUS:
            case VK_ADD:
                ApplyZoom(view_.Zoom() + 10);
                return true;
            case VK_OEM_MINUS:
            case VK_SUBTRACT:
                ApplyZoom(view_.Zoom() - 10);
                return true;
            case '0':
            case VK_NUMPAD0:
                ApplyZoom(CurrentSettings().helpZoomPercent);
                return true;
            default:
                return false;
        }
    }

    void MoveFocus(bool forward) {
        std::vector<HWND> order;
        for (HWND control : tabOrder_) {
            if (IsWindowVisible(control) && IsWindowEnabled(control)) {
                order.push_back(control);
            }
        }
        if (order.empty()) {
            return;
        }
        const HWND focus = GetFocus();
        auto it = std::find(order.begin(), order.end(), focus);
        std::size_t index = 0;
        if (it != order.end()) {
            const std::size_t current = static_cast<std::size_t>(it - order.begin());
            index = forward ? (current + 1) % order.size() : (current + order.size() - 1) % order.size();
        }
        SetFocus(order[index]);
        if (IsEditClass(order[index])) {
            SendMessageW(order[index], EM_SETSEL, 0, -1);
        }
    }

    void ShowCopyMenu(POINT anchor, bool withSelectAll) {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING | (view_.HasSelection() ? 0 : MF_GRAYED), kCopyFormatted,
                    LoadStr(IDS_HELP_COPY_FORMATTED).c_str());
        AppendMenuW(menu, MF_STRING, kCopyMarkdown, LoadStr(IDS_HELP_COPY_MARKDOWN).c_str());
        AppendMenuW(menu, MF_STRING, kCopyHtml, LoadStr(IDS_HELP_COPY_HTML).c_str());
        if (withSelectAll) {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, kSelectAll, LoadStr(IDS_HELP_SELECT_ALL).c_str());
        }
        const UINT chosen = static_cast<UINT>(TrackPopupMenu(
            menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN, anchor.x, anchor.y, 0, hwnd_, nullptr));
        DestroyMenu(menu);
        const help::Document& doc = GetHelpDocument(g_instance);
        switch (chosen) {
            case kCopyFormatted: view_.Copy(); break;
            case kCopyMarkdown: CopyMarkdown(); break;
            case kCopyHtml: CopyHelpHtml(hwnd_, g_instance, doc, view_.SelectedBlocks()); break;
            case kSelectAll: view_.SelectAll(); break;
            default: break;
        }
    }

    void CopyMarkdown() { CopyHelpMarkdown(hwnd_, GetHelpDocument(g_instance), view_.SelectedBlocks()); }

    POINT BelowButton(int id) const {
        RECT rect{};
        GetWindowRect(GetDlgItem(hwnd_, id), &rect);
        return POINT{rect.left, rect.bottom};
    }

    // Druck/Export: Umfang waehlen lassen (Hilfe) bzw. das Sheet.
    virtual void ChoosePrint() = 0;
    virtual void ChooseExport() = 0;
    virtual bool HandleKey(UINT msg, WPARAM key) = 0;
    virtual void OnLink(const std::wstring& target) = 0;
    virtual LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam) = 0;

    static LRESULT CALLBACK StaticProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        HelpFrame* self = nullptr;
        if (msg == WM_NCCREATE) {
            self = static_cast<HelpFrame*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<HelpFrame*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) {
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        if (msg == WM_NCDESTROY) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            const LRESULT result = self->WndProc(msg, wParam, lParam);
            self->hwnd_ = nullptr;
            self->OnFinalDestroy();  // darf `self` loeschen
            return result;
        }
        return self->WndProc(msg, wParam, lParam);
    }

    virtual void OnFinalDestroy() = 0;

    static void RegisterFrameClass(const wchar_t* name) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        if (GetClassInfoExW(g_instance, name, &wc)) {
            return;
        }
        wc.lpfnWndProc = &HelpFrame::StaticProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = name;
        wc.hIcon = LoadIconW(g_instance, MAKEINTRESOURCEW(IDI_APP));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
    }

    // Tasten der Steuerelemente ans Fenster; die zugehoerigen Zeichen
    // verarbeiteter Tasten (Enter, ESC, Tab) nicht ans Steuerelement.
    static LRESULT CALLBACK ChildProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data) {
        auto* self = reinterpret_cast<HelpFrame*>(data);
        switch (msg) {
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
                if (self->HandleKey(msg, wParam)) {
                    self->swallowChar_ = true;
                    return 0;
                }
                self->swallowChar_ = false;
                break;
            case WM_CHAR:
            case WM_SYSCHAR:
                if (self->swallowChar_) {
                    self->swallowChar_ = false;
                    return 0;
                }
                break;
            case WM_GETDLGCODE:
                return DLGC_WANTALLKEYS | DefSubclassProc(hwnd, msg, wParam, lParam);
            case WM_NCDESTROY:
                RemoveWindowSubclass(hwnd, &HelpFrame::ChildProc, 1);
                break;
            default:
                break;
        }
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    HWND hwnd_ = nullptr;
    HWND tooltip_ = nullptr;
    int dpi_ = 96;
    int zoom_ = 100;
    bool swallowChar_ = false;
    HelpTextView view_;
    std::vector<HWND> tabOrder_;
    std::vector<std::unique_ptr<std::wstring>> tipTexts_;
};

// --- Hilfefenster ------------------------------------------------------------

struct HelpSession {
    RECT rect{};
    bool hasRect = false;
    int leftWidth = 0;
    int zoom = 0;
    int lastTopic = -1;
};
HelpSession g_helpSession;

class HelpWindowImpl : public HelpFrame {
public:
    static HelpWindowImpl* instance;

    bool Create() {
        RegisterFrameClass(kHelpClass);
        RECT rect{};
        if (g_helpSession.hasRect) {
            rect = g_helpSession.rect;
        } else {
            const int dpi = SystemDpi();
            const int width = MulDiv(980, dpi, 96);
            const int height = MulDiv(700, dpi, 96);
            RECT owner{};
            GetWindowRect(g_owner, &owner);
            const int x = std::max<int>(owner.left + 40, owner.left + (owner.right - owner.left - width) / 2);
            const int y = std::max<int>(owner.top + 40, owner.top + (owner.bottom - owner.top - height) / 2);
            rect = RECT{x, y, x + width, y + height};
        }
        if (!CreateFrame(kHelpClass, LoadStr(IDS_HELP_TITLE), rect, 0)) {
            return false;
        }
        SetHelpTopic(hwnd_, L"help.window");
        back_ = MakeButton(IDS_HELP_BACK, kIdBack, IDS_HELP_TIP_BACK);
        forward_ = MakeButton(IDS_HELP_FORWARD, kIdForward, IDS_HELP_TIP_FORWARD);
        MakeButton(IDS_HELP_HOME, kIdHome, IDS_HELP_TIP_HOME);
        MakeButton(IDS_HELP_SYNC, kIdSync, IDS_HELP_TIP_SYNC);
        MakeButton(IDS_HELP_PRINT, kIdPrint, IDS_HELP_TIP_PRINT);
        MakeButton(IDS_HELP_EXPORT, kIdExport, IDS_HELP_TIP_EXPORT);
        MakeButton(IDS_HELP_COPY, kIdCopy, IDS_HELP_TIP_COPY);
        // Die Knoepfe stehen oben, in der Tab-Reihenfolge aber hinter
        // Suche, Liste und Text.
        tabOrder_.clear();
        search_ = MakeControl(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdSearch, WS_EX_CLIENTEDGE);
        SendMessageW(search_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(LoadStr(IDS_HELP_SEARCH_CUE).c_str()));
        AddTip(search_, IDS_HELP_TIP_SEARCH);
        MakeButton(IDS_HELP_FIND, kIdFind, IDS_HELP_TIP_SEARCH);
        matchCase_ = MakeControl(L"BUTTON", LoadStr(IDS_HELP_MATCH_CASE), WS_TABSTOP | BS_AUTOCHECKBOX, kIdMatchCase);
        wholeWord_ = MakeControl(L"BUTTON", LoadStr(IDS_HELP_WHOLE_WORD), WS_TABSTOP | BS_AUTOCHECKBOX, kIdWholeWord);
        regex_ = MakeControl(L"BUTTON", LoadStr(IDS_HELP_REGEX), WS_TABSTOP | BS_AUTOCHECKBOX, kIdRegex);
        tabs_ = MakeControl(WC_TABCONTROLW, L"", WS_CLIPSIBLINGS, kIdTabs);
        TCITEMW item{};
        item.mask = TCIF_TEXT;
        std::wstring contents = LoadStr(IDS_HELP_TAB_CONTENTS);
        std::wstring results = LoadStr(IDS_HELP_TAB_RESULTS);
        item.pszText = contents.data();
        TabCtrl_InsertItem(tabs_, 0, &item);
        item.pszText = results.data();
        TabCtrl_InsertItem(tabs_, 1, &item);
        tree_ = MakeControl(WC_TREEVIEWW, L"",
                            WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT | TVS_SHOWSELALWAYS, kIdTree,
                            WS_EX_CLIENTEDGE);
        list_ = MakeControl(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, kIdList,
                            WS_EX_CLIENTEDGE);
        ShowWindow(list_, SW_HIDE);
        ListView_SetExtendedListViewStyle(list_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
        const UINT columns[] = {IDS_HELP_COL_TOPIC, IDS_HELP_COL_LOCATION, IDS_HELP_COL_HITS, IDS_HELP_COL_CONTEXT};
        const int widths[] = {150, 150, 40, 300};
        for (int i = 0; i < 4; ++i) {
            std::wstring text = LoadStr(columns[i]);
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
            column.fmt = i == 2 ? LVCFMT_RIGHT : LVCFMT_LEFT;
            column.cx = Scale(widths[i]);
            column.pszText = text.data();
            ListView_InsertColumn(list_, i, &column);
        }
        if (!CreateView()) {
            return false;
        }
        status_ = MakeControl(L"STATIC", L"", SS_LEFTNOWORDWRAP | SS_NOPREFIX | SS_CENTERIMAGE, kIdStatus);
        // Knoepfe ans Ende der Tab-Reihenfolge.
        for (int id = kIdBack; id <= kIdCopy; ++id) {
            tabOrder_.push_back(GetDlgItem(hwnd_, id));
        }
        leftWidth_ = g_helpSession.leftWidth > 0 ? g_helpSession.leftWidth : Scale(270);
        if (g_helpSession.zoom > 0) {
            zoom_ = g_helpSession.zoom;
        }
        view_.SetZoom(zoom_);
        FillTree();
        if (!view_.IsRich()) {
            SetStatus(LoadStr(IDS_HELP_PLAIN_NOTE));
        }
        Layout();
        return true;
    }

    void Navigate(int topic, bool addHistory = true, bool syncTree = true) {
        const help::Document& doc = GetHelpDocument(g_instance);
        if (topic < 0 || topic >= static_cast<int>(doc.topics.size())) {
            return;
        }
        if (addHistory) {
            if (historyIndex_ >= 0 && history_[static_cast<std::size_t>(historyIndex_)] == topic) {
                // dasselbe Thema - nur neu zeichnen
            } else {
                history_.resize(static_cast<std::size_t>(historyIndex_ + 1));
                history_.push_back(topic);
                historyIndex_ = static_cast<int>(history_.size()) - 1;
            }
        }
        current_ = topic;
        g_helpSession.lastTopic = topic;
        view_.Show(doc, {topic}, true);
        view_.SetZoom(zoom_);
        if (!query_.text.empty()) {
            const int count = view_.Highlight(query_, WordBoundaryConfig{});
            if (count == 0) {
                SetStatus(LoadStr(IDS_HELP_NO_MATCH_IN_TOPIC));
            } else {
                SetStatus(doc.PathOf(topic));
            }
        } else {
            SetStatus(view_.IsRich() ? doc.PathOf(topic) : LoadStr(IDS_HELP_PLAIN_NOTE));
        }
        if (syncTree) {
            SelectInTree(topic);
        }
        EnableWindow(back_, historyIndex_ > 0);
        EnableWindow(forward_, historyIndex_ + 1 < static_cast<int>(history_.size()));
    }

    void FocusSearch() {
        SetFocus(search_);
        SendMessageW(search_, EM_SETSEL, 0, -1);
    }

    int Current() const { return current_; }

private:
    void FillTree() {
        const help::Document& doc = GetHelpDocument(g_instance);
        items_.assign(doc.topics.size(), nullptr);
        SendMessageW(tree_, WM_SETREDRAW, FALSE, 0);
        for (std::size_t i = 0; i < doc.topics.size(); ++i) {
            const help::Topic& topic = doc.topics[i];
            TVINSERTSTRUCTW insert{};
            insert.hParent = topic.parent >= 0 ? items_[static_cast<std::size_t>(topic.parent)] : TVI_ROOT;
            insert.hInsertAfter = TVI_LAST;
            insert.item.mask = TVIF_TEXT | TVIF_PARAM;
            std::wstring title = topic.title;
            insert.item.pszText = title.data();
            insert.item.lParam = static_cast<LPARAM>(i);
            items_[i] = TreeView_InsertItem(tree_, &insert);
        }
        SendMessageW(tree_, WM_SETREDRAW, TRUE, 0);
    }

    void SelectInTree(int topic) {
        if (topic < 0 || topic >= static_cast<int>(items_.size()) || !items_[static_cast<std::size_t>(topic)]) {
            return;
        }
        syncing_ = true;
        TreeView_SelectItem(tree_, items_[static_cast<std::size_t>(topic)]);
        TreeView_EnsureVisible(tree_, items_[static_cast<std::size_t>(topic)]);
        syncing_ = false;
    }

    void ShowTab(int tab) {
        TabCtrl_SetCurSel(tabs_, tab);
        ShowWindow(tree_, tab == 0 ? SW_SHOW : SW_HIDE);
        ShowWindow(list_, tab == 1 ? SW_SHOW : SW_HIDE);
    }

    void SetStatus(const std::wstring& text) { SetWindowTextW(status_, text.c_str()); }

    void RunSearch() {
        const help::Document& doc = GetHelpDocument(g_instance);
        const int length = GetWindowTextLengthW(search_);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        GetWindowTextW(search_, text.data(), length + 1);
        text.resize(static_cast<std::size_t>(length));
        FilterEntry query;
        query.text = text;
        query.mode = Button_GetCheck(regex_) == BST_CHECKED ? SearchMode::Regex : SearchMode::PlainText;
        query.caseInsensitive = Button_GetCheck(matchCase_) != BST_CHECKED;
        query.wholeWord = Button_GetCheck(wholeWord_) == BST_CHECKED;
        ListView_DeleteAllItems(list_);
        hits_.clear();
        if (text.empty()) {
            query_ = FilterEntry{};
            ShowTab(0);
            Navigate(current_, false, false);
            return;
        }
        bool valid = true;
        hits_ = help::Search(doc, query, WordBoundaryConfig{}, &valid);
        if (!valid) {
            query_ = FilterEntry{};
            SetStatus(LoadStr(IDS_HELP_INVALID_REGEX));
            ShowTab(1);
            return;
        }
        query_ = query;
        for (std::size_t i = 0; i < hits_.size(); ++i) {
            const help::SearchHit& hit = hits_[i];
            const help::Topic& topic = doc.topics[static_cast<std::size_t>(hit.topic)];
            LVITEMW item{};
            item.mask = LVIF_TEXT | LVIF_PARAM;
            item.iItem = static_cast<int>(i);
            std::wstring title = topic.title;
            item.pszText = title.data();
            item.lParam = static_cast<LPARAM>(hit.topic);
            const int row = ListView_InsertItem(list_, &item);
            std::wstring location = topic.parent >= 0 ? doc.PathOf(topic.parent) : std::wstring();
            std::wstring count = std::to_wstring(hit.count);
            std::wstring snippet = hit.snippet;
            ListView_SetItemText(list_, row, 1, location.data());
            ListView_SetItemText(list_, row, 2, count.data());
            ListView_SetItemText(list_, row, 3, snippet.data());
        }
        ShowTab(1);
        if (hits_.empty()) {
            SetStatus(FormatStr(IDS_HELP_NO_HITS, L"\"" + text + L"\""));
            Navigate(current_, false, false);
            return;
        }
        SetStatus(FormatStr(IDS_HELP_HITS_STATUS, std::to_wstring(hits_.size())));
        ListView_SetItemState(list_, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }

    void Layout() {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int m = Scale(6);
        const int gap = Scale(4);
        const int buttonH = Scale(25);
        const int buttonW = Scale(76);
        const int editH = Scale(23);
        const int checkH = Scale(20);
        const int tabH = Scale(24);
        const int statusH = Scale(20);
        const int splitW = Scale(6);
        HDWP dwp = BeginDeferWindowPos(20);
        auto place = [&dwp](HWND control, int x, int y, int w, int h) {
            dwp = DeferWindowPos(dwp, control, nullptr, x, y, std::max(0, w), std::max(0, h),
                                 SWP_NOZORDER | SWP_NOACTIVATE);
        };
        int x = m;
        for (int id = kIdBack; id <= kIdCopy; ++id) {
            place(GetDlgItem(hwnd_, id), x, m, buttonW, buttonH);
            x += buttonW + (id == kIdSync ? Scale(14) : gap);
        }
        const int top = m + buttonH + m;
        const int bottom = client.bottom - m - statusH;
        leftWidth_ = std::clamp(leftWidth_, Scale(160), std::max(Scale(160), static_cast<int>(client.right) - Scale(240)));
        const int findW = Scale(60);
        place(search_, m, top, leftWidth_ - findW - gap, editH);
        place(GetDlgItem(hwnd_, kIdFind), m + leftWidth_ - findW, top - 1, findW, editH + 2);
        const int checksY = top + editH + gap;
        const int third = leftWidth_ / 3;
        place(matchCase_, m, checksY, third, checkH);
        place(wholeWord_, m + third, checksY, third, checkH);
        place(regex_, m + 2 * third, checksY, leftWidth_ - 2 * third, checkH);
        const int tabsY = checksY + checkH + gap;
        place(tabs_, m, tabsY, leftWidth_, tabH);
        const int listY = tabsY + tabH;
        place(tree_, m, listY, leftWidth_, bottom - listY);
        place(list_, m, listY, leftWidth_, bottom - listY);
        splitX_ = m + leftWidth_;
        const int viewX = splitX_ + splitW;
        place(view_.Handle(), viewX, top, client.right - m - viewX, bottom - top);
        place(status_, m, bottom + Scale(2), client.right - 2 * m, statusH - Scale(2));
        EndDeferWindowPos(dwp);
        splitTop_ = top;
        splitBottom_ = bottom;
    }

    bool OnSplitter(POINT point) const {
        return point.x >= splitX_ && point.x < splitX_ + Scale(6) && point.y >= splitTop_ && point.y < splitBottom_;
    }

    void GoHistory(int delta) {
        const int target = historyIndex_ + delta;
        if (target < 0 || target >= static_cast<int>(history_.size())) {
            return;
        }
        historyIndex_ = target;
        Navigate(history_[static_cast<std::size_t>(target)], false);
    }

    void ChoosePrint() override {
        HelpScope scope;
        if (!ChooseHelpScope(hwnd_, BelowButton(kIdPrint), false, scope)) {
            return;
        }
        const help::Document& doc = GetHelpDocument(g_instance);
        PrintHelp(hwnd_, g_instance, doc, TopicsForScope(doc, current_, scope), ScopeTitle(scope), &view_);
    }

    void ChooseExport() override {
        HelpScope scope;
        if (!ChooseHelpScope(hwnd_, BelowButton(kIdExport), false, scope)) {
            return;
        }
        const help::Document& doc = GetHelpDocument(g_instance);
        const std::wstring title = ScopeTitle(scope);
        ExportHelp(hwnd_, g_instance, doc, TopicsForScope(doc, current_, scope), title, title);
    }

    std::wstring ScopeTitle(HelpScope scope) const {
        const help::Document& doc = GetHelpDocument(g_instance);
        if (scope == HelpScope::All || current_ < 0) {
            return LoadStr(IDS_HELP_TITLE);
        }
        return L"AVTail - " + doc.topics[static_cast<std::size_t>(current_)].title;
    }

    void OnLink(const std::wstring& target) override {
        if (!target.empty() && target[0] == L'#') {
            const int topic = GetHelpDocument(g_instance).Find(target.substr(1));
            if (topic >= 0) {
                Navigate(topic);
            }
            return;
        }
        OpenExternalHelpLink(hwnd_, target);
    }

    bool HandleKey(UINT msg, WPARAM key) override {
        const HWND focus = GetFocus();
        if (msg == WM_SYSKEYDOWN && (key == VK_LEFT || key == VK_RIGHT)) {
            GoHistory(key == VK_LEFT ? -1 : 1);
            return true;
        }
        if (msg == WM_KEYDOWN) {
            if (key == VK_BACK && !IsEditClass(focus)) {
                GoHistory(-1);
                return true;
            }
            if (key == VK_RETURN && focus == search_) {
                RunSearch();
                return true;
            }
            if (key == VK_F3) {
                view_.NextMatch(!ShiftDown());
                return true;
            }
            if (key == VK_F6) {
                const HWND left = IsWindowVisible(list_) ? list_ : tree_;
                SetFocus(focus == view_.Handle() ? left : view_.Handle());
                return true;
            }
            if (key == 'F' && CtrlDown()) {
                FocusSearch();
                return true;
            }
        }
        return CommonKey(msg, key);
    }

    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam) override {
        switch (msg) {
            case WM_SIZE:
                Layout();
                return 0;
            case WM_GETMINMAXINFO: {
                auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
                info->ptMinTrackSize = POINT{Scale(560), Scale(360)};
                return 0;
            }
            case WM_SETCURSOR: {
                POINT point{};
                GetCursorPos(&point);
                ScreenToClient(hwnd_, &point);
                if (reinterpret_cast<HWND>(wParam) == hwnd_ && OnSplitter(point)) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
                break;
            }
            case WM_LBUTTONDOWN: {
                const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                if (OnSplitter(point)) {
                    dragging_ = true;
                    dragOffset_ = point.x - splitX_;
                    SetCapture(hwnd_);
                }
                return 0;
            }
            case WM_MOUSEMOVE:
                if (dragging_) {
                    leftWidth_ = GET_X_LPARAM(lParam) - dragOffset_ - Scale(6);
                    Layout();
                }
                return 0;
            case WM_LBUTTONUP:
            case WM_CAPTURECHANGED:
                if (dragging_) {
                    dragging_ = false;
                    if (msg == WM_LBUTTONUP) {
                        ReleaseCapture();
                    }
                }
                return 0;
            case WM_APPCOMMAND:
                switch (GET_APPCOMMAND_LPARAM(lParam)) {
                    case APPCOMMAND_BROWSER_BACKWARD: GoHistory(-1); return TRUE;
                    case APPCOMMAND_BROWSER_FORWARD: GoHistory(1); return TRUE;
                    default: break;
                }
                break;
            case WM_ACTIVATE:
                if (LOWORD(wParam) != WA_INACTIVE) {
                    if (lastFocus_ && IsWindow(lastFocus_)) {
                        SetFocus(lastFocus_);
                    } else {
                        SetFocus(view_.Handle());
                    }
                } else {
                    lastFocus_ = GetFocus();
                    if (lastFocus_ && !IsChild(hwnd_, lastFocus_)) {
                        lastFocus_ = nullptr;
                    }
                }
                return 0;
            case WM_COMMAND:
                switch (LOWORD(wParam)) {
                    case kIdBack: GoHistory(-1); return 0;
                    case kIdForward: GoHistory(1); return 0;
                    case kIdHome: Navigate(std::max(0, GetHelpDocument(g_instance).Find(L"overview"))); return 0;
                    case kIdSync:
                        ShowTab(0);
                        SelectInTree(current_);
                        return 0;
                    case kIdPrint: ChoosePrint(); return 0;
                    case kIdExport: ChooseExport(); return 0;
                    case kIdCopy: ShowCopyMenu(BelowButton(kIdCopy), false); return 0;
                    case kIdFind: RunSearch(); return 0;
                    case kIdMatchCase:
                    case kIdWholeWord:
                    case kIdRegex:
                        if (HIWORD(wParam) == BN_CLICKED && !query_.text.empty()) {
                            RunSearch();
                        }
                        return 0;
                    default: break;
                }
                break;
            case WM_NOTIFY: {
                const auto* header = reinterpret_cast<const NMHDR*>(lParam);
                if (header->hwndFrom == view_.Handle()) {
                    return view_.HandleNotify(header) ? 1 : 0;
                }
                if (header->hwndFrom == tabs_ && header->code == TCN_SELCHANGE) {
                    ShowTab(TabCtrl_GetCurSel(tabs_));
                    return 0;
                }
                if (header->hwndFrom == tree_ && header->code == TVN_SELCHANGEDW && !syncing_) {
                    const auto* change = reinterpret_cast<const NMTREEVIEWW*>(lParam);
                    if (change->itemNew.hItem) {
                        Navigate(static_cast<int>(change->itemNew.lParam), true, false);
                    }
                    return 0;
                }
                if (header->hwndFrom == list_ && header->code == LVN_ITEMCHANGED) {
                    const auto* change = reinterpret_cast<const NMLISTVIEW*>(lParam);
                    if ((change->uChanged & LVIF_STATE) != 0 && (change->uNewState & LVIS_SELECTED) != 0 &&
                        (change->uOldState & LVIS_SELECTED) == 0) {
                        Navigate(static_cast<int>(change->lParam), true, true);
                    }
                    return 0;
                }
                break;
            }
            case WM_CLOSE:
                DestroyWindow(hwnd_);
                return 0;
            case WM_DESTROY: {
                WINDOWPLACEMENT placement{};
                placement.length = sizeof(placement);
                if (GetWindowPlacement(hwnd_, &placement)) {
                    g_helpSession.rect = placement.rcNormalPosition;
                    g_helpSession.hasRect = true;
                }
                g_helpSession.leftWidth = leftWidth_;
                g_helpSession.zoom = zoom_;
                // Das Hauptfenster bekommt die Aktivierung zurueck.
                if (GetActiveWindow() == hwnd_ && g_owner && IsWindowEnabled(g_owner)) {
                    SetActiveWindow(g_owner);
                }
                return 0;
            }
            default:
                break;
        }
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }

    void OnFinalDestroy() override {
        if (instance == this) {
            instance = nullptr;
        }
        delete this;
    }

    HWND back_ = nullptr;
    HWND forward_ = nullptr;
    HWND search_ = nullptr;
    HWND matchCase_ = nullptr;
    HWND wholeWord_ = nullptr;
    HWND regex_ = nullptr;
    HWND tabs_ = nullptr;
    HWND tree_ = nullptr;
    HWND list_ = nullptr;
    HWND status_ = nullptr;
    HWND lastFocus_ = nullptr;
    std::vector<HTREEITEM> items_;
    std::vector<help::SearchHit> hits_;
    FilterEntry query_;
    std::vector<int> history_;
    int historyIndex_ = -1;
    int current_ = -1;
    int leftWidth_ = 0;
    int splitX_ = 0;
    int splitTop_ = 0;
    int splitBottom_ = 0;
    bool dragging_ = false;
    int dragOffset_ = 0;
    bool syncing_ = false;
};

HelpWindowImpl* HelpWindowImpl::instance = nullptr;

// --- Cheat-Sheets --------------------------------------------------------------

struct SheetSession {
    RECT rect{};
    bool onTop = false;
};
std::map<std::wstring, SheetSession> g_sheetSessions;

class CheatSheetWindow : public HelpFrame {
public:
    static std::map<int, CheatSheetWindow*> open;

    bool Create(int topic) {
        topic_ = topic;
        const help::Document& doc = GetHelpDocument(g_instance);
        const help::Topic& sheet = doc.topics[static_cast<std::size_t>(topic)];
        RegisterFrameClass(kCheatClass);
        auto known = g_sheetSessions.find(sheet.id);
        RECT rect{};
        bool onTop = CurrentSettings().cheatSheetsOnTop;
        if (known != g_sheetSessions.end()) {
            rect = known->second.rect;
            onTop = known->second.onTop;
        } else {
            const int dpi = SystemDpi();
            RECT owner{};
            GetWindowRect(g_owner, &owner);
            const int offset = MulDiv(24, dpi, 96) * static_cast<int>(open.size());
            const int x = owner.left + MulDiv(80, dpi, 96) + offset;
            const int y = owner.top + MulDiv(60, dpi, 96) + offset;
            rect = RECT{x, y, x + MulDiv(660, dpi, 96), y + MulDiv(720, dpi, 96)};
        }
        if (!CreateFrame(kCheatClass, FormatStr(IDS_CHEAT_TITLE, sheet.title), rect, onTop ? WS_EX_TOPMOST : 0)) {
            return false;
        }
        SetHelpTopic(hwnd_, L"help.cheat-sheets");
        find_ = MakeControl(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdSearch, WS_EX_CLIENTEDGE);
        SendMessageW(find_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(LoadStr(IDS_CHEAT_FIND_CUE).c_str()));
        if (!CreateView()) {
            return false;
        }
        MakeButton(IDS_CHEAT_OPEN_HELP, kIdOpenHelp);
        MakeButton(IDS_HELP_PRINT, kIdPrint, IDS_HELP_TIP_PRINT);
        MakeButton(IDS_HELP_EXPORT, kIdExport, IDS_HELP_TIP_EXPORT);
        MakeButton(IDS_HELP_COPY, kIdCopy, IDS_HELP_TIP_COPY);
        onTop_ = MakeControl(L"BUTTON", LoadStr(IDS_CHEAT_ON_TOP), WS_TABSTOP | BS_AUTOCHECKBOX, kIdOnTop);
        Button_SetCheck(onTop_, onTop ? BST_CHECKED : BST_UNCHECKED);
        // Erst anordnen: Show misst die Breite der Ansicht fuer die Tabellen.
        Layout();
        view_.SetZoom(zoom_);
        view_.Show(doc, doc.Subtree(topic), false);
        return true;
    }

private:
    void Layout() {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int m = Scale(6);
        const int gap = Scale(4);
        const int h = Scale(25);
        HDWP dwp = BeginDeferWindowPos(8);
        auto place = [&dwp](HWND control, int x, int y, int w, int height) {
            dwp = DeferWindowPos(dwp, control, nullptr, x, y, std::max(0, w), std::max(0, height),
                                 SWP_NOZORDER | SWP_NOACTIVATE);
        };
        int x = m;
        place(find_, x, m + 1, Scale(190), h - 2);
        x += Scale(190) + gap;
        const int widths[] = {96, 70, 70, 60};
        const int ids[] = {kIdOpenHelp, kIdPrint, kIdExport, kIdCopy};
        for (int i = 0; i < 4; ++i) {
            place(GetDlgItem(hwnd_, ids[i]), x, m, Scale(widths[i]), h);
            x += Scale(widths[i]) + gap;
        }
        place(onTop_, x + gap, m, Scale(120), h);
        const int top = m + h + m;
        place(view_.Handle(), m, top, client.right - 2 * m, client.bottom - m - top);
        EndDeferWindowPos(dwp);
    }

    void FindInSheet(bool forward) {
        const int length = GetWindowTextLengthW(find_);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        GetWindowTextW(find_, text.data(), length + 1);
        text.resize(static_cast<std::size_t>(length));
        if (text != lastFind_) {
            lastFind_ = text;
            FilterEntry query;
            query.text = text;
            query.mode = SearchMode::PlainText;
            query.caseInsensitive = true;
            const int count = text.empty() ? view_.Highlight(FilterEntry{}, WordBoundaryConfig{})
                                           : view_.Highlight(query, WordBoundaryConfig{});
            if (!text.empty() && count == 0) {
                MessageBeep(MB_ICONWARNING);
            }
            return;
        }
        view_.NextMatch(forward);
    }

    void ChoosePrint() override {
        const help::Document& doc = GetHelpDocument(g_instance);
        PrintHelp(hwnd_, g_instance, doc, doc.Subtree(topic_), SheetTitle(), &view_);
    }

    void ChooseExport() override {
        const help::Document& doc = GetHelpDocument(g_instance);
        const std::wstring title = SheetTitle();
        ExportHelp(hwnd_, g_instance, doc, doc.Subtree(topic_), title, title);
    }

    std::wstring SheetTitle() const {
        return FormatStr(IDS_CHEAT_TITLE, GetHelpDocument(g_instance).topics[static_cast<std::size_t>(topic_)].title);
    }

    void OnLink(const std::wstring& target) override {
        if (!target.empty() && target[0] == L'#') {
            ShowHelpTopic(target.substr(1));
            return;
        }
        OpenExternalHelpLink(hwnd_, target);
    }

    bool HandleKey(UINT msg, WPARAM key) override {
        if (msg == WM_KEYDOWN) {
            if (key == 'F' && CtrlDown()) {
                SetFocus(find_);
                SendMessageW(find_, EM_SETSEL, 0, -1);
                return true;
            }
            if (key == VK_F3 || (key == VK_RETURN && GetFocus() == find_)) {
                FindInSheet(!ShiftDown());
                return true;
            }
        }
        return CommonKey(msg, key);
    }

    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam) override {
        switch (msg) {
            case WM_SIZE:
                Layout();
                return 0;
            case WM_GETMINMAXINFO: {
                auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
                info->ptMinTrackSize = POINT{Scale(520), Scale(240)};
                return 0;
            }
            case WM_ACTIVATE:
                if (LOWORD(wParam) != WA_INACTIVE) {
                    SetFocus(lastFocus_ && IsWindow(lastFocus_) ? lastFocus_ : view_.Handle());
                } else {
                    lastFocus_ = GetFocus();
                    if (lastFocus_ && !IsChild(hwnd_, lastFocus_)) {
                        lastFocus_ = nullptr;
                    }
                }
                return 0;
            case WM_COMMAND:
                switch (LOWORD(wParam)) {
                    case kIdOpenHelp:
                        ShowHelpTopic(GetHelpDocument(g_instance).topics[static_cast<std::size_t>(topic_)].id);
                        return 0;
                    case kIdPrint: ChoosePrint(); return 0;
                    case kIdExport: ChooseExport(); return 0;
                    case kIdCopy: ShowCopyMenu(BelowButton(kIdCopy), false); return 0;
                    case kIdOnTop:
                        SetWindowPos(hwnd_, Button_GetCheck(onTop_) == BST_CHECKED ? HWND_TOPMOST : HWND_NOTOPMOST, 0,
                                     0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                        return 0;
                    default: break;
                }
                break;
            case WM_NOTIFY: {
                const auto* header = reinterpret_cast<const NMHDR*>(lParam);
                if (header->hwndFrom == view_.Handle()) {
                    return view_.HandleNotify(header) ? 1 : 0;
                }
                break;
            }
            case WM_CLOSE:
                DestroyWindow(hwnd_);
                return 0;
            case WM_DESTROY: {
                WINDOWPLACEMENT placement{};
                placement.length = sizeof(placement);
                SheetSession& session = g_sheetSessions[GetHelpDocument(g_instance).topics[static_cast<std::size_t>(topic_)].id];
                if (GetWindowPlacement(hwnd_, &placement)) {
                    session.rect = placement.rcNormalPosition;
                }
                session.onTop = Button_GetCheck(onTop_) == BST_CHECKED;
                if (GetActiveWindow() == hwnd_ && g_owner && IsWindowEnabled(g_owner)) {
                    SetActiveWindow(g_owner);
                }
                return 0;
            }
            default:
                break;
        }
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }

    void OnFinalDestroy() override {
        auto it = open.find(topic_);
        if (it != open.end() && it->second == this) {
            open.erase(it);
        }
        delete this;
    }

    int topic_ = -1;
    HWND find_ = nullptr;
    HWND onTop_ = nullptr;
    HWND lastFocus_ = nullptr;
    std::wstring lastFind_;
};

std::map<int, CheatSheetWindow*> CheatSheetWindow::open;

bool ContentAvailable() {
    if (!GetHelpDocument(g_instance).topics.empty()) {
        return true;
    }
    MessageBoxW(g_owner, LoadStr(IDS_HELP_MISSING).c_str(), LoadStr(IDS_HELP_TITLE).c_str(), MB_OK | MB_ICONWARNING);
    return false;
}

void BringToFront(HWND hwnd) {
    if (IsIconic(hwnd)) {
        ShowWindow(hwnd, SW_RESTORE);
    } else {
        ShowWindow(hwnd, SW_SHOW);
    }
    SetForegroundWindow(hwnd);
}

}  // namespace

void InitHelpWindows(HINSTANCE instance, HWND owner, HFONT uiFont) {
    g_instance = instance;
    g_owner = owner;
    g_font = uiFont ? uiFont : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES};
    InitCommonControlsEx(&controls);
}

void ShowHelpTopic(const std::wstring& topicId, bool focusSearch) {
    if (!g_instance || !ContentAvailable()) {
        return;
    }
    const help::Document& doc = GetHelpDocument(g_instance);
    bool created = false;
    if (!HelpWindowImpl::instance) {
        auto* window = new HelpWindowImpl();
        HelpWindowImpl::instance = window;
        if (!window->Create()) {
            AVTAIL_LOG_ERR(L"Help window could not be created");
            if (window->Handle()) {
                DestroyWindow(window->Handle());
            } else {
                HelpWindowImpl::instance = nullptr;
                delete window;
            }
            return;
        }
        created = true;
    }
    HelpWindowImpl* window = HelpWindowImpl::instance;
    int topic = topicId.empty() ? -1 : doc.Find(topicId);
    if (topic < 0 && !topicId.empty()) {
        AVTAIL_LOG_WRN(L"Help: unknown topic " + topicId);
    }
    if (topic < 0) {
        topic = created ? (g_helpSession.lastTopic >= 0 ? g_helpSession.lastTopic : std::max(0, doc.Find(L"overview")))
                        : window->Current();
    }
    if (topic != window->Current() || created) {
        window->Navigate(topic);
    }
    BringToFront(window->Handle());
    if (focusSearch) {
        window->FocusSearch();
    }
}

void ShowCheatSheet(const std::wstring& topicId) {
    if (!g_instance || !ContentAvailable()) {
        return;
    }
    const int topic = GetHelpDocument(g_instance).Find(topicId);
    if (topic < 0) {
        AVTAIL_LOG_WRN(L"Help: unknown cheat sheet " + topicId);
        return;
    }
    auto it = CheatSheetWindow::open.find(topic);
    if (it != CheatSheetWindow::open.end()) {
        BringToFront(it->second->Handle());
        return;
    }
    auto* window = new CheatSheetWindow();
    CheatSheetWindow::open[topic] = window;
    if (!window->Create(topic)) {
        AVTAIL_LOG_ERR(L"Cheat sheet window could not be created");
        if (window->Handle()) {
            DestroyWindow(window->Handle());
        } else {
            CheatSheetWindow::open.erase(topic);
            delete window;
        }
        return;
    }
    BringToFront(window->Handle());
}

bool OwnsHelpWindowMessage(HWND hwnd) {
    if (!hwnd) {
        return false;
    }
    const HWND root = GetAncestor(hwnd, GA_ROOT);
    wchar_t name[32] = {};
    GetClassNameW(root, name, static_cast<int>(std::size(name)));
    return wcscmp(name, kHelpClass) == 0 || wcscmp(name, kCheatClass) == 0;
}

void CloseHelpWindows() {
    std::vector<HWND> windows;
    if (HelpWindowImpl::instance) {
        windows.push_back(HelpWindowImpl::instance->Handle());
    }
    for (const auto& entry : CheatSheetWindow::open) {
        windows.push_back(entry.second->Handle());
    }
    for (HWND hwnd : windows) {
        if (hwnd && IsWindow(hwnd)) {
            DestroyWindow(hwnd);
        }
    }
}

}  // namespace avtail
