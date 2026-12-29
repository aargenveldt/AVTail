#include "FileTab.h"

#include <algorithm>
#include <cmath>
#include <atomic>
#include <cwchar>
#include <vector>

#include "LogText.h"
#include "Logging.h"

#include "AppSettings.h"
#include "ClipboardHtml.h"
#include "ContextHelp.h"
#include "DisplayText.h"
#include "FileLineScanner.h"
#include "FilterColumnHeader.h"
#include "FilterLibrary.h"
#include "FilterLineReader.h"
#include "ConfigStore.h"
#include "FilterLibraryRegistry.h"
#include "FilterGroupDialog.h"
#include "FilterPanel.h"
#include "FilterProgram.h"
#include "FindActivity.h"
#include "ShellActions.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kContainerClassName[] = L"AVTailFileTab";

// Vom Hintergrund-Thread an das Container-Fenster gepostet (siehe
// FileTab-Klassenkommentar). kLineChangeMessage traegt im lParam ein
// heap-alloziertes LineChangeEvent, dessen Besitz der Empfaenger uebernimmt.
constexpr UINT kLineChangeMessage = WM_APP + 1;
// Zeilen-Filterung (docs/Decisions.md #23): "die Ergebnisliste hat sich
// geaendert" - vom Worker-Thread der LineFilterEngine gepostet, siehe
// filterMessagePosted_.
constexpr UINT kFilterChangeMessage = WM_APP + 2;

// "Goto Line" (Phase 7): der Zaehl-Thread ist fertig. wParam: 1 = Ziel
// gefunden (gotoResult_), 0 = abgebrochen/Fehler.
constexpr UINT kGotoDoneMessage = WM_APP + 3;

// [18] Spool: neuer Stand (geschrieben, gestoppt) - vom Spool-Thread
// gepostet, siehe spoolMessagePosted_.
constexpr UINT kSpoolChangeMessage = WM_APP + 4;

// [22] Find Text: der Such-Thread ist fertig (Ergebnis in findResult_).
constexpr UINT kFindDoneMessage = WM_APP + 5;
// Die Aktivitaetsanzeige erscheint erst nach dieser Zeit - eine kurze Suche
// soll nicht flackern.
constexpr DWORD kFindActivityDelayMs = 200;

constexpr int kSplitterPx = 6;
constexpr int kMinPanePx = 60;

// Kopfbereich der Filteransicht (Phase 9): Takt fuer Aktivitaetsanzeige und
// Status. Konfigurationsoptionen ([14], AppSettings): eingeklappt bleibt der
// Kopfbereich sichtbar oder nur ein Anfasser (collapsedKeepsHeader);
// Suchtext/-ausdruck waehrend der Pause geaendert: "Fortsetzen" deaktivieren
// oder "Neu starten" hervorheben (pausedChangeHighlightsRestart).
constexpr UINT_PTR kHeaderTimerId = 1;
constexpr UINT kHeaderRefreshMs = 500;
bool CollapsedKeepsHeader() { return CurrentSettings().collapsedKeepsHeader; }
// [14] Speicher der Ergebnisliste je Filterlauf.
FilterResultStore::Config FilterStoreConfig() {
    FilterResultStore::Config config;
    config.maxBytes = static_cast<std::size_t>(CurrentSettings().filterMaxResultsMiB) << 20;
    // [16]: Zaehlschritt der Zeitstempel.
    config.timeStepMs = CurrentSettings().filterTimeStepMs == 100 ? 100 : 1000;
    return config;
}
// [16] Startwerte der Spalten der Filteransicht.
FilterResultView::ColumnOptions FilterColumnDefaults() {
    const AppSettings& settings = CurrentSettings();
    FilterResultView::ColumnOptions options;
    options.showLine = settings.filterColumnLine;
    options.showTime = settings.filterColumnTime;
    options.showGroups = settings.filterColumnGroups;
    options.textOnly = settings.filterTextOnly;
    options.timeOnly = settings.filterTimeFormat == 1;
    options.initialWidth = settings.filterColumnWidthMode == 0   ? FilterResultView::InitialColumnWidth::Minimal
                           : settings.filterColumnWidthMode == 2 ? FilterResultView::InitialColumnWidth::Pixels
                                                                 : FilterResultView::InitialColumnWidth::Optimal;
    options.initialWidthPx = settings.filterColumnWidthPx;
    return options;
}
bool ChangedWhilePausedHighlightsRestart() { return CurrentSettings().pausedChangeHighlightsRestart; }
// Grenzwerte der Treffer-Aktivitaetsanzeige - unabhaengig von denen des
// Reiters ([12]); Standard wie dort 10/20/50/100 Zeilen/s.

// Kopieren ([12] Phase 7, Rueckfrage 10): bis copyConfirmBytes direkt,
// darueber erst nach einer Rueckfrage. "Copy with Highlighting": die
// HTML-Fassung ist ein Vielfaches des Textes - ueber copyHtmlMaxChars nur
// reiner Text, mit Hinweis. Beides Konfigurationsoptionen ([14]).

// Mitfuehren der Hauptansicht mit der aktuellen Zeile der Trefferansicht
// (docs/Decisions.md #35): wie viele Zeilen ueber der Zeile sichtbar sein
// sollen, wenn die Hauptansicht dafuer verschoben wird - Konfigurations-
// option filterSyncContextLines ([14], 0 bis 20); weniger, wenn neben der
// Zeile nicht genug Platz bleibt.

// Laufender Zaehler fuer die Kennung "[tab N]" in Logmeldungen.
std::atomic<unsigned> g_nextTabLogId{1};

void LogFilterStatus(const std::wstring& tag, const wchar_t* what, const FilterStatus& status) {
    if (!log::IsEnabled(log::Level::Vbs)) {
        return;
    }
    wchar_t buffer[512];
    swprintf_s(buffer,
               L"Filter event [%ls]: current file %ls (%.1f%%, %lld/%lld), tail %ls, entries %zu, "
               L"start missing %d, end missing %d, evicted %llu",
               what, FilterPhaseName(status.currentFile), status.currentFilePercent,
               static_cast<long long>(status.currentFilePosition), static_cast<long long>(status.currentFileTarget),
               FilterPhaseName(status.tail), status.hitCount, status.evictedAtStart ? 1 : 0,
               status.missingAtEnd ? 1 : 0, static_cast<unsigned long long>(status.evictedHitCount));
    AVTAIL_LOG_VBS(tag + buffer);
}

}  // namespace

const wchar_t* FilterPhaseName(FilterPhaseState state) {
    switch (state) {
        case FilterPhaseState::Inactive: return L"inactive";
        case FilterPhaseState::Running: return L"running";
        case FilterPhaseState::Paused: return L"paused";
        case FilterPhaseState::Finished: return L"finished";
        case FilterPhaseState::Stopped: return L"stopped";
        case FilterPhaseState::Aborted: return L"aborted";
    }
    return L"?";
}

// Datenquelle der Trefferansicht: Trefferliste aus der Engine, Text aus der
// Quelldatei (FilterLineReader - eigenes Handle, gebuendelte Lesezugriffe),
// dekodiert mit der aktuellen Kodierung des FileViewManager. Laeuft
// vollstaendig auf dem UI-Thread.
namespace {

// [18] Grund eines Spool-Endes fuer die Anzeige.
std::wstring SpoolReasonText(FilterSpoolStop reason) {
    switch (reason) {
        case FilterSpoolStop::User: return LoadStr(IDS_SP_REASON_USER);
        case FilterSpoolStop::TabClosed: return LoadStr(IDS_SP_REASON_TAB_CLOSED);
        case FilterSpoolStop::MaxSize: return LoadStr(IDS_SP_REASON_MAX_SIZE);
        case FilterSpoolStop::MaxDuration: return LoadStr(IDS_SP_REASON_MAX_DURATION);
        case FilterSpoolStop::LowDisk: return LoadStr(IDS_SP_REASON_LOW_DISK);
        case FilterSpoolStop::WriteError: return LoadStr(IDS_SP_REASON_WRITE_ERROR);
        case FilterSpoolStop::None: break;
    }
    return std::wstring();
}

// "2 h 05 min" bzw. "4 min" bzw. "12 s".
std::wstring FormatSpoolDuration(std::uint64_t ms) {
    const std::uint64_t seconds = ms / 1000;
    wchar_t text[64];
    if (seconds >= 3600) {
        swprintf_s(text, L"%llu h %02llu min", seconds / 3600, (seconds / 60) % 60);
    } else if (seconds >= 60) {
        swprintf_s(text, L"%llu min", seconds / 60);
    } else {
        swprintf_s(text, L"%llu s", seconds);
    }
    return text;
}

std::wstring FileNameOf(const std::wstring& path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// Kopfzeile der Filteransicht: laufender bzw. von selbst gestoppter Spool.
void FillSpoolHeader(const FilterSpool* spool, FilterPanel::HeaderState& state) {
    if (!spool) {
        return;
    }
    const FilterSpoolStatus status = spool->Status();
    const std::wstring name = FileNameOf(spool->Path());
    const std::wstring size = FormatFileSize(static_cast<std::int64_t>(status.fileSize));
    const std::wstring hits = std::to_wstring(status.hits);
    wchar_t text[1024];
    if (status.running) {
        swprintf_s(text, LoadStr(IDS_SP_HEADER_RUNNING).c_str(), name.c_str(), size.c_str());
        state.spoolText = text;
        const FilterSpoolLimits& limits = spool->Config().limits;
        const std::wstring noLimit = LoadStr(IDS_SP_NO_LIMIT);
        const std::wstring maxSize = FormatFileSize(static_cast<std::int64_t>(limits.maxFileBytes));
        const std::wstring maxDuration = limits.maxDurationMs > 0 ? FormatSpoolDuration(limits.maxDurationMs) : noLimit;
        const std::wstring minFree =
            limits.minFreeBytes > 0 ? FormatFileSize(static_cast<std::int64_t>(limits.minFreeBytes)) : noLimit;
        const std::wstring running = FormatSpoolDuration(GetTickCount64() - status.startedTick);
        swprintf_s(text, LoadStr(IDS_SP_TIP_RUNNING).c_str(), spool->Path().c_str(), running.c_str(), hits.c_str(),
                   size.c_str(), maxSize.c_str(), maxDuration.c_str(), minFree.c_str());
        state.spoolTip = text;
    } else {
        const std::wstring reason = SpoolReasonText(status.stop);
        swprintf_s(text, LoadStr(IDS_SP_HEADER_STOPPED).c_str(), reason.c_str());
        state.spoolText = text;
        state.spoolStopped = true;
        swprintf_s(text, LoadStr(IDS_SP_TIP_STOPPED).c_str(), spool->Path().c_str(), reason.c_str(), hits.c_str(),
                   size.c_str());
        state.spoolTip = text;
        if (!status.error.empty()) {
            state.spoolTip += L"\n" + status.error;
        }
    }
}

}  // namespace

class FilterViewSource : public FilterResultView::Source {
public:
    FilterViewSource(LineFilterEngine& engine, FileViewManager& fileViewManager)
        : engine_(engine), fileViewManager_(fileViewManager), reader_(fileViewManager.Path()) {}

    Window CopyWindow(std::size_t first, std::size_t count) override {
        LineFilterEngine::HitWindow engineWindow = engine_.CopyWindow(first, count);
        Window window;
        window.first = engineWindow.first;
        window.hits = std::move(engineWindow.hits);
        window.totalCount = engineWindow.totalCount;
        window.evictedAtStart = engineWindow.evictedAtStart;
        window.missingAtEnd = engineWindow.missingAtEnd;
        return window;
    }

    std::size_t LowerBound(std::int64_t fileOffset) override { return engine_.LowerBound(fileOffset); }

