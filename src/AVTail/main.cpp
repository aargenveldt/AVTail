#include <windows.h>

#include <shellapi.h>

#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "FileViewManager.h"
#include "FilterLineReader.h"
#include "FilterResultView.h"
#include "Highlighting.h"
#include "LineFilterEngine.h"
#include "SmokeTests.h"
#include "TextViewControl.h"
#include "resource.h"

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailMainWindow";

// Real file connection (docs/Decisions.md #13 "Noch offen" ->
// "Anbindung an FileWatchHandler/FileViewManager"). FileViewManager's
// line-change callback fires on its own background thread (see its class
// comment / FileWatchHandler's, section 11); TextViewControl is not
// thread-safe, so the callback only ever heap-allocates a copy of the event
// and PostMessage()s it over - all actual decoding and TextViewControl
// access happens back on the UI thread in WindowProc.
std::unique_ptr<avtail::TextViewControl> g_textView;
std::unique_ptr<avtail::FileViewManager> g_fileViewManager;
constexpr UINT kLineChangeMessage = WM_APP + 1;
// Zeilen-Filterung (docs/Decisions.md #23): "die Ergebnisliste hat sich
// geaendert" - vom Worker-Thread der LineFilterEngine gepostet, siehe
// g_filterMessagePosted.
constexpr UINT kFilterChangeMessage = WM_APP + 2;

// Text-Highlighting ([10] AVTail - Text Highlighting.md, docs/Decisions.md -
// neuer Abschnitt): eine fest verdrahtete Beispiel-Regelliste, die einmal
// alle Aspekte der Spezifikation zeigt (G-Regel, F-Regeln vor/nach ihr mit
// und ohne HighlightAlways, ganzes Wort, Invertierung). Die zentrale Pool-/
// Verweislisten-Verwaltung (global vs. dateispezifisch) sowie jede
// Persistenz/GUI dafuer sind bewusst noch nicht Teil dieser Anwendung -
// siehe docs/ToDo.md. Erst hier (nicht in TextViewControl) entsteht das
// Wissen "was ist eine Regel" - TextViewControl selbst bekommt nur schon
// fertig berechnete StyledSegments, siehe DecodeDisplayLines() unten.
std::unique_ptr<avtail::CompiledHighlightRules> g_highlightRules;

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

// The manual/display-window request TextViewControl's
// ManualWindowRequestCallback most recently handed to
// FileViewManager::RequestDisplayWindow() - tracked here (not just inside
// TextViewControl's own ManualWindowPlanner) so CheckManualWindowCompletion()
// can recognize, purely by comparing byte ranges, when FileViewManager's
// display snapshot has caught up with THIS specific request (see
// docs/Decisions.md #15 on why this needs polling at all: servicing a
// RequestDisplayWindow() call fires no event of its own). Cleared once
// serviced, or once TextViewControl reports it left manual mode again (a
// stale in-flight request from an abandoned manual session is simply
// irrelevant once that happens).
std::optional<std::pair<std::int64_t, std::size_t>> g_pendingManualWindowRequest;

// Zeilen-Filterung, Phase 1 ([11] AVTail - Zeilen Filterung.md,
// docs/Decisions.md #20): nur die Engine - eine Anzeige der Ergebnisliste
// gibt es erst mit Phase 2 (FilterResultView). Bis dahin: fest verdrahtete
// Beispiel-Filterliste (analog zu BuildExampleHighlightRules()), Steuerung
// ueber Funktionstasten (siehe HandleFilterHotkey()), Ergebnis nur als
// OutputDebugStringW-Diagnose. Muss vor g_fileViewManager->Start()
// konstruiert und nach g_fileViewManager->Stop() zerstoert werden (siehe
// LineFilterEngine's Konstruktor-Kommentar).
std::unique_ptr<avtail::LineFilterEngine> g_lineFilter;

