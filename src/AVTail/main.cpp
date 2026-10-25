#include <windows.h>

#include <shellapi.h>

#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>

#include <cwchar>
#include <memory>
#include <string>
#include <vector>

#include "FileTab.h"
#include "Highlighting.h"
#include "SmokeTests.h"
#include "resource.h"

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailMainWindow";

// Text-Highlighting ([10] AVTail - Text Highlighting.md, docs/Decisions.md -
// neuer Abschnitt): eine fest verdrahtete Beispiel-Regelliste, die einmal
// alle Aspekte der Spezifikation zeigt (G-Regel, F-Regeln vor/nach ihr mit
// und ohne HighlightAlways, ganzes Wort, Invertierung). Die zentrale Pool-/
// Verweislisten-Verwaltung (global vs. dateispezifisch) sowie jede
// Persistenz/GUI dafuer sind bewusst noch nicht Teil dieser Anwendung -
// siehe docs/ToDo.md. Erst hier (nicht in TextViewControl) entsteht das
// Wissen "was ist eine Regel" - die Ansichten bekommen nur schon fertig
// berechnete StyledSegments. Von allen Tabs gemeinsam genutzt (nur auf dem
// UI-Thread, siehe FileTab::Open()).
std::shared_ptr<avtail::CompiledHighlightRules> g_highlightRules;

std::vector<avtail::HighlightRule> BuildExampleHighlightRules() {
    std::vector<avtail::HighlightRule> rules;

    // Hoechste Prioritaet, F-Regel VOR der untenstehenden G-Regel -> wird in
    // jedem Fall zusaetzlich zu deren Zeilen-Highlighting angewendet.
    avtail::HighlightRule errorWord;
    errorWord.scope = avtail::RuleScope::Matches;
    errorWord.mode = avtail::SearchMode::PlainText;
    errorWord.pattern = L"ERROR";
    errorWord.caseInsensitive = true;
    errorWord.wholeWord = true;
    errorWord.style.foreground = RGB(255, 255, 255);
    errorWord.style.background = RGB(192, 0, 0);
    errorWord.style.decoration = avtail::Decoration::Bold;
    rules.push_back(errorWord);

    // G-Regel: eine Zeile, die "WARN" enthaelt, wird komplett eingefaerbt.
    avtail::HighlightRule warnLine;
    warnLine.scope = avtail::RuleScope::WholeLine;
    warnLine.mode = avtail::SearchMode::PlainText;
    warnLine.pattern = L"WARN";
    warnLine.caseInsensitive = true;
    warnLine.style.background = RGB(255, 244, 200);
    rules.push_back(warnLine);

    // F-Regel NACH der G-Regel, ohne HighlightAlways -> wird auf einer
    // WARN-Zeile ignoriert, greift aber ganz normal auf jeder anderen Zeile.
    avtail::HighlightRule timestamp;
    timestamp.scope = avtail::RuleScope::Matches;
    timestamp.mode = avtail::SearchMode::Regex;
    timestamp.pattern = LR"(^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})";
    timestamp.style.foreground = RGB(0, 0, 160);
    rules.push_back(timestamp);

    // F-Regel NACH der G-Regel, MIT HighlightAlways -> greift zusaetzlich
    // auch auf einer bereits per G-Regel eingefaerbten Zeile.
    avtail::HighlightRule tag;
    tag.scope = avtail::RuleScope::Matches;
    tag.mode = avtail::SearchMode::PlainText;
    tag.pattern = L"#";
    tag.highlightAlways = true;
    tag.invert = false;
    tag.style.decoration = avtail::Decoration::Underline;
    rules.push_back(tag);

    // Niedrigste Prioritaet, invertiert ([10], "Fund invertieren"): auf
    // jeder Zeile ohne gewinnende G-Regel wird alles AUSSER Ziffernfolgen
    // gedimmt dargestellt.
    avtail::HighlightRule invertDigits;
    invertDigits.scope = avtail::RuleScope::Matches;
    invertDigits.mode = avtail::SearchMode::Regex;
    invertDigits.pattern = LR"(\d+)";
    invertDigits.invert = true;
    invertDigits.style.foreground = RGB(140, 140, 140);
    rules.push_back(invertDigits);

    // Zusaetzliche Prioritaet ueber allen anderen: zeigt variable
    // Zeilenhoehe (docs/Decisions.md - Text-Highlighting-Abschnitt, Nachtrag
    // "variable Zeilenhoehe") - eine Zeile mit "BIG" bekommt eine deutlich
    // groessere Schrift, was die ganze Zeile (nicht nur das Wort) hoeher
    // macht als ihre Nachbarn, bei gemeinsamer Grundlinie.
    avtail::HighlightRule bigWord;
    bigWord.scope = avtail::RuleScope::Matches;
    bigWord.mode = avtail::SearchMode::PlainText;
    bigWord.pattern = L"BIG";
    bigWord.style.foreground = RGB(160, 0, 160);
    bigWord.style.fontSize = avtail::FontSizeSpec{avtail::FontSizeSpec::Kind::RelativeSteps, 0.0f, 3};
    bigWord.style.decoration = avtail::Decoration::Bold;
    rules.insert(rules.begin(), bigWord);

    return rules;
}