    std::vector<std::wstring> LoadTexts(const std::vector<FilterResultEntry>& hits,
                                        std::vector<LineEnd>* lineEnds = nullptr) override {
        // [24] Phase 4: zwei Code-Einheiten hinter der Zeile genuegen fuer
        // jedes Zeilenende (CR LF in UTF-32).
        constexpr std::size_t kTailBytes = 8;
        FilterLineReader::Result raw = reader_.Read(hits, lineEnds ? kTailBytes : 0);
        const DecoderConfig config = fileViewManager_.CurrentDecoderConfig();
        std::vector<std::wstring> texts;
        texts.reserve(hits.size());
        if (lineEnds) {
            lineEnds->assign(hits.size(), LineEnd::None);
            for (std::size_t i = 0; i < hits.size(); ++i) {
                (*lineEnds)[i] = DetectLineEnd(raw.tails[i].data(), raw.tails[i].size(), config);
            }
        }
        for (std::size_t i = 0; i < hits.size(); ++i) {
            if (raw.lines[i].empty() && hits[i].lineLength > 0) {
                // Datei inzwischen kuerzer/nicht lesbar (z.B. kurz vor einem
                // Rollover, der die Liste gleich verwirft).
                texts.push_back(L"[Zeile nicht lesbar]");
                continue;
            }
            TextLine line;
            line.fileOffset = hits[i].fileOffset;
            line.bytes = std::move(raw.lines[i]);
            texts.push_back(DecodeLineText(line, config));
        }
        return texts;
    }

private:
    LineFilterEngine& engine_;
    FileViewManager& fileViewManager_;
    FilterLineReader reader_;
};

FileTab::FileTab(std::wstring path, bool followTail, std::shared_ptr<CompiledHighlightRules> highlightRules)
    : path_(std::move(path)),
      logId_(g_nextTabLogId++),
      logTag_(log::TabTag(logId_)),
      followTail_(followTail),
      highlightRules_(std::move(highlightRules)),
      filterActivity_(CurrentSettings().filterActivity) {}

FileTab::~FileTab() { Close(); }

void FileTab::SetHighlightRules(std::shared_ptr<CompiledHighlightRules> rules) {
    highlightRules_ = std::move(rules);
    if (textView_) {
        ConnectHighlightRules();
    }
}

void FileTab::ConnectHighlightRules() {
    // Verzoegertes Highlighting (docs/Decisions.md #22): die Ansichten fragen
    // die Segmente erst beim Zeichnen ab, immer auf dem UI-Thread - derselbe
    // Thread, der die (gemeinsam genutzten, nicht thread-sicheren)
    // CompiledHighlightRules auch sonst ausschliesslich nutzt. Die Lambdas
    // halten die Regeln selbst: ein neuer Regelsatz (Live-Vorschau des
    // Highlighting-Dialogs, Phase 10) ersetzt sie, ohne dass ein alter
    // Verweis haengen bleibt. Ein neuer Provider verwirft alle berechneten
    // Segmente und Zeilenhoehen.
    const std::shared_ptr<CompiledHighlightRules> rules = highlightRules_;
    const TextViewBase::SegmentProvider provider = [rules](const std::wstring& text) {
        return rules->ComputeStyledLine(text);
    };
    // Wortweise springen im Edit-Modus mit den Trennzeichen aus [10] (Phase 8).
    const linecaret::SeparatorTest separator = [rules](wchar_t c) { return rules->WordBoundaries().IsSeparatorChar(c); };
    textView_->SetSegmentProvider(provider);
    textView_->SetWordSeparatorTest(separator);
    filterView_->SetSegmentProvider(provider);
    filterView_->SetWordSeparatorTest(separator);
}

bool FileTab::Open(HWND parent, HINSTANCE instance) {
    static bool classRegistered = false;
    if (!classRegistered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &FileTab::StaticWndProc;
        wc.hInstance = instance;
        wc.lpszClassName = kContainerClassName;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        // Sichtbar nur als Trenner zwischen den beiden Ansichten (#23).
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        RegisterClassExW(&wc);
        classRegistered = true;
    }
    // container_ is set by StaticWndProc's WM_NCCREATE already.
    CreateWindowExW(0, kContainerClassName, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0, 0, parent, nullptr, instance,
                    this);
    if (!container_) {
        return false;
    }

    textView_ = std::make_unique<TextViewControl>();
    textView_->Create(container_, instance, /*id=*/1, 0, 0, 0, 0);
    banner_ = std::make_unique<FollowBanner>();
    banner_->Create(container_, instance, uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)));
    banner_->SetClickCallback([this]() {
        SetFollowing(true, L"notice bar click");
        Focus();
    });
    findActivity_ = std::make_unique<FindActivity>();
    findActivity_->Create(container_, instance,
                          uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)));

    // Trefferansicht (docs/Decisions.md #23): gleiche Highlighting-Regeln,
    // anfangs eingeklappt (Phase 9).
    filterView_ = std::make_unique<FilterResultView>();
    filterView_->Create(container_, instance, /*id=*/2, 0, 0, 0, 0);
    ShowWindow(filterView_->Handle(), SW_HIDE);
    // [23] Kontexthilfe: gleiche Fensterklasse wie die Hauptansicht.
    SetHelpTopic(filterView_->Handle(), L"filter.results");
    // [16] Spaltenkopf ueber der Trefferansicht.
    const HFONT headerFont = uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    filterView_->SetUiFont(headerFont);
    textView_->SetGutterUiFont(headerFont);  // [20] Nummern im Gutter.
    filterHeader_ = std::make_unique<FilterColumnHeader>(*filterView_);
    filterHeader_->Create(container_, instance, headerFont);
    filterView_->SetColumnsChangedCallback([this]() {
        if (filterHeader_) {
            filterHeader_->Refresh();
        }
    });
    ConnectHighlightRules();
    // [14] Anzeige-Optionen; der Zeilenumbruch nur als Startwert (danach je
    // Tab ueber die Symbolleiste).
    ApplyViewSettings();
    textView_->SetWordWrap(CurrentSettings().wordWrap);
    filterView_->SetWordWrap(CurrentSettings().filterWordWrap);

    // Encoding auto-detection (docs/Decisions.md #12) - Rueckfallkodierung,
    // ANSI-Codepage und Zeilenende sind Konfigurationsoptionen ([14]; CrLf =
    // der robuste Standard CrAndLf). Die Kodierung selbst setzt
    // MainWindow::ApplyDisplayDefaults().
    EncodingConfig encodingConfig;
    encodingConfig.fallbackEncoding = CurrentSettings().fallbackUtf8 ? Encoding::Utf8 : Encoding::Ansi;
    encodingConfig.ansiCodePage = CurrentSettings().ansiCodePage;
    const LineEndingMode lineEnding = CurrentSettings().lineEnding == 1   ? LineEndingMode::Lf
                                      : CurrentSettings().lineEnding == 2 ? LineEndingMode::Cr
                                                                          : LineEndingMode::CrAndLf;
    // [14] Advanced: Follow-Fenster und Hoechstlaenge einer Zeile gelten fuer
    // die Lebensdauer des FileViewManager (neu geoeffnete Dateien).
    fileViewManager_ = std::make_unique<FileViewManager>(path_, encodingConfig, lineEnding,
                                                         std::chrono::milliseconds(CurrentSettings().pollIntervalMs),
                                                         CurrentSettings().followWindowBytes, CurrentSettings().maxLineBytes);
    fileViewManager_->SetLogTag(logTag_);
    fileViewManager_->SetDeletedThreshold(CurrentSettings().deletedDebounceCycles);

    // Manual/display-window plumbing (docs/Decisions.md #15): TextViewControl
    // only ever asks for a byte range and later receives decoded lines for
    // one - it has no reference to FileViewManager itself. Both callbacks run
    // synchronously on the UI thread (they only ever fire from inside
    // TextViewControl's own WndProc), so no PostMessage marshalling here.
    textView_->SetManualWindowRequestCallback([this](std::int64_t offset, std::size_t length) {
        pendingManualWindowRequest_ = std::make_pair(offset, length);
        fileViewManager_->RequestDisplayWindow(offset, length);
    });
    textView_->SetManualWindowReleaseCallback([this]() {
        fileViewManager_->ReleaseManualWindow();
        // Whatever request was still in flight for the manual session that
        // just ended is moot now.
        pendingManualWindowRequest_.reset();
    });
    // docs/Decisions.md #17: no status-line UI exists yet - see
    // ReportFollowLineLengthStatusIfChanged().
    // Symbolleiste "Follow Tail" (Phase 4) haelt sich ueber den
    // ChangeCallback aktuell.
    // [14]: jeder Wechsel mit Ausloeser ins Log; die Hinweisleiste zaehlt
    // neue Daten ab hier.
    textView_->SetAutoScrollChangedCallback([this](bool following, const wchar_t* cause) {
        AVTAIL_LOG_DBG(logTag_ + L"Follow tail " + log::OnOff(following) + L" (" + cause + L")");
        if (!following) {
            pausedAtSize_ = fileSize_;
        }
        UpdateBanner();
        NotifyChanged();
    });
    // Phase 7: die zuletzt markierte Ansicht ist Ziel von Copy/Goto Line.
    textView_->SetSelectionChangedCallback([this]() {
        selectionView_ = View::Main;
        NotifyChanged();
    });
    filterView_->SetSelectionChangedCallback([this]() {
        selectionView_ = View::Filter;
        SyncMainViewToFilterLine();
        NotifyChanged();
    });
    textView_->SetContextMenuCallback([this](POINT screen) {
        selectionView_ = View::Main;
        if (viewContextMenuCallback_) {
            viewContextMenuCallback_(*this, View::Main, screen);
        }
    });
    filterView_->SetContextMenuCallback([this](POINT screen) {
        selectionView_ = View::Filter;
        if (viewContextMenuCallback_) {
            viewContextMenuCallback_(*this, View::Filter, screen);
        }
    });
    textView_->SetManualStallStatusChangedCallback([tag = logTag_](bool stalled) {
        if (stalled) {
            AVTAIL_LOG_WRN(tag + L"Manual navigation stalled: no line boundary found near the requested position");
        } else {
            AVTAIL_LOG_DBG(tag + L"Manual navigation no longer stalled");
        }
    });

    HWND target = container_;
    fileViewManager_->SetLineChangeCallback([target](const LineChangeEvent& event) {
        // Fires on FileWatchHandler's background thread (docs/Decisions.md
        // #11/#12) - TextViewControl is not thread-safe, so only a copy of
        // the event is handed over here; all real work happens back on the
        // UI thread in OnLineChange().
        auto* heapEvent = new LineChangeEvent(event);
        if (!PostMessageW(target, kLineChangeMessage, 0, reinterpret_cast<LPARAM>(heapEvent))) {
            delete heapEvent;
        }
    });

    // Zeilen-Filterung (docs/Decisions.md #20): vor Start(), da sich die
    // Engine als Line-Observer registriert. Der Event-Callback feuert auf dem
    // Worker-Thread der Engine - die Trefferansicht wird deshalb nur per
    // PostMessage benachrichtigt (gebuendelt, siehe filterMessagePosted_).
    // [14]: Wortgrenzen und Speicher fuer die Treffer - vor jedem Start neu
    // aus den Einstellungen (StartFilter...).
    lineFilter_ = std::make_unique<LineFilterEngine>(*fileViewManager_, CurrentSettings().wordBoundaries,
                                                     FilterStoreConfig());
    lineFilter_->SetLogTag(logTag_);
    filterSource_ = std::make_unique<FilterViewSource>(*lineFilter_, *fileViewManager_);
    // [20] "Hauptansicht": Treffer des Tab-Filters per Binaersuche in der
    // Ergebnisliste; verdraengte/zurueckgehaltene bleiben unmarkiert.
    textView_->SetHitSymbolProvider([this](std::int64_t fileOffset) -> std::optional<GutterSymbol> {
        if (!runExists_ || !lineFilter_) {
            return std::nullopt;
        }
        const std::optional<int> index = lineFilter_->HitFilterIndexAt(fileOffset);
        if (!index) {
            return std::nullopt;
        }
        return SymbolForElement(runShape_, *index);
    });
    filterView_->SetSource(filterSource_.get());
    lineFilter_->SetEventCallback([this, target, tag = logTag_](const FilterEvent& event) {
        if (event.listReset) {
            filterListResetPending_ = true;
        }
        if (event.scopedGroupsAborted != 0) {
            scopedAbortsPending_ += event.scopedGroupsAborted;
        }
        if (!filterMessagePosted_.exchange(true)) {
            if (!PostMessageW(target, kFilterChangeMessage, 0, 0)) {
                filterMessagePosted_ = false;
            }
        }
        if (log::IsEnabled(log::Level::Vbs)) {
            std::wstring what;
            if (event.listReset) what += L" reset";
            if (event.stateChanged) what += L" state";
            if (event.currentFileFinished) what += L" cf-end";
            if (event.evicted) what += L" evicted";
            if (event.resultsChanged) what += L" results";
            if (event.progress) what += L" progress";
            LogFilterStatus(tag, what.c_str(), event.status);
        }
    });

    // Kopf-/Eingabebereich der Filteransicht ([12] Phase 9).
    panel_ = std::make_unique<FilterPanel>();
    if (panel_->Create(container_, instance, uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)),
                       inputFont_ ? inputFont_ : static_cast<HFONT>(GetStockObject(ANSI_FIXED_FONT)))) {
        panel_->SetCommandCallback([this](FilterPanel::Command command) { OnPanelCommand(static_cast<int>(command)); });
        panel_->SetLibrary(library_);
    }
    // Ohne Kopfbereich im eingeklappten Zustand (Konfigurationsoption) nur
    // ein Anfasser unten in der Hauptansicht: Ziehen bzw. Klicken klappt die
    // Filteransicht wieder aus. Der Callback steht immer - die Option kann
    // sich zur Laufzeit aendern.
    textView_->SetGripCallback([this](int releaseY) {
        RECT client{};
        GetClientRect(container_, &client);
        if (releaseY < client.bottom - 2 * kMinPanePx) {
            splitterY_ = std::max(kMinPanePx, releaseY);
            splitterRatioDirty_ = true;
        }
        SetFilterViewVisible(true);
    });
    // Die Filteransicht startet eingeklappt.
    textView_->SetGripVisible(!filterViewVisible_ && !CollapsedKeepsHeader());
    SetTimer(container_, kHeaderTimerId, kHeaderRefreshMs, nullptr);
    UpdateFilterHeader();

    if (!fileViewManager_->Start()) {
        const DWORD error = GetLastError();
        Close();
        SetLastError(error);
        return false;
    }
    AVTAIL_LOG_DBG(logTag_ + L"View created for " + path_ + L", follow tail " + log::OnOff(followTail_));
    return true;
}

void FileTab::Close() {
    FilterGroupDialog::CloseFor(this);  // [20] Nachtrag: ohne Uebernahme.
    if (container_) {
        AVTAIL_LOG_DBG(logTag_ + L"View closed");
    }
    StopGotoThread();
    StopFindThread();  // [22] liest aus Datei und Engine.
    findActivity_.reset();
    // [18] Spool vor der Engine beenden - er ist bei ihr als Sink angemeldet.
    if (spool_) {
        spool_->Stop(FilterSpoolStop::TabClosed);
        spool_.reset();
    }
    if (panel_) {
        // Fenster vor dem Objekt abbauen - es verweist auf das Objekt.
        if (panel_->Handle()) {
            DestroyWindow(panel_->Handle());
        }
        panel_.reset();
    }
    if (fileViewManager_) {
        // Stop() joins FileWatchHandler's background thread, so no further
        // kLineChangeMessage can be posted after this returns - and
        // FileViewManager no longer calls the engine's line observer.
        fileViewManager_->Stop();
    }
    // Trefferansicht + Datenquelle vor der Engine abbauen - die Quelle
    // verweist auf sie. Die Engine joint ihren Worker im Destruktor.
    filterHeader_.reset();  // verweist auf die Trefferansicht.
    filterView_.reset();
    filterSource_.reset();
    lineFilter_.reset();
    // Erst jetzt kann garantiert nichts mehr nachkommen.
    DiscardPendingMessages();
    fileViewManager_.reset();
    textView_.reset();
    pendingManualWindowRequest_.reset();
    if (container_) {
        HWND container = container_;
        container_ = nullptr;
        DestroyWindow(container);
    }
}

