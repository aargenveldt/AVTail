#include "MainWindow.h"

#include <commctrl.h>

#include <algorithm>
#include <vector>

#include "AboutDialog.h"
#include "DisplayText.h"
#include "LongPath.h"
#include "OpenFileDialog.h"
#include "RecentFilesRegistry.h"
#include "ShellActions.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailMainWindow";
constexpr int kTabControlId = 100;
// Roll-Buttons der Reiterzeile (Phase 3): links, aktiven Tab zeigen, rechts.
constexpr int kScrollButtonFirstId = 110;

// [12] "Open...": ob "Follow Tail" im Oeffnen-Dialog vorausgewaehlt ist.
// Konfigurationskandidat (docs/ToDo.md).
constexpr bool kDefaultFollowTail = true;

// [12] "Open Recent Files": Anzahl gemerkter Dateien (n) und Laenge, ab der
// ein Pfad im Menue gekuerzt wird (x). Konfigurationskandidaten
// (docs/ToDo.md).
constexpr std::size_t kRecentFilesCapacity = 15;
constexpr int kRecentPathMaxChars = 50;
// Die ersten zehn Eintraege sind mit 0..9 nummeriert und darueber direkt
// anwaehlbar ([12]).
constexpr std::size_t kRecentNumberedEntries = 10;

// [12] "Anzeige in Tabs": Dateinamen auf dem Reiter werden ab dieser Laenge
// gekuerzt (Minimum 20, siehe AbbreviateFileName()). Konfigurationskandidat
// (docs/ToDo.md).
constexpr int kTabNameMaxChars = 30;

// Takt, in dem die Reiter-Anzeigen (Aktivitaet, Filtersymbol) aktualisiert
// werden. Neu gezeichnet werden nur Reiter, deren Anzeige sich geaendert hat.
constexpr UINT_PTR kIndicatorTimerId = 1;
constexpr UINT kIndicatorRefreshMs = 500;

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
// zwei Querstriche, der untere doppelt so stark wie der obere (Nachtrag des
// Projektverantwortlichen).
//
// Das Dreieck hat in allen Varianten dieselbe Groesse und Lage - die
// Querstriche liegen darueber im selben, fest eingeteilten Bereich. So ist
// das (graue oder gruene) T-Dreieck deckungsgleich mit dem des CF-Symbols.
// Gezeichnet Zeile fuer Zeile statt per Polygon(): bei so kleinen Formen
// ist das pixelgenau und symmetrisch (die Breite ist ungerade, die Spitze
// genau ein Pixel).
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

// Stellt den Reiterhintergrund unter `area` wieder her, bevor dort neu
// gezeichnet wird. Noetig, weil der Timer (RefreshTabIndicators()) nur den
// Reiter invalidiert und das Tab-Control dabei den Hintergrund nicht
// zuverlaessig erneuert - sonst blieben Reste eines vorherigen Symbols
// stehen (z.B. ein gruener Rand unter dem grauen Dreieck nach Ende einer
// CF-Suche).
//
// Die Farbe wird an `samplePoint` aus dem Reiter selbst gelesen - einer
// Stelle, an die nie gezeichnet wird (der "W"-Abstand zwischen Name und
// Symbol). Verworfen: DrawThemeBackground(TABP_TABITEM) - unter Windows 11
// weicht das Theme-Bauteil sichtbar (heller) von dem ab, was das Tab-Control
// tatsaechlich malt.
void RestoreTabBackground(HDC dc, POINT samplePoint, const RECT& area) {
    COLORREF color = GetPixel(dc, samplePoint.x, samplePoint.y);
    if (color == CLR_INVALID) {
        color = GetSysColor(COLOR_BTNFACE);
    }
    FillSolid(dc, area, color);
}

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

// Absoluter, normalisierter Pfad (".."/"." aufgeloest, relative Pfade gegen
// das aktuelle Verzeichnis) - Grundlage fuer "ist diese Datei schon offen?"
// und fuer die Recent-Liste. Bei Fehler unveraendert.
std::wstring FullPath(const std::wstring& path) {
    const DWORD needed = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        return path;
    }
    std::wstring full(needed, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), needed, full.data(), nullptr);
    if (written == 0 || written >= needed) {
        return path;
    }
    full.resize(written);
    return full;
}

// Ob ein Recent-Eintrag angezeigt wird ([12]: "Es werden nur Dateien
// angezeigt, die noch existieren"). Netzwerkpfade (UNC und verbundene
// Netzlaufwerke) werden NICHT geprueft und immer angezeigt ([12]-Rueckfrage
// 7): eine nicht erreichbare Freigabe kann GetFileAttributesW sekundenlang
// blockieren - hier im UI-Thread, beim Aufklappen des Menues.
bool IsRecentFileAvailable(const std::wstring& path) {
    if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\') {
        return true;
    }
    if (path.size() >= 3 && path[1] == L':') {
        const wchar_t root[] = {path[0], L':', L'\\', L'\0'};
        if (GetDriveTypeW(root) == DRIVE_REMOTE) {
            return true;
        }
    }
    const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(path).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

// '&' leitet in Menuetexten ein Kuerzel ein - als Zeichen verdoppeln.
std::wstring EscapeMenuText(const std::wstring& text) {
    std::wstring escaped;
    escaped.reserve(text.size());
    for (wchar_t c : text) {
        if (c == L'&') {
            escaped += L'&';
        }
        escaped += c;
    }
    return escaped;
}

}  // namespace

MainWindow::MainWindow(std::shared_ptr<CompiledHighlightRules> highlightRules)
    : recentFiles_(kRecentFilesCapacity), highlightRules_(std::move(highlightRules)) {}

