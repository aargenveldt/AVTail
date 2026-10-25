// Console runner for the FileWindow/LongPath/Logging smoke tests - lets both
// this session and later `ctest` runs check the result by exit code instead
// of needing a debugger attached to read AVTail.exe's OutputDebugStringW log
// (see main.cpp's CheckFileWindowSmokeTest()/CheckLoggingSmokeTest(), which
// run the same checks for manual/interactive use).
#include <cstdio>
#include <string>
#include <vector>

#include "SmokeTests.h"

int main() {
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
    const bool loggingOk = avtail::RunLoggingSmokeTest(log);
    const bool displayTextOk = avtail::RunDisplayTextSmokeTest(log);
    const bool recentFileListOk = avtail::RunRecentFileListSmokeTest(log);
    const bool activityMeterOk = avtail::RunActivityMeterSmokeTest(log);
    const bool allPassed = longPathOk && fileWindowOk && fileWindowRefreshOk && fileWatchHandlerOk &&
                            textDecoderOk && fileViewManagerOk && truncateRewriteRaceOk &&
                            manualWindowPlannerOk && highlightingOk && filterResultStoreOk &&
                            lineFilterEngineOk && filterLineReaderOk && loggingOk && displayTextOk &&
                            recentFileListOk && activityMeterOk;

    for (const std::wstring& line : log) {
        std::fwprintf(stdout, L"%ls\n", line.c_str());
    }
    std::fwprintf(stdout, L"%ls\n",
                  allPassed ? L"ALL SMOKE TESTS PASSED" : L"SMOKE TESTS FAILED");

    return allPassed ? 0 : 1;
}