void FileTab::SetBounds(const RECT& bounds) {
    if (container_) {
        // SWP_NOCOPYBITS: beim Verschieben (Tab-Leiste wechselt die Lage)
        // keine alten Bildinhalte mitnehmen - die Ansichten zeichnen neu.
        SetWindowPos(container_, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                     bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    }
}

void FileTab::Show(bool visible) {
    if (container_) {
        ShowWindow(container_, visible ? SW_SHOWNA : SW_HIDE);
    }
}

void FileTab::SwitchViewFocus() {
    // Aus der Hauptansicht in die Trefferansicht (klappt sie ggf. aus), von
    // ueberall sonst - Trefferansicht, Kopf-/Eingabebereich - in die
    // Hauptansicht (docs/Decisions.md #36).
    if (!textView_ || !filterView_) {
        return;
    }
    if (GetFocus() == textView_->Handle()) {
        SetFilterViewVisible(true);
        SetFocus(filterView_->Handle());
    } else {
        SetFocus(textView_->Handle());
    }
}

std::optional<std::int64_t> FileTab::ScrollPosition() const {
    if (!textView_ || textView_->IsAutoScroll()) {
        return std::nullopt;
    }
    return textView_->TopFileOffset();
}

bool FileTab::FilterTailChecked() const { return panel_ && panel_->IsTailChecked(); }

void FileTab::PresetFilterInput(const FilterGroup& group, bool tail) {
    if (!panel_) {
        return;
    }
    if (!group.entries.empty()) {
        panel_->LoadGroup(group);
    }
    panel_->SetTailChecked(tail);
    UpdateFilterHeader();
}

void FileTab::PresetFilterLayout(bool visible, double ratio) {
    if (ratio >= 0.0) {
        // Beim naechsten Layout aus dem Anteil neu berechnen (andere Hoehe
        // als die Quelle moeglich); splitterY_ > 0 verhindert die 60/40-
        // Vorgabe beim ersten Ausklappen.
        splitterRatio_ = ratio;
        splitterRatioDirty_ = false;
        splitterLayoutHeight_ = -1;
        splitterY_ = std::max(splitterY_, 1);
    }
    if (visible) {
        SetFilterViewVisible(true);
    } else {
        LayoutChildren();
    }
}

void FileTab::Focus() {
    if (textView_ && textView_->Handle()) {
        SetFocus(textView_->Handle());
    }
}

FilterStatus FileTab::CurrentFilterStatus() const {
    return lineFilter_ ? lineFilter_->Status() : FilterStatus{};
}

// [12] "Anzeige in Tabs": eine laufende CF-Suche hat Vorrang vor dem
// T-Symbol (sie zeigt T ueber ihre Farbe mit an). Pausierte Teiloperationen
// zeigen kein Symbol ([12]-Rueckfrage 9).
TabIndicators FileTab::Indicators(std::int64_t nowMs) {
    TabIndicators indicators;
    indicators.litBars = activity_.LitBars(nowMs);
    const FilterStatus status = CurrentFilterStatus();
    const bool tailRunning = status.tail == FilterPhaseState::Running;
    if (status.currentFile == FilterPhaseState::Running) {
        indicators.filter = tailRunning ? TabIndicators::Filter::CurrentFileWithTail
                                        : TabIndicators::Filter::CurrentFileOnly;
    } else if (tailRunning) {
        indicators.filter = TabIndicators::Filter::Tail;
    }
    indicators.paused = !IsFollowing() && CurrentSettings().pausedTabMarker;
    indicators.spool = IsSpooling();
    return indicators;
}

bool FileTab::HandleFilterHotkey(const MSG& msg) {
    if (!lineFilter_ || !panel_) {
        return false;
    }
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (msg.message == WM_SYSKEYDOWN) {
        // Alt+R/T/C/W/I: Optionen, auch waehrend der Eingabe - die
        // Eingabezeile behaelt den Fokus ([12]).
        switch (msg.wParam) {
            case 'R': panel_->ToggleOption(FilterPanel::Option::Regex); return true;
            case 'T': panel_->ToggleOption(FilterPanel::Option::Text); return true;
            case 'C': panel_->ToggleOption(FilterPanel::Option::IgnoreCase); return true;
            case 'W': panel_->ToggleOption(FilterPanel::Option::WholeWord); return true;
            case 'I': panel_->ToggleOption(FilterPanel::Option::Invert); return true;
            case VK_DOWN:
                if (GetFocus() == panel_->InputHandle()) {
                    panel_->ToggleList();
                    return true;
                }
                return false;
            default: return false;
        }
    }
    if (msg.message != WM_KEYDOWN) {
        return false;
    }
    switch (msg.wParam) {
        case VK_F8:
            // [22] Umbelegung (bis 2026-12 F4 / F3 / Ctrl+F8): F8 klappt die
            // Filteransicht ein/aus, Shift+F8 aktiviert die Eingabezeile
            // (klappt bei Bedarf aus). Ctrl+F8 bleibt frei - eine loeschende
            // Aktion laege sonst neben dem Umschalten der Ansicht.
            if (ctrl) {
                return false;
            }
            if (shift) {
                SetFilterViewVisible(true);
                panel_->FocusInput();
                return true;
            }
            SetFilterViewVisible(!filterViewVisible_);
            return true;
        case VK_F4:
            // Optional ([22] Konfigurationsoption): F4 wie F8. Alt+F4 und
            // Ctrl+F4 bleiben Windows-Standard.
            if (ctrl || shift || !CurrentSettings().filterViewKeyF4) {
                return false;
            }
            SetFilterViewVisible(!filterViewVisible_);
            return true;
        case VK_F6:
            // Zwischen Haupt- und Trefferansicht wechseln (#36); Shift+F6
            // ebenso - bei zwei Ansichten ist die Richtung egal.
            if (ctrl) {
                return false;
            }
            SwitchViewFocus();
            return true;
        case VK_F9:
            if (ctrl && shift) {
                // [22] Clear (bis 2026-12 Ctrl+F8): zur Laufsteuerung auf F9,
                // mit zwei Modifiern schwer versehentlich zu treffen.
                lineFilter_->ClearResults();
            } else if (ctrl) {
                PauseResumeFilter();
            } else if (shift) {
                StopFilter();
            } else {
                StartFilter();
            }
            return true;
        case VK_F7:
            if (ctrl) {
                return false;
            }
            if (shift) {
                // "Follow Filter Tail" durchschalten.
                panel_->CycleFollow();
                UpdateFilterHeader();
                return true;
            }
            panel_->SetTailChecked(!panel_->IsTailChecked());
            ToggleTail();
            return true;
        case 'D':
            if (!ctrl) {
                return false;
            }
            OnPanelCommand(static_cast<int>(shift ? FilterPanel::Command::Favorites
                                                  : FilterPanel::Command::AddFavorite));
            return true;
        case 'E':
            if (!ctrl || shift) {
                return false;
            }
            OnPanelCommand(static_cast<int>(FilterPanel::Command::EditGroup));
            return true;
        default:
            return false;
    }
}

FilterGroup FileTab::CurrentInputGroup() const {
    // Die aus der Liste gewaehlte Gruppe (auch mit mehreren Eintraegen) bzw.
    // die Eingabe ([12] "Eingabeverhalten").
    return panel_ ? panel_->CurrentGroup() : FilterGroup{};
}

std::optional<std::wstring> FileTab::ValidateInput(const FilterEntry& entry) const {
    if (entry.text.empty()) {
        return std::nullopt;
    }
    // Syntax des Ausdrucks samt Makros ([20]: Makros aus [13]).
    FilterGroup single;
    single.entries.push_back(entry);
    if (const auto problem = CheckFilterProgram(single.ToProgram(1, 1))) {
        return problem->message;
    }
    return std::nullopt;
}

std::optional<std::wstring> FileTab::ValidateGroup(const FilterGroup& group) const {
    const AppSettings& settings = CurrentSettings();
    const FilterProgram program = group.ToProgram(static_cast<std::uint32_t>(std::max(1, settings.scopedMaxLines)),
                                                  static_cast<std::uint32_t>(std::max(1, settings.scopedMaxOpenGroups)));
    const auto problem = CheckFilterProgram(program);
    if (!problem) {
        return std::nullopt;
    }
    if (problem->index >= group.entries.size()) {
        return FormatStr(IDS_SG_INVALID_GROUP, problem->message);
    }
    if (group.entries.size() == 1) {
        return problem->message;
    }
    return FormatStr(IDS_SG_INVALID_GROUP,
                     L"#" + std::to_wstring(problem->index + 1) + L" " + log::Quote(group.entries[problem->index].text) +
                         L": " + problem->message);
}

void FileTab::OnPanelCommand(int command) {
    switch (static_cast<FilterPanel::Command>(command)) {
        case FilterPanel::Command::Start:
            StartFilter();
            break;
        case FilterPanel::Command::PauseResume:
            PauseResumeFilter();
            break;
        case FilterPanel::Command::Stop:
            StopFilter();
            break;
        case FilterPanel::Command::Clear:
            // Laufende Teiloperationen laufen weiter ([12]).
            lineFilter_->ClearResults();
            break;
        case FilterPanel::Command::TailToggled:
            ToggleTail();
            break;
        case FilterPanel::Command::FollowChanged:
            break;  // UpdateFilterHeader() unten wendet es an.
        case FilterPanel::Command::Collapse:
            SetFilterViewVisible(!filterViewVisible_);
            break;
        case FilterPanel::Command::WordWrapToggled:
            SetFilterViewWordWrap(!IsFilterViewWordWrap());
            break;
        case FilterPanel::Command::AddFavorite:
            AddCurrentToFavorites();
            break;
        case FilterPanel::Command::Favorites:
            if (favoritesDialogCallback_) {
                favoritesDialogCallback_();
            }
            break;
        case FilterPanel::Command::EditGroup:
            EditGroup();
            break;
        case FilterPanel::Command::DropDown:
            panel_->ToggleList();
            break;
        case FilterPanel::Command::SpoolClicked:
            AcknowledgeSpool();  // [18] nur "gestoppt" - ein laufender Spool bleibt.
            break;
        case FilterPanel::Command::InputChanged:
            // Eine angezeigte Fehlermeldung folgt der Eingabe, bis der Fehler
            // behoben ist ([12]).
            if (expressionError_) {
                expressionError_ = ValidateInput(panel_->Entry());
            }
            break;
    }
    UpdateFilterHeader();
}

void FileTab::StartFilter(std::optional<FilterMode> forcedMode) {
    const FilterGroup group = CurrentInputGroup();
    if (group.entries.empty() || group.entries.front().text.empty()) {
        return;  // [12]: bei leerer Eingabe ohne Wirkung.
    }
    // Regulaere Ausdruecke vorher pruefen; bei einem Fehler startet nichts
    // und das Statuslabel zeigt ihn ([12]).
    // [20]: die ganze Gruppe samt Rollen und Makros.
    expressionError_ = ValidateGroup(group);
    if (expressionError_) {
        AVTAIL_LOG_INF(logTag_ + L"Filter not started: " + *expressionError_);
        UpdateFilterHeader();
        return;
    }
    AVTAIL_LOG_DBG(logTag_ + L"Filter requested from the input (config set " + log::Quote(configSetId_) +
                   (forcedMode ? L", mode forced" : L"") + L", filter tail " +
                   log::OnOff(panel_->IsTailChecked()) + L")");
    // [12] Rueckfrage 1: die ganze Datei, mit "Filter Tail" auch das Tail.
    const FilterMode mode = forcedMode ? *forcedMode
                            : panel_->IsTailChecked() ? FilterMode::CurrentFileAndTail
                                                      : FilterMode::CurrentFile;
    // Ohne Tail bleibt die Trefferansicht am Anfang der Ergebnisse.
    ApplyFollowPolicy(ModeHasTail(mode));
    const FilterResultStore::Config storeConfig = FilterStoreConfig();
    lineFilter_->SetConfig(CurrentSettings().wordBoundaries, storeConfig);
    lineFilter_->SetLineCountPass(CurrentSettings().filterLineCountPass);
    // [20]: Makros einmal beim Start - die Anzeige (Spalten, Export, Spool)
    // sieht dieselben Werte wie die Engine.
    FilterProgram program =
        group.ToProgram(static_cast<std::uint32_t>(std::max(1, CurrentSettings().scopedMaxLines)),
                        static_cast<std::uint32_t>(std::max(1, CurrentSettings().scopedMaxOpenGroups)));
    GetSystemTimeAsFileTime(&program.macroTime);
    const std::vector<FilterExpression> expressions = DisplayExpressions(program);
    const GroupShape shape = ShapeOf(program);
    // [16]: Gruppenspalten, Ausdrucksnummern und Zeitaufloesung gelten fuer
    // diesen Lauf - [18] ein laufender Spool uebernimmt sie mit der
    // Abschnittsmarke, die Start() ausloest.
    const FilterGroupScope groupScope = CurrentSettings().filterGroupScope == 1 ? FilterGroupScope::MainExpression
                                                                                : FilterGroupScope::AllExpressions;
    const std::size_t maxGroupColumns = static_cast<std::size_t>(std::max(0, CurrentSettings().filterMaxGroupColumns));
    const bool timeTenths = storeConfig.timeStepMs == 100;
    if (IsSpooling()) {
        spool_->SetNextRun(groupScope, maxGroupColumns, timeTenths);
    }
    if (lineFilter_->Start(mode, std::move(program))) {
        runExpressions_ = expressions;
        runGroupScope_ = groupScope;
        runMaxGroupColumns_ = maxGroupColumns;
        runTimeTenths_ = timeTenths;
        runShape_ = shape;
        filterView_->SetGroupShape(shape);
        filterView_->SetFilterExpressions(expressions, runGroupScope_, runMaxGroupColumns_, runTimeTenths_);
        runGroup_ = group;
        runExists_ = true;
        stoppedByUser_ = false;
        runPaused_ = false;
        rolledOver_ = false;
        lastHitTotal_ = 0;
        if (library_) {
            UseInFilterHistory(*library_, group);
        }
        SetFilterViewVisible(true);
        panel_->OnRunStarted();  // neue Editiersitzung, Liste aktualisieren.
    }
    UpdateFilterHeader();
}

FilterStatus FileTab::EffectiveFilterStatus() const {
    FilterStatus status = lineFilter_->Status();
    if (status.tail == FilterPhaseState::Paused && panel_ && !panel_->IsTailChecked()) {
        status.tail = FilterPhaseState::Inactive;
    }
    return status;
}

void FileTab::PauseResumeFilter() {
    // Pause/Fortsetzen wirken auf den ganzen Lauf ([12] Rueckfrage 2).
    const FilterStatus status = EffectiveFilterStatus();
    const bool running = status.currentFile == FilterPhaseState::Running || status.tail == FilterPhaseState::Running;
    const bool paused = status.currentFile == FilterPhaseState::Paused || status.tail == FilterPhaseState::Paused;
    if (running) {
        lineFilter_->PauseCurrentFile();
        lineFilter_->PauseTail();
        runPaused_ = true;
    } else if (paused) {
        const bool changed = !CurrentInputGroup().SameContent(runGroup_);
        if (changed && !ChangedWhilePausedHighlightsRestart()) {
            MessageBeep(MB_OK);  // "Fortsetzen" ist dann deaktiviert.
            return;
        }
        lineFilter_->ResumeCurrentFile();
        if (panel_->IsTailChecked()) {
            lineFilter_->ResumeTail();
        }
        runPaused_ = false;
    }
    UpdateFilterHeader();
}

void FileTab::StopFilter() {
    const FilterStatus status = lineFilter_->Status();
    auto active = [](FilterPhaseState state) {
        return state == FilterPhaseState::Running || state == FilterPhaseState::Paused;
    };
    if (!active(status.currentFile) && !active(status.tail)) {
        return;
    }
    // Stopp beendet den ganzen Lauf endgueltig; das Ergebnis bleibt ([12]).
    lineFilter_->StopCurrentFile();
    lineFilter_->StopTail();
    stoppedByUser_ = true;
    runPaused_ = false;
    UpdateFilterHeader();
}

void FileTab::ToggleTail() {
    // Der Haken wirkt sofort ([12] Phase 9, Rueckmeldung zur Pruefung):
    // - abwaehlen: das Tail-Filtern endet (in der Engine pausiert, damit ein
    //   Wiederanwaehlen die Luecke markieren kann),
    // - anwaehlen: ein so pausiertes Tail laeuft weiter; in einem Lauf ohne
    //   Tail wird es zugeschaltet (LineFilterEngine::EnableTail()).
    // Ohne aktive Suche (Rueckmeldung zur Pruefung, "Filter Tail" als Button)
    // wechselt Anwaehlen direkt in den Tail-Modus: mit unveraenderter Eingabe
    // laeuft der bisherige Lauf als reines Tail weiter (die Liste bleibt),
    // sonst startet ein neuer Lauf nur mit Tail.
    const FilterStatus status = lineFilter_->Status();
    bool activated = false;
    if (!panel_->IsTailChecked()) {
        if (status.tail == FilterPhaseState::Running) {
            lineFilter_->PauseTail();
        }
    } else if (status.tail == FilterPhaseState::Paused) {
        if (!runPaused_) {
            lineFilter_->ResumeTail();
        }
        activated = true;
    } else if (status.tail == FilterPhaseState::Inactive) {
        const bool searchActive =
            status.currentFile == FilterPhaseState::Running || status.currentFile == FilterPhaseState::Paused;
        if (searchActive || (runExists_ && CurrentInputGroup().SameContent(runGroup_))) {
            activated = lineFilter_->EnableTail();
            if (activated) {
                stoppedByUser_ = false;
                runPaused_ = false;
            }
        }
        if (!activated && !searchActive) {
            StartFilter(FilterMode::Tail);
            const FilterPhaseState tail = lineFilter_->Status().tail;
            activated = tail == FilterPhaseState::Running || tail == FilterPhaseState::Paused;
        }
    }
    const FilterPhaseState tail = EffectiveFilterStatus().tail;
    ApplyFollowPolicy(tail == FilterPhaseState::Running || tail == FilterPhaseState::Paused);
    if (activated && panel_->FollowMode() == FilterPanel::Follow::Auto) {
        // "Follow Filter Tail" grau: vom Benutzer zugeschaltetes Tail springt
        // ans Ende und folgt.
        filterView_->ShowEnd();
    }
    UpdateFilterHeader();
}

void FileTab::ApplyFollowPolicy(bool tailActive) {
    if (!filterView_ || !panel_) {
        return;
    }
    FilterResultView::FollowPolicy policy = FilterResultView::FollowPolicy::Never;
    if (tailActive) {
        switch (panel_->FollowMode()) {
            case FilterPanel::Follow::Auto: policy = FilterResultView::FollowPolicy::Auto; break;
            case FilterPanel::Follow::Always: policy = FilterResultView::FollowPolicy::Always; break;
            case FilterPanel::Follow::Never: policy = FilterResultView::FollowPolicy::Never; break;
        }
    }
    filterView_->SetFollowPolicy(policy);
}

void FileTab::RefreshFilterList() {
    if (panel_) {
        panel_->RefreshList();
    }
}

void FileTab::EditGroup() {
    // [20] Nachtrag: hoechstens ein Gruppendialog - ist er offen (auch fuer
    // einen anderen Tab), wird er nur nach vorn geholt.
    if (FilterGroupDialog::OpenTarget()) {
        FilterGroupDialog::Activate();
        return;
    }
    // [20] "Aufruf und Uebernahme": die gewaehlte Gruppe bzw. die Eingabe
    // als Liste mit einem Element.
    FilterGroup group = CurrentInputGroup();
    if (group.entries.size() == 1 && group.entries.front().text.empty()) {
        group.entries.clear();
    }
    // Ein Favorit des Satzes (keine Referenz): "Update favorite".
    int favoriteIndex = -1;
    if (library_ && !group.id.empty()) {
        for (std::size_t i = 0; i < library_->favorites.size(); ++i) {
            if (library_->favorites[i].id == group.id && !library_->favorites[i].IsReference()) {
                favoriteIndex = static_cast<int>(i);
                break;
            }
        }
    }
    const auto option = !library_ ? FilterGroupDialog::FavoriteOption::None
                        : favoriteIndex >= 0 ? FilterGroupDialog::FavoriteOption::Update
                                             : FilterGroupDialog::FavoriteOption::Save;
    FilterGroupDialog::Params params;
    params.instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(container_, GWLP_HINSTANCE));
    params.owner = GetAncestor(container_, GA_ROOT);
    params.uiFont = uiFont_;
    params.inputFont = inputFont_;
    params.history = library_;
    params.initial = group;
    params.favoriteOption = option;
    params.defaultMaxLines = std::max(1, CurrentSettings().scopedMaxLines);
    const std::size_t slash = path_.find_last_of(L"\\/");
    params.titleSuffix = slash == std::wstring::npos ? path_ : path_.substr(slash + 1);
    // [20] Nachtrag: nicht modal, an diesen Tab gebunden.
    FilterGroupDialog::Show(params, this, [this](const FilterGroupDialog::Result& result) { OnGroupEdited(result); });
}