MainWindow::~MainWindow() {
    // Normalfall: alles schon in WM_DESTROY abgebaut.
    tabs_.clear();
    if (uiFont_) {
        DeleteObject(uiFont_);
    }
    if (uiBoldFont_) {
        DeleteObject(uiBoldFont_);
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
    wc.lpszMenuName = MAKEINTRESOURCEW(IDR_MAINMENU);
    RegisterClassExW(&wc);

    accelerators_ = LoadAcceleratorsW(instance, MAKEINTRESOURCEW(IDR_ACCELERATORS));

    CreateWindowExW(0, kWindowClassName, LoadStr(IDS_APP_NAME).c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                    CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700, nullptr, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    ShowWindow(hwnd_, showCommand);
    UpdateWindow(hwnd_);
    return true;
}

bool MainWindow::OpenFile(const std::wstring& requestedPath, bool followTail) {
    const std::wstring path = FullPath(requestedPath);

    const int existing = FindTab(path);
    if (existing >= 0) {
        const int answer = MessageBoxW(hwnd_, FormatStr(IDS_ALREADY_OPEN, FileNameOf(path)).c_str(),
                                       LoadStr(IDS_APP_NAME).c_str(), MB_YESNO | MB_ICONQUESTION);
        if (answer != IDYES) {
            ActivateTab(existing);
            return true;
        }
    }

    auto tab = std::make_unique<FileTab>(path, followTail, highlightRules_);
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
    item.mask = TCIF_TEXT | TCIF_IMAGE;
    item.pszText = const_cast<wchar_t*>(L"");
    item.iImage = 0;  // reserviert die Breite der Reiter-Anzeigen, siehe indicatorSpacer_.
    SendMessageW(tabControl_, TCM_INSERTITEMW, index, reinterpret_cast<LPARAM>(&item));
    RenumberViews();
    // Der erste Reiter aendert die Hoehe der Reiterzeile von 0 auf normal.
    LayoutChildren();
    ActivateTab(index);
    AddToRecentFiles(path);
    return true;
}

FileTab* MainWindow::ActiveTab() const {
    return activeIndex_ >= 0 ? tabs_[activeIndex_].get() : nullptr;
}

bool MainWindow::PreTranslateMessage(MSG& msg) {
    if (accelerators_ && TranslateAcceleratorW(hwnd_, accelerators_, &msg)) {
        return true;
    }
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
            // Symbolleiste (Phase 4) - nach dem Tab-Control, das die
            // UI-Schrift anlegt.
            if (toolbar_.Create(hwnd_, instance_, uiFont_)) {
                toolbar_.SetEventCallback([this](const MainToolbar::Event& event) { OnToolbarEvent(event); });
            }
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
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (lParam != 0 && id >= kScrollButtonFirstId && id < kScrollButtonFirstId + 3) {
                if (HIWORD(wParam) == BN_CLICKED) {
                    const int which = id - kScrollButtonFirstId;
                    if (which == 0) {
                        ScrollTabs(-1);
                    } else if (which == 1) {
                        ScrollActiveTabToCenter();
                    } else {
                        ScrollTabs(+1);
                    }
                    // Der Button hat beim Klick den Fokus bekommen - zurueck
                    // an die Ansicht, damit die Tastatur weiter scrollt.
                    if (FileTab* tab = ActiveTab()) {
                        tab->Focus();
                    }
                }
                return 0;
            }
            OnCommand(id);
            return 0;
        }
        case WM_INITMENUPOPUP:
            OnInitMenuPopup(reinterpret_cast<HMENU>(wParam));
            return 0;
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->hwndItem == tabControl_) {
                DrawTab(*item);
                return TRUE;
            }
            for (HWND button : scrollButtons_) {
                if (button && item->hwndItem == button) {
                    DrawScrollButton(*item);
                    return TRUE;
                }
            }
            return FALSE;
        }
        case WM_TIMER:
            if (wParam == kIndicatorTimerId) {
                RefreshTabIndicators();
            }
            return 0;
        case WM_NOTIFY: {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header->hwndFrom == tabControl_ && header->code == TCN_SELCHANGE) {
                ActivateTab(static_cast<int>(SendMessageW(tabControl_, TCM_GETCURSEL, 0, 0)));
            } else if (header->code == TTN_GETDISPINFOW &&
                       header->hwndFrom == reinterpret_cast<HWND>(SendMessageW(tabControl_, TCM_GETTOOLTIPS, 0, 0))) {
                // [12] Phase 2: Hover ueber einem Reiter zeigt den
                // vollstaendigen Pfad. idFrom ist der Index des Reiters. Der
                // Text muss den Aufruf ueberleben (szText fasst nur 80
                // Zeichen) - daher tooltipText_.
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                const std::size_t index = static_cast<std::size_t>(header->idFrom);
                tooltipText_ = index < tabs_.size() ? tabs_[index]->Path() : std::wstring();
                info->lpszText = tooltipText_.data();
            }
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd_, kIndicatorTimerId);
            // Joins every tab's background threads (FileTab::Close()).
            tabs_.clear();
            activeIndex_ = -1;
            if (indicatorSpacer_) {
                ImageList_Destroy(indicatorSpacer_);
                indicatorSpacer_ = nullptr;
            }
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

