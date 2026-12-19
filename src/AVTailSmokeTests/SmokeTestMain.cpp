// Console runner for all smoke tests of the shared logic layer (src/Common)
// - the only place they run: `ctest` and manual runs check the result by
// exit code. (Until GUI phase 1, AVTail.exe additionally ran a subset at
// every start, which delayed the main window by ~3 s - removed, see
// docs/Decisions.md #24.)
#include <cstdio>
#include <string>
#include <vector>

#include "BuildInfo.h"
#include "SmokeTests.h"

int wmain(int argc, wchar_t** argv) {
    // Kindprozess des Tests der gemeinsamen Logdatei.
    if (argc >= 2 && std::wstring(argv[1]) == L"--log-writer") {
        return avtail::RunLogWriterChild(std::vector<std::wstring>(argv + 2, argv + argc));
    }
    if (argc >= 3 && std::wstring(argv[1]) == L"--bench-line-count") {
        return avtail::RunLineCountBenchmark(argv[2]);
    }
    // Build-Informationen als Markdown fuer die Release-Notes
    // (.github/workflows/release.yml) - dieselben Werte wie im About-Dialog.
    if (argc >= 2 && std::wstring(argv[1]) == L"--build-info") {
        std::fwprintf(stdout, L"%ls", avtail::FormatBuildInfoMarkdown(avtail::CompiledBuildInfo()).c_str());
        return 0;
    }

    std::vector<std::wstring> log;

    const bool longPathOk = avtail::RunLongPathSmokeTest(log);
    const bool fileWindowOk = avtail::RunFileWindowSmokeTest(log);
    const bool fileWindowRefreshOk = avtail::RunFileWindowRefreshSmokeTest(log);
    const bool fileWatchHandlerOk = avtail::RunFileWatchHandlerSmokeTest(log);
    const bool textDecoderOk = avtail::RunTextDecoderSmokeTest(log);
    const bool fileViewManagerOk = avtail::RunFileViewManagerSmokeTest(log);
    const bool truncateRewriteRaceOk = avtail::RunTruncateRewriteRaceSmokeTest(log);
    const bool manualWindowPlannerOk = avtail::RunManualWindowPlannerSmokeTest(log);
    const bool highlightingOk = avtail::RunHighlightingSmokeTest(log);
    const bool filterResultStoreOk = avtail::RunFilterResultStoreSmokeTest(log);
    const bool lineFilterEngineOk = avtail::RunLineFilterEngineSmokeTest(log);
    const bool filterLineReaderOk = avtail::RunFilterLineReaderSmokeTest(log);
    const bool filterLineNumberOk = avtail::RunFilterLineNumberSmokeTest(log);
    const bool filterGroupColumnsOk = avtail::RunFilterGroupColumnsSmokeTest(log);
    const bool loggingOk = avtail::RunLoggingSmokeTest(log);
    const bool displayTextOk = avtail::RunDisplayTextSmokeTest(log);
    const bool recentFileListOk = avtail::RunRecentFileListSmokeTest(log);
    const bool activityMeterOk = avtail::RunActivityMeterSmokeTest(log);
    const bool encodingChoiceOk = avtail::RunEncodingChoiceSmokeTest(log);
    const bool tabStripModelOk = avtail::RunTabStripModelSmokeTest(log);
    const bool textWrapOk = avtail::RunTextWrapSmokeTest(log);
    const bool lineSelectionOk = avtail::RunLineSelectionSmokeTest(log);
    const bool fileLineScannerOk = avtail::RunFileLineScannerSmokeTest(log);
    const bool clipboardHtmlOk = avtail::RunClipboardHtmlSmokeTest(log);
    const bool lineCaretOk = avtail::RunLineCaretSmokeTest(log);
    const bool filterInputModelOk = avtail::RunFilterInputModelSmokeTest(log);
    const bool highlightRuleListOk = avtail::RunHighlightRuleListSmokeTest(log);
    const bool favoriteListOk = avtail::RunFavoriteListSmokeTest(log);
    const bool configSetOk = avtail::RunConfigSetSmokeTest(log);
    const bool configSetReferenceOk = avtail::RunConfigSetReferenceSmokeTest(log);
    const bool commandLineOk = avtail::RunCommandLineSmokeTest(log);
    const bool logConfigOk = avtail::RunLogConfigSmokeTest(log);
    const bool sharedLogOk = avtail::RunSharedLogSmokeTest(log);
    const bool globOk = avtail::RunGlobSmokeTest(log);
    const bool fileCollectorOk = avtail::RunFileCollectorSmokeTest(log);
    const bool pathMacrosOk = avtail::RunPathMacrosSmokeTest(log);
    const bool fastOpenOk = avtail::RunFastOpenSmokeTest(log);
    const bool settingsModelOk = avtail::RunSettingsModelSmokeTest(log);
    const bool configTreeOk = avtail::RunConfigTreeSmokeTest(log);
    const bool configExchangeOk = avtail::RunConfigExchangeSmokeTest(log);
    const bool configMergeOk = avtail::RunConfigMergeSmokeTest(log);
    const bool filterExportOk = avtail::RunFilterExportSmokeTest(log);
    const bool filterSpoolOk = avtail::RunFilterSpoolSmokeTest(log);
    const bool scopedGroupOk = avtail::RunScopedGroupSmokeTest(log);
    const bool filterEqualityOk = avtail::RunFilterEqualitySmokeTest(log);
    const bool findTextOk = avtail::RunFindTextSmokeTest(log);
    const bool helpDocumentOk = avtail::RunHelpDocumentSmokeTest(log);
    const bool helpContentOk = avtail::RunHelpContentSmokeTest(log);
    const bool specialCharsOk = avtail::RunSpecialCharsSmokeTest(log);
    const bool buildInfoOk = avtail::RunBuildInfoSmokeTest(log);
    const bool win7CompatOk = avtail::RunWin7CompatSmokeTest(log);
    const bool allPassed = longPathOk && fileWindowOk && fileWindowRefreshOk && fileWatchHandlerOk &&
                            textDecoderOk && fileViewManagerOk && truncateRewriteRaceOk &&
                            manualWindowPlannerOk && highlightingOk && filterResultStoreOk &&
                            lineFilterEngineOk && filterLineReaderOk && filterLineNumberOk && filterGroupColumnsOk && loggingOk && displayTextOk &&
                            recentFileListOk && activityMeterOk && encodingChoiceOk &&
                            tabStripModelOk && textWrapOk && lineSelectionOk &&
                            fileLineScannerOk && clipboardHtmlOk && lineCaretOk &&
                            filterInputModelOk && highlightRuleListOk && favoriteListOk &&
                            configSetOk && configSetReferenceOk && commandLineOk && logConfigOk &&
                            sharedLogOk && globOk && fileCollectorOk && pathMacrosOk &&
                            fastOpenOk && settingsModelOk && configTreeOk &&
                            configExchangeOk && configMergeOk && filterExportOk && filterSpoolOk && scopedGroupOk &&
                            filterEqualityOk && findTextOk && helpDocumentOk && helpContentOk && specialCharsOk &&
                            buildInfoOk && win7CompatOk;

    for (const std::wstring& line : log) {
        std::fwprintf(stdout, L"%ls\n", line.c_str());
    }
    // Am Ende noch einmal die fehlgeschlagenen Gruppen - die Einzelmeldungen
    // stehen weiter oben und sind in einem langen CI-Log leicht zu uebersehen.
    struct Result {
        const wchar_t* name;
        bool ok;
    };
    const Result results[] = {
        {L"LongPath", longPathOk},
        {L"FileWindow", fileWindowOk},
        {L"FileWindowRefresh", fileWindowRefreshOk},
        {L"FileWatchHandler", fileWatchHandlerOk},
        {L"TextDecoder", textDecoderOk},
        {L"FileViewManager", fileViewManagerOk},
        {L"TruncateRewriteRace", truncateRewriteRaceOk},
        {L"ManualWindowPlanner", manualWindowPlannerOk},
        {L"Highlighting", highlightingOk},
        {L"FilterResultStore", filterResultStoreOk},
        {L"LineFilterEngine", lineFilterEngineOk},
        {L"FilterLineReader", filterLineReaderOk},
        {L"FilterLineNumber", filterLineNumberOk},
        {L"FilterGroupColumns", filterGroupColumnsOk},
        {L"Logging", loggingOk},
        {L"DisplayText", displayTextOk},
        {L"RecentFileList", recentFileListOk},
        {L"ActivityMeter", activityMeterOk},
        {L"EncodingChoice", encodingChoiceOk},
        {L"TabStripModel", tabStripModelOk},
        {L"TextWrap", textWrapOk},
        {L"LineSelection", lineSelectionOk},
        {L"FileLineScanner", fileLineScannerOk},
        {L"ClipboardHtml", clipboardHtmlOk},
        {L"LineCaret", lineCaretOk},
        {L"FilterInputModel", filterInputModelOk},
        {L"HighlightRuleList", highlightRuleListOk},
        {L"FavoriteList", favoriteListOk},
        {L"ConfigSet", configSetOk},
        {L"ConfigSetReference", configSetReferenceOk},
        {L"CommandLine", commandLineOk},
        {L"LogConfig", logConfigOk},
        {L"SharedLog", sharedLogOk},
        {L"Glob", globOk},
        {L"FileCollector", fileCollectorOk},
        {L"PathMacros", pathMacrosOk},
        {L"FastOpen", fastOpenOk},
        {L"SettingsModel", settingsModelOk},
        {L"ConfigTree", configTreeOk},
        {L"ConfigExchange", configExchangeOk},
        {L"ConfigMerge", configMergeOk},
        {L"FilterExport", filterExportOk},
        {L"FilterSpool", filterSpoolOk},
        {L"ScopedGroup", scopedGroupOk},
        {L"FilterEquality", filterEqualityOk},
        {L"FindText", findTextOk},
        {L"SpecialChars", specialCharsOk},
        {L"HelpDocument", helpDocumentOk},
        {L"HelpContent", helpContentOk},
        {L"BuildInfo", buildInfoOk},
        {L"Win7Compat", win7CompatOk},
    };
    std::wstring failed;
    for (const Result& result : results) {
        if (!result.ok) {
            failed += (failed.empty() ? L"" : L", ") + std::wstring(result.name);
        }
    }
    if (!failed.empty()) {
        std::fwprintf(stdout, L"Failed: %ls\n", failed.c_str());
    }
    std::fwprintf(stdout, L"%ls\n",
                  allPassed ? L"ALL SMOKE TESTS PASSED" : L"SMOKE TESTS FAILED");

    return allPassed ? 0 : 1;
}