void FileTab::OnGroupEdited(const FilterGroupDialog::Result& result) {
    if (result.group.entries.empty()) {
        return;
    }
    // Der Ausgangsstand als Favorit des Satzes (keine Referenz) - erst jetzt
    // bestimmt: die Favoriten koennen sich geaendert haben, waehrend der
    // Dialog offen war. "Save as new" legt immer einen neuen an.
    int favoriteIndex = -1;
    if (library_ && !result.asNew && !result.origin.id.empty()) {
        for (std::size_t i = 0; i < library_->favorites.size(); ++i) {
            if (library_->favorites[i].id == result.origin.id && !library_->favorites[i].IsReference()) {
                favoriteIndex = static_cast<int>(i);
                break;
            }
        }
    }
    FilterGroup edited = result.group;
    if (result.favorite && library_) {
        if (favoriteIndex >= 0) {
            edited.id = result.origin.id;
            library_->favorites[static_cast<std::size_t>(favoriteIndex)] = edited;
            ActiveConfigStore().SaveConfigSetFavorites(configSetId_, library_->favorites);
            if (favoriteUpdatedCallback_) {
                favoriteUpdatedCallback_();
            }
        } else {
            edited.id.clear();  // ein neuer Favorit.
            if (AddToFilterFavorites(*library_, configSetId_, edited) && !library_->favorites.empty()) {
                edited = library_->favorites.back();
                if (favoriteAddedCallback_) {
                    favoriteAddedCallback_(edited);
                }
            }
        }
    } else if (favoriteIndex < 0) {
        edited.id.clear();  // ad hoc: kein Favorit.
    }
    // In die Eingabezeile und den Verlauf - wirksam beim naechsten Start.
    // [20] Nachtrag: OK ersetzt den Ausgangsstand im Verlauf.
    if (library_) {
        if (result.asNew) {
            UseInFilterHistory(*library_, edited);
        } else {
            ReplaceInFilterHistory(*library_, result.origin, edited);
        }
    }
    panel_->RefreshList();
    panel_->ChooseGroup(edited, !edited.id.empty() && (result.favorite || favoriteIndex >= 0));
    expressionError_.reset();
    AVTAIL_LOG_INF(logTag_ + L"Filter group edited: " + std::to_wstring(edited.entries.size()) + L" element(s), " +
                   (edited.IsScoped() ? L"scoped group" : L"list of expressions") +
                   (result.asNew ? L", stored as a new group" : L", replaces the edited group") +
                   (result.favorite ? L", saved as favorite" : L""));
    UpdateFilterHeader();
}

void FileTab::AddCurrentToFavorites() {
    const FilterGroup group = CurrentInputGroup();
    if (group.entries.empty() || group.entries.front().text.empty() || !library_) {
        return;
    }
    // Nur syntaktisch korrekte Ausdruecke; sonst Fehleranzeige und die
    // Eingabezeile blinkt 3x ([12]).
    expressionError_ = ValidateInput(group.entries.front());
    if (expressionError_) {
        panel_->FlashInput();
        UpdateFilterHeader();
        return;
    }
    // Angefuegt wird am Ende der Favoriten - im offenen Favoriten-Dialog
    // ebenso (Rueckmeldung zu Phase 11).
    if (AddToFilterFavorites(*library_, configSetId_, group) && favoriteAddedCallback_ && !library_->favorites.empty()) {
        favoriteAddedCallback_(library_->favorites.back());
    }
    panel_->RefreshList();
    UpdateFilterHeader();
}

void FileTab::UpdateFilterHeader() {
    if (!panel_ || !lineFilter_) {
        return;
    }
    const FilterStatus status = EffectiveFilterStatus();
    const std::int64_t now = static_cast<std::int64_t>(GetTickCount64());
    auto active = [](FilterPhaseState state) {
        return state == FilterPhaseState::Running || state == FilterPhaseState::Paused;
    };
    const bool running = status.currentFile == FilterPhaseState::Running || status.tail == FilterPhaseState::Running;
    const bool paused = !running && (status.currentFile == FilterPhaseState::Paused ||
                                     status.tail == FilterPhaseState::Paused);

    // Treffer-Durchsatz: die wahre Gesamtzahl (inkl. verdraengter) - ein
    // Neustart oder Abloeschen setzt die Basis zurueck.
    const std::uint64_t total = status.hitCount + status.evictedHitCount;
    if (total > lastHitTotal_) {
        filterActivity_.OnLinesAppended(now, static_cast<std::size_t>(total - lastHitTotal_));
    }
    lastHitTotal_ = total;

    FilterPanel::HeaderState state;
    if (active(status.currentFile)) {
        state.symbol = active(status.tail) ? TabIndicators::Filter::CurrentFileWithTail
                                           : TabIndicators::Filter::CurrentFileOnly;
    } else if (active(status.tail)) {
        state.symbol = TabIndicators::Filter::Tail;
    }
    state.symbolPaused = paused;  // Rueckfrage 6: pausiert grau.
    ApplyFollowPolicy(active(status.tail));
    // Rueckfrage 7: grau ohne laufende Filteroperation; sonst der
    // Treffer-Durchsatz (ohne Treffer dunkel). "Grau nach 10 s ohne Aenderung
    // der Datei" gilt nur, solange allein das Tail filtert - die Suche ueber
    // die Datei aendert sie nicht, liefert aber Treffer (Rueckmeldung zur
    // Pruefung: blieb dabei grau).
    const bool onlyTail = status.currentFile != FilterPhaseState::Running;
    if (!running || (onlyTail && activity_.IsIdle(now))) {
        state.litBars = ActivityMeter::kIdle;
    } else {
        state.litBars = std::max(0, filterActivity_.LitBars(now));
    }
    state.run = running ? FilterPanel::Run::Running : paused ? FilterPanel::Run::Paused : FilterPanel::Run::Ready;
    const bool changed = runExists_ && !CurrentInputGroup().SameContent(runGroup_);
    const bool highlightRestart = ChangedWhilePausedHighlightsRestart();
    state.resumeEnabled = !(paused && changed) || highlightRestart;
    state.highlightRestart = paused && changed && highlightRestart;
    state.stopEnabled = running || paused;
    if (expressionError_) {
        state.status = FormatStr(IDS_FP_STATUS_ERROR, *expressionError_);
        state.statusError = true;
    } else {
        FilterStatusLine line;
        line.status = status;
        line.paused = paused;
        line.stopped = stoppedByUser_ && !running && !paused;
        line.rolledOver = rolledOver_;
        state.status = FilterStatusText(line);
    }
    state.expanded = filterViewVisible_;
    state.addEnabled = !panel_->Entry().text.empty();
    state.wordWrap = IsFilterViewWordWrap();
    FillSpoolHeader(spool_.get(), state);
    panel_->Update(state);
}