// Mausklicks auf die Reiter, per Subclassing (comctl32 v6, ab XP) - das
// Tab-Control meldet den Mittelklick gar nicht und den Rechtsklick nur als
// NM_RCLICK ohne Position an sein Elternfenster:
// - Mittelklick schliesst den Reiter ([12]-Rueckfrage 5),
// - Rechtsklick oeffnet sein Kontextmenue ([12] Phase 2).
LRESULT CALLBACK MainWindow::TabControlSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                                    DWORD_PTR refData) {
    if (msg == WM_MBUTTONUP || msg == WM_RBUTTONUP) {
        auto* self = reinterpret_cast<MainWindow*>(refData);
        const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        if (msg == WM_RBUTTONUP) {
            self->ShowTabContextMenu(point);
            return 0;
        }
        TCHITTESTINFO hit{};
        hit.pt = point;
        const int index = static_cast<int>(SendMessageW(hwnd, TCM_HITTEST, 0, reinterpret_cast<LPARAM>(&hit)));
        if (index >= 0) {
            self->CloseTab(index);
        }
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void MainWindow::CreateTabControl() {
    tabControl_ = CreateWindowExW(
        0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_OWNERDRAWFIXED | TCS_TOOLTIPS, 0, 0, 0,
        0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kTabControlId)), instance_, nullptr);
    uiFont_ = CreateUiFont();
    // Der aktive Reiter steht in Fettschrift (siehe DrawTab()). Das
    // Tab-Control bemisst die Reiterbreiten nach SEINER Schrift - deshalb
    // bekommt es die fette, sonst wuerde der Name auf dem aktiven Reiter
    // abgeschnitten; inaktive Reiter haben dadurch etwas Luft.
    if (uiFont_) {
        LOGFONTW bold{};
        GetObjectW(uiFont_, sizeof(bold), &bold);
        bold.lfWeight = FW_BOLD;
        uiBoldFont_ = CreateFontIndirectW(&bold);
    }
    if (uiBoldFont_) {
        SendMessageW(tabControl_, WM_SETFONT, reinterpret_cast<WPARAM>(uiBoldFont_), FALSE);
    }
    // Pfad-Tooltips (Phase 2): ohne eine maximale Breite schneidet das
    // Tooltip-Control nicht ab, bricht aber auch nicht um - lange Pfade
    // sollen dagegen notfalls an Leerzeichen umbrechen statt aus dem
    // Bildschirm zu ragen.
    HWND tooltips = reinterpret_cast<HWND>(SendMessageW(tabControl_, TCM_GETTOOLTIPS, 0, 0));
    if (tooltips) {
        SendMessageW(tooltips, TTM_SETMAXTIPWIDTH, 0, GetSystemMetrics(SM_CXSCREEN) / 2);
    }
    SetWindowSubclass(tabControl_, &MainWindow::TabControlSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));

    // Groessen der Reiter-Anzeigen relativ zur Schrift - skaliert so
    // automatisch mit der System-DPI.
    HDC dc = GetDC(tabControl_);
    HGDIOBJ oldFont = SelectObject(dc, uiFont_ ? uiFont_ : GetStockObject(DEFAULT_GUI_FONT));
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SIZE letterW{};
    GetTextExtentPoint32W(dc, L"W", 1, &letterW);
    SelectObject(dc, oldFont);
    ReleaseDC(tabControl_, dc);
    const int fontHeight = static_cast<int>(metrics.tmHeight);
    indicatorGapPx_ = static_cast<int>(letterW.cx);
    filterSymbolWidthPx_ = std::max(7, fontHeight * 2 / 3) | 1;  // ungerade: symmetrische Spitze.
    meterWidthPx_ = std::max(6, fontHeight / 2);
    const int spacerWidth = indicatorGapPx_ + filterSymbolWidthPx_ + indicatorGapPx_ / 3 + meterWidthPx_;

    indicatorSpacer_ = ImageList_Create(spacerWidth, 1, ILC_COLOR32, 1, 0);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = spacerWidth;
    info.bmiHeader.biHeight = 1;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP blank = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);  // nullinitialisiert.
    ImageList_Add(indicatorSpacer_, blank, nullptr);
    DeleteObject(blank);
    SendMessageW(tabControl_, TCM_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(indicatorSpacer_));
    // Etwas hoehere Reiter als Standard (Innenabstand 6/3), damit die fuenf
    // Balken der Aktivitaetsanzeige noch unterscheidbar sind.
    SendMessageW(tabControl_, TCM_SETPADDING, 0, MAKELPARAM(6, std::max(5, fontHeight / 3)));

    // Roll-Buttons (Phase 3), anfangs verborgen - LayoutChildren() zeigt sie
    // bei Ueberlauf. Breite relativ zur Schrift (skaliert mit der DPI).
    scrollButtonSizePx_ = fontHeight + 8;
    for (int i = 0; i < 3; ++i) {
        scrollButtons_[i] = CreateWindowExW(0, WC_BUTTONW, L"", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, hwnd_,
                                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kScrollButtonFirstId + i)),
                                            instance_, nullptr);
    }

    SetTimer(hwnd_, kIndicatorTimerId, kIndicatorRefreshMs, nullptr);
}

// Owner-Draw eines Reiters ([12] "Anzeige in Tabs"): linksbuendig der
// (gekuerzte) Dateiname, dann ein Abstand von der Breite eines "W", dann
// rechtsbuendig Filtersymbol und Aktivitaetsanzeige. Rahmen und Hintergrund
// des Reiters zeichnet das Tab-Control selbst.
void MainWindow::DrawTab(const DRAWITEMSTRUCT& item) {
    const int index = static_cast<int>(item.itemID);
    if (index < 0 || index >= static_cast<int>(tabs_.size())) {
        return;
    }
    FileTab& tab = *tabs_[index];
    const TabIndicators indicators = tab.Indicators(static_cast<std::int64_t>(GetTickCount64()));
    tab.SetDrawnIndicators(indicators);

    HDC dc = item.hDC;
    const bool active = (item.itemState & ODS_SELECTED) != 0;
    // Waagerecht etwas Abstand zum Reiterrand; senkrecht nur fuer die
    // Symbole - der Text braucht die volle Hoehe, sonst werden bei den
    // (niedrigeren) nicht ausgewaehlten Reitern die Unterlaengen abgeschnitten.
    RECT rect = item.rcItem;
    InflateRect(&rect, -GetSystemMetrics(SM_CXEDGE) * 2, 0);
    const int symbolPadding = GetSystemMetrics(SM_CYEDGE) + 1;

    RECT meter{rect.right - meterWidthPx_, rect.top + symbolPadding, rect.right, rect.bottom - symbolPadding};
    DrawActivityMeter(dc, meter, indicators.litBars);
    const int symbolRight = meter.left - indicatorGapPx_ / 3;
    RECT symbol{symbolRight - filterSymbolWidthPx_, meter.top, symbolRight, meter.bottom};
    RestoreTabBackground(dc, POINT{symbol.left - indicatorGapPx_ / 2, (symbol.top + symbol.bottom) / 2}, symbol);
    DrawFilterSymbol(dc, symbol, indicators.filter, indicators.litBars == ActivityMeter::kIdle);

    wchar_t text[512] = {};
    TCITEMW tcItem{};
    tcItem.mask = TCIF_TEXT;
    tcItem.pszText = text;
    tcItem.cchTextMax = ARRAYSIZE(text);
    SendMessageW(tabControl_, TCM_GETITEMW, index, reinterpret_cast<LPARAM>(&tcItem));
    RECT textRect{rect.left, rect.top, symbol.left - indicatorGapPx_, rect.bottom};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    HFONT font = active && uiBoldFont_ ? uiBoldFont_ : uiFont_;
    HGDIOBJ oldFont = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    DrawTextW(dc, text, -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, oldFont);

    if (active) {
        // Der aktive Reiter soll deutlich hervortreten: Akzentleiste oben in
        // der Systemhervorhebungsfarbe (zusaetzlich zur Fettschrift). Als
        // Letztes gezeichnet, weil RestoreTabBackground() den Symbolbereich
        // bis in ihre Hoehe hinein ueberdeckt. Direkt unter dem
        // Reiterrahmen: dessen obere Kante (SM_CYEDGE) zeichnet das Theme
        // erst nach dem Owner-Draw und wuerde die Leiste dort teilweise
        // ueberdecken.
        const int edge = GetSystemMetrics(SM_CYEDGE);
        const int top = item.rcItem.top + edge;
        const int accentHeight = edge + 1;
        const RECT accent{item.rcItem.left + edge, top, item.rcItem.right - edge, top + accentHeight};
        FillSolid(dc, accent, GetSysColor(COLOR_HIGHLIGHT));
    }
}