// Only the first command-line argument is used - a target file path.
// CommandLineToArgvW (rather than wWinMain's own pCmdLine) is used so a path
// containing spaces, passed quoted, is split correctly.
std::wstring GetTargetPathFromCommandLine() {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return {};
    }
    std::wstring path = argc > 1 ? argv[1] : std::wstring();
    LocalFree(argv);
    return path;
}

// DPI_AWARENESS_CONTEXT and its PerMonitorV2 value only exist in the Windows
// SDK headers when _WIN32_WINNT targets Windows 10 1607+; the x86 build
// targets Windows 7 (see docs/Decisions.md #7) and would fail to compile
// against them. Declared by hand with plain HANDLE so the same source
// compiles for both targets, and resolved via GetProcAddress at runtime so a
// missing export (Windows 7 has no such function at all) never breaks
// loading there.
using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(HANDLE);
const HANDLE kPerMonitorAwareV2 = reinterpret_cast<HANDLE>(-4);

// Redundant with resources/app.manifest's dpiAwareness declaration - kept as
// a runtime fallback because the manifest's effect could not be conclusively
// verified in this environment. Harmless if the manifest already worked; a
// no-op on Windows 7, which never has this export.
void EnablePerMonitorV2DpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) {
        return;
    }
    auto setDpiAwareness = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
        GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (setDpiAwareness) {
        setDpiAwareness(kPerMonitorAwareV2);
    }
}

// Smoke test: prove PCRE2::16BIT is correctly linked before any real feature
// work. 16-bit, not 8-bit (docs/Decisions.md #2) - Highlighting.cpp matches
// directly on already UTF-16-decoded line text, not on raw UTF-8 bytes.
void CheckPcre2Linkage() {
    int errorCode = 0;
    PCRE2_SIZE errorOffset = 0;
    pcre2_code* re = pcre2_compile(
        reinterpret_cast<PCRE2_SPTR>(L"(?<=foo)bar"), PCRE2_ZERO_TERMINATED,
        PCRE2_UTF, &errorCode, &errorOffset, nullptr);

    const wchar_t* result = re ? L"AVTail: PCRE2 (16BIT) smoke test OK\n"
                               : L"AVTail: PCRE2 (16BIT) smoke test FAILED\n";
    OutputDebugStringW(result);

    if (re) {
        pcre2_code_free(re);
    }
}

// Smoke test: prove the sliding-window memory-mapped file access
// (docs/Decisions.md #6) and its long-path helper (docs/Decisions.md #8)
// behave correctly, including the >4GiB-offset case. Only logs - never
// blocks or fails startup, same as CheckPcre2Linkage() above.
void CheckFileWindowSmokeTest() {
    std::vector<std::wstring> log;
    const bool longPathOk = avtail::RunLongPathSmokeTest(log);
    const bool fileWindowOk = avtail::RunFileWindowSmokeTest(log);
    const bool fileWindowRefreshOk = avtail::RunFileWindowRefreshSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(longPathOk && fileWindowOk && fileWindowRefreshOk
                            ? L"AVTail: FileWindow smoke test OK\n"
                            : L"AVTail: FileWindow smoke test FAILED\n");
}