// Anzeige der Ergebnisliste (docs/Decisions.md #23): unterhalb der
// Hauptansicht, getrennt durch einen verschiebbaren Trenner (ein schmaler
// Streifen Hauptfenster-Hintergrund zwischen beiden Controls, siehe
// LayoutChildren()/WM_LBUTTONDOWN). Bis zum ersten Filterstart ausgeblendet.
const wchar_t* PhaseName(avtail::FilterPhaseState state);

std::unique_ptr<avtail::FilterResultView> g_filterView;
HWND g_mainWindow = nullptr;
bool g_filterViewVisible = false;
int g_splitterY = 0;  // Hoehe der Hauptansicht in Pixeln.
bool g_splitterDragging = false;
constexpr int kSplitterPx = 6;
constexpr int kMinPanePx = 60;

// Datenquelle der Trefferansicht: Trefferliste aus der Engine, Text aus der
// Quelldatei (FilterLineReader - eigenes Handle, gebuendelte Lesezugriffe),
// dekodiert mit der aktuellen Kodierung des FileViewManager. Laeuft
// vollstaendig auf dem UI-Thread.
class FilterViewSource : public avtail::FilterResultView::Source {
public:
    FilterViewSource(avtail::LineFilterEngine& engine, avtail::FileViewManager& fileViewManager)
        : engine_(engine), fileViewManager_(fileViewManager), reader_(fileViewManager.Path()) {}

    Window CopyWindow(std::size_t first, std::size_t count) override {
        avtail::LineFilterEngine::HitWindow engineWindow = engine_.CopyWindow(first, count);
        Window window;
        window.first = engineWindow.first;
        window.hits = std::move(engineWindow.hits);
        window.totalCount = engineWindow.totalCount;
        window.evictedAtStart = engineWindow.evictedAtStart;
        window.missingAtEnd = engineWindow.missingAtEnd;
        return window;
    }

    std::size_t LowerBound(std::int64_t fileOffset) override { return engine_.LowerBound(fileOffset); }

    std::vector<std::wstring> LoadTexts(const std::vector<avtail::FilterHit>& hits) override {
        avtail::FilterLineReader::Result raw = reader_.Read(hits);
        const avtail::DecoderConfig config = fileViewManager_.CurrentDecoderConfig();
        std::vector<std::wstring> texts;
        texts.reserve(hits.size());
        for (std::size_t i = 0; i < hits.size(); ++i) {
            if (raw.lines[i].empty()) {
                // Datei inzwischen kuerzer/nicht lesbar (z.B. kurz vor einem
                // Rollover, der die Liste gleich verwirft).
                texts.push_back(L"[Zeile nicht lesbar]");
                continue;
            }
            avtail::TextLine line;
            line.fileOffset = hits[i].fileOffset;
            line.bytes = std::move(raw.lines[i]);
            texts.push_back(avtail::DecodeLineText(line, config));
        }
        return texts;
    }

private:
    avtail::LineFilterEngine& engine_;
    avtail::FileViewManager& fileViewManager_;
    avtail::FilterLineReader reader_;
};
std::unique_ptr<FilterViewSource> g_filterSource;

// Engine-Events werden gebuendelt: hoechstens EINE kFilterChangeMessage ist
// unterwegs; ein Listen-Neubeginn (listReset) dazwischen wird gesammelt.
std::atomic<bool> g_filterMessagePosted{false};
std::atomic<bool> g_filterListResetPending{false};

