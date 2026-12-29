#include "AppSettings.h"

#include <algorithm>
#include <climits>

#include "FilterResultStore.h"
#include "SettingsCatalog.h"

namespace avtail {

namespace {

// Wert einer Option - fehlt er oder ist er ungueltig, der Standard.
std::wstring Value(const SettingsValues& values, const wchar_t* key) {
    const OptionDef* option = FindOption(key);
    if (!option) {
        return {};
    }
    const auto it = values.find(key);
    if (it == values.end() || ValidateOptionValue(*option, it->second)) {
        return option->defaultValue;
    }
    return NormalizeOptionValue(*option, it->second);
}

bool Flag(const SettingsValues& values, const wchar_t* key) {
    return Value(values, key) == L"1";
}

long long Number(const SettingsValues& values, const wchar_t* key) {
    return ParseIntInRange(Value(values, key), LLONG_MIN / 2, LLONG_MAX / 2).value_or(0);
}

// Index des Werts in der Auswahlliste der Option.
int ChoiceIndex(const SettingsValues& values, const wchar_t* key) {
    const OptionDef* option = FindOption(key);
    const std::wstring value = Value(values, key);
    if (option) {
        for (std::size_t i = 0; i < option->choices.size(); ++i) {
            if (value == option->choices[i].value) {
                return static_cast<int>(i);
            }
        }
    }
    return 0;
}

std::optional<COLORREF> Color(const SettingsValues& values, const wchar_t* key) {
    if (const auto color = ParseColorText(Value(values, key))) {
        return static_cast<COLORREF>(*color);
    }
    return std::nullopt;
}

ButtonLabel Label(const SettingsValues& values, const wchar_t* key) {
    return ParseButtonLabel(Value(values, key)).value_or(ButtonLabel::IconAndText);
}

// Funktionslokal: der Katalog ist selbst ein statisches Objekt einer anderen
// Datei (Reihenfolge der Initialisierung).
AppSettings& Settings() {
    static AppSettings settings;
    return settings;
}

SettingsValues& Values() {
    static SettingsValues values = DefaultSettingsValues();
    return values;
}

}  // namespace

AppSettings ToAppSettings(const SettingsValues& values) {
    AppSettings s;
    s.tabPosition = ChoiceIndex(values, L"TabPosition");
    s.tabNameMaxChars = static_cast<int>(Number(values, L"TabNameMaxChars"));
    s.middleClickClosesTab = Flag(values, L"MiddleClickClosesTab");
    s.autoHideEmptyView = Flag(values, L"AutoHideEmptyView");
    s.focusFrameColor = Color(values, L"FocusFrameColor").value_or(s.focusFrameColor);
    s.recentFilesCount = static_cast<int>(Number(values, L"RecentFilesCount"));
    s.recentPathMaxChars = static_cast<int>(Number(values, L"RecentPathMaxChars"));
    s.dialogsOptimizedSize = ChoiceIndex(values, L"DialogInitialSize") == 1;
    s.configAutoReload = Flag(values, L"ConfigAutoReload");
    s.helpZoomPercent = static_cast<int>(Number(values, L"HelpZoomPercent"));
    s.cheatSheetsOnTop = Flag(values, L"CheatSheetsOnTop");
    s.helpEscCloses = Flag(values, L"HelpEscCloses");
    s.configReloadToast = ChoiceIndex(values, L"ConfigReloadNotice") == 0;

    s.followTailOnOpen = Flag(values, L"FollowTailOnOpen");
    s.askForDuplicates = Flag(values, L"AskForDuplicates");
    s.confirmThreshold = static_cast<unsigned>(Number(values, L"ConfirmThreshold"));

    s.fontFace = Value(values, L"FontFace");
    s.fontPointSize = static_cast<int>(Number(values, L"FontSize"));
    s.lineSpacingPx = static_cast<int>(Number(values, L"LineSpacing"));
    s.textColor = Color(values, L"TextColor");
    s.backgroundColor = Color(values, L"BackgroundColor");
    s.wordWrap = Flag(values, L"WordWrap");
    s.filterWordWrap = Flag(values, L"FilterWordWrap");
    s.wrapIndentChars = static_cast<int>(Number(values, L"WrapIndent"));
    s.tabWidthChars = static_cast<int>(Number(values, L"TabWidth"));
    s.tabStops = ChoiceIndex(values, L"TabMode") == 0;
    s.controlCharMode = ChoiceIndex(values, L"ControlChars");
    s.controlCharReplacement = Value(values, L"ControlCharReplacement");
    s.showUnicodeFormatChars = Flag(values, L"ShowUnicodeFormatChars");
    s.showTabArrows = Flag(values, L"ShowTabArrows");
    s.showLineEnds = Flag(values, L"ShowLineEnds");  // [24] Phase 3
    s.wholeLineToEdge = Flag(values, L"WholeLineToEdge");
    s.verticalCentered = ChoiceIndex(values, L"VerticalAlignment") == 1;

    s.followColor = Color(values, L"FollowColor").value_or(s.followColor);
    s.pausedColor = Color(values, L"PausedColor").value_or(s.pausedColor);
    s.pausedBanner = Flag(values, L"PausedBanner");
    s.pausedTabMarker = Flag(values, L"PausedTabMarker");
    s.followFilterTail = ChoiceIndex(values, L"FollowFilterTail");

    s.toolbar = ParseToolbarLayout(Value(values, L"ToolbarLayout")).value_or(DefaultToolbarLayout());
    s.filterHeaderLabels.start = Label(values, L"FilterButtonStart");
    s.filterHeaderLabels.pause = Label(values, L"FilterButtonPause");
    s.filterHeaderLabels.stop = Label(values, L"FilterButtonStop");
    s.filterHeaderLabels.clear = Label(values, L"FilterButtonClear");
    s.filterHeaderLabels.tail = Label(values, L"FilterButtonTail");
    s.filterHeaderLabels.follow = Label(values, L"FilterButtonFollow");
    s.filterHeaderLabels.wordWrap = Label(values, L"FilterButtonWordWrap");
    s.filterInputLabels = Label(values, L"FilterInputLabels");

    s.filterHistorySize = static_cast<int>(Number(values, L"FilterHistorySize"));
    s.filterSyncContextLines = static_cast<int>(Number(values, L"FilterSyncContext"));
    s.filterViewKeyF4 = Flag(values, L"FilterViewKeyF4");
    s.collapsedKeepsHeader = Flag(values, L"CollapsedKeepsHeader");
    s.pausedChangeHighlightsRestart = Flag(values, L"PausedChangeHighlightsRestart");
    s.filterMaxResultsMiB = static_cast<int>(Number(values, L"FilterMaxResultsMiB"));
    s.filterColumnLine = Flag(values, L"FilterColumnLine");
    s.filterColumnTime = Flag(values, L"FilterColumnTime");
    s.filterColumnGroups = Flag(values, L"FilterColumnGroups");
    s.filterTextOnly = Flag(values, L"FilterTextOnly");
    s.filterCopyLineTextOnly = Flag(values, L"FilterCopyLineTextOnly");
    s.filterLineCountPass = Flag(values, L"FilterLineCountPass");
    s.filterGroupScope = ChoiceIndex(values, L"FilterGroupScope");
    s.filterMaxGroupColumns = static_cast<int>(Number(values, L"FilterMaxGroupColumns"));
    s.filterTimeFormat = ChoiceIndex(values, L"FilterTimeFormat");
    s.filterTimeStepMs = ChoiceIndex(values, L"FilterTimeStep") == 1 ? 100 : 1000;
    s.filterColumnWidthMode = ChoiceIndex(values, L"FilterColumnWidth");
    s.filterColumnWidthPx = static_cast<int>(Number(values, L"FilterColumnWidthPx"));
    s.spoolMaxFileMiB = static_cast<int>(Number(values, L"SpoolMaxFileMiB"));
    s.spoolMaxHours = static_cast<int>(Number(values, L"SpoolMaxHours"));
    s.spoolMinFreeDiskMiB = static_cast<int>(Number(values, L"SpoolMinFreeDiskMiB"));
    s.scopedMaxLines = static_cast<int>(Number(values, L"ScopedMaxLines"));
    s.scopedMaxOpenGroups = static_cast<int>(Number(values, L"ScopedMaxOpenGroups"));
    s.scopedAbortToast = Flag(values, L"ScopedAbortToast");

    s.highlightHistorySize = static_cast<int>(Number(values, L"HighlightHistorySize"));
    s.findCacheSize = static_cast<int>(Number(values, L"FindCacheSize"));
    // Tabulator und Zeilenwechsel trennen immer (sie lassen sich in der
    // Textbox nicht eingeben) - wie im bisherigen Standard.
    s.wordBoundaries.separatorChars = Value(values, L"WordSeparators") + L"\t\n\r\f\v";
    s.wordBoundaries.includeWhitespaceClass = Flag(values, L"SeparatorWhitespace");
    s.wordBoundaries.includePunctuationClass = Flag(values, L"SeparatorPunctuation");
    s.wordBoundaries.includeControlClass = Flag(values, L"SeparatorControl");

    s.defaultEncoding = ParseEncodingChoice(Value(values, L"DefaultEncoding")).value_or(EncodingChoice{});
    s.fallbackUtf8 = ChoiceIndex(values, L"FallbackEncoding") == 1;
    s.ansiCodePage = static_cast<unsigned>(Number(values, L"AnsiCodePage"));
    s.lineEnding = ChoiceIndex(values, L"LineEnding");

    s.copyConfirmBytes = static_cast<std::int64_t>(Number(values, L"CopyConfirmMB")) << 20;
    s.copyHtmlMaxChars = static_cast<std::size_t>(Number(values, L"CopyHtmlMaxMB")) << 20;

    s.crashDump = Flag(values, L"CrashDump");
    s.loggingEnabled = Flag(values, L"Enabled");

    s.followWindowBytes = static_cast<std::size_t>(Number(values, L"FollowWindowKiB")) << 10;
    s.followLinesBudgetBytes = static_cast<std::int64_t>(Number(values, L"FollowLinesBudgetKiB")) << 10;
    s.manualWindowBytes = static_cast<std::size_t>(Number(values, L"ManualWindowKiB")) << 10;
    s.manualReloadMarginBytes = std::min(static_cast<std::int64_t>(Number(values, L"ManualReloadMarginKiB")) << 10,
                                         static_cast<std::int64_t>(s.manualWindowBytes / 4));
    s.manualMaxEmptyReloads = static_cast<int>(Number(values, L"ManualMaxEmptyReloads"));
    // [16]: hoechstens 16 MiB (Katalog), gerechnet mit 16 MiB - 1 Byte - die
    // Laenge einer Trefferzeile hat im Ergebnisrecord 24 Bit.
    s.maxLineBytes = std::min(static_cast<std::size_t>(Number(values, L"MaxLineMiB")) << 20, kMaxFilterLineBytes);
    s.filterViewWindowHits = static_cast<std::size_t>(Number(values, L"FilterViewWindowHits"));
    s.filterViewTextBudgetBytes = static_cast<std::size_t>(Number(values, L"FilterViewTextBudgetKiB")) << 10;
    s.filterViewReloadMarginRows =
        std::min(static_cast<std::size_t>(Number(values, L"FilterViewReloadMarginRows")), s.filterViewWindowHits / 4);

    s.pollIntervalMs = static_cast<int>(Number(values, L"PollIntervalMs"));
    s.deletedDebounceCycles = static_cast<int>(Number(values, L"DeletedDebounceCycles"));
    s.indicatorRefreshMs = static_cast<int>(Number(values, L"IndicatorRefreshMs"));
    s.toastVisibleMs = static_cast<int>(Number(values, L"ToastVisibleMs"));
    s.selectionDragScrollMs = static_cast<int>(Number(values, L"SelectionDragScrollMs"));
    s.tabDragScrollMs = static_cast<int>(Number(values, L"TabDragScrollMs"));
    s.doubleEscapeMs = static_cast<int>(Number(values, L"DoubleEscapeMs"));
    s.tripleEscapeMs = static_cast<int>(Number(values, L"TripleEscapeMs"));
    s.configReloadDelayMs = static_cast<int>(Number(values, L"ConfigReloadDelayMs"));
    for (ActivityMeter::Config* config : {&s.tabActivity, &s.filterActivity}) {
        config->windowMs = Number(values, L"ActivityWindowMs");
        config->idleMs = Number(values, L"ActivityIdleMs");
        const std::wstring prefix = config == &s.tabActivity ? L"ActivityLevel" : L"FilterActivityLevel";
        for (int i = 0; i < 4; ++i) {
            config->thresholds[i] = static_cast<double>(Number(values, (prefix + std::to_wstring(i + 1)).c_str()));
        }
        std::sort(std::begin(config->thresholds), std::end(config->thresholds));
    }

    s.gutterColor = Color(values, L"GutterColor").value_or(s.gutterColor);
    s.controlBoxFontPercent = static_cast<int>(Number(values, L"ControlBoxFontPercent"));
    s.controlBoxBackground = Color(values, L"ControlBoxBackground");
    s.controlBoxForeground = Color(values, L"ControlBoxForeground");
    s.tabArrowColor = Color(values, L"TabArrowColor").value_or(s.tabArrowColor);
    s.gutterLineColor = Color(values, L"GutterLineColor").value_or(s.gutterLineColor);
    s.markerBorderColor = Color(values, L"MarkerBorderColor").value_or(s.markerBorderColor);
    s.markerFillColor = Color(values, L"MarkerFillColor").value_or(s.markerFillColor);
    s.gutterWidthPx = static_cast<int>(Number(values, L"GutterWidthPx"));
    s.markerDiameterPx = static_cast<int>(Number(values, L"MarkerDiameterPx"));
    s.lineMarkerDiameterPx = static_cast<int>(Number(values, L"LineMarkerDiameterPx"));
    s.textPaddingPx = static_cast<int>(Number(values, L"TextPaddingPx"));
    s.hitMarkerColor = Color(values, L"HitMarkerColor").value_or(s.hitMarkerColor);
    s.hitSymbolColor = Color(values, L"HitSymbolColor").value_or(s.hitSymbolColor);
    s.triggerSymbolColor = Color(values, L"TriggerSymbolColor").value_or(s.triggerSymbolColor);
    s.terminatorSymbolColor = Color(values, L"TerminatorSymbolColor").value_or(s.terminatorSymbolColor);
    s.referenceSymbolColor = Color(values, L"ReferenceSymbolColor").value_or(s.referenceSymbolColor);
    s.referencedSymbolColor = Color(values, L"ReferencedSymbolColor").value_or(s.referencedSymbolColor);
    s.referenceTint = Color(values, L"ReferenceTint").value_or(s.referenceTint);
    s.referencedTint = Color(values, L"ReferencedTint").value_or(s.referencedTint);
    s.selectionMatchBackground = Color(values, L"SelectionMatchBackground").value_or(s.selectionMatchBackground);
    s.findMatchBackground = Color(values, L"FindMatchBackground").value_or(s.findMatchBackground);
    return s;
}

const AppSettings& CurrentSettings() {
    return Settings();
}

const SettingsValues& CurrentSettingsValues() {
    return Values();
}

void SetCurrentSettings(const SettingsValues& values) {
    Values() = values;
    Settings() = ToAppSettings(values);
}

}  // namespace avtail