LRESULT CALLBACK FileTab::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* created = reinterpret_cast<FileTab*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        created->container_ = hwnd;
    }
    auto* self = reinterpret_cast<FileTab*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->container_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT FileTab::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    HWND hwnd = container_;
    switch (msg) {
        case WM_SIZE:
            LayoutChildren();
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
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        case WM_LBUTTONDOWN:
            if (IsOverSplitter(static_cast<short>(HIWORD(lParam)))) {
                splitterDragging_ = true;
                SetCapture(hwnd);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (splitterDragging_) {
                const int newY = static_cast<short>(HIWORD(lParam)) - kSplitterPx / 2;
                if (newY == splitterY_) {
                    return 0;
                }
                splitterY_ = newY;
                splitterRatioDirty_ = true;
                LayoutChildren();
                // Sofort neu zeichnen: WM_PAINT kaeme erst, wenn keine
                // Mausmeldungen mehr anstehen - waehrend des Ziehens also
                // nie, und die verschobenen Bereiche blieben als Artefakte
                // stehen, bis der Trenner losgelassen wird (#37).
                RedrawWindow(hwnd, nullptr, nullptr, RDW_UPDATENOW | RDW_ERASENOW | RDW_ALLCHILDREN);
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if (splitterDragging_) {
                splitterDragging_ = false;
                if (msg == WM_LBUTTONUP) {
                    ReleaseCapture();
                }
            }
            return 0;
        case WM_SETFOCUS:
            // The container itself never displays anything and has no use
            // for keyboard input - hand focus on to the main view (same
            // reasoning as the main window's WM_SETFOCUS).
            Focus();
            return 0;
        case kLineChangeMessage:
            // Takes ownership of the heap-allocated event the background
            // thread posted (see the SetLineChangeCallback() lambda in Open()).
            OnLineChange(std::unique_ptr<LineChangeEvent>(reinterpret_cast<LineChangeEvent*>(lParam)));
            return 0;
        case kFilterChangeMessage:
            OnFilterChange();
            return 0;
        case kGotoDoneMessage:
            OnGotoDone(wParam != 0);
            return 0;
        case kFindDoneMessage:
            OnFindDone();
            return 0;
        case kSpoolChangeMessage:
            OnSpoolChange();
            return 0;
        case WM_TIMER:
            if (wParam == kHeaderTimerId) {
                UpdateFilterHeader();  // Aktivitaetsanzeige, Status.
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void FileTab::LayoutChildren() {
    LayoutViews();
    RepositionFindActivity();  // [22]
}

void FileTab::LayoutViews() {
    if (!container_ || !textView_ || !textView_->Handle()) {
        return;
    }
    RECT client{};
    GetClientRect(container_, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    const int headerHeight = panel_ ? panel_->HeaderHeight() : 0;
    const int panelHeight = panel_ ? panel_->FullHeight() : 0;
    // [14] Hinweisleiste unter der Hauptansicht: verkleinert sie, damit die
    // letzte Zeile erreichbar und lesbar bleibt.
    const int bannerHeight = bannerShown_ && banner_ ? banner_->Height() : 0;
    auto placeMain = [&](int mainHeight) {
        const int viewHeight = std::max(0, mainHeight - bannerHeight);
        SetWindowPos(textView_->Handle(), nullptr, 0, 0, width, viewHeight, SWP_NOZORDER | SWP_NOACTIVATE);
        if (banner_ && banner_->Handle()) {
            if (bannerHeight > 0) {
                SetWindowPos(banner_->Handle(), nullptr, 0, viewHeight, width, std::min(bannerHeight, mainHeight),
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            } else {
                ShowWindow(banner_->Handle(), SW_HIDE);
            }
        }
    };
    if (!filterViewVisible_ || !filterView_ || !filterView_->Handle()) {
        // Eingeklappt ([12] Phase 9): der Kopfbereich bleibt unten sichtbar -
        // bzw. (Konfigurationsoption) nur ein Anfasser in der Hauptansicht.
        const bool header = panel_ && CollapsedKeepsHeader();
        const int mainHeight = header ? std::max(0, height - headerHeight) : height;
        placeMain(mainHeight);
        if (panel_) {
            if (header) {
                panel_->SetBounds(0, mainHeight, width, /*withInput=*/false);
            } else {
                ShowWindow(panel_->Handle(), SW_HIDE);
            }
        }
        return;
    }
    // Ausgeklappt: Hauptansicht, Trenner, Kopf- und Eingabebereich,
    // Trefferansicht.
    const int below = kSplitterPx + panelHeight;
    const int available = height - below;
    // Fenstergroesse geaendert (auch Maximieren/Wiederherstellen, auch
    // waehrend die Filteransicht eingeklappt war): die zuletzt gewaehlte
    // Aufteilung relativ uebernehmen statt die Hoehe der Hauptansicht
    // beizubehalten. Das Begrenzen unten veraendert den Anteil nicht - nach
    // Verkleinern und erneutem Vergroessern stimmt die Aufteilung wieder.
    if (height != splitterLayoutHeight_ && !splitterRatioDirty_ && splitterRatio_ >= 0.0 && available > 0) {
        splitterY_ = static_cast<int>(std::lround(splitterRatio_ * available));
    }
    if (height >= 2 * kMinPanePx + below) {
        splitterY_ = std::clamp(splitterY_, kMinPanePx, height - below - kMinPanePx);
    } else {
        splitterY_ = std::max(0, available / 2);
    }
    if ((splitterRatioDirty_ || splitterRatio_ < 0.0) && available > 0) {
        splitterRatio_ = static_cast<double>(splitterY_) / available;
        splitterRatioDirty_ = false;
    }
    splitterLayoutHeight_ = height;
    placeMain(splitterY_);
    if (panel_) {
        panel_->SetBounds(0, splitterY_ + kSplitterPx, width, /*withInput=*/true);
    }
    int filterTop = splitterY_ + below;
    if (filterHeader_ && filterHeader_->Handle()) {
        const int headerPx = std::min(filterHeader_->HeightPx(), std::max(0, height - filterTop));
        SetWindowPos(filterHeader_->Handle(), nullptr, 0, filterTop, width, headerPx,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        filterTop += headerPx;
    }
    SetWindowPos(filterView_->Handle(), nullptr, 0, filterTop, width, std::max(0, height - filterTop),
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

FileTab::View FileTab::TargetView() const {
    const HWND focus = GetFocus();
    if (filterView_ && focus == filterView_->Handle()) {
        return View::Filter;
    }
    if (textView_ && focus == textView_->Handle()) {
        return View::Main;
    }
    return selectionView_ == View::Filter && filterViewVisible_ ? View::Filter : View::Main;
}

TextViewBase& FileTab::ViewOf(View view) const {
    if (view == View::Filter) {
        return *filterView_;
    }
    return *textView_;
}

HWND FileTab::ViewHandle(View view) const {
    return ViewOf(view).Handle();
}

bool FileTab::HasSelection(View view) const {
    return textView_ && filterView_ && ViewOf(view).HasCopyableSelection();
}

std::vector<std::wstring> FileTab::CollectEditSelection(View view, std::wstring& lineText) {
    TextViewBase& source = ViewOf(view);
    const std::optional<std::int64_t> key = source.EditLineKey();
    lineText = source.EditLineText().value_or(std::wstring());
    if (view == View::Main && key) {
        // Aus der Datei: ohne das "..." der noch nicht abgeschlossenen
        // letzten Zeile, in der aktuellen Kodierung (wie Phase 7).
        const DecoderConfig config = fileViewManager_->CurrentDecoderConfig();
        FileLineScanner scanner(path_, config, FileLineScanner::kBlockBytes, fileViewManager_->MaxLineBytes());
        scanner.ForEachLine(*key, [&](TextLine& line) {
            line.isLeftover = false;
            lineText = DecodeLineText(line, config);
            return false;
        });
    }
    // [12] Phase 8: jeder Bereich eine eigene Zeile, in der Reihenfolge der
    // Position; auf den Text geklemmt.
    std::vector<std::wstring> pieces;
    for (const CharSelection::Range& range : source.EditSelectionRanges()) {
        const std::size_t start = std::min(range.start, lineText.size());
        const std::size_t end = std::min(range.end, lineText.size());
        if (start < end) {
            pieces.push_back(lineText.substr(start, end - start));
        }
    }
    return pieces;
}

std::optional<std::vector<std::wstring>> FileTab::CollectSelectedLines(View view, HWND owner,
                                                                       std::vector<FilterResultEntry>* entries) {
    std::vector<std::wstring> texts;
    const DecoderConfig config = fileViewManager_->CurrentDecoderConfig();
    std::int64_t bytes = 0;
    bool confirmed = false;
    bool aborted = false;
    // [12] Rueckfrage 10: bis copyConfirmBytes direkt, darueber erst nach
    // einer Rueckfrage (einmal je Kopiervorgang).
    const std::int64_t confirmBytes = CurrentSettings().copyConfirmBytes;
    auto withinLimit = [&](std::size_t lineBytes) {
        bytes += static_cast<std::int64_t>(lineBytes);
        if (bytes > confirmBytes && !confirmed) {
            const std::wstring question = FormatStr(IDS_COPY_CONFIRM_LARGE, FormatFileSize(confirmBytes));
            if (MessageBoxW(owner, question.c_str(), LoadStr(IDS_APP_NAME).c_str(),
                            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
                aborted = true;
                return false;
            }
            confirmed = true;
        }
        return true;
    };

    const std::vector<LineSelection::Range> ranges = ViewOf(view).Selection().Ranges();
    if (view == View::Main) {
        // Direkt aus der Datei - die Markierung kann weit ueber den
        // geladenen Anzeigepuffer hinausreichen ([12] Rueckfrage 10).
        FileLineScanner scanner(path_, config, FileLineScanner::kBlockBytes, fileViewManager_->MaxLineBytes());
        for (const LineSelection::Range& range : ranges) {
            scanner.ForEachLine(range.start, [&](TextLine& line) {
                if (line.fileOffset >= range.end || !withinLimit(line.bytes.size())) {
                    return false;
                }
                // Die noch nicht abgeschlossene letzte Zeile ohne das "..."
                // der Anzeige ([12] Rueckfrage 9).
                line.isLeftover = false;
                texts.push_back(DecodeLineText(line, config));
                return true;
            });
            if (aborted) {
                return std::nullopt;
            }
        }
        return texts;
    }

    // Trefferansicht: die Treffer in den markierten Bereichen, ohne Marker.
    constexpr std::size_t kBatch = 1000;
    for (const LineSelection::Range& range : ranges) {
        std::size_t index = filterSource_->LowerBound(range.start);
        bool done = false;
        while (!done) {
            const FilterResultView::Source::Window window = filterSource_->CopyWindow(index, kBatch);
            if (window.hits.empty()) {
                break;
            }
            std::vector<FilterResultEntry> hits;
            for (const FilterResultEntry& hit : window.hits) {
                if (hit.fileOffset >= range.end) {
                    done = true;
                    break;
                }
                if (!hit.IsMarker()) {
                    if (!withinLimit(hit.lineLength)) {
                        return std::nullopt;
                    }
                    hits.push_back(hit);
                    if (entries) {
                        entries->push_back(hit);
                    }
                }
            }
            for (std::wstring& text : filterSource_->LoadTexts(hits)) {
                texts.push_back(std::move(text));
            }
            index = window.first + window.hits.size();
        }
    }
    return texts;
}

void FileTab::SelectAll(View view) {
    if (!textView_ || !filterView_) {
        return;
    }
    TextViewBase& target = ViewOf(view);
    if (target.SelectAllEditText()) {
        return;
    }
    if (view == View::Main) {
        // Vom Dateianfang bis zum Anfang der letzten Zeile (der Folge-Puffer
        // reicht immer bis zum Dateiende); kopiert wird direkt aus der Datei.
        const std::optional<std::int64_t> last = textView_->LastLineOffset();
        if (!last) {
            return;
        }
        textView_->SelectSpanByKeys(0, *last, false);
        selectionView_ = View::Main;
        NotifyChanged();
        return;
    }
    // Trefferansicht: vom ersten bis zum letzten Treffer, Marker an den
    // Enden ausgenommen (sie sind ohnehin nicht markierbar). Ohne Mitfuehren
    // der Hauptansicht - sie bliebe sonst am letzten Treffer stehen.
    const std::size_t total = filterSource_->CopyWindow(0, 0).totalCount;
    auto hitAt = [this](std::size_t index) -> std::optional<FilterResultEntry> {
        const FilterResultView::Source::Window window = filterSource_->CopyWindow(index, 1);
        if (window.hits.empty()) {
            return std::nullopt;
        }
        return window.hits.front();
    };
    std::optional<FilterResultEntry> first;
    for (std::size_t i = 0; i < total; ++i) {
        first = hitAt(i);
        if (!first || !first->IsMarker()) {
            break;
        }
    }
    std::optional<FilterResultEntry> last;
    for (std::size_t i = total; i > 0; --i) {
        last = hitAt(i - 1);
        if (!last || !last->IsMarker()) {
            break;
        }
    }
    if (!first || !last || first->IsMarker() || last->IsMarker()) {
        return;
    }
    filterView_->SelectSpanByKeys(first->fileOffset, last->fileOffset, false);
    selectionView_ = View::Filter;
    NotifyChanged();
}

FilterExportSource FileTab::ExportSource() const {
    FilterExportSource source;
    source.sourcePath = path_;
    source.decoder = fileViewManager_->CurrentDecoderConfig();
    source.filters = runExpressions_;
    source.groupScope = runGroupScope_;
    source.maxGroupColumns = runMaxGroupColumns_;
    return source;
}

FilterExportColumns FileTab::ExportColumns() const {
    // Dieselben Gruppenspalten wie die Anzeige - aus denselben Regeln.
    return MakeExportColumns(LoadStr(IDS_FC_LINE), LoadStr(IDS_FC_TIME), LoadStr(IDS_FC_TEXT), runExpressions_,
                             runGroupScope_, runMaxGroupColumns_, runTimeTenths_);
}

void FileTab::CopySelection(View view, bool withHighlighting, HWND owner, bool textOnly) {
    if (!HasSelection(view)) {
        return;
    }
    TextViewBase& source = ViewOf(view);
    source.SetBusy(true);
    HCURSOR previousCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    // Edit-Modus: die markierten Zeichenbereiche der Zeile; sonst die
    // markierten Zeilen. Fuer das Highlighting der Bereiche werden die
    // Segmente der ganzen Zeile auf den Bereich zugeschnitten.
    std::wstring editLineText;
    const bool editing = source.IsEditing();
    // [16] "Kopieren": aus der Trefferansicht die sichtbaren Spalten, TAB-
    // getrennt vor dem Zeilentext - ausser bei "Nur Fundtext", "Copy Text
    // Only" oder der Option "Nur Zeilentext kopieren".
    const bool withColumns = view == View::Filter && !editing && !textOnly && filterView_->HasVisibleColumns() &&
                             !CurrentSettings().filterCopyLineTextOnly;
    std::vector<FilterResultEntry> entries;
    const std::optional<std::vector<std::wstring>> lines =
        editing ? std::optional<std::vector<std::wstring>>(CollectEditSelection(view, editLineText))
                : CollectSelectedLines(view, owner, withColumns ? &entries : nullptr);
    std::vector<std::vector<std::wstring>> cells;
    if (withColumns && lines && entries.size() == lines->size()) {
        cells.reserve(lines->size());
        for (std::size_t i = 0; i < lines->size(); ++i) {
            cells.push_back(filterView_->VisibleCells(entries[i], (*lines)[i]));
        }
    }
    const std::vector<CharSelection::Range> editRanges = editing ? source.EditSelectionRanges()
                                                                 : std::vector<CharSelection::Range>{};
    bool ok = true;
    bool tooLargeForHtml = false;
    const std::size_t htmlMaxChars = CurrentSettings().copyHtmlMaxChars;
    if (lines) {
        // [12] Rueckfrage 8: Zeilen mit CRLF verbunden, nach der letzten
        // keines.
        std::wstring text;
        for (std::size_t i = 0; i < lines->size(); ++i) {
            if (i > 0) {
                text += L"\r\n";
            }
            if (i < cells.size()) {
                // Leere Zellen bleiben als leerer Wert, die TABs erhalten.
                for (const std::wstring& cell : cells[i]) {
                    text += cell;
                    text += L'\t';
                }
            }
            text += (*lines)[i];
        }
        // "Copy with Highlighting": zusaetzlich HTML, mit dem Highlighting
        // genau so, wie die Ansicht es zeigt (dieselben Regeln) - in ihrer
        // Grundschrift. Die Markierungsfarbe gehoert nicht dazu.
        std::string html;
        if (withHighlighting && text.size() <= htmlMaxChars) {
            std::vector<HtmlLine> htmlLines;
            htmlLines.reserve(lines->size());
            if (editing) {
                const std::vector<StyledSegment> segments =
                    highlightRules_ ? highlightRules_->ComputeStyledSegments(editLineText) : std::vector<StyledSegment>{};
                for (const CharSelection::Range& range : editRanges) {
                    const std::size_t start = std::min(range.start, editLineText.size());
                    const std::size_t end = std::min(range.end, editLineText.size());
                    if (start >= end) {
                        continue;
                    }
                    HtmlLine piece{editLineText.substr(start, end - start), {}};
                    for (const StyledSegment& segment : segments) {
                        const std::size_t from = std::max(segment.start, start);
                        const std::size_t to = std::min(segment.start + segment.length, end);
                        if (from < to) {
                            piece.segments.push_back(StyledSegment{from - start, to - from, segment.style});
                        }
                    }
                    htmlLines.push_back(std::move(piece));
                }
            } else {
                for (const std::wstring& lineText : *lines) {
                    htmlLines.push_back(HtmlLine{lineText, highlightRules_
                                                               ? highlightRules_->ComputeStyledSegments(lineText)
                                                               : std::vector<StyledSegment>{}});
                }
            }
            const std::wstring& face = source.FontFace().empty() ? TextViewBase::DefaultFontFace() : source.FontFace();
            if (!cells.empty()) {
                std::vector<HtmlTableRow> rows;
                rows.reserve(htmlLines.size());
                for (std::size_t i = 0; i < htmlLines.size(); ++i) {
                    rows.push_back(HtmlTableRow{i < cells.size() ? cells[i] : std::vector<std::wstring>{},
                                                std::move(htmlLines[i])});
                }
                html = BuildClipboardHtmlTable(rows, face, source.FontPointSize());
            } else {
                html = BuildClipboardHtml(htmlLines, face, source.FontPointSize());
            }
        }
        ok = CopyTextToClipboard(owner, text, html.empty() ? nullptr : &html);
        tooLargeForHtml = withHighlighting && text.size() > htmlMaxChars;
    }
    SetCursor(previousCursor);
    source.SetBusy(false);
    if (!ok) {
        MessageBoxW(owner, LoadStr(IDS_COPY_FAILED).c_str(), LoadStr(IDS_APP_NAME).c_str(), MB_OK | MB_ICONERROR);
    } else if (tooLargeForHtml) {
        const std::wstring message = FormatStr(IDS_COPY_HTML_TOO_LARGE, FormatFileSize(static_cast<std::int64_t>(htmlMaxChars)));
        MessageBoxW(owner, message.c_str(), LoadStr(IDS_APP_NAME).c_str(), MB_OK | MB_ICONINFORMATION);
    }
}

void FileTab::GotoLine(View view, const GotoLineRequest& request) {
    if (!textView_ || !filterView_) {
        return;
    }
    // "Goto Line" beendet den Edit-Modus ([12] Phase 8, Rueckfrage 1).
    textView_->ExitEditMode();
    filterView_->ExitEditMode();
    if (view == View::Filter) {
        GotoLineInFilterView(request);
        return;
    }
    // Aktuelle Zeile: das zuletzt bewegte Ende der Markierung, sonst die
    // letzte Zeile der Datei ([12] Rueckfrage 1).
    const auto current = textView_->Selection().Current();
    const std::optional<std::int64_t> from = current ? std::optional<std::int64_t>(current->start)
                                                      : textView_->LastLineOffset();
    if (!from) {
        return;
    }
    StopGotoThread();
    gotoRequest_ = request;
    gotoFrom_ = *from;
    gotoCancel_ = false;
    textView_->SetBusy(true);
    // Zaehlen direkt in der Datei statt den Anzeigepuffer schrittweise
    // nachzuladen ([12] Rueckfrage 6) - die Anzeige bleibt bis zum Ziel
    // unveraendert.
    const std::wstring path = path_;
    const DecoderConfig config = fileViewManager_->CurrentDecoderConfig();
    const std::size_t maxLineBytes = fileViewManager_->MaxLineBytes();
    const HWND container = container_;
    const std::int64_t start = *from;
    const std::int64_t delta = request.delta;
    gotoThread_ = std::thread([this, path, config, maxLineBytes, container, start, delta]() {
        FileLineScanner scanner(path, config, FileLineScanner::kBlockBytes, maxLineBytes);
        std::int64_t result = start;
        const FileLineScanner::Status status = scanner.SeekLines(start, delta, result, &gotoCancel_);
        gotoResult_ = result;
        PostMessageW(container, kGotoDoneMessage, status == FileLineScanner::Status::Ok ? 1 : 0, 0);
    });
}

void FileTab::OnGotoDone(bool ok) {
    StopGotoThread();
    textView_->SetBusy(false);
    if (!ok) {
        return;  // abgebrochen (ESC) oder Datei nicht lesbar - Anzeige bleibt.
    }
    const std::int64_t target = gotoResult_;
    // Markieren haelt das Folgen an ([12] Rueckfrage 4); der Sprung selbst
    // markiert die Zielzeile bzw. den Bereich - so ist sie die neue aktuelle
    // Zeile und Enter im naechsten Goto springt von dort weiter.
    textView_->SetAutoScroll(false);
    if (gotoRequest_.selectRange) {
        textView_->SelectSpanByKeys(gotoFrom_, target, gotoRequest_.extendSelection);
    } else {
        textView_->SelectLineByKey(target, gotoRequest_.extendSelection);
    }
    selectionView_ = View::Main;
    textView_->ShowLineCentered(target);
    NotifyChanged();
}

void FileTab::CancelGoto() {
    gotoCancel_ = true;
}

void FileTab::StopGotoThread() {
    if (gotoThread_.joinable()) {
        gotoCancel_ = true;
        gotoThread_.join();
    }
}

// --- [22] Find Text ---

std::optional<std::int64_t> FileTab::CurrentLineOffset(View view) const {
    if (!textView_ || !filterView_) {
        return std::nullopt;
    }
    const auto current = ViewOf(view).Selection().Current();
    return current ? std::optional<std::int64_t>(current->start) : std::nullopt;
}

bool FileTab::HasCurrentLine(View view) const {
    return CurrentLineOffset(view).has_value();
}

std::optional<FilterEntry> FileTab::LastFindEntry(View view) const {
    return FindStateOf(view).entry;
}

FindOrigin FileTab::LastFindOrigin(View view) const {
    return FindStateOf(view).origin;
}

std::uint64_t FileTab::KnownLineNumber(View view, std::int64_t offset) const {
    if (const std::optional<FindHit> hit = FindStateOf(view).cache.At(offset); hit && hit->lineNumber != 0) {
        return hit->lineNumber;
    }
    // Ein Treffer der Filteransicht kennt seine Zeilennummer ([16]).
    if (lineFilter_) {
        const LineFilterEngine::HitWindow window = lineFilter_->CopyWindow(lineFilter_->LowerBound(offset), 1);
        if (!window.hits.empty()) {
            const FilterResultEntry& entry = window.hits.front();
            if (entry.fileOffset == offset && !entry.IsMarker() && !entry.lineRelative && !entry.lineOverflow) {
                return entry.lineNumber;
            }
        }
    }
    return 0;
}

void FileTab::StartFind(View view, const FilterEntry& entry, FindOrigin origin) {
    if (!textView_ || !filterView_ || entry.text.empty()) {
        return;
    }
    StopFindThread();
    // Eine neue Suche verwirft den Cache ([22]).
    FindState& state = FindStateOf(view);
    state.entry = entry;
    state.origin = origin;
    state.cache.Clear();
    state.found.clear();
    ClearFindMark(view);
    // Derselbe Verlauf wie die Filter-Eingabe ([22]).
    if (library_) {
        FilterGroup group;
        group.entries.push_back(entry);
        UseInFilterHistory(*library_, group);
    }
    std::optional<std::int64_t> from;
    if (StartsAtCurrent(origin)) {
        from = CurrentLineOffset(view);  // ohne aktuelle Zeile: ab Anfang bzw. Ende.
    }
    AVTAIL_LOG_INF(logTag_ + L"Find in the " + (view == View::Main ? L"main view" : L"filter view") + L": " +
                   DescribeSearchPattern(entry.ToExpression().pattern) + (entry.invert ? L", invert match" : L""));
    RunFind(view, DirectionOf(origin), from);
}

bool FileTab::FindAgain(View view, FindDirection direction) {
    FindState& state = FindStateOf(view);
    if (!state.entry) {
        return false;
    }
    if (IsFindRunning() || !textView_ || !filterView_) {
        return true;  // laeuft noch - die Taste hat nichts weiter zu tun.
    }
    state.cache.SetCapacity(static_cast<std::size_t>(std::max(0, CurrentSettings().findCacheSize)));
    const std::optional<std::int64_t> from = CurrentLineOffset(view);
    if (from) {
        if (const std::optional<FindHit> hit = state.cache.Next(*from, direction)) {
            // Sicher bekannt: direkt dorthin, ohne erneut zu suchen ([22]).
            textView_->ExitEditMode();
            filterView_->ExitEditMode();
            AVTAIL_LOG_DBG(logTag_ + L"Find: match at offset " + std::to_wstring(hit->fileOffset) + L" from the cache");
            state.found.insert(hit->fileOffset);
            ShowFindHit(view, *hit);
            return true;
        }
    }
    RunFind(view, direction, from);
    return true;
}

void FileTab::RunFind(View view, FindDirection direction, std::optional<std::int64_t> from) {
    StopFindThread();
    // Wie "Goto Line": die Suche beendet den Edit-Modus.
    textView_->ExitEditMode();
    filterView_->ExitEditMode();
    FindState& state = FindStateOf(view);
    state.cache.SetCapacity(static_cast<std::size_t>(std::max(0, CurrentSettings().findCacheSize)));
    findView_ = view;
    findDirection_ = direction;
    findFrom_ = from;
    findProgress_.cancel = false;
    findProgress_.scanned = 0;
    findProgress_.lineNumber = 0;
    findResult_ = FindResult{};

    const FilterEntry entry = *state.entry;
    const WordBoundaryConfig boundaries = CurrentSettings().wordBoundaries;
    const HWND container = container_;
    const DecoderConfig config = fileViewManager_->CurrentDecoderConfig();
    if (view == View::Main) {
        FileFindParams params;
        params.path = path_;
        params.config = config;
        params.maxLineBytes = fileViewManager_->MaxLineBytes();
        params.direction = direction;
        params.from = from;
        params.fromLineNumber = from ? KnownLineNumber(View::Main, *from) : 0;
        params.endOffset = fileSize_;
        findThread_ = std::thread([this, params, entry, boundaries, container]() {
            const FindMatcher matcher(entry, boundaries);
            findResult_ = FindInFile(params, matcher, findProgress_);
            PostMessageW(container, kFindDoneMessage, 0, 0);
        });
    } else {
        LineFilterEngine* engine = lineFilter_.get();
        const std::wstring path = path_;
        findThread_ = std::thread([this, engine, path, config, direction, from, entry, boundaries, container]() {
            const FindMatcher matcher(entry, boundaries);
            FilterLineReader reader(path);
            std::wstring text;
            HitListAccess access;
            access.lowerBound = [engine](std::int64_t offset) { return engine->LowerBound(offset); };
            access.copy = [engine](std::size_t first, std::size_t count, std::size_t& total) {
                LineFilterEngine::HitWindow window = engine->CopyWindow(first, count);
                total = window.totalCount;
                return std::move(window.hits);
            };
            access.loadTexts = [&reader, &text, config](const std::vector<FilterResultEntry>& entries) {
                FilterLineReader::Result raw = reader.Read(entries);
                std::vector<std::wstring> texts;
                texts.reserve(entries.size());
                for (std::size_t i = 0; i < entries.size(); ++i) {
                    if (i < raw.lines.size()) {
                        DecodeBytesToWide(raw.lines[i].data(), raw.lines[i].size(), config, text);
                        texts.push_back(text);
                    } else {
                        texts.emplace_back();
                    }
                }
                return texts;
            };
            findResult_ = FindInHitList(access, direction, from, matcher, findProgress_);
            PostMessageW(container, kFindDoneMessage, 0, 0);
        });
    }
    if (findActivity_) {
        findActivity_->Start(
            ViewRectInContainer(view), kFindActivityDelayMs, [this]() { return FindActivityText(); },
            [this]() { CancelFind(); });
    }
}

std::wstring FileTab::FindActivityText() const {
    bool absolute = false;
    const std::wstring position =
        FormatFindPosition(findProgress_.lineNumber.load(), findProgress_.scanned.load(), findDirection_, absolute);
    if (absolute) {
        return FormatStr(IDS_FIND_PROGRESS_LINE, position);
    }
    return FormatStr(findView_ == View::Filter ? IDS_FIND_PROGRESS_RELATIVE_HITS : IDS_FIND_PROGRESS_RELATIVE, position);
}

RECT FileTab::ViewRectInContainer(View view) const {
    RECT rect{};
    const HWND handle = ViewHandle(view);
    if (handle && container_) {
        GetWindowRect(handle, &rect);
        MapWindowPoints(nullptr, container_, reinterpret_cast<POINT*>(&rect), 2);
    }
    return rect;
}

void FileTab::RepositionFindActivity() {
    if (findActivity_ && findActivity_->IsActive()) {
        findActivity_->Reposition(ViewRectInContainer(findView_));
    }
}

void FileTab::CancelFind() {
    if (IsFindRunning()) {
        findProgress_.cancel = true;
    }
}

void FileTab::StopFindThread() {
    if (findThread_.joinable()) {
        findProgress_.cancel = true;
        findThread_.join();
        // Die Fertig-Meldung des abgebrochenen Laufs nicht mehr auswerten.
        MSG msg{};
        while (container_ && PeekMessageW(&msg, container_, kFindDoneMessage, kFindDoneMessage, PM_REMOVE)) {
        }
    }
    if (findActivity_) {
        findActivity_->Stop();
    }
}

void FileTab::InvalidateFind(View view) {
    if (IsFindRunning() && findView_ == view) {
        StopFindThread();
    }
    FindState& state = FindStateOf(view);
    state.cache.Clear();
    state.found.clear();
    ClearFindMark(view);
}

void FileTab::OnFindDone() {
    if (!findThread_.joinable()) {
        return;  // veraltete Meldung.
    }
    findThread_.join();
    const bool activityHadFocus =
        findActivity_ && findActivity_->Handle() && IsChild(findActivity_->Handle(), GetFocus());
    if (findActivity_) {
        findActivity_->Stop();
    }
    if (activityHadFocus) {
        SetFocus(ViewHandle(findView_));
    }
    if (!textView_ || !filterView_) {
        return;
    }
    FindState& state = FindStateOf(findView_);
    switch (findResult_.status) {
        case FindResult::Status::Cancelled:
            // Ein Abbruch verwirft den Cache ([22]) und die Hervorhebung.
            state.cache.Clear();
            ClearFindMark(findView_);
            AVTAIL_LOG_INF(logTag_ + L"Find cancelled");
            break;
        case FindResult::Status::Failed:
            AVTAIL_LOG_WRN(logTag_ + L"Find failed: the file could not be read");
            ReportFindMiss(findView_, findDirection_, true);
            break;
        case FindResult::Status::NotFound:
            AVTAIL_LOG_DBG(logTag_ + L"Find: no match after " + std::to_wstring(findProgress_.scanned.load()) +
                           L" lines/hits");
            ReportFindMiss(findView_, findDirection_, false);
            break;
        case FindResult::Status::Found: {
            const FindHit hit{findResult_.fileOffset, findResult_.lineNumber};
            AVTAIL_LOG_DBG(logTag_ + L"Find: match at offset " + std::to_wstring(hit.fileOffset) +
                           (hit.lineNumber != 0 ? L", line " + std::to_wstring(hit.lineNumber) : L"") + L", after " +
                           std::to_wstring(findProgress_.scanned.load()) + L" lines/hits");
            state.cache.Record(findFrom_, findDirection_, hit);
            state.found.insert(hit.fileOffset);
            ShowFindHit(findView_, hit);
            break;
        }
    }
}

void FileTab::ShowFindHit(View view, const FindHit& hit) {
    if (view == View::Main) {
        // Wie ein Klick: markieren haelt das Folgen an; die Zeile wird nur
        // bewegt, wenn ihr Anfang nicht sichtbar ist - dann mit den
        // Kontextzeilen der Option "Context lines when the main view follows
        // a hit" ([22]).
        textView_->SetAutoScroll(false);
        textView_->SelectLineByKey(hit.fileOffset, false);
        selectionView_ = View::Main;
        textView_->ShowLineWithContext(hit.fileOffset, CurrentSettings().filterSyncContextLines);
    } else {
        // Filteransicht: ausserhalb der Anzeige wird der Treffer die oberste
        // Zeile ([22]); die Hauptansicht folgt wie bei einem Klick (#35).
        filterView_->SelectLineByKey(hit.fileOffset, false);
        selectionView_ = View::Filter;
        filterView_->ShowHitAtTop(filterSource_->LowerBound(hit.fileOffset));
        SyncMainViewToFilterLine();
    }
    MarkFindHit(view, hit.fileOffset);
    NotifyChanged();
}

void FileTab::MarkFindHit(View view, std::int64_t fileOffset) {
    const FindState& state = FindStateOf(view);
    if (!state.entry || !textView_ || !filterView_) {
        return;
    }
    // Eigener Matcher fuer das Zeichnen (der Such-Thread hat seinen eigenen);
    // die Ansichten zeichnen im UI-Thread.
    auto matcher = std::make_shared<FindMatcher>(*state.entry, CurrentSettings().wordBoundaries);
    if (!matcher->IsValid()) {
        return;
    }
    auto spans = [matcher](const std::wstring& text) { return matcher->Spans(text); };
    if (view == View::Filter) {
        filterView_->SetFindMark(fileOffset, spans);
    }
    textView_->SetFindMark(fileOffset, spans);
}

void FileTab::ClearFindMark(View view) {
    if (!textView_ || !filterView_) {
        return;
    }
    if (view == View::Filter) {
        filterView_->ClearFindMark();
    }
    textView_->ClearFindMark();
}

void FileTab::ReportFindMiss(View view, FindDirection direction, bool failed) {
    if (!toastCallback_) {
        return;
    }
    const FindState& state = FindStateOf(view);
    std::vector<std::wstring> lines;
    if (failed) {
        lines.push_back(LoadStr(IDS_FIND_FAILED));
    } else {
        const std::wstring pattern = L"\"" + (state.entry ? state.entry->text : std::wstring()) + L"\"";
        UINT text = IDS_FIND_NONE;
        if (findFrom_) {
            text = direction == FindDirection::Forward ? IDS_FIND_NO_MORE_FORWARD : IDS_FIND_NO_MORE_BACKWARD;
        }
        lines.push_back(FormatStr(text, pattern));
        lines.push_back(FormatStr(IDS_FIND_COUNT, GroupDigits(state.found.size())));
    }
    toastCallback_(LoadStr(IDS_FIND_TOAST_TITLE), lines);
}

void FileTab::SyncMainViewToFilterLine() {
    // Die aktuelle Zeile der Trefferansicht (angeklickt bzw. per Shift+Cursor/
    // Seite bewegt) wird auch in der Hauptansicht die aktuelle - und einzige
    // markierte - Zeile. Wie beim Markieren dort endet ein Folgen ([12]
    // Rueckfrage 4); die Zeile wird nur bewegt, wenn ihr Anfang nicht schon
    // sichtbar ist. Der Treffer-Schluessel ist der Datei-Offset des
    // Zeilenanfangs - derselbe Schluessel wie in der Hauptansicht.
    if (!textView_ || !filterView_) {
        return;
    }
    const auto current = filterView_->Selection().Current();
    if (!current) {
        return;  // Markierung verworfen (2x ESC) - die Hauptansicht bleibt.
    }
    const std::int64_t lineStart = current->start;
    textView_->SetAutoScroll(false);
    textView_->SelectLineByKey(lineStart, false);
    textView_->ShowLineWithContext(lineStart, CurrentSettings().filterSyncContextLines);
}

void FileTab::GotoLineInFilterView(const GotoLineRequest& request) {
    // Die Trefferliste liegt im Speicher - relativ in Listenpositionen,
    // synchron. Marker-Eintraege werden uebersprungen.
    const std::size_t total = filterSource_->CopyWindow(0, 0).totalCount;
    if (total == 0) {
        return;
    }
    auto hitAt = [this](std::size_t index) -> std::optional<FilterResultEntry> {
        const FilterResultView::Source::Window window = filterSource_->CopyWindow(index, 1);
        if (window.hits.empty()) {
            return std::nullopt;
        }
        return window.hits.front();
    };
    const auto current = filterView_->Selection().Current();
    std::size_t from = current ? std::min(filterSource_->LowerBound(current->start), total - 1) : total - 1;
    const std::int64_t wanted = static_cast<std::int64_t>(from) + request.delta;
    std::size_t target = static_cast<std::size_t>(std::clamp<std::int64_t>(wanted, 0, static_cast<std::int64_t>(total) - 1));
    // Auf einem Marker gelandet: zum naechsten echten Treffer, zuerst in
    // Sprungrichtung zurueck (Richtung Ausgangszeile).
    std::optional<FilterResultEntry> targetHit = hitAt(target);
    for (std::size_t step = 1; targetHit && targetHit->IsMarker() && step < total; ++step) {
        const std::int64_t back = static_cast<std::int64_t>(target) + (request.delta > 0 ? -1 : 1);
        if (back < 0 || back >= static_cast<std::int64_t>(total)) {
            break;
        }
        target = static_cast<std::size_t>(back);
        targetHit = hitAt(target);
    }
    std::optional<FilterResultEntry> fromHit = hitAt(from);
    if (!targetHit || targetHit->IsMarker() || !fromHit) {
        return;
    }
    if (request.selectRange) {
        filterView_->SelectSpanByKeys(fromHit->fileOffset, targetHit->fileOffset, request.extendSelection);
    } else {
        filterView_->SelectLineByKey(targetHit->fileOffset, request.extendSelection);
    }
    selectionView_ = View::Filter;
    filterView_->ShowHitCentered(target);
    NotifyChanged();
}

void FileTab::ShowFilterView() {
    SetFilterViewVisible(true);
}

TextViewBase::SpecialCharSettings FileTab::EffectiveSpecialChars() const {
    const AppSettings& settings = CurrentSettings();
    TextViewBase::SpecialCharSettings result;
    result.mode = specialTab_.mode.value_or(
        specialSet_.mode.value_or(static_cast<specialchars::Mode>(std::clamp(settings.controlCharMode, 0, 2))));
    result.replacement = specialTab_.replacement.value_or(specialSet_.replacement.value_or(settings.controlCharReplacement));
    result.formatChars = specialTab_.formatChars.value_or(specialSet_.formatChars.value_or(settings.showUnicodeFormatChars));
    result.tabArrows = specialTab_.tabArrows.value_or(specialSet_.tabArrows.value_or(settings.showTabArrows));
    result.lineEnds = specialTab_.lineEnds.value_or(specialSet_.lineEnds.value_or(settings.showLineEnds));
    result.boxFontPercent = settings.controlBoxFontPercent;
    result.boxBackground = settings.controlBoxBackground;
    result.boxForeground = settings.controlBoxForeground;
    result.tabArrowColor = settings.tabArrowColor;
    return result;
}

void FileTab::ApplySpecialChars() {
    const TextViewBase::SpecialCharSettings effective = EffectiveSpecialChars();
    for (TextViewBase* view : {static_cast<TextViewBase*>(textView_.get()), static_cast<TextViewBase*>(filterView_.get())}) {
        if (view) {
            view->SetSpecialChars(effective);
        }
    }
    NotifyChanged();
}

void FileTab::SetSpecialCharDefaults(const SpecialCharChoice& fromSet) {
    if (fromSet == specialSet_) {
        return;
    }
    specialSet_ = fromSet;
    ApplySpecialChars();
}

specialchars::Mode FileTab::SpecialCharMode() const { return EffectiveSpecialChars().mode; }
bool FileTab::ShowsUnicodeFormatChars() const { return EffectiveSpecialChars().formatChars; }
bool FileTab::ShowsTabArrows() const { return EffectiveSpecialChars().tabArrows; }
bool FileTab::ShowsLineEnds() const { return EffectiveSpecialChars().lineEnds; }

void FileTab::SetSpecialCharMode(specialchars::Mode mode) {
    specialTab_.mode = mode;
    AVTAIL_LOG_DBG(logTag_ + L"Special characters: mode " + std::to_wstring(static_cast<int>(mode)));
    ApplySpecialChars();
}

void FileTab::SetShowUnicodeFormatChars(bool show) {
    specialTab_.formatChars = show;
    AVTAIL_LOG_DBG(logTag_ + L"Special characters: Unicode format characters " + log::OnOff(show));
    ApplySpecialChars();
}

void FileTab::SetShowTabArrows(bool show) {
    specialTab_.tabArrows = show;
    AVTAIL_LOG_DBG(logTag_ + L"Special characters: tab arrows " + log::OnOff(show));
    ApplySpecialChars();
}

void FileTab::SetShowLineEnds(bool show) {
    specialTab_.lineEnds = show;
    AVTAIL_LOG_DBG(logTag_ + L"Special characters: line endings " + log::OnOff(show));
    ApplySpecialChars();
}

void FileTab::ResetSpecialChars() {
    if (!HasSpecialCharOverride()) {
        return;
    }
    specialTab_ = SpecialCharChoice{};
    AVTAIL_LOG_DBG(logTag_ + L"Special characters: back to the configuration");
    ApplySpecialChars();
}

bool FileTab::IsWordWrap() const {
    return textView_ && textView_->IsWordWrap();
}

void FileTab::SetWordWrap(bool enabled) {
    if (!textView_ || enabled == textView_->IsWordWrap()) {
        return;
    }
    textView_->SetWordWrap(enabled);
    AVTAIL_LOG_DBG(logTag_ + L"Word wrap (main view) " + log::OnOff(enabled));
    NotifyChanged();
}

bool FileTab::IsFilterViewWordWrap() const {
    return filterView_ && filterView_->IsWordWrap();
}

void FileTab::SetFilterViewWordWrap(bool enabled) {
    if (!filterView_ || enabled == filterView_->IsWordWrap()) {
        return;
    }
    filterView_->SetWordWrap(enabled);
    AVTAIL_LOG_DBG(logTag_ + L"Word wrap (filter results) " + log::OnOff(enabled));
    UpdateFilterHeader();  // Button "Word Wrap" (auch beim Weg ueber das Menue).
    NotifyChanged();
}

void FileTab::SetFilterViewVisible(bool visible) {
    if (visible == filterViewVisible_ || !filterView_ || !container_) {
        if (visible && panel_) {
            panel_->FocusInput();
        }
        return;
    }
    filterViewVisible_ = visible;
    AVTAIL_LOG_DBG(logTag_ + L"Filter view " + (visible ? L"expanded" : L"collapsed"));
    if (visible) {
        // Beim ersten Einblenden 60/40 aufteilen; danach die zuletzt
        // gezogene Aufteilung behalten.
        if (splitterY_ <= 0) {
            RECT client{};
            GetClientRect(container_, &client);
            splitterY_ = (client.bottom - client.top) * 3 / 5;
            splitterRatioDirty_ = true;
        }
        ShowWindow(filterView_->Handle(), SW_SHOWNA);
        if (filterHeader_ && filterHeader_->Handle()) {
            ShowWindow(filterHeader_->Handle(), SW_SHOWNA);
        }
    } else {
        // Hatte die Trefferansicht oder die Eingabe den Fokus, geht er an die
        // Hauptansicht.
        const HWND focus = GetFocus();
        if (focus == filterView_->Handle() || (panel_ && IsChild(panel_->Handle(), focus))) {
            Focus();
        }
        ShowWindow(filterView_->Handle(), SW_HIDE);
        if (filterHeader_ && filterHeader_->Handle()) {
            ShowWindow(filterHeader_->Handle(), SW_HIDE);
        }
    }
    if (textView_) {
        // Anfasser nur eingeklappt (Konfigurationsoption, siehe Open()).
        textView_->SetGripVisible(!visible && !CollapsedKeepsHeader());
    }
    LayoutChildren();
    UpdateFilterHeader();
    if (visible && panel_) {
        // [12]: ausgeklappt ist die Eingabezeile das aktive Steuerelement.
        panel_->FocusInput();
    }
    NotifyChanged();
}

void FileTab::SetBaseStyle(COLORREF text, COLORREF background, Decoration decoration) {
    if (log::IsEnabled(log::Level::Dbg)) {
        wchar_t colors[80];
        swprintf_s(colors, L"text #%06X, background #%06X, decoration %d",
                   static_cast<unsigned>(text) & 0xFFFFFFu, static_cast<unsigned>(background) & 0xFFFFFFu,
                   static_cast<int>(decoration));
        AVTAIL_LOG_DBG(logTag_ + L"Base style: " + colors);
    }
    if (textView_) {
        textView_->SetBaseStyle(text, background, decoration);
    }
    if (filterView_) {
        filterView_->SetBaseStyle(text, background, decoration);
    }
}

void FileTab::SetFont(const std::wstring& face, int pointSize, int extraLineSpacingPx) {
    AVTAIL_LOG_DBG(logTag_ + L"Font " + (face.empty() ? std::wstring(L"(default)") : log::Quote(face)) + L", " +
                   std::to_wstring(pointSize) + L" pt, extra line spacing " +
                   std::to_wstring(extraLineSpacingPx) + L" px");
    if (textView_) {
        textView_->SetFont(face, pointSize, extraLineSpacingPx);
    }
    if (filterView_) {
        filterView_->SetFont(face, pointSize, extraLineSpacingPx);
    }
    NotifyChanged();
}

const std::wstring& FileTab::FontFace() const {
    static const std::wstring empty;
    return textView_ ? textView_->FontFace() : empty;
}

int FileTab::FontPointSize() const {
    return textView_ ? textView_->FontPointSize() : TextViewBase::kDefaultFontPointSize;
}

int FileTab::ExtraLineSpacingPx() const {
    return textView_ ? textView_->ExtraLineSpacingPx() : 0;
}

int FileTab::FontLineHeightPx() const {
    return textView_ ? textView_->FontLineHeightPx() : 0;
}

void FileTab::SetEncodingChoice(const EncodingChoice& choice) {
    if (!fileViewManager_) {
        return;
    }
    encodingChoice_ = choice;
    // Die Neudekodierung kommt als frisches Loaded zurueck und springt dabei
    // ans Ende - eine manuelle Position merken (siehe OnLineChange()).
    positionToRestore_.reset();
    if (textView_ && !textView_->IsAutoScroll()) {
        positionToRestore_ = textView_->TopFileOffset();
    }
    relockFollowingAfterReload_ = textView_ && textView_->IsFollowLocked();
    encodingChangePending_ = true;
    Encoding encoding = Encoding::Utf8;
    unsigned int codePage = 0;
    if (ToDecoderEncoding(choice, encoding, codePage)) {
        fileViewManager_->SetEncodingOverride(encoding, codePage);
    } else {
        fileViewManager_->SetEncodingAuto();
    }
    NotifyChanged();
}

std::wstring FileTab::DiagnosticState() const {
    std::wstring text = logTag_ + path_ + L": size " + std::to_wstring(fileSize_) + L" bytes, config set " +
                        log::Quote(configSetId_);
    if (fileViewManager_) {
        text += L", encoding " + DescribeDecoderConfig(fileViewManager_->CurrentDecoderConfig()) + L", manual mode " +
                log::OnOff(fileViewManager_->IsManualMode()) + L", overload " +
                log::OnOff(fileViewManager_->IsOverloaded());
        const FileViewManager::DisplayWindowInfo window = fileViewManager_->CurrentDisplayWindow();
        if (window.hasSnapshot) {
            text += L", display window " + std::to_wstring(window.start) + L".." + std::to_wstring(window.end);
        }
    }
    if (textView_) {
        text += L", following " + std::wstring(log::OnOff(textView_->IsAutoScroll())) + L", word wrap " +
                log::OnOff(textView_->IsWordWrap()) + L", font " + log::Quote(textView_->FontFace()) + L" " +
                std::to_wstring(textView_->FontPointSize()) + L" pt";
    }
    text += L", filter view " + std::wstring(filterViewVisible_ ? L"expanded" : L"collapsed");
    if (lineFilter_) {
        const FilterStatus status = lineFilter_->Status();
        wchar_t buffer[256];
        swprintf_s(buffer, L", filter: current file %ls (%.1f%%), tail %ls, %zu entries%ls",
                   FilterPhaseName(status.currentFile), status.currentFilePercent, FilterPhaseName(status.tail),
                   status.hitCount, rolledOver_ ? L", outdated" : L"");
        text += buffer;
    }
    if (spool_) {
        const FilterSpoolStatus spool = spool_->Status();
        text += L", spool " + log::Quote(spool_->Path()) +
                (spool.running ? std::wstring(L" running") : L" stopped (" + FilterSpoolStopKey(spool.stop) + L")") +
                L", " + std::to_wstring(spool.hits) + L" hit(s), " + std::to_wstring(spool.fileSize) + L" bytes";
        if (spool.lostHits > 0) {
            text += L", " + std::to_wstring(spool.lostHits) + L" lost";
        }
    }
    return text;
}

std::wstring FileTab::EffectiveEncodingName() const {
    if (!fileViewManager_) {
        return std::wstring();
    }
    const DecoderConfig config = fileViewManager_->CurrentDecoderConfig();
    return EncodingShortName(config.encoding, config.ansiCodePage);
}

bool FileTab::IsFollowing() const {
    return textView_ ? textView_->IsAutoScroll() : true;
}

void FileTab::SetFollowing(bool follow, const wchar_t* cause) {
    if (textView_ && textView_->IsAutoScroll() != follow) {
        textView_->SetNextFollowCause(cause);
        textView_->SetAutoScroll(follow);
        textView_->SetNextFollowCause(nullptr);
    }
}

void FileTab::UpdateBanner() {
    if (!banner_ || !banner_->Handle()) {
        return;
    }
    // Das Ein-/Ausblenden aendert die Groesse der Ansicht, und das kann den
    // Folgen-Zustand erneut wechseln (verschachtelter Aufruf hierher). Der
    // innere Aufruf merkt sich das nur; die aeussere Schleife gleicht ab,
    // bis Hinweiszeile und Zustand zueinander passen.
    if (updatingBanner_) {
        bannerUpdatePending_ = true;
        return;
    }
    updatingBanner_ = true;
    for (int round = 0; round < 4; ++round) {
        bannerUpdatePending_ = false;
        const bool show = !IsFollowing() && CurrentSettings().pausedBanner;
        if (fileSize_ < pausedAtSize_) {
            pausedAtSize_ = fileSize_;  // gekuerzt/rotiert: ab hier zaehlen.
        }
        banner_->SetNewBytes(fileSize_ - pausedAtSize_);
        if (show != bannerShown_) {
            bannerShown_ = show;
            LayoutChildren();
        }
        if (!bannerUpdatePending_) {
            break;
        }
    }
    updatingBanner_ = false;
}

void FileTab::ApplyViewSettings() {
    const AppSettings& settings = CurrentSettings();
    const TextViewBase::VerticalAlignment alignment = settings.verticalCentered
                                                          ? TextViewBase::VerticalAlignment::Centered
                                                          : TextViewBase::VerticalAlignment::SharedBaseline;
    for (TextViewBase* view : {static_cast<TextViewBase*>(textView_.get()), static_cast<TextViewBase*>(filterView_.get())}) {
        if (view) {
            view->SetWrapIndentChars(settings.wrapIndentChars);
            view->SetTabWidthChars(settings.tabWidthChars);
            view->SetTabStops(settings.tabStops);
            view->SetSpecialChars(EffectiveSpecialChars());
            view->SetWholeLineToEdge(settings.wholeLineToEdge);
            view->SetVerticalAlignment(alignment);
            view->RefreshGutter();
        }
    }
    // [14] Advanced: Aktivitaetsanzeigen und Puffer - gelten sofort (Puffer
    // ab dem naechsten Laden).
    activity_.SetConfig(settings.tabActivity);
    filterActivity_.SetConfig(settings.filterActivity);
    if (textView_) {
        ManualWindowPlanner::Config manual;
        manual.windowSize = settings.manualWindowBytes;
        manual.reloadMarginBytes = settings.manualReloadMarginBytes;
        manual.maxConsecutiveEmptyReloads = settings.manualMaxEmptyReloads;
        textView_->SetBufferConfig(settings.followLinesBudgetBytes, manual);
    }
    if (filterView_) {
        filterView_->SetWindowConfig(settings.filterViewWindowHits, settings.filterViewTextBudgetBytes,
                                     settings.filterViewReloadMarginRows);
        // [16]: Startwerte der Spalten - nur wenn sich die Konfiguration
        // geaendert hat, sonst bliebe eine Wahl im Spaltenkopf-Menue nicht
        // stehen.
        const FilterResultView::ColumnOptions defaults = FilterColumnDefaults();
        if (!columnDefaultsApplied_ || defaults != *columnDefaultsApplied_) {
            columnDefaultsApplied_ = defaults;
            filterView_->SetColumnOptions(defaults);
        }
    }
}

bool FileTab::FilterAreaHasFocus() const {
    const HWND focus = GetFocus();
    return focus && filterViewVisible_ &&
           ((filterView_ && focus == filterView_->Handle()) ||
            (filterHeader_ && focus == filterHeader_->Handle()) || (panel_ && IsChild(panel_->Handle(), focus)));
}

void FileTab::ToggleFilterTextOnly() {
    if (!filterView_) {
        return;
    }
    FilterResultView::ColumnOptions options = filterView_->GetColumnOptions();
    options.textOnly = !options.textOnly;
    filterView_->SetColumnOptions(options);
    AVTAIL_LOG_DBG(logTag_ + L"Filter view text only " + log::OnOff(options.textOnly));
    NotifyChanged();
}

bool FileTab::IsFilterTextOnly() const {
    return filterView_ && filterView_->GetColumnOptions().textOnly;
}

void FileTab::RefreshSettings() {
    ApplyViewSettings();
    UpdateBanner();
    if (banner_) {
        banner_->Refresh();
    }
    // [14] Filter-Optionen: Beschriftung der Buttons, Anfasser/Kopfbereich
    // im eingeklappten Zustand, Zustand der Pause-Schaltflaechen.
    if (panel_) {
        panel_->RefreshSettings();
    }
    if (textView_) {
        textView_->SetGripVisible(!filterViewVisible_ && !CollapsedKeepsHeader());
    }
    LayoutChildren();
    UpdateFilterHeader();
}

bool FileTab::IsOverSplitter(int y) const {
    return filterViewVisible_ && y >= splitterY_ && y < splitterY_ + kSplitterPx;
}

void FileTab::OnLineChange(std::unique_ptr<LineChangeEvent> event) {
    if (!textView_) {
        return;
    }
    if (runExists_ && (event->kind == FileChangeKind::Rotated || event->kind == FileChangeKind::TruncatedInPlace ||
                       event->kind == FileChangeKind::Deleted)) {
        // [12] Phase 9: die Filterergebnisse werden verworfen - das
        // Statuslabel sagt es.
        if (!rolledOver_) {
            AVTAIL_LOG_INF(logTag_ + L"Filter results are outdated: the file was rotated, truncated or deleted");
        }
        rolledOver_ = true;
    }
    if (event->kind == FileChangeKind::Loaded || event->kind == FileChangeKind::Rotated ||
        event->kind == FileChangeKind::TruncatedInPlace || event->kind == FileChangeKind::Deleted) {
        // [22] Anderer Inhalt bzw. neu dekodiert (Kodierungswechsel): die
        // gecachten Treffer gelten nicht mehr.
        InvalidateFind(View::Main);
        InvalidateFind(View::Filter);
    }
    switch (event->kind) {
        case FileChangeKind::Loaded:
        case FileChangeKind::Rotated:
        case FileChangeKind::TruncatedInPlace:
            // Rotiert/gekuerzt: die markierten Offsets gehoeren zu anderem
            // Inhalt ([12] Phase 7, Rueckfrage 11). Ein Loaded (auch nach
            // einem Kodierungswechsel) hat dieselben Offsets - bleibt.
            if (event->kind != FileChangeKind::Loaded) {
                textView_->ClearSelection();
            }
            // All three hand back the decoder's full re-decode of the
            // current follow window from scratch - treated as a fresh file
            // (docs/Decisions.md #15), including forcing an end to manual
            // navigation if it was active.
            textView_->SetFollowLines(DecodeDisplayLines(event->newLines), DecodePendingLine(*event),
                                      event->fileSize);
            // "Follow Tail" abgewaehlt: nur beim allerersten Laden an den
            // Dateianfang - ein spaeteres Rotated/TruncatedInPlace ist eine
            // neue Datei, der wie gewohnt gefolgt wird.
            if (event->kind == FileChangeKind::Loaded && !firstLoadSeen_) {
                firstLoadSeen_ = true;
                if (startOffset_) {
                    // [17] Duplikat: die Position des Originals.
                    textView_->ShowFileOffset(*startOffset_);
                    startOffset_.reset();
                } else if (!followTail_) {
                    textView_->ShowFileStart();
                }
            } else if (event->kind == FileChangeKind::Loaded && encodingChangePending_) {
                // Neu dekodiert nach einem Kodierungswechsel (SetEncodingChoice()):
                // SetFollowLines() hat - wie bei jeder frischen Datei - an das
                // Ende gesprungen; eine vorher manuell angesteuerte Stelle
                // wieder zeigen, und die Treffer neu dekodieren.
                encodingChangePending_ = false;
                if (positionToRestore_) {
                    textView_->ShowFileOffset(*positionToRestore_);
                    positionToRestore_.reset();
                }
                if (relockFollowingAfterReload_) {
                    // War das Folgen per Symbolleiste angehalten, bleibt es das.
                    textView_->SetAutoScroll(false);
                    relockFollowingAfterReload_ = false;
                }
                if (filterView_) {
                    filterView_->ReloadTexts();
                }
                if (IsSpooling()) {
                    spool_->OnEncodingChanged(EffectiveEncodingName());  // [18] Abschnittsmarke.
                }
                NotifyChanged();  // die erkannte Kodierung kann sich geaendert haben.
            }
            break;
        case FileChangeKind::Appended:
        case FileChangeKind::Overload:
            textView_->AppendFollowLines(DecodeDisplayLines(event->newLines), DecodePendingLine(*event),
                                         event->fileSize);
            break;
        case FileChangeKind::Unchanged:
            // The alive-beacon - keeps the file-size-oriented scrollbar
            // (docs/Decisions.md #15) current, even in manual mode.
            textView_->SetKnownFileSize(event->fileSize);
            break;
        case FileChangeKind::Deleted:
            break;  // nothing left to show - no display change.
    }
    // Aktivitaetsanzeige des Reiters ([12]-Rueckfrage 10): angehaengte
    // Zeilen zaehlen, Overload ist rot, Rotation/Truncate/Loeschen sind nur
    // "Aenderung"; das erste Laden zaehlt nicht.
    const std::int64_t now = static_cast<std::int64_t>(GetTickCount64());
    switch (event->kind) {
        case FileChangeKind::Appended:
            activity_.OnLinesAppended(now, event->newLines.size());
            break;
        case FileChangeKind::Overload:
            activity_.OnLinesAppended(now, event->newLines.size());
            activity_.OnOverload(now);
            break;
        case FileChangeKind::Rotated:
        case FileChangeKind::TruncatedInPlace:
        case FileChangeKind::Deleted:
            activity_.OnChange(now);
            break;
        case FileChangeKind::Loaded:
        case FileChangeKind::Unchanged:
            break;
    }

    // Every LineChangeEvent doubles as the manual-window-completion poll
    // (FileWatchHandler's Unchanged heartbeat guarantees one per poll cycle,
    // docs/Decisions.md #11) and carries the current extreme-line-length
    // status (#17).
    ReportFollowLineLengthStatusIfChanged(*event);
    CheckManualWindowCompletion();

    if (event->kind != FileChangeKind::Deleted && event->fileSize != fileSize_) {
        fileSize_ = event->fileSize;
        UpdateBanner();
        NotifyChanged();
    }
}

void FileTab::OnFilterChange() {
    filterMessagePosted_ = false;
    const bool listReset = filterListResetPending_.exchange(false);
    if (listReset) {
        InvalidateFind(View::Filter);  // [22] eine andere Ergebnisliste.
    }
    // [20] "Failsafes": Abbrueche eines Event-Takts gesammelt melden.
    if (const std::size_t aborted = scopedAbortsPending_.exchange(0);
        aborted != 0 && toastCallback_ && CurrentSettings().scopedAbortToast) {
        toastCallback_(LoadStr(IDS_SG_TOAST_TITLE), {FormatStr(IDS_SG_TOAST_ABORTED, std::to_wstring(aborted)), path_});
    }
    if (filterView_) {
        filterView_->OnResultsChanged(listReset);
    }
    if (textView_) {
        textView_->RefreshGutter();  // [20] Treffersymbole der Hauptansicht.
    }
    UpdateFilterHeader();
    NotifyChanged();
}

// Decodes raw TextLine entries to TextViewControl::DisplayLine under the
// encoding currently in effect, paired with each line's absolute file
// offset - the anchor TextViewControl navigates by (docs/Decisions.md #15).
// Highlighting deliberately does NOT happen here but only at paint time for
// the visible lines (docs/Decisions.md #22).
std::optional<TextViewControl::DisplayLine> FileTab::DecodePendingLine(const LineChangeEvent& event) const {
    if (!event.pendingLeftover || event.pendingLeftover->bytes.empty()) {
        return std::nullopt;
    }
    TextViewControl::DisplayLine line;
    line.fileOffset = event.pendingLeftover->fileOffset;
    line.text = DecodeLineText(*event.pendingLeftover, fileViewManager_->CurrentDecoderConfig());
    return line;
}

std::vector<TextViewControl::DisplayLine> FileTab::DecodeDisplayLines(const std::vector<TextLine>& lines) const {
    const DecoderConfig config = fileViewManager_->CurrentDecoderConfig();
    std::vector<TextViewControl::DisplayLine> decoded;
    decoded.reserve(lines.size());
    for (const TextLine& line : lines) {
        TextViewControl::DisplayLine displayLine;
        displayLine.fileOffset = line.fileOffset;
        displayLine.text = DecodeLineText(line, config);
        displayLine.lineEnd = line.lineEnd;  // [24] Phase 3
        decoded.push_back(std::move(displayLine));
    }
    return decoded;
}

// Polls FileViewManager for whether the manual/display window most recently
// requested via TextViewControl's ManualWindowRequestCallback has actually
// been read back yet - servicing RequestDisplayWindow() fires no event of
// its own (docs/Decisions.md #15). "Has it landed" is recognized by
// comparing the display snapshot's start offset against what was requested -
// sufficient because ManualWindowPlanner never re-requests an already-loaded
// range, so two different requests in a row essentially never share a start.
void FileTab::CheckManualWindowCompletion() {
    if (!pendingManualWindowRequest_ || !fileViewManager_ || !textView_) {
        return;
    }
    const FileViewManager::DisplayWindowInfo info = fileViewManager_->CurrentDisplayWindow();
    if (!info.hasSnapshot || info.start != pendingManualWindowRequest_->first) {
        return;  // still showing the previous window - not serviced yet.
    }
    textView_->ProvideManualWindow(DecodeDisplayLines(fileViewManager_->DisplayLines()), info.start, info.end,
                                    info.fileSize);
    pendingManualWindowRequest_.reset();
}

// docs/Decisions.md #17: reports a change in the follow-side extreme-line-
// length diagnostics. No status-line UI exists yet (docs/ToDo.md) - so this
// goes to the diagnostic log only (VBS; the cap itself is a WRN from
// FileViewManager).
void FileTab::ReportFollowLineLengthStatusIfChanged(const LineChangeEvent& event) {
    if (event.followLineLengthCapped == lastReportedFollowLineLengthCapped_ &&
        event.maxObservedLineBytes == lastReportedMaxObservedLineBytes_) {
        return;
    }
    lastReportedFollowLineLengthCapped_ = event.followLineLengthCapped;
    lastReportedMaxObservedLineBytes_ = event.maxObservedLineBytes;
    // Die Kappung selbst meldet FileViewManager (WRN); hier nur der Verlauf.
    AVTAIL_LOG_VBS(logTag_ + L"Follow line length: capped " + log::OnOff(event.followLineLengthCapped) +
                   L", longest line " + std::to_wstring(event.maxObservedLineBytes) + L" bytes");
}

// Drains and discards any messages still queued for this container (posted
// before the background threads were joined, but not yet dispatched),
// freeing the heap-allocated LineChangeEvent payloads - otherwise they would
// leak, or be delivered after the views are gone.
void FileTab::DiscardPendingMessages() {
    if (!container_) {
        return;
    }
    MSG msg{};
    while (PeekMessageW(&msg, container_, kLineChangeMessage, kLineChangeMessage, PM_REMOVE)) {
        delete reinterpret_cast<LineChangeEvent*>(msg.lParam);
    }
    while (PeekMessageW(&msg, container_, kFilterChangeMessage, kFilterChangeMessage, PM_REMOVE)) {
    }
    while (PeekMessageW(&msg, container_, kGotoDoneMessage, kGotoDoneMessage, PM_REMOVE)) {
    }
    while (PeekMessageW(&msg, container_, kSpoolChangeMessage, kSpoolChangeMessage, PM_REMOVE)) {
    }
    while (PeekMessageW(&msg, container_, kFindDoneMessage, kFindDoneMessage, PM_REMOVE)) {
    }
}

void FileTab::NotifyChanged() {
    if (changeCallback_) {
        changeCallback_(*this);
    }
}


// --- [18] Phase 2: Spool ---

std::shared_ptr<FilterSpool> FileTab::StartSpool(FilterSpoolConfig config) {
    if (spool_) {
        StopSpool(FilterSpoolStop::User);
        spool_.reset();
    }
    config.source = ExportSource();
    config.timeTenths = runTimeTenths_;
    config.lineTitle = LoadStr(IDS_FC_LINE);
    config.timeTitle = LoadStr(IDS_FC_TIME);
    config.textTitle = LoadStr(IDS_FC_TEXT);
    HWND target = container_;
    std::atomic<bool>* posted = &spoolMessagePosted_;
    auto spool = std::make_shared<FilterSpool>(std::move(config), [target, posted] {
        if (!posted->exchange(true) && !PostMessageW(target, kSpoolChangeMessage, 0, 0)) {
            *posted = false;
        }
    });
    if (spool->Start(lineFilter_.get())) {
        spool_ = spool;
        spoolStopReported_ = false;
        AVTAIL_LOG_INF(logTag_ + L"Spooling filter results to " + log::Quote(spool_->Path()) + L" (" +
                       (spool_->Config().options.append ? L"append" : L"overwrite") +
                       (spool_->Config().writeCurrentFirst ? L", current results first" : L"") + L")");
    }
    UpdateFilterHeader();
    NotifyChanged();
    return spool;
}

void FileTab::StopSpool(FilterSpoolStop reason) {
    if (!spool_) {
        return;
    }
    spool_->Stop(reason);
    spoolStopReported_ = true;  // vom Benutzer gestoppt: kein Hinweis.
    if (reason == FilterSpoolStop::User) {
        spool_.reset();  // nichts zu quittieren.
    }
    UpdateFilterHeader();
    NotifyChanged();
}

bool FileTab::IsSpooling() const { return spool_ && spool_->Status().running; }

void FileTab::AcknowledgeSpool() {
    if (spool_ && !spool_->Status().running) {
        spool_.reset();
        UpdateFilterHeader();
        NotifyChanged();
    }
}

void FileTab::OnSpoolChange() {
    spoolMessagePosted_ = false;
    if (!spool_) {
        return;
    }
    const FilterSpoolStatus status = spool_->Status();
    if (!status.running && !spoolStopReported_) {
        // Von selbst gestoppt: der Thread ist fertig - abmelden und warten
        // kostet nichts mehr. Die Anzeige bleibt bis zum Quittieren.
        spool_->Stop(status.stop);
        spoolStopReported_ = true;
        AVTAIL_LOG_WRN(logTag_ + L"Spooling to " + log::Quote(spool_->Path()) + L" stopped by itself (" +
                       FilterSpoolStopKey(status.stop) + L")" + (status.error.empty() ? L"" : L": " + status.error));
        if (spoolStoppedCallback_) {
            spoolStoppedCallback_(*this, status);
        }
    }
    UpdateFilterHeader();
    NotifyChanged();
}

}  // namespace avtail