// Zeichnet die Reiter neu, deren Anzeige sich seit dem letzten Zeichnen
// geaendert hat (Timer, siehe kIndicatorRefreshMs) - z.B. das Grauwerden
// nach 10 s ohne Aenderung, das ohne eigenes Ereignis eintritt.
void MainWindow::RefreshTabIndicators() {
    const std::int64_t now = static_cast<std::int64_t>(GetTickCount64());
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        if (tabs_[i]->Indicators(now) != tabs_[i]->DrawnIndicators()) {
            RECT rect{};
            if (SendMessageW(tabControl_, TCM_GETITEMRECT, i, reinterpret_cast<LPARAM>(&rect))) {
                InvalidateRect(tabControl_, &rect, FALSE);
            }
        }
    }
}

// Layout ab GUI-Phase 3 (docs/Decisions.md #26): das Tab-Control umfasst nur
// noch die Reiterzeile; die Inhalte der Tabs liegen in voller Breite darunter.
// Passen nicht alle Reiter in die Zeile, wird das Tab-Control um die drei
// Roll-Buttons schmaler, und die Buttons erscheinen rechts daneben - so
// verdecken sie nie einen Reiter, und das Tab-Control beschneidet die Reiter
// selbst an seinem rechten Rand. Seine eigenen Pfeiltasten (Up-Down-Control)
// sind dauerhaft unterdrueckt (SuppressNativeUpDown()); gerollt wird ueber
// dieselbe Nachricht, die sie senden wuerden (ScrollTabsTo()).
void MainWindow::LayoutChildren() {
    if (!tabControl_) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    // Symbolleiste (Phase 4) ganz oben, darunter die Reiterzeile.
    const int toolbarHeight = toolbar_.Handle() ? toolbar_.Height() : 0;
    if (toolbar_.Handle()) {
        toolbar_.SetBounds(0, 0, client.right);
    }
    // Hoehe der Reiterzeile: wo die Anzeigeflaeche des Tab-Controls beginnen
    // wuerde.
    RECT probe = client;
    SendMessageW(tabControl_, TCM_ADJUSTRECT, FALSE, reinterpret_cast<LPARAM>(&probe));
    const int headerHeight = std::max(0, static_cast<int>(probe.top));

    // Erst in voller Breite, um festzustellen, ob alle Reiter Platz haben.
    SetWindowPos(tabControl_, nullptr, 0, toolbarHeight, client.right, headerHeight,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    const int count = static_cast<int>(tabs_.size());
    bool overflow = false;
    if (count > 0) {
        const RECT first = TabItemRect(0);
        const RECT last = TabItemRect(count - 1);
        overflow = last.right - first.left > client.right;
    }
    const int buttonsWidth = overflow ? 3 * scrollButtonSizePx_ : 0;
    if (overflow) {
        SetWindowPos(tabControl_, nullptr, 0, toolbarHeight,
                     std::max(0, static_cast<int>(client.right) - buttonsWidth), headerHeight,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    SuppressNativeUpDown();

    // Buttons so hoch wie ein (nicht ausgewaehlter) Reiter, buendig mit der
    // Reiterzeile.
    const int buttonHeight = count > 0 ? static_cast<int>(TabItemRect(count == 1 || activeIndex_ != 0 ? 0 : 1).bottom)
                                       : scrollButtonSizePx_;
    for (int i = 0; i < 3; ++i) {
        if (!scrollButtons_[i]) {
            continue;
        }
        SetWindowPos(scrollButtons_[i], nullptr, client.right - buttonsWidth + i * scrollButtonSizePx_,
                     toolbarHeight,
                     scrollButtonSizePx_, std::max(buttonHeight, 1),
                     SWP_NOZORDER | SWP_NOACTIVATE | (overflow ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }

    const RECT content = TabContentRect();
    for (const auto& tab : tabs_) {
        tab->SetBounds(content);
    }
    UpdateTabScrollButtons();
}

// Die Flaeche fuer die Inhalte der Tabs in Client-Koordinaten des
// Hauptfensters: alles unterhalb der Reiterzeile (= des Tab-Controls, das
// unter der Symbolleiste liegt).
RECT MainWindow::TabContentRect() const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    RECT header{};
    GetWindowRect(tabControl_, &header);
    MapWindowPoints(nullptr, hwnd_, reinterpret_cast<POINT*>(&header), 2);
    client.top = std::min(client.bottom, header.bottom);
    return client;
}

// --- Rollen der Reiterzeile ([12] GUI, Phase 3) -----------------------------

namespace {

// Ein ausgewaehlter Reiter ist ein paar Pixel groesser gezeichnet als die
// anderen (er ragt links/rechts ueber seinen Platz hinaus) - bei der Frage
// "liegt er im sichtbaren Bereich" wird das toleriert.
int SelectedTabOverhangPx() {
    return 2 * GetSystemMetrics(SM_CXEDGE);
}

}  // namespace

// Haelt das Up-Down-Control des Tab-Controls (seine eigenen Rollpfeile)
// dauerhaft verborgen - die Rolle uebernehmen die eigenen Buttons. Das
// Tab-Control legt es bei Bedarf neu an und zeigt es bei jeder Groessen-
// aenderung wieder; deshalb per Subclassing jedes Anzeigen verhindert.
LRESULT CALLBACK MainWindow::UpDownSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                                DWORD_PTR) {
    if (msg == WM_WINDOWPOSCHANGING) {
        auto* position = reinterpret_cast<WINDOWPOS*>(lParam);
        position->flags &= ~SWP_SHOWWINDOW;
        position->flags |= SWP_HIDEWINDOW;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void MainWindow::SuppressNativeUpDown() {
    HWND upDown = FindWindowExW(tabControl_, nullptr, UPDOWN_CLASSW, nullptr);
    if (upDown) {
        SetWindowSubclass(upDown, &MainWindow::UpDownSubclassProc, 1, 0);  // mehrfach aufrufbar.
        ShowWindow(upDown, SW_HIDE);
    }
}

// Rechteck eines Reiters in Client-Koordinaten des Tab-Controls - beim
// Rollen nach links herausgeschobene Reiter liegen bei negativem x.
RECT MainWindow::TabItemRect(int index) const {
    RECT rect{};
    SendMessageW(tabControl_, TCM_GETITEMRECT, index, reinterpret_cast<LPARAM>(&rect));
    return rect;
}

int MainWindow::FirstVisibleTab() const {
    const int count = static_cast<int>(tabs_.size());
    for (int i = 0; i < count; ++i) {
        if (TabItemRect(i).left >= -SelectedTabOverhangPx()) {
            return i;
        }
    }
    return 0;
}

// Rollt so, dass `firstIndex` der erste sichtbare Reiter ist - ueber genau
// die Nachricht, die das (verborgene) Up-Down-Control selbst senden wuerde.
// Der aktive Tab aendert sich dabei nicht ([12]).
//
// Begrenzt auf den kleinsten ersten Reiter, ab dem der letzte vollstaendig
// sichtbar ist: das Tab-Control selbst liesse bis zum letzten Reiter rollen
// und haette rechts dann eine leere Flaeche (gesehen beim Zentrieren des
// letzten Tabs).
void MainWindow::ScrollTabsTo(int firstIndex) {
    HWND upDown = FindWindowExW(tabControl_, nullptr, UPDOWN_CLASSW, nullptr);
    if (!upDown) {
        return;  // kein Ueberlauf - nichts zu rollen.
    }
    const int count = static_cast<int>(tabs_.size());
    RECT visible{};
    GetClientRect(tabControl_, &visible);
    const int lastRight = TabItemRect(count - 1).right;
    int maxFirst = count - 1;
    for (int i = 0; i < count; ++i) {
        if (lastRight - TabItemRect(i).left <= visible.right) {
            maxFirst = i;
            break;
        }
    }
    firstIndex = std::clamp(firstIndex, 0, maxFirst);
    SendMessageW(tabControl_, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, firstIndex),
                 reinterpret_cast<LPARAM>(upDown));
    InvalidateRect(tabControl_, nullptr, TRUE);
    UpdateTabScrollButtons();
}

void MainWindow::ScrollTabs(int delta) {
    ScrollTabsTo(FirstVisibleTab() + delta);
}

// Mittlerer Button ([12]): den aktiven Tab mittig in den sichtbaren Bereich
// rollen - soweit moeglich (am Ende der Zeile laesst das Tab-Control nicht
// weiter rollen, als der letzte Reiter es erlaubt).
void MainWindow::ScrollActiveTabToCenter() {
    if (activeIndex_ < 0) {
        return;
    }
    RECT visible{};
    GetClientRect(tabControl_, &visible);
    const RECT active = TabItemRect(activeIndex_);
    const int targetOffset = std::max(0, static_cast<int>((visible.right - (active.right - active.left)) / 2));
    int first = activeIndex_;
    while (first > 0 && active.left - TabItemRect(first - 1).left <= targetOffset) {
        --first;
    }
    ScrollTabsTo(first);
}

// Ausgrauen nach [12]: links/rechts, wenn dort keine herausgerollten Reiter
// liegen; Mitte, wenn der aktive Tab schon sichtbar ist.
void MainWindow::UpdateTabScrollButtons() {
    if (!scrollButtons_[0] || !IsWindowVisible(scrollButtons_[0])) {
        return;
    }
    const int count = static_cast<int>(tabs_.size());
    RECT visible{};
    GetClientRect(tabControl_, &visible);
    const int tolerance = SelectedTabOverhangPx();
    bool leftHidden = false;
    bool rightHidden = false;
    bool activeHidden = false;
    if (count > 0) {
        leftHidden = TabItemRect(0).left < -tolerance;
        rightHidden = TabItemRect(count - 1).right > visible.right + tolerance;
        if (activeIndex_ >= 0) {
            const RECT active = TabItemRect(activeIndex_);
            activeHidden = active.left < -tolerance || active.right > visible.right + tolerance;
        }
    }
    const bool enabled[3] = {leftHidden, activeHidden, rightHidden};
    for (int i = 0; i < 3; ++i) {
        // Nur bei einer Aenderung - EnableWindow() zeichnet den Button neu.
        if ((IsWindowEnabled(scrollButtons_[i]) != FALSE) != enabled[i]) {
            EnableWindow(scrollButtons_[i], enabled[i] ? TRUE : FALSE);
        }
    }
}

// Flache Buttons passend zur Reiterzeile; Symbole wie die Reiter-Symbole
// zeilen-/spaltenweise gezeichnet (pixelgenau). Ausgegraut: Symbol in
// COLOR_GRAYTEXT.
void MainWindow::DrawScrollButton(const DRAWITEMSTRUCT& item) {
    HDC dc = item.hDC;
    const RECT& rect = item.rcItem;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;

    FillSolid(dc, rect, GetSysColor(pressed ? COLOR_3DSHADOW : COLOR_BTNFACE));
    HBRUSH border = CreateSolidBrush(GetSysColor(COLOR_3DSHADOW));
    FrameRect(dc, &rect, border);
    DeleteObject(border);

    const COLORREF color = GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT);
    const int size = filterSymbolWidthPx_;  // ungerade.
    const int centerX = (rect.left + rect.right) / 2;
    const int centerY = (rect.top + rect.bottom) / 2;
    int which = 0;
    for (int i = 0; i < 3; ++i) {
        if (scrollButtons_[i] == item.hwndItem) {
            which = i;
        }
    }
    if (which == 1) {
        // Bullet Point.
        const int radius = std::max(2, size / 4);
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
    // Dreieck: `size` hoch, (size+1)/2 breit, Spitze nach links bzw. rechts.
    const int width = (size + 1) / 2;
    const int left = centerX - width / 2;
    for (int column = 0; column < width; ++column) {
        // Spalte vom Spitzenende her: 1, 3, 5, ... Pixel hoch.
        const int x = which == 0 ? left + column : left + width - 1 - column;
        FillSolid(dc, RECT{x, centerY - column, x + 1, centerY + column + 1}, color);
    }
}

void MainWindow::OnCommand(int id) {
    const int count = static_cast<int>(tabs_.size());
    switch (id) {
        case ID_FILE_OPEN:
            ShowOpenDialog();
            break;
        case ID_FILE_CLOSE:
        case ID_FILE_CLOSE_OTHERS:
        case ID_FILE_CLOSE_RIGHT:
        case ID_FILE_CLOSE_LEFT:
            ExecuteCloseCommand(id, activeIndex_);
            break;
        case ID_FILE_CLOSE_ALL:
            CloseTabs(0, count, -1);
            break;
        case ID_FILE_EXIT:
            SendMessageW(hwnd_, WM_CLOSE, 0, 0);
            break;
        case ID_HELP_ABOUT:
            ShowAboutDialog(instance_, hwnd_);
            break;
        case ID_TAB_NEXT:
        case ID_TAB_PREVIOUS:
            if (count > 1) {
                const int step = id == ID_TAB_NEXT ? 1 : count - 1;
                ActivateTab((activeIndex_ + step) % count);
            }
            break;
        default:
            if (id >= ID_FILE_RECENT_FIRST && id <= ID_FILE_RECENT_LAST) {
                const std::size_t index = static_cast<std::size_t>(id - ID_FILE_RECENT_FIRST);
                if (index < recentShown_.size()) {
                    // Kopie: OpenFile() aendert recentFiles_, und ein neues
                    // Aufklappen des Menues baut recentShown_ neu auf.
                    const std::wstring path = recentShown_[index];
                    OpenFile(path, kDefaultFollowTail);
                }
            }
            break;
    }
}

// Close / Close other / right / left bezogen auf den Tab `index` - aus dem
// Hauptmenue der aktive Tab, aus dem Kontextmenue der angeklickte
// ([12] Phase 2: "Die Close Funktionen entsprechen ihren Pendants aus dem
// Hauptmenue").
void MainWindow::ExecuteCloseCommand(int id, int index) {
    const int count = static_cast<int>(tabs_.size());
    if (index < 0 || index >= count) {
        return;
    }
    switch (id) {
        case ID_FILE_CLOSE:
            CloseTab(index);
            break;
        case ID_FILE_CLOSE_OTHERS:
            CloseTabs(0, count, index);
            break;
        case ID_FILE_CLOSE_RIGHT:
            CloseTabs(index + 1, count, -1);
            break;
        case ID_FILE_CLOSE_LEFT:
            CloseTabs(0, index, -1);
            break;
        default:
            break;
    }
}

// Kontextmenue eines Reiters ([12] GUI, Phase 2) - wirkt auf den
// angeklickten Tab, ohne ihn vorher zu aktivieren.
void MainWindow::ShowTabContextMenu(POINT clientPoint) {
    POINT screen = clientPoint;
    ClientToScreen(tabControl_, &screen);
    TCHITTESTINFO hit{};
    hit.pt = clientPoint;
    const int index = static_cast<int>(SendMessageW(tabControl_, TCM_HITTEST, 0, reinterpret_cast<LPARAM>(&hit)));
    if (index < 0 || index >= static_cast<int>(tabs_.size())) {
        return;
    }

    HMENU menuBar = LoadMenuW(instance_, MAKEINTRESOURCEW(IDR_TAB_CONTEXT_MENU));
    HMENU menu = GetSubMenu(menuBar, 0);
    const int count = static_cast<int>(tabs_.size());
    auto enable = [menu](UINT id, bool enabled) {
        EnableMenuItem(menu, id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
    };
    enable(ID_FILE_CLOSE_OTHERS, count > 1);
    enable(ID_FILE_CLOSE_RIGHT, index < count - 1);
    enable(ID_FILE_CLOSE_LEFT, index > 0);
    // [12]: "ist Windows Terminal nicht verfuegbar, dann erscheint der
    // Menuepunkt nicht" - bei jedem Oeffnen neu geprueft (billig), so wirkt
    // eine Installation waehrend der Laufzeit sofort.
    const std::wstring terminal = FindWindowsTerminal();
    if (terminal.empty()) {
        DeleteMenu(menu, ID_TAB_OPEN_TERMINAL, MF_BYCOMMAND);
    }

    const int command = static_cast<int>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr));
    DestroyMenu(menuBar);
    if (command == 0 || index >= static_cast<int>(tabs_.size())) {
        return;
    }

    // Kopie: die Close-Befehle zerstoeren den Tab.
    const std::wstring path = tabs_[index]->Path();
    bool ok = true;
    switch (command) {
        case ID_FILE_CLOSE:
        case ID_FILE_CLOSE_OTHERS:
        case ID_FILE_CLOSE_RIGHT:
        case ID_FILE_CLOSE_LEFT:
            ExecuteCloseCommand(command, index);
            break;
        case ID_TAB_COPY_NAME:
            ok = CopyTextToClipboard(hwnd_, FileNameOf(path));
            break;
        case ID_TAB_COPY_FOLDER:
            ok = CopyTextToClipboard(hwnd_, FolderOf(path));
            break;
        case ID_TAB_COPY_PATH:
            ok = CopyTextToClipboard(hwnd_, path);
            break;
        case ID_TAB_OPEN_LOCATION:
            ok = OpenFileLocation(path);
            break;
        case ID_TAB_OPEN_CONSOLE:
            ok = OpenConsole(FolderOf(path));
            break;
        case ID_TAB_OPEN_TERMINAL:
            ok = OpenTerminal(terminal, FolderOf(path));
            break;
        default:
            break;
    }
    if (!ok) {
        MessageBoxW(hwnd_, FormatStr(IDS_ERROR_TAB_ACTION, path).c_str(), LoadStr(IDS_APP_NAME).c_str(),
                    MB_OK | MB_ICONERROR);
    }
}

// Graut Menuepunkte aus, die gerade nichts bewirken wuerden, und baut das
// Untermenue "Open Recent Files" neu auf.
//
// Nur fuer das File-Menue: auch das Kontextmenue der Reiter enthaelt die
// Close-Befehle und loest (ueber TrackPopupMenu mit diesem Fenster als
// Besitzer) WM_INITMENUPOPUP aus - dort beziehen sie sich aber auf den
// angeklickten, nicht den aktiven Tab (ShowTabContextMenu()).
void MainWindow::OnInitMenuPopup(HMENU menu) {
    const HMENU fileMenu = GetSubMenu(GetMenu(hwnd_), 0);
    if (menu != fileMenu) {
        return;
    }
    RebuildRecentFilesMenu(fileMenu);
    const int count = static_cast<int>(tabs_.size());
    auto enable = [menu](UINT id, bool enabled) {
        EnableMenuItem(menu, id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
    };
    enable(ID_FILE_CLOSE, activeIndex_ >= 0);
    enable(ID_FILE_CLOSE_OTHERS, count > 1);
    enable(ID_FILE_CLOSE_RIGHT, activeIndex_ >= 0 && activeIndex_ < count - 1);
    enable(ID_FILE_CLOSE_LEFT, activeIndex_ > 0);
    enable(ID_FILE_CLOSE_ALL, count > 0);
}

// [12] "Open Recent Files": zuletzt geoeffnete Datei zuerst, nur noch
// existierende Dateien, in einem Tab offene mit Haken, die ersten zehn mit
// 0..9 als Kuerzel, lange Pfade gekuerzt. Ohne anzuzeigende Eintraege wird
// der Menuepunkt selbst ausgegraut.
//
// Laeuft beim Aufklappen des File-Menues (nicht erst des Untermenues), weil
// nur dann noch entschieden werden kann, ob "Open Recent Files" ausgegraut
// sein muss.
void MainWindow::RebuildRecentFilesMenu(HMENU fileMenu) {
    // Frisch aus der Registry: eine parallel laufende AVTail-Instanz kann
    // die Liste inzwischen ergaenzt haben.
    recentFiles_.Assign(LoadRecentFiles());
    recentShown_.clear();
    for (const std::wstring& path : recentFiles_.Items()) {
        if (IsRecentFileAvailable(path)) {
            recentShown_.push_back(path);
        }
    }

    constexpr int kRecentMenuPosition = 1;  // siehe IDR_MAINMENU in AVTail.rc.
    const HMENU recentMenu = GetSubMenu(fileMenu, kRecentMenuPosition);
    while (GetMenuItemCount(recentMenu) > 0) {
        DeleteMenu(recentMenu, 0, MF_BYPOSITION);
    }
    for (std::size_t i = 0; i < recentShown_.size(); ++i) {
        // "&0  C:\...\app.log" - die Ziffer als Kuerzel (auch ueber den
        // Ziffernblock, da der dieselben Zeichen liefert); ab dem elften
        // Eintrag ohne Nummer, aber buendig eingerueckt.
        std::wstring text = i < kRecentNumberedEntries ? L"&" + std::to_wstring(i) + L"  " : L"     ";
        text += EscapeMenuText(AbbreviatePath(recentShown_[i], kRecentPathMaxChars));
        const UINT flags = MF_STRING | (FindTab(recentShown_[i]) >= 0 ? MF_CHECKED : MF_UNCHECKED);
        AppendMenuW(recentMenu, flags, ID_FILE_RECENT_FIRST + i, text.c_str());
    }
    if (recentShown_.empty()) {
        // Ein Popup darf nicht leer sein - Platzhalter wie in AVTail.rc.
        AppendMenuW(recentMenu, MF_STRING | MF_GRAYED, ID_FILE_RECENT_NONE, LoadStr(IDS_RECENT_EMPTY).c_str());
    }
    EnableMenuItem(fileMenu, kRecentMenuPosition,
                   MF_BYPOSITION | (recentShown_.empty() ? MF_GRAYED : MF_ENABLED));
}

void MainWindow::AddToRecentFiles(const std::wstring& path) {
    recentFiles_.Assign(LoadRecentFiles());
    recentFiles_.Add(path);
    SaveRecentFiles(recentFiles_.Items());
}

void MainWindow::ShowOpenDialog() {
    const std::optional<OpenFileDialogResult> result = ShowOpenFileDialog(hwnd_, kDefaultFollowTail);
    if (!result) {
        return;
    }
    for (const std::wstring& path : result->paths) {
        OpenFile(path, result->followTail);
    }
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
    // TCM_SETCURSEL rollt einen nicht sichtbaren Reiter selbst in die Zeile.
    UpdateTabScrollButtons();
    UpdateWindowTitle();
    UpdateToolbar();
}

void MainWindow::CloseTab(int index) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) {
        return;
    }
    CloseTabs(index, index + 1, -1);
}

void MainWindow::CloseTabs(int first, int last, int keep) {
    first = std::max(first, 0);
    last = std::min(last, static_cast<int>(tabs_.size()));
    if (first >= last) {
        return;
    }
    // Rueckwaerts, damit die Indizes der noch zu schliessenden Tabs gueltig
    // bleiben. `next` verfolgt, wo der aktive Tab bzw. - wenn er selbst
    // geschlossen wird - sein rechter Nachbar landet ([12]: "Der Tab rechts
    // davon wird zum aktuellen Tab. Ist kein rechter Tab vorhanden, dann der
    // Tab links.").
    int next = activeIndex_;
    for (int i = last - 1; i >= first; --i) {
        if (i == keep) {
            continue;
        }
        tabs_.erase(tabs_.begin() + i);  // FileTab's destructor stops and destroys everything.
        SendMessageW(tabControl_, TCM_DELETEITEM, i, 0);
        if (i < next) {
            --next;
        }
    }
    activeIndex_ = -1;
    RenumberViews();
    // Die Reiterzeile verschwindet ggf. ganz, oder alle Reiter passen wieder
    // hinein (dann keine Roll-Buttons mehr).
    LayoutChildren();
    if (tabs_.empty()) {
        UpdateWindowTitle();
        UpdateToolbar();
        return;
    }
    // Wurde der aktive Tab geschlossen, steht `next` jetzt auf seinem
    // rechten Nachbarn (bzw. hinter dem Ende, wenn es keinen gab).
    ActivateTab(std::min(next, static_cast<int>(tabs_.size()) - 1));
}

int MainWindow::FindTab(const std::wstring& path) const {
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        if (SamePath(tabs_[i]->Path(), path)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// Mehrere Ansichten derselben Datei werden auf dem Reiter durchnummeriert
// ("MyFile.txt (1)", "MyFile.txt (2)"). Vergebene Nummern bleiben stabil;
// neue Ansichten bekommen die naechste freie Nummer hinter der hoechsten.
// Bleibt nur eine Ansicht uebrig, verliert sie ihre Nummer wieder.
void MainWindow::RenumberViews() {
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        std::vector<FileTab*> group;
        for (std::size_t j = 0; j < tabs_.size(); ++j) {
            if (SamePath(tabs_[i]->Path(), tabs_[j]->Path())) {
                group.push_back(tabs_[j].get());
            }
        }
        if (group.size() == 1) {
            tabs_[i]->SetViewNumber(0);
        } else if (tabs_[i]->ViewNumber() == 0) {
            int highest = 0;
            for (const FileTab* tab : group) {
                highest = std::max(highest, tab->ViewNumber());
            }
            tabs_[i]->SetViewNumber(highest + 1);
        }
    }
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        UpdateTabLabel(static_cast<int>(i));
    }
}

void MainWindow::UpdateTabLabel(int index) {
    const FileTab& tab = *tabs_[index];
    std::wstring label = AbbreviateFileName(FileNameOf(tab.Path()), kTabNameMaxChars);
    if (tab.ViewNumber() > 0) {
        label += L" (" + std::to_wstring(tab.ViewNumber()) + L")";
    }
    TCITEMW item{};
    item.mask = TCIF_TEXT | TCIF_IMAGE;
    item.pszText = label.data();
    item.iImage = 0;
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
        UpdateToolbar();
    }
}

// --- Symbolleiste ([12] GUI, Phase 4) ---------------------------------------

// Gibt der Symbolleiste den Stand des aktiven Tabs.
void MainWindow::UpdateToolbar() {
    if (!toolbar_.Handle()) {
        return;
    }
    MainToolbar::State state;
    if (FileTab* tab = ActiveTab()) {
        state.hasTab = true;
        state.following = tab->IsFollowing();
        state.filterVisible = tab->IsFilterViewVisible();
        state.encoding = tab->CurrentEncodingChoice();
        state.effectiveEncoding = tab->EffectiveEncodingName();
        state.fontFace = tab->FontFace().empty() ? TextViewBase::DefaultFontFace() : tab->FontFace();
        state.fontSize = tab->FontPointSize();
        state.canFontBigger = state.fontSize < MainToolbar::kMaxFontSize;
        state.canFontSmaller = state.fontSize > MainToolbar::kMinFontSize;
        const int spacing = tab->ExtraLineSpacingPx();
        state.canSpacingBigger = spacing < tab->FontLineHeightPx();
        state.canSpacingSmaller = spacing > 0;
        state.pathText = tab->Path() + L" (" + FormatFileSize(tab->FileSize()) + L")";
    }
    toolbar_.Update(state);
}

// Schrift setzen und dabei den zusaetzlichen Zeilenabstand auf die neue
// Obergrenze klemmen ([12]: hoechstens eine Zeilenhoehe der gewaehlten
// Schrift und Groesse).
void MainWindow::ApplyFont(FileTab& tab, const std::wstring& face, int pointSize, int spacing) {
    pointSize = std::clamp(pointSize, MainToolbar::kMinFontSize, MainToolbar::kMaxFontSize);
    tab.SetFont(face, pointSize, std::max(0, spacing));
    const int maxSpacing = tab.FontLineHeightPx();
    if (tab.ExtraLineSpacingPx() > maxSpacing) {
        tab.SetFont(face, pointSize, maxSpacing);
    }
}

void MainWindow::OnToolbarEvent(const MainToolbar::Event& event) {
    using Kind = MainToolbar::Event::Kind;
    if (event.kind == Kind::Open) {
        ShowOpenDialog();
        return;
    }
    FileTab* tab = ActiveTab();
    if (!tab) {
        return;
    }
    const std::wstring face = tab->FontFace();
    const int size = tab->FontPointSize();
    const int spacing = tab->ExtraLineSpacingPx();
    // Nach Buttons/Checkbox geht der Tastaturfokus zurueck an die Ansicht;
    // nach Combobox-Eingaben nicht - die kommen auch beim Verlassen der
    // Combobox, und dann hat der Benutzer den Fokus schon woanders hin gesetzt.
    bool refocus = true;
    switch (event.kind) {
        case Kind::Close:
            CloseTab(activeIndex_);
            return;
        case Kind::Follow:
            tab->SetFollowing(event.flag);
            break;
        case Kind::Filter:
            tab->SetFilterViewVisible(event.flag);
            break;
        case Kind::Highlighting:
            // Der Dialog folgt in einer spaeteren Phase ([12]).
            MessageBoxW(hwnd_, LoadStr(IDS_HIGHLIGHTING_LATER).c_str(), LoadStr(IDS_APP_NAME).c_str(),
                        MB_OK | MB_ICONINFORMATION);
            break;
        case Kind::Encoding:
            tab->SetEncodingChoice(event.encoding);
            refocus = false;
            break;
        case Kind::FontFace:
            // Die Standardschrift wird als "Standard" (leer) gemerkt.
            ApplyFont(*tab, event.text == TextViewBase::DefaultFontFace() ? std::wstring() : event.text, size,
                      spacing);
            refocus = false;
            break;
        case Kind::FontSize:
            ApplyFont(*tab, face, event.value, spacing);
            refocus = false;
            break;
        case Kind::FontBigger:
            ApplyFont(*tab, face, size + 1, spacing);
            break;
        case Kind::FontSmaller:
            ApplyFont(*tab, face, size - 1, spacing);
            break;
        case Kind::SpacingBigger:
            ApplyFont(*tab, face, size, std::min(spacing + 1, tab->FontLineHeightPx()));
            break;
        case Kind::SpacingSmaller:
            ApplyFont(*tab, face, size, spacing - 1);
            break;
        case Kind::Reset:
            // [12]: Kodierung, Schrift, Groesse und Zeilenabstand auf die
            // Standardvorgaben.
            ApplyFont(*tab, std::wstring(), TextViewBase::kDefaultFontPointSize, 0);
            if (tab->CurrentEncodingChoice().kind != EncodingChoice::Kind::Auto) {
                tab->SetEncodingChoice(EncodingChoice{});
            }
            break;
        case Kind::Open:
            break;
    }
    UpdateToolbar();
    if (refocus) {
        tab->Focus();
    }
}

}  // namespace avtail
