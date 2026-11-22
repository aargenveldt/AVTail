#include "AddReferencesDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <memory>

#include "ConfigSetReferences.h"
#include "FavoritesListView.h"
#include "HighlightRuleListView.h"
#include "ReferenceEditing.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailAddReferencesDialog";
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
constexpr int kIdSource = 100;
constexpr int kIdList = 101;
constexpr int kIdAdd = 102;

// Die Liste des Editors fuer eine Art von Eintraegen.
class ListAdapter {
public:
    virtual ~ListAdapter() = default;
    virtual CheckListView& View() = 0;
    virtual bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT patternFont) = 0;
    // Zeigt die Eintraege des Satzes `source` mit den Markierungen.
    virtual void Show(const std::vector<ConfigSet>& sets, const ConfigSet& source, const std::vector<bool>& marked,
                      int current) = 0;
    virtual int Count() const = 0;
    virtual std::wstring IdAt(int index) const = 0;
};

template <typename Entry, typename ListViewType>
class ListAdapterT : public ListAdapter {
public:
    CheckListView& View() override { return view_; }
    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT patternFont) override {
        if (!view_.Create(parent, instance, kIdList, uiFont, patternFont)) {
            return false;
        }
        view_.EnableReferenceColumn();
        return true;
    }
    void Show(const std::vector<ConfigSet>& sets, const ConfigSet& source, const std::vector<bool>& marked,
              int current) override {
        entries_ = SetEntries<Entry>::Of(source);
        // Symbole wie im Editor des Quellsatzes.
        std::vector<CheckListView::ReferenceMark> marks(entries_.size());
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            const Entry& entry = entries_[i];
            if (entry.IsReference()) {
                marks[i].kind = CheckListView::ReferenceKind::Reference;
                marks[i].tip = FormatStr(IDS_REF_TIP_REFERENCE, ConfigSetName(sets, entry.refSet));
                continue;
            }
            const ReferenceUsage usage = FindReferences<Entry>(sets, source.id, {entry.id});
            if (!usage.Empty()) {
                marks[i].kind = CheckListView::ReferenceKind::Referenced;
                wchar_t text[4096]{};
                swprintf_s(text, LoadStr(IDS_REF_TIP_REFERENCED).c_str(), static_cast<int>(usage.setNames.size()),
                           JoinSetNames(usage.setNames).c_str());
                marks[i].tip = text;
            }
        }
        view_.SetReferenceMarks(std::move(marks));
        view_.SetEntries(entries_, current, marked);
    }
    int Count() const override { return static_cast<int>(entries_.size()); }
    std::wstring IdAt(int index) const override { return entries_[static_cast<std::size_t>(index)].id; }

private:
    ListViewType view_;
    std::vector<Entry> entries_;
};

class Dialog {
public:
    Dialog(AddReferencesDialog::Kind kind, HINSTANCE instance, HWND owner, HFONT uiFont, HFONT patternFont,
           std::vector<ConfigSet> sets, std::wstring ownSetId, AddReferencesDialog::AddCallback add)
        : instance_(instance),
          owner_(owner),
          uiFont_(uiFont),
          patternFont_(patternFont),
          sets_(std::move(sets)),
          ownSetId_(std::move(ownSetId)),
          add_(std::move(add)) {
        if (kind == AddReferencesDialog::Kind::Rules) {
            list_ = std::make_unique<ListAdapterT<HighlightRuleEntry, HighlightRuleListView>>();
        } else {
            list_ = std::make_unique<ListAdapterT<FilterGroup, FavoritesListView>>();
        }
        order_ = ReferenceSourceOrder(sets_, ownSetId_);
    }

    void Run();

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    int Scale(int px) const { return MulDiv(px, dpi_, 96); }
    void Layout();
    void ShowSource();
    void UpdateButtons();
    // Markierte Eintraege uebernehmen; false = keine markiert.
    bool AddMarked();
    const ConfigSet* Source() const;

    HINSTANCE instance_;
    HWND owner_;
    HFONT uiFont_;
    HFONT patternFont_;
    std::vector<ConfigSet> sets_;
    std::wstring ownSetId_;
    AddReferencesDialog::AddCallback add_;
    std::unique_ptr<ListAdapter> list_;
    std::vector<int> order_;  // Indizes in sets_ in der Reihenfolge der Auswahl.
    std::vector<bool> marked_;
    int current_ = -1;  // aktueller Eintrag der Liste (Tastatur).

