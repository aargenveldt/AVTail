#pragma once

#include <string>
#include <vector>

namespace avtail {

// All return true iff every check passed. Each appends one human-readable
// line per check (and any skip reason) to `log` regardless of outcome; the
// console runner (AVTailSmokeTests) prints it to stdout.
bool RunLongPathSmokeTest(std::vector<std::wstring>& log);
bool RunFileWindowSmokeTest(std::vector<std::wstring>& log);
bool RunFileWindowRefreshSmokeTest(std::vector<std::wstring>& log);
bool RunFileWatchHandlerSmokeTest(std::vector<std::wstring>& log);
bool RunLoggingSmokeTest(std::vector<std::wstring>& log);
bool RunTextDecoderSmokeTest(std::vector<std::wstring>& log);
bool RunFileViewManagerSmokeTest(std::vector<std::wstring>& log);
bool RunTruncateRewriteRaceSmokeTest(std::vector<std::wstring>& log);
bool RunManualWindowPlannerSmokeTest(std::vector<std::wstring>& log);
bool RunHighlightingSmokeTest(std::vector<std::wstring>& log);
bool RunFilterResultStoreSmokeTest(std::vector<std::wstring>& log);
bool RunLineFilterEngineSmokeTest(std::vector<std::wstring>& log);
bool RunFilterLineReaderSmokeTest(std::vector<std::wstring>& log);
// [16]: Zeilennummern der Treffer und Zaehldurchlauf.
bool RunFilterLineNumberSmokeTest(std::vector<std::wstring>& log);
// [16]: Regex-Gruppenspalten.
bool RunFilterGroupColumnsSmokeTest(std::vector<std::wstring>& log);
// [16]: Messung des Zaehldurchlaufs (--bench-line-count <Datei>), kein Test.
int RunLineCountBenchmark(const std::wstring& path);
// GUI helpers (GuiSmokeTests.cpp).
bool RunDisplayTextSmokeTest(std::vector<std::wstring>& log);
bool RunRecentFileListSmokeTest(std::vector<std::wstring>& log);
bool RunActivityMeterSmokeTest(std::vector<std::wstring>& log);
bool RunEncodingChoiceSmokeTest(std::vector<std::wstring>& log);
bool RunTabStripModelSmokeTest(std::vector<std::wstring>& log);
bool RunTextWrapSmokeTest(std::vector<std::wstring>& log);
bool RunLineSelectionSmokeTest(std::vector<std::wstring>& log);
bool RunFileLineScannerSmokeTest(std::vector<std::wstring>& log);
bool RunClipboardHtmlSmokeTest(std::vector<std::wstring>& log);
bool RunLineCaretSmokeTest(std::vector<std::wstring>& log);
bool RunFilterInputModelSmokeTest(std::vector<std::wstring>& log);
bool RunHighlightRuleListSmokeTest(std::vector<std::wstring>& log);
bool RunFavoriteListSmokeTest(std::vector<std::wstring>& log);
bool RunConfigSetSmokeTest(std::vector<std::wstring>& log);
bool RunConfigSetReferenceSmokeTest(std::vector<std::wstring>& log);
// Kommandozeile und Logging-Einstellungen (CommandLineSmokeTests.cpp).
bool RunCommandLineSmokeTest(std::vector<std::wstring>& log);
bool RunLogConfigSmokeTest(std::vector<std::wstring>& log);
// Startet den Testlaeufer mehrmals selbst ("--log-writer ...").
bool RunSharedLogSmokeTest(std::vector<std::wstring>& log);
// Kindprozess von RunSharedLogSmokeTest: args nach "--log-writer".
int RunLogWriterChild(const std::vector<std::wstring>& args);
// Glob (GlobSmokeTests.cpp).
bool RunGlobSmokeTest(std::vector<std::wstring>& log);
bool RunFileCollectorSmokeTest(std::vector<std::wstring>& log);
// Makros in Pfaden und Mustern (PathMacrosSmokeTests.cpp).
bool RunPathMacrosSmokeTest(std::vector<std::wstring>& log);
// Fast-Open-Modell (FastOpenSmokeTests.cpp).
bool RunFastOpenSmokeTest(std::vector<std::wstring>& log);
// Bausteine des Konfigurationsdialogs (SettingsSmokeTests.cpp).
bool RunSettingsModelSmokeTest(std::vector<std::wstring>& log);
// Export/Import der Konfiguration ([15]).
bool RunConfigTreeSmokeTest(std::vector<std::wstring>& log);
bool RunConfigExchangeSmokeTest(std::vector<std::wstring>& log);
bool RunConfigMergeSmokeTest(std::vector<std::wstring>& log);
// Textexport der Filteransicht ([18]).
bool RunFilterExportSmokeTest(std::vector<std::wstring>& log);
bool RunFilterSpoolSmokeTest(std::vector<std::wstring>& log);
// Filtergruppen ([20]).
bool RunScopedGroupSmokeTest(std::vector<std::wstring>& log);
// [21] Optimierung der Filterengine: neuer Weg gleich dem bisherigen.
bool RunFilterEqualitySmokeTest(std::vector<std::wstring>& log);

// [22] Find Text: Matcher, Suche in Datei und Trefferliste, Treffer-Cache.
bool RunFindTextSmokeTest(std::vector<std::wstring>& log);

// [23] Hilfe: Parser, Ausgabe (RTF/HTML/Markdown), Suche, Pruefung.
bool RunHelpDocumentSmokeTest(std::vector<std::wstring>& log);
// [23] Hilfeinhalte (docs/help/en): Pruefung und Abdeckung der Kontexthilfe.
bool RunHelpContentSmokeTest(std::vector<std::wstring>& log);
// Build-Informationen: Makros der Uebersetzung gleich den von CMake gelesenen.
bool RunBuildInfoSmokeTest(std::vector<std::wstring>& log);
// Windows-7-Build: Systemzeit der STL ueber den Ersatz von
// GetSystemTimePreciseAsFileTime (Win7Compat.cpp).
bool RunWin7CompatSmokeTest(std::vector<std::wstring>& log);

// [24] Steuerzeichen: Klassifizierung, Kuerzel, Ersatzzeichen.
bool RunSpecialCharsSmokeTest(std::vector<std::wstring>& log);

}  // namespace avtail
