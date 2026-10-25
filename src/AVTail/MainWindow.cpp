#include "MainWindow.h"

#include <commctrl.h>

#include <algorithm>

#include "DisplayText.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailMainWindow";
constexpr int kTabControlId = 100;

// Die Schrift, die Windows selbst fuer Dialoge/Meldungen verwendet
// (Segoe UI unter Windows 7+) - DEFAULT_GUI_FONT waere das veraltete MS
// Shell Dlg. Muss vom Aufrufer per DeleteObject() freigegeben werden.
HFONT CreateUiFont() {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0)) {
        return nullptr;
    }
    return CreateFontIndirectW(&metrics.lfMessageFont);
}

}  // namespace

MainWindow::MainWindow(std::shared_ptr<CompiledHighlightRules> highlightRules)
    : highlightRules_(std::move(highlightRules)) {}

MainWindow::~MainWindow() {
    // Normalfall: alles schon in WM_DESTROY abgebaut.
    tabs_.clear();
    if (uiFont_) {
        DeleteObject(uiFont_);
    }
}

bool MainWindow::Create(HINSTANCE instance, int showCommand) {
    instance_ = instance;

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &MainWindow::StaticWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kWindowClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    // Explicit sizes instead of LoadIcon(): LoadIcon() always picks the
    // SM_CXICON frame and lets Windows downscale it for the title bar, which
    // looks blurry next to the dedicated small frame in AVTail.ico.
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    CreateWindowExW(0, kWindowClassName, LoadStr(IDS_APP_NAME).c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                    CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700, nullptr, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    ShowWindow(hwnd_, showCommand);
    UpdateWindow(hwnd_);
    return true;
}

bool MainWindow::OpenFile(const std::wstring& path) {
    auto tab = std::make_unique<FileTab>(path, highlightRules_);
    tab->SetChangeCallback([this](FileTab& changed) { OnTabChanged(changed); });
    if (!tab->Open(hwnd_, instance_)) {
        MessageBoxW(hwnd_, FormatStr(IDS_ERROR_OPEN_FILE, path).c_str(), LoadStr(IDS_APP_NAME).c_str(),
                    MB_OK | MB_ICONERROR);
        return false;
    }
    // Ueber dem Tab-Control, damit dessen Anzeigeflaeche den Inhalt nicht
    // verdeckt (siehe Klassenkommentar).
    SetWindowPos(tab->Handle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    tab->SetBounds(TabContentRect());

    const int index = static_cast<int>(tabs_.size());
    tabs_.push_back(std::move(tab));
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    std::wstring label = FileNameOf(path);
    item.pszText = label.data();
    SendMessageW(tabControl_, TCM_INSERTITEMW, index, reinterpret_cast<LPARAM>(&item));
    // Der erste Reiter aendert die Hoehe der Reiterzeile von 0 auf normal.
    LayoutChildren();
    ActivateTab(index);
    return true;
}

FileTab* MainWindow::ActiveTab() const {
    return activeIndex_ >= 0 ? tabs_[activeIndex_].get() : nullptr;
}

bool MainWindow::PreTranslateMessage(const MSG& msg) {
    // F5..F9 (Filter-Provisorium, docs/GUI-Baseline.md Abschnitt 6) gelten
    // fuer den aktiven Tab, egal welches seiner Kind-Fenster den Fokus hat.
    if (msg.message == WM_KEYDOWN) {
        FileTab* tab = ActiveTab();
        if (tab && tab->HandleFilterHotkey(msg.wParam)) {
            return true;
        }
    }
    return false;
}

LRESULT CALLBACK MainWindow::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* created = reinterpret_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        created->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

LRESULT MainWindow::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            CreateTabControl();
            return 0;
        case WM_SIZE:
            LayoutChildren();
            return 0;
        case WM_SETFOCUS:
            // The main frame window itself has no use for keyboard input -
            // without this, it receives focus (e.g. right after
            // ShowWindow(), on alt-tab back into the app or a click on its
            // title bar) and silently swallows every keystroke. Hand it on
            // to the active tab's main view.
            if (FileTab* tab = ActiveTab()) {
                tab->Focus();
            }
            return 0;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == tabControl_ && header->code == TCN_SELCHANGE) {
                ActivateTab(static_cast<int>(SendMessageW(tabControl_, TCM_GETCURSEL, 0, 0)));
            }
            return 0;
        }
        case WM_DESTROY:
            // Joins every tab's background threads (FileTab::Close()).
            tabs_.clear();
            activeIndex_ = -1;
            PostQuitMessage(0);
            return 0;
        case WM_DPICHANGED: {
            // Only reached on Windows 10 1607+, where the manifest (see
            // resources/app.manifest) opts us into PerMonitorV2: Windows
            // does not rescale the window for us, it just suggests a new
            // size/position via lParam that keeps the window's on-screen
            // extent visually consistent across the DPI change. Windows 7
            // never sends this message (it only ever grants System DPI
            // Aware), so this handler is inert there.
            //
            // This only repositions the window frame. Rescaling fonts and
            // metrics is still open - see docs/Decisions.md #7.
            const RECT* suggested = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                         suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

void MainWindow::CreateTabControl() {
    tabControl_ = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                                  hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kTabControlId)), instance_,
                                  nullptr);
    uiFont_ = CreateUiFont();
    if (uiFont_) {
        SendMessageW(tabControl_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
    }
}

