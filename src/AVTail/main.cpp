#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <memory>
#include <string>
#include <vector>

#include "Highlighting.h"
#include "MainWindow.h"

namespace {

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

// Every command-line argument is a file to open, one tab each ([12] GUI,
// Phase 1 - Rueckfrage 6). CommandLineToArgvW (rather than wWinMain's own
// pCmdLine) so a path containing spaces, passed quoted, is split correctly.
std::vector<std::wstring> GetPathsFromCommandLine() {
    std::vector<std::wstring> paths;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return paths;
    }
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != L'\0') {
            paths.emplace_back(argv[i]);
        }
    }
    LocalFree(argv);
    return paths;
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

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    EnablePerMonitorV2DpiAwareness();

    // Fuer den Oeffnen-Dialog (IFileOpenDialog, OpenFileDialog.cpp) - ein
    // Shell-Dialog verlangt ein Single-Threaded Apartment.
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    int exitCode = 0;
    {
        // Text-Highlighting: muss vor dem ersten LineChangeEvent stehen, da
        // die Ansichten ab dann jederzeit darauf zugreifen.
        avtail::MainWindow mainWindow(std::make_shared<avtail::CompiledHighlightRules>(
            BuildExampleHighlightRules(), avtail::WordBoundaryConfig{}));
        if (mainWindow.Create(hInstance, nCmdShow)) {
            for (const std::wstring& path : GetPathsFromCommandLine()) {
                mainWindow.OpenFile(path, /*followTail=*/true);
            }

            MSG msg{};
            while (GetMessageW(&msg, nullptr, 0, 0)) {
                if (mainWindow.PreTranslateMessage(msg)) {
                    continue;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            exitCode = static_cast<int>(msg.wParam);
        }
    }

    if (SUCCEEDED(comResult)) {
        CoUninitialize();
    }
    return exitCode;
}