// Smoke test for the background file-watch handler (docs/Decisions.md).
// Only logs - the handler is not activated here; that is left to whatever
// future code actually needs to watch a file (GUI/Manager layer).
void CheckFileWatchHandlerSmokeTest() {
    std::vector<std::wstring> log;
    const bool fileWatchHandlerOk = avtail::RunFileWatchHandlerSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(fileWatchHandlerOk ? L"AVTail: FileWatchHandler smoke test OK\n"
                                           : L"AVTail: FileWatchHandler smoke test FAILED\n");
}

// Smoke test for the text-decoding/line-management layer above
// FileWatchHandler (docs/Decisions.md #12). Only logs - like
// FileWatchHandler itself, nothing in the real application activates
// FileViewManager yet; that is left to the GUI/Management layer that will
// actually consume it.
void CheckTextDecoderSmokeTest() {
    std::vector<std::wstring> log;
    const bool textDecoderOk = avtail::RunTextDecoderSmokeTest(log);
    const bool fileViewManagerOk = avtail::RunFileViewManagerSmokeTest(log);
    const bool truncateRewriteRaceOk = avtail::RunTruncateRewriteRaceSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(textDecoderOk && fileViewManagerOk && truncateRewriteRaceOk
                           ? L"AVTail: TextDecoder/FileViewManager smoke test OK\n"
                           : L"AVTail: TextDecoder/FileViewManager smoke test FAILED\n");
}

// Smoke test for ManualWindowPlanner (docs/Decisions.md #15) - the pure-
// logic half of TextViewControl's manual/display-window reload policy. Only
// logs, same as every other check here.
void CheckManualWindowPlannerSmokeTest() {
    std::vector<std::wstring> log;
    const bool manualWindowPlannerOk = avtail::RunManualWindowPlannerSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(manualWindowPlannerOk ? L"AVTail: ManualWindowPlanner smoke test OK\n"
                                              : L"AVTail: ManualWindowPlanner smoke test FAILED\n");
}

// Smoke test for the Text-Highlighting engine (docs/Decisions.md - neuer
// Abschnitt, [10] AVTail - Text Highlighting.md). Only logs, same pattern as
// every other check here.
void CheckHighlightingSmokeTest() {
    std::vector<std::wstring> log;
    const bool highlightingOk = avtail::RunHighlightingSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(highlightingOk ? L"AVTail: Highlighting smoke test OK\n"
                                       : L"AVTail: Highlighting smoke test FAILED\n");
}

// Smoke test for the diagnostic-logging module (docs/Decisions.md). Only
// logs - the module itself is not activated here; that is left to the
// later config/CLI-driven activation step.
void CheckLoggingSmokeTest() {
    std::vector<std::wstring> log;
    const bool loggingOk = avtail::RunLoggingSmokeTest(log);

    for (const std::wstring& line : log) {
        OutputDebugStringW((line + L"\n").c_str());
    }
    OutputDebugStringW(loggingOk ? L"AVTail: Logging smoke test OK\n"
                                  : L"AVTail: Logging smoke test FAILED\n");
}

// Bis zur Tab-Leiste (naechster Schritt) genau ein Tab, der die ganze
// Client-Flaeche fuellt.
std::unique_ptr<avtail::FileTab> g_tab;