    HWND hwnd_ = nullptr;
    HWND label_ = nullptr;
    HWND source_ = nullptr;
    HWND addButton_ = nullptr;
    HWND ok_ = nullptr;
    HWND exit_ = nullptr;
    int dpi_ = 96;
    int textHeight_ = 16;
    int buttonWidth_ = 80;
    bool running_ = false;
};

const ConfigSet* Dialog::Source() const {
    const int selection = static_cast<int>(SendMessageW(source_, CB_GETCURSEL, 0, 0));
    if (selection < 0 || selection >= static_cast<int>(order_.size())) {
        return nullptr;
    }
    return &sets_[static_cast<std::size_t>(order_[static_cast<std::size_t>(selection)])];
}

void Dialog::Run() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &Dialog::StaticWndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(kExStyle, kClassName, LoadStr(IDS_AR_TITLE).c_str(), kStyle, 0, 0, 100, 100, owner_, nullptr,
                    instance_, this);
    if (!hwnd_) {
        return;
    }
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, 0);
    HDC dc = GetDC(hwnd_);
    dpi_ = GetDeviceCaps(dc, LOGPIXELSY);
    TEXTMETRICW metrics{};
    HGDIOBJ old = SelectObject(dc, uiFont_);
    GetTextMetricsW(dc, &metrics);
    int widest = 0;
    for (UINT id : {IDS_AR_ADD, IDS_AR_OK, IDS_AR_EXIT}) {
        const std::wstring text = LoadStr(id);
        SIZE size{};
        GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
        widest = std::max(widest, static_cast<int>(size.cx));
    }
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    textHeight_ = metrics.tmHeight;
    buttonWidth_ = std::max(Scale(75), widest + Scale(24));

    auto control = [this](const wchar_t* className, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0) {
        HWND hwnd = CreateWindowExW(exStyle, className, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };
    // Tab-Reihenfolge: Quellsatz, Liste, Buttons.
    label_ = control(WC_STATICW, LoadStr(IDS_AR_SOURCE_LABEL), SS_LEFT, -1);
    source_ = control(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, kIdSource);
    for (int index : order_) {
        SendMessageW(source_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(sets_[static_cast<std::size_t>(index)].name.c_str()));
    }
    list_->Create(hwnd_, instance_, uiFont_, patternFont_);
    list_->View().SetSelectCallback([this](int index) { current_ = index; });
    list_->View().SetMarkCallback([this](int index) {
        if (index < 0) {
            const bool any = std::find(marked_.begin(), marked_.end(), true) != marked_.end();
            std::fill(marked_.begin(), marked_.end(), !any);
        } else if (index < static_cast<int>(marked_.size())) {
            marked_[static_cast<std::size_t>(index)] = !marked_[static_cast<std::size_t>(index)];
        }
        if (const ConfigSet* source = Source()) {
            list_->Show(sets_, *source, marked_, current_);
        }
        UpdateButtons();
    });
    addButton_ = control(WC_BUTTONW, LoadStr(IDS_AR_ADD), WS_TABSTOP | BS_PUSHBUTTON, kIdAdd);
    ok_ = control(WC_BUTTONW, LoadStr(IDS_AR_OK), WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK);
    exit_ = control(WC_BUTTONW, LoadStr(IDS_AR_EXIT), WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);
    SendMessageW(source_, CB_SETCURSEL, 0, 0);
    ShowSource();

    // Mittig ueber dem Besitzer.
    RECT ownerRect{};
    GetWindowRect(owner_, &ownerRect);
    const int width = Scale(680);
    const int height = Scale(440);
    SetWindowPos(hwnd_, nullptr, (ownerRect.left + ownerRect.right - width) / 2,
                 (ownerRect.top + ownerRect.bottom - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();

    EnableWindow(owner_, FALSE);
    SendMessageW(hwnd_, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    ShowWindow(hwnd_, SW_SHOW);
    SetFocus(source_);
    running_ = true;
    MSG msg{};
    while (running_) {
        const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result == 0) {
            PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        if (result == -1) {
            break;
        }
        if (!IsDialogMessageW(hwnd_, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    running_ = false;
    EnableWindow(owner_, TRUE);
    SetActiveWindow(owner_);
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

void Dialog::Layout() {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int margin = Scale(8);
    const int gap = Scale(6);
    const int comboHeight = textHeight_ + Scale(10);
    const int buttonHeight = textHeight_ + Scale(10);
    int y = margin;
    SIZE labelSize{};
    {
        HDC dc = GetDC(hwnd_);
        HGDIOBJ old = SelectObject(dc, uiFont_);
        const std::wstring text = LoadStr(IDS_AR_SOURCE_LABEL);
        GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &labelSize);
        SelectObject(dc, old);
        ReleaseDC(hwnd_, dc);
    }
    MoveWindow(label_, margin, y + (comboHeight - textHeight_) / 2, labelSize.cx + Scale(4), textHeight_, TRUE);
    const int comboLeft = margin + labelSize.cx + Scale(10);
    MoveWindow(source_, comboLeft, y, std::max(Scale(120), std::min(Scale(320), static_cast<int>(client.right) - comboLeft - margin)),
               comboHeight + Scale(200), TRUE);
    y += comboHeight + gap;
    const int buttonsTop = client.bottom - margin - buttonHeight;
    MoveWindow(list_->View().Handle(), margin, y, std::max(Scale(50), static_cast<int>(client.right) - 2 * margin),
               std::max(Scale(40), buttonsTop - gap - y), TRUE);
    int x = client.right - margin - buttonWidth_;
    for (HWND button : {exit_, ok_, addButton_}) {
        MoveWindow(button, x, buttonsTop, buttonWidth_, buttonHeight, TRUE);
        x -= buttonWidth_ + gap;
    }
}

void Dialog::ShowSource() {
    marked_.clear();
    if (const ConfigSet* source = Source()) {
        current_ = -1;
        list_->Show(sets_, *source, {}, -1);
        marked_.assign(static_cast<std::size_t>(list_->Count()), false);
        list_->Show(sets_, *source, marked_, current_);
    }
    UpdateButtons();
}

void Dialog::UpdateButtons() {
    const bool any = std::find(marked_.begin(), marked_.end(), true) != marked_.end();
    EnableWindow(addButton_, any);
    EnableWindow(ok_, any);
}

bool Dialog::AddMarked() {
    const ConfigSet* source = Source();
    if (!source) {
        return false;
    }
    std::vector<std::wstring> ids;
    for (int i = 0; i < list_->Count() && i < static_cast<int>(marked_.size()); ++i) {
        if (marked_[static_cast<std::size_t>(i)]) {
            ids.push_back(list_->IdAt(i));
        }
    }
    if (ids.empty()) {
        return false;
    }
    if (add_) {
        add_(source->id, ids);
    }
    std::fill(marked_.begin(), marked_.end(), false);
    list_->Show(sets_, *source, marked_, current_);
    UpdateButtons();
    return true;
}

LRESULT CALLBACK Dialog::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<Dialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        self->running_ = false;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT Dialog::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            Layout();
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize.x = Scale(420);
            info->ptMinTrackSize.y = Scale(280);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case kIdSource:
                    if (HIWORD(wParam) == CBN_SELCHANGE) {
                        ShowSource();
                    }
                    return 0;
                case kIdAdd:
                    AddMarked();
                    return 0;
                case IDOK:
                    // Enter ohne Markierung tut nichts (OK ist dann gesperrt).
                    if (IsWindowEnabled(ok_) && AddMarked()) {
                        running_ = false;
                    }
                    return 0;
                case IDCANCEL:
                    running_ = false;
                    return 0;
                default:
                    break;
            }
            break;
        case WM_CLOSE:
            running_ = false;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace

void AddReferencesDialog::Run(Kind kind, HINSTANCE instance, HWND owner, HFONT uiFont, HFONT patternFont,
                              std::vector<ConfigSet> sets, const std::wstring& ownSetId, AddCallback add) {
    Dialog dialog(kind, instance, owner, uiFont, patternFont, std::move(sets), ownSetId, std::move(add));
    dialog.Run();
}

}  // namespace avtail