void MainWindow::LayoutChildren() {
    if (!tabControl_) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    SetWindowPos(tabControl_, nullptr, 0, 0, client.right, client.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
    const RECT content = TabContentRect();
    for (const auto& tab : tabs_) {
        tab->SetBounds(content);
    }
}

// Die Anzeigeflaeche des Tab-Controls in Client-Koordinaten des
// Hauptfensters (das Tab-Control liegt bei 0/0, die Koordinaten sind also
// identisch).
RECT MainWindow::TabContentRect() const {
    RECT rect{};
    GetClientRect(tabControl_, &rect);
    SendMessageW(tabControl_, TCM_ADJUSTRECT, FALSE, reinterpret_cast<LPARAM>(&rect));
    return rect;
}

void MainWindow::ActivateTab(int index) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) {
        index = -1;
    }
    if (activeIndex_ >= 0 && activeIndex_ != index && activeIndex_ < static_cast<int>(tabs_.size())) {
        tabs_[activeIndex_]->Show(false);
    }
    activeIndex_ = index;
    if (index >= 0) {
        SendMessageW(tabControl_, TCM_SETCURSEL, index, 0);
        tabs_[index]->Show(true);
        if (GetForegroundWindow() == hwnd_) {
            tabs_[index]->Focus();
        }
    }
    UpdateWindowTitle();
}

void MainWindow::CloseTab(int index) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) {
        return;
    }
    const bool wasActive = index == activeIndex_;
    tabs_.erase(tabs_.begin() + index);  // FileTab's destructor stops and destroys everything.
    SendMessageW(tabControl_, TCM_DELETEITEM, index, 0);
    if (!wasActive) {
        if (index < activeIndex_) {
            --activeIndex_;
        }
        return;
    }
    // [12]: "Der Tab rechts davon wird zum aktuellen Tab. Ist kein rechter
    // Tab vorhanden, dann der Tab links." Nach dem Entfernen steht der
    // rechte Nachbar auf `index`.
    activeIndex_ = -1;
    if (tabs_.empty()) {
        LayoutChildren();
        UpdateWindowTitle();
        return;
    }
    ActivateTab(std::min(index, static_cast<int>(tabs_.size()) - 1));
}

void MainWindow::UpdateTabLabel(int index) {
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    std::wstring label = FileNameOf(tabs_[index]->Path());
    item.pszText = label.data();
    SendMessageW(tabControl_, TCM_SETITEMW, index, reinterpret_cast<LPARAM>(&item));
}

// [12] "Inhalt der Titelzeile": "AVTail - <Dateiname> (<Groesse>)" fuer den
// aktiven Tab, sonst nur "AVTail".
void MainWindow::UpdateWindowTitle() {
    std::wstring title = LoadStr(IDS_APP_NAME);
    if (const FileTab* tab = ActiveTab()) {
        title += L" - " + FileNameOf(tab->Path()) + L" (" + FormatFileSize(tab->FileSize()) + L")";
    }
    SetWindowTextW(hwnd_, title.c_str());
}

void MainWindow::OnTabChanged(FileTab& tab) {
    if (&tab == ActiveTab()) {
        UpdateWindowTitle();
    }
}

int MainWindow::IndexOf(const FileTab& tab) const {
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        if (tabs_[i].get() == &tab) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

}  // namespace avtail