// Filterstatus im Fenstertitel - es gibt (noch) keine Statusleiste.
void UpdateWindowTitle(HWND hwnd) {
    if (!g_tab) {
        SetWindowTextW(hwnd, L"AVTail");
        return;
    }
    const avtail::FilterStatus status = g_tab->CurrentFilterStatus();
    if (status.currentFile == avtail::FilterPhaseState::Inactive &&
        status.tail == avtail::FilterPhaseState::Inactive) {
        SetWindowTextW(hwnd, L"AVTail");
        return;
    }
    wchar_t buffer[256];
    swprintf_s(buffer, L"AVTail \u2013 Filter: CF %ls %.0f%% | T %ls | %zu Treffer%ls%ls",
               avtail::FilterPhaseName(status.currentFile), status.currentFilePercent,
               avtail::FilterPhaseName(status.tail), status.hitCount,
               status.evictedAtStart ? L" | Anfang verdraengt" : L"",
               status.missingAtEnd ? L" | Ende unvollstaendig" : L"");
    SetWindowTextW(hwnd, buffer);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            if (g_tab) {
                RECT client{};
                GetClientRect(hwnd, &client);
                g_tab->SetBounds(client);
            }
            return 0;
        case WM_SETFOCUS:
            // The main frame window itself never displays anything and has
            // no use for keyboard input - without this, it receives focus
            // (e.g. right after ShowWindow(), on alt-tab back into the app or
            // a click on its title bar) and silently swallows every
            // keystroke. Hand it on to the active tab's main view.
            if (g_tab) {
                g_tab->Focus();
            }
            return 0;
        case WM_DESTROY:
            g_tab.reset();  // joins the tab's background threads (FileTab::Close()).
            g_highlightRules.reset();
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
            // This only repositions the window frame. Rescaling the actual
            // text rendering (fonts, line/column metrics) is still open -
            // see docs/Decisions.md #7.
            const RECT* suggestedRect = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd, nullptr,
                         suggestedRect->left, suggestedRect->top,
                         suggestedRect->right - suggestedRect->left,
                         suggestedRect->bottom - suggestedRect->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    EnablePerMonitorV2DpiAwareness();
    CheckPcre2Linkage();
    CheckFileWindowSmokeTest();
    CheckFileWatchHandlerSmokeTest();
    CheckTextDecoderSmokeTest();
    CheckManualWindowPlannerSmokeTest();
    CheckHighlightingSmokeTest();
    CheckLoggingSmokeTest();

    const std::wstring targetPath = GetTargetPathFromCommandLine();
    if (targetPath.empty()) {
        MessageBoxW(nullptr, L"Verwendung: AVTail.exe <Dateipfad>", L"AVTail", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kWindowClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    // Explicit sizes instead of LoadIcon(): LoadIcon() always picks the
    // SM_CXICON frame and lets Windows downscale it for the title bar, which
    // looks blurry next to the dedicated small frame in AVTail.ico.
    wc.hIcon = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, kWindowClassName, L"AVTail",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700,
        nullptr, nullptr, hInstance, nullptr);

    if (!hwnd) {
        return 0;
    }

    // Text-Highlighting: muss vor dem ersten LineChangeEvent stehen, da die
    // Ansichten ab dann jederzeit darauf zugreifen.
    g_highlightRules =
        std::make_shared<avtail::CompiledHighlightRules>(BuildExampleHighlightRules(), avtail::WordBoundaryConfig{});

    g_tab = std::make_unique<avtail::FileTab>(targetPath, g_highlightRules);
    g_tab->SetChangeCallback([hwnd](avtail::FileTab&) { UpdateWindowTitle(hwnd); });
    if (!g_tab->Open(hwnd, hInstance)) {
        g_tab.reset();
        MessageBoxW(hwnd, (L"Datei konnte nicht geoeffnet werden:\n" + targetPath).c_str(), L"AVTail",
                    MB_OK | MB_ICONERROR);
        DestroyWindow(hwnd);
        return 0;
    }
    RECT client{};
    GetClientRect(hwnd, &client);
    g_tab->SetBounds(client);
    g_tab->Show(true);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessage(&msg, nullptr, 0, 0)) {
        // F5..F9 im Nachrichtenloop abgefangen, weil der Fokus immer in
        // einer der Ansichten liegt - eine Menue-/Accelerator-Infrastruktur
        // gibt es noch nicht.
        if (msg.message == WM_KEYDOWN && g_tab && g_tab->HandleFilterHotkey(msg.wParam)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return static_cast<int>(msg.wParam);
}