void LayoutChildren(HWND hwnd) {
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (!g_textView || !g_textView->Handle()) {
        return;
    }
    if (!g_filterViewVisible || !g_filterView || !g_filterView->Handle()) {
        SetWindowPos(g_textView->Handle(), nullptr, 0, 0, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    if (height >= 2 * kMinPanePx + kSplitterPx) {
        g_splitterY = std::clamp(g_splitterY, kMinPanePx, height - kSplitterPx - kMinPanePx);
    } else {
        g_splitterY = std::max(0, (height - kSplitterPx) / 2);
    }
    SetWindowPos(g_textView->Handle(), nullptr, 0, 0, width, g_splitterY, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(g_filterView->Handle(), nullptr, 0, g_splitterY + kSplitterPx, width,
                 std::max(0, height - g_splitterY - kSplitterPx), SWP_NOZORDER | SWP_NOACTIVATE);
}

void ShowFilterView() {
    if (g_filterViewVisible || !g_filterView || !g_mainWindow) {
        return;
    }
    RECT client{};
    GetClientRect(g_mainWindow, &client);
    g_splitterY = (client.bottom - client.top) * 3 / 5;
    g_filterViewVisible = true;
    ShowWindow(g_filterView->Handle(), SW_SHOWNA);
    LayoutChildren(g_mainWindow);
}

bool IsOverSplitter(int y) {
    return g_filterViewVisible && y >= g_splitterY && y < g_splitterY + kSplitterPx;
}

// Filterstatus im Fenstertitel - es gibt (noch) keine Statusleiste.
void UpdateWindowTitle() {
    if (!g_mainWindow || !g_lineFilter) {
        return;
    }
    const avtail::FilterStatus status = g_lineFilter->Status();
    if (status.currentFile == avtail::FilterPhaseState::Inactive &&
        status.tail == avtail::FilterPhaseState::Inactive) {
        SetWindowTextW(g_mainWindow, L"AVTail");
        return;
    }
    wchar_t buffer[256];
    swprintf_s(buffer, L"AVTail \u2013 Filter: CF %ls %.0f%% | T %ls | %zu Treffer%ls%ls",
               PhaseName(status.currentFile), status.currentFilePercent, PhaseName(status.tail), status.hitCount,
               status.evictedAtStart ? L" | Anfang verdraengt" : L"",
               status.missingAtEnd ? L" | Ende unvollstaendig" : L"");
    SetWindowTextW(g_mainWindow, buffer);
}

std::vector<avtail::SearchPattern> BuildExampleFilters() {
    return {
        avtail::SearchPattern{avtail::SearchMode::PlainText, L"error", /*caseInsensitive=*/true, /*wholeWord=*/true},
        avtail::SearchPattern{avtail::SearchMode::Regex, L"\\bWARN(ING)?\\b", /*caseInsensitive=*/false, false},
    };
}

const wchar_t* PhaseName(avtail::FilterPhaseState state) {
    switch (state) {
        case avtail::FilterPhaseState::Inactive: return L"inaktiv";
        case avtail::FilterPhaseState::Running: return L"laeuft";
        case avtail::FilterPhaseState::Paused: return L"pausiert";
        case avtail::FilterPhaseState::Finished: return L"fertig";
        case avtail::FilterPhaseState::Stopped: return L"gestoppt";
        case avtail::FilterPhaseState::Aborted: return L"abgebrochen";
    }
    return L"?";
}

void LogFilterStatus(const wchar_t* prefix, const avtail::FilterStatus& status) {
    wchar_t buffer[512];
    swprintf_s(buffer,
               L"AVTail: [Filter] %ls CF=%ls (%.1f%%, %lld/%lld) T=%ls Treffer=%zu Anfang-fehlt=%d "
               L"Ende-fehlt=%d verdraengt=%llu\n",
               prefix, PhaseName(status.currentFile), status.currentFilePercent,
               static_cast<long long>(status.currentFilePosition), static_cast<long long>(status.currentFileTarget),
               PhaseName(status.tail), status.hitCount, status.evictedAtStart ? 1 : 0, status.missingAtEnd ? 1 : 0,
               static_cast<unsigned long long>(status.evictedHitCount));
    OutputDebugStringW(buffer);
}

// F5 = Start CF+T, Shift+F5 = Start CF, Ctrl+F5 = Start T,
// F6 = CF pausieren/fortsetzen, Shift+F6 = CF stoppen,
// F7 = T pausieren/fortsetzen, F8 = Ergebnisliste abloeschen,
// F9 = Status + die ersten/letzten Treffer ausgeben.
// Im Nachrichtenloop abgefangen, weil der Fokus immer auf TextViewControl
// liegt (siehe WM_SETFOCUS) - eine Menue-/Accelerator-Infrastruktur gibt es
// noch nicht.
bool HandleFilterHotkey(WPARAM key) {
    if (!g_lineFilter || key < VK_F5 || key > VK_F9) {
        return false;
    }
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const avtail::FilterStatus status = g_lineFilter->Status();
    switch (key) {
        case VK_F5: {
            const avtail::FilterMode mode = shift  ? avtail::FilterMode::CurrentFile
                                            : ctrl ? avtail::FilterMode::Tail
                                                   : avtail::FilterMode::CurrentFileAndTail;
            if (g_lineFilter->Start(mode, BuildExampleFilters())) {
                ShowFilterView();
            }
            break;
        }
        case VK_F6:
            if (shift) {
                g_lineFilter->StopCurrentFile();
            } else if (status.currentFile == avtail::FilterPhaseState::Paused) {
                g_lineFilter->ResumeCurrentFile();
            } else {
                g_lineFilter->PauseCurrentFile();
            }
            break;
        case VK_F7:
            if (status.tail == avtail::FilterPhaseState::Paused) {
                g_lineFilter->ResumeTail();
            } else {
                g_lineFilter->PauseTail();
            }
            break;
        case VK_F8:
            g_lineFilter->ClearResults();
            break;
        case VK_F9: {
            LogFilterStatus(L"Status:", status);
            auto logHits = [](const std::vector<avtail::FilterHit>& hits) {
                for (const avtail::FilterHit& hit : hits) {
                    wchar_t buffer[160];
                    swprintf_s(buffer, L"AVTail: [Filter]   offset=%lld len=%u filter=%d\n",
                               static_cast<long long>(hit.fileOffset), hit.lineLength, hit.filterIndex);
                    OutputDebugStringW(buffer);
                }
            };
            logHits(g_lineFilter->CopyHits(0, 5));
            if (status.hitCount > 10) {
                OutputDebugStringW(L"AVTail: [Filter]   ...\n");
            }
            if (status.hitCount > 5) {
                const std::size_t tail = std::min<std::size_t>(5, status.hitCount - 5);
                logHits(g_lineFilter->CopyHits(status.hitCount - tail, tail));
            }
            break;
        }
    }
    return true;
}

// docs/Decisions.md #17 - "Robustheit bei extrem langen Zeilen": last-
// reported values of the extreme-line-length status/diagnostics, tracked
// here purely to detect a CHANGE (LineChangeEvent carries the current
// values on every single event, including the Unchanged heartbeat, so
// comparing against these is how the "only react when something actually
// changed" contract from TextViewControl's ManualStallStatusChangedCallback
// is mirrored for the follow-side fields, which have no such edge-
// triggered callback of their own - see FileViewManager::LineChangeEvent's
// comment on why they are delivered as plain values instead). No status-
// line UI exists yet to update (see docs/ToDo.md) - reacting here is
// currently limited to a development-visible OutputDebugStringW line, kept
// deliberately minimal until a real status display exists to hand these to.
bool g_lastReportedFollowLineLengthCapped = false;
std::int64_t g_lastReportedMaxObservedLineBytes = 0;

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

// Decodes a LineChangeEvent's (or a manual display window's) raw TextLine
// entries to TextViewControl::DisplayLine - displayable text under the
// encoding currently in effect (CurrentDecoderConfig() already accounts for
// any runtime SetEncodingOverride()/SetEncodingAuto() and for
// Rotated/TruncatedInPlace re-detection - see FileViewManager.h), paired
// with each line's absolute file offset. That offset is not incidental:
// docs/Decisions.md #15's whole follow/manual split and its file-size-
// oriented scrollbar are built on TextViewControl navigating by file offset
// rather than by array index - see TextViewControl.h's class comment.
std::vector<avtail::TextViewControl::DisplayLine> DecodeDisplayLines(const std::vector<avtail::TextLine>& lines) {
    const avtail::DecoderConfig config = g_fileViewManager->CurrentDecoderConfig();
    std::vector<avtail::TextViewControl::DisplayLine> decoded;
    decoded.reserve(lines.size());
    for (const avtail::TextLine& line : lines) {
        // Text-Highlighting laeuft bewusst NICHT hier (fuer jede Zeile eines
        // ganzen 1-MiB-Fensters), sondern erst beim Zeichnen und nur fuer
        // die sichtbaren Zeilen - siehe SetSegmentProvider() in wWinMain und
        // docs/Decisions.md #22.
        avtail::TextViewControl::DisplayLine displayLine;
        displayLine.fileOffset = line.fileOffset;
        displayLine.text = avtail::DecodeLineText(line, config);
        decoded.push_back(std::move(displayLine));
    }
    return decoded;
}

// Polls FileViewManager for whether the manual/display window most
// recently requested via TextViewControl's ManualWindowRequestCallback
// (see wWinMain's SetManualWindowRequestCallback() lambda) has actually
// been read back yet. Called from WindowProc's kLineChangeMessage handler -
// i.e. on the UI thread, once per LineChangeEvent - rather than from a
// dedicated timer, deliberately: FileWatchHandler's Unchanged heartbeat
// (docs/Decisions.md #11) already guarantees at least one such message
// every poll cycle (~100ms by default) even on an otherwise perfectly idle
// file, so this already runs on a steady cadence "for free" without adding
// a second, redundant timer to the UI thread.
//
// "Has it landed" is recognized by comparing the display snapshot's start
// offset against what was requested (see g_pendingManualWindowRequest's
// comment) - a plain heuristic, not a request-id/generation counter, but
// sufficient: ManualWindowPlanner never re-requests an already-loaded range
// (see its OnViewportChanged()), so two genuinely different requests in a
// row essentially never share a start offset in practice.
void CheckManualWindowCompletion() {
    if (!g_pendingManualWindowRequest || !g_fileViewManager || !g_textView) {
        return;
    }
    const avtail::FileViewManager::DisplayWindowInfo info = g_fileViewManager->CurrentDisplayWindow();
    if (!info.hasSnapshot || info.start != g_pendingManualWindowRequest->first) {
        return;  // still showing the previous window - not serviced yet.
    }
    g_textView->ProvideManualWindow(DecodeDisplayLines(g_fileViewManager->DisplayLines()), info.start, info.end,
                                     info.fileSize);
    g_pendingManualWindowRequest.reset();
}

// docs/Decisions.md #17: reports a change in the follow-side extreme-line-
// length diagnostics (event->followLineLengthCapped/maxObservedLineBytes) -
// called on every kLineChangeMessage, same as CheckManualWindowCompletion()
// (both piggyback on the same message traffic rather than adding a second
// notification path). See g_lastReportedFollowLineLengthCapped's comment on
// why this is currently just a diagnostic log line, not a UI update.
void ReportFollowLineLengthStatusIfChanged(const avtail::LineChangeEvent& event) {
    if (event.followLineLengthCapped == g_lastReportedFollowLineLengthCapped &&
        event.maxObservedLineBytes == g_lastReportedMaxObservedLineBytes) {
        return;
    }
    g_lastReportedFollowLineLengthCapped = event.followLineLengthCapped;
    g_lastReportedMaxObservedLineBytes = event.maxObservedLineBytes;
    wchar_t buffer[160];
    swprintf_s(buffer,
               L"AVTail: [Status] follow-line-length-capped=%ls, max-observed-line-bytes=%lld\n",
               event.followLineLengthCapped ? L"true" : L"false",
               static_cast<long long>(event.maxObservedLineBytes));
    OutputDebugStringW(buffer);
}

// Drains and discards any WM_APP_LINE_CHANGE messages still sitting in the
// queue (posted before FileViewManager::Stop() returned, but not yet
// dispatched), freeing their heap-allocated payload - otherwise they would
// either leak or, worse, be delivered after g_textView/g_fileViewManager
// have already been torn down.
void DiscardPendingLineChangeMessages(HWND hwnd) {
    MSG msg{};
    while (PeekMessageW(&msg, hwnd, kLineChangeMessage, kLineChangeMessage, PM_REMOVE)) {
        delete reinterpret_cast<avtail::LineChangeEvent*>(msg.lParam);
    }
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

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            LayoutChildren(hwnd);
            return 0;
        case WM_SETCURSOR:
            if (reinterpret_cast<HWND>(wParam) == hwnd && LOWORD(lParam) == HTCLIENT) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                if (IsOverSplitter(pt.y)) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZENS));
                    return TRUE;
                }
            }
            return DefWindowProc(hwnd, msg, wParam, lParam);
        case WM_LBUTTONDOWN:
            if (IsOverSplitter(static_cast<short>(HIWORD(lParam)))) {
                g_splitterDragging = true;
                SetCapture(hwnd);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (g_splitterDragging) {
                g_splitterY = static_cast<short>(HIWORD(lParam)) - kSplitterPx / 2;
                LayoutChildren(hwnd);
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if (g_splitterDragging) {
                g_splitterDragging = false;
                if (msg == WM_LBUTTONUP) {
                    ReleaseCapture();
                }
            }
            return 0;
        case kFilterChangeMessage: {
            g_filterMessagePosted = false;
            const bool listReset = g_filterListResetPending.exchange(false);
            if (g_filterView) {
                g_filterView->OnResultsChanged(listReset);
            }
            UpdateWindowTitle();
            return 0;
        }
        case WM_SETFOCUS:
            // The main frame window itself never displays anything and has
            // no use for keyboard input - TextViewControl is the sole
            // child and the only thing keyboard navigation should ever
            // reach. Without this, the frame window receives focus (e.g.
            // right after CreateWindowExW()/ShowWindow(), or whenever the
            // user alt-tabs back into the app or clicks its title bar) and
            // silently swallows every keystroke - TextViewControl's
            // WM_GETDLGCODE already claims arrow/page/home/end keys, but
            // that only matters once it actually has focus.
            // TextViewControl itself already calls SetFocus() on a direct
            // left-click (WM_LBUTTONDOWN) - this covers every other way
            // the frame window can end up focused.
            if (g_textView && g_textView->Handle()) {
                SetFocus(g_textView->Handle());
            }
            return 0;
        case kLineChangeMessage: {
            // Takes ownership of the heap-allocated event the background
            // thread posted (see the SetLineChangeCallback() lambda in
            // wWinMain).
            std::unique_ptr<avtail::LineChangeEvent> event(
                reinterpret_cast<avtail::LineChangeEvent*>(lParam));
            if (!g_textView) {
                return 0;
            }
            switch (event->kind) {
                case avtail::FileChangeKind::Loaded:
                case avtail::FileChangeKind::Rotated:
                case avtail::FileChangeKind::TruncatedInPlace:
                    // All three hand back the decoder's full re-decode of the
                    // current follow window from scratch (see
                    // FileViewManager::OnFileChangeEvent()) - treated as a
                    // fresh file the same way SetFollowLines() itself
                    // documents (docs/Decisions.md #15), including forcing
                    // an end to manual navigation if it was active.
                    g_textView->SetFollowLines(DecodeDisplayLines(event->newLines), event->fileSize);
                    break;
                case avtail::FileChangeKind::Appended:
                case avtail::FileChangeKind::Overload:
                    // AppendFollowLines() itself is the empty-newLines-only-
                    // updates-fileSize_ check now (docs/Decisions.md #15) -
                    // no need to guard it here.
                    g_textView->AppendFollowLines(DecodeDisplayLines(event->newLines), event->fileSize);
                    break;
                case avtail::FileChangeKind::Unchanged:
                    // The alive-beacon - no line content changed, but the
                    // file-size-oriented scrollbar (docs/Decisions.md #15)
                    // still needs event->fileSize kept current, including
                    // while manual navigation is showing an unrelated part
                    // of a growing/shrinking file.
                    g_textView->SetKnownFileSize(event->fileSize);
                    break;
                case avtail::FileChangeKind::Deleted:
                    break;  // nothing left to show - no display change.
            }
            // Every LineChangeEvent - not just the ones handled above -
            // doubles as this session's manual-window-completion poll; see
            // CheckManualWindowCompletion()'s comment on why piggybacking
            // here (rather than a dedicated timer) is sufficient. Same
            // reasoning for the extreme-line-length status (docs/Decisions.md
            // #17) - every event already carries the current values.
            ReportFollowLineLengthStatusIfChanged(*event);
            CheckManualWindowCompletion();
            return 0;
        }
        case WM_DESTROY:
            if (g_fileViewManager) {
                // Stop() joins FileWatchHandler's background thread, so no
                // further WM_APP_LINE_CHANGE can be posted after this
                // returns - only messages already queued before it remain.
                g_fileViewManager->Stop();
            }
            DiscardPendingLineChangeMessages(hwnd);
            // Nach Stop() - erst dann ruft FileViewManager den Line-Observer
            // der Engine garantiert nicht mehr auf.
            // Trefferansicht + Datenquelle vor der Engine abbauen - die Quelle
            // verweist auf sie.
            g_filterView.reset();
            g_filterSource.reset();
            g_lineFilter.reset();
            g_fileViewManager.reset();
            g_textView.reset();
            g_highlightRules.reset();
            g_pendingManualWindowRequest.reset();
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
            // text rendering (fonts, line/column metrics) is deferred until
            // the real text-viewer control exists - see docs/Decisions.md #7.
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
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700,
        nullptr, nullptr, hInstance, nullptr);

    if (!hwnd) {
        return 0;
    }

    RECT clientRect{};
    GetClientRect(hwnd, &clientRect);
    g_textView = std::make_unique<avtail::TextViewControl>();
    g_textView->Create(hwnd, hInstance, /*id=*/1, 0, 0, clientRect.right - clientRect.left,
                        clientRect.bottom - clientRect.top);

    // Text-Highlighting: muss vor dem ersten LineChangeEvent stehen, da
    // DecodeDisplayLines() ab dann jederzeit darauf zugreift.
    g_highlightRules =
        std::make_unique<avtail::CompiledHighlightRules>(BuildExampleHighlightRules(), avtail::WordBoundaryConfig{});
    // Verzoegertes Highlighting (docs/Decisions.md #22): TextViewControl
    // fragt die Segmente erst beim Zeichnen ab, immer auf dem UI-Thread -
    // derselbe Thread, der g_highlightRules auch sonst ausschliesslich nutzt
    // (CompiledHighlightRules ist nicht thread-sicher).
    g_textView->SetSegmentProvider(
        [](const std::wstring& text) { return g_highlightRules->ComputeStyledSegments(text); });

    // Trefferansicht (docs/Decisions.md #23): gleiche Highlighting-Regeln,
    // bis zum ersten Filterstart ausgeblendet. Die Datenquelle wird unten
    // gesetzt, sobald Engine und FileViewManager existieren.
    g_mainWindow = hwnd;
    g_filterView = std::make_unique<avtail::FilterResultView>();
    g_filterView->Create(hwnd, hInstance, /*id=*/2, 0, 0, 0, 0);
    ShowWindow(g_filterView->Handle(), SW_HIDE);
    g_filterView->SetSegmentProvider(
        [](const std::wstring& text) { return g_highlightRules->ComputeStyledSegments(text); });

    // Encoding auto-detection, CrAndLf as the robust default line-ending mode
    // (docs/Decisions.md #12) - no CLI switches for either yet (see
    // FileViewManager::SetEncodingOverride()/SetEncodingAuto() for later
    // runtime control once the GUI exposes it).
    g_fileViewManager = std::make_unique<avtail::FileViewManager>(
        targetPath, avtail::EncodingConfig{}, avtail::LineEndingMode::CrAndLf);

    // Manual/display-window plumbing (docs/Decisions.md #15): TextViewControl
    // only ever asks for a byte range and later receives decoded lines for
    // one - it has no reference to FileViewManager itself (see
    // TextViewControl.h's class comment on why). Both callbacks run
    // synchronously on the UI thread (they only ever fire from inside
    // TextViewControl's own WndProc, in direct response to a keyboard/
    // mouse/scrollbar event), so unlike SetLineChangeCallback() just below,
    // no PostMessage marshalling is needed here.
    g_textView->SetManualWindowRequestCallback([](std::int64_t offset, std::size_t length) {
        g_pendingManualWindowRequest = std::make_pair(offset, length);
        g_fileViewManager->RequestDisplayWindow(offset, length);
    });
    g_textView->SetManualWindowReleaseCallback([]() {
        g_fileViewManager->ReleaseManualWindow();
        // Whatever request was still in flight for the manual session that
        // just ended is moot now - clearing it here just avoids
        // CheckManualWindowCompletion() doing a pointless DisplayLines()
        // round trip for it later (ProvideManualWindow() would ignore the
        // result anyway once autoScroll_ is back on - see its own guard).
        g_pendingManualWindowRequest.reset();
    });
    // docs/Decisions.md #17: fires synchronously on the UI thread (same
    // contract as the two callbacks above) whenever manual navigation gives
    // up finding a line boundary in the current direction, or recovers from
    // that state. No status-line UI exists yet to update (docs/ToDo.md) -
    // see g_lastReportedFollowLineLengthCapped's comment for why this is
    // currently just a diagnostic log line.
    g_textView->SetManualStallStatusChangedCallback([](bool stalled) {
        OutputDebugStringW(stalled ? L"AVTail: [Status] manual-navigation-stalled=true (keine "
                                      L"Zeilengrenze in der Naehe gefunden)\n"
                                    : L"AVTail: [Status] manual-navigation-stalled=false\n");
    });

    g_fileViewManager->SetLineChangeCallback([hwnd](const avtail::LineChangeEvent& event) {
        // Fires on FileWatchHandler's background thread (docs/Decisions.md
        // #11/#12) - TextViewControl is not thread-safe, so only a copy of
        // the event is handed over here; all real work happens back on the
        // UI thread in WindowProc's kLineChangeMessage handler.
        auto* heapEvent = new avtail::LineChangeEvent(event);
        if (!PostMessageW(hwnd, kLineChangeMessage, 0, reinterpret_cast<LPARAM>(heapEvent))) {
            delete heapEvent;
        }
    });
    // Zeilen-Filterung (docs/Decisions.md #20): vor Start(), da sich die
    // Engine als Line-Observer registriert. Der Event-Callback feuert auf dem
    // Worker-Thread der Engine - die Trefferansicht wird deshalb nur per
    // PostMessage benachrichtigt (gebuendelt, siehe g_filterMessagePosted);
    // OutputDebugStringW ist dort unbedenklich.
    g_lineFilter = std::make_unique<avtail::LineFilterEngine>(*g_fileViewManager);
    g_filterSource = std::make_unique<FilterViewSource>(*g_lineFilter, *g_fileViewManager);
    g_filterView->SetSource(g_filterSource.get());
    g_lineFilter->SetEventCallback([hwnd](const avtail::FilterEvent& event) {
        if (event.listReset) {
            g_filterListResetPending = true;
        }
        if (!g_filterMessagePosted.exchange(true)) {
            if (!PostMessageW(hwnd, kFilterChangeMessage, 0, 0)) {
                g_filterMessagePosted = false;
            }
        }
        std::wstring what;
        if (event.listReset) what += L"neu ";
        if (event.stateChanged) what += L"zustand ";
        if (event.currentFileFinished) what += L"CF-ende ";
        if (event.evicted) what += L"verdraengt ";
        if (event.resultsChanged) what += L"treffer ";
        if (event.progress) what += L"fortschritt ";
        LogFilterStatus(what.c_str(), event.status);
    });

    if (!g_fileViewManager->Start()) {
        MessageBoxW(hwnd, (L"Datei konnte nicht geoeffnet werden:\n" + targetPath).c_str(), L"AVTail",
                    MB_OK | MB_ICONERROR);
        DestroyWindow(hwnd);  // drives WM_DESTROY, which tears down g_fileViewManager/g_textView.
        return 0;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessage(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && HandleFilterHotkey(msg.wParam)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return static_cast<int>(msg.wParam);
}
