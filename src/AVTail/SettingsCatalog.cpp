#include "SettingsCatalog.h"

#include <algorithm>
#include <set>
#include <utility>

#include "EncodingChoice.h"
#include "LogOptions.h"
#include "Logging.h"
#include "RegistryValues.h"
#include "SpecialChars.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kAppKey[] = AVTAIL_REGISTRY_ROOT L"\\";
constexpr wchar_t kSettingsSubkey[] = L"Settings";

// Erzeugt einmalig aus einer Tabelle (Schluessel, Art, Gruppen, Standard,
// Grenzen, Texte) - Texte in der STRINGTABLE (IDS_OPT_*), Reihenfolge =
// Reihenfolge auf den Seiten.
const std::vector<OptionDef> kCatalog = {
    {L"TabPosition", nullptr, OptionKind::Choice, {SettingsGroup::General}, IDS_OPT_TAB_POSITION_TITLE, IDS_OPT_TAB_POSITION_HELP,
     L"Top", 0, 0, 0, {{L"Top", IDS_OPT_TAB_POSITION_C0}, {L"Bottom", IDS_OPT_TAB_POSITION_C1}, {L"Left", IDS_OPT_TAB_POSITION_C2}, {L"Right", IDS_OPT_TAB_POSITION_C3}}},
    {L"TabNameMaxChars", nullptr, OptionKind::Int, {SettingsGroup::General}, IDS_OPT_TAB_NAME_MAX_CHARS_TITLE, IDS_OPT_TAB_NAME_MAX_CHARS_HELP,
     L"30", 20, 200, IDS_SETUNIT_CHARACTERS, {}},
    {L"MiddleClickClosesTab", nullptr, OptionKind::Bool, {SettingsGroup::General}, IDS_OPT_MIDDLE_CLICK_CLOSES_TAB_TITLE, IDS_OPT_MIDDLE_CLICK_CLOSES_TAB_HELP,
     L"1", 0, 0, 0, {}},
    {L"AutoHideEmptyView", nullptr, OptionKind::Bool, {SettingsGroup::General}, IDS_OPT_AUTO_HIDE_EMPTY_VIEW_TITLE, IDS_OPT_AUTO_HIDE_EMPTY_VIEW_HELP,
     L"0", 0, 0, 0, {}},
    {L"FocusFrameColor", nullptr, OptionKind::Color, {SettingsGroup::General}, IDS_OPT_FOCUS_FRAME_COLOR_TITLE, IDS_OPT_FOCUS_FRAME_COLOR_HELP,
     L"#0078D7", 0, 0, 0, {}},
    {L"RecentFilesCount", nullptr, OptionKind::Int, {SettingsGroup::General}, IDS_OPT_RECENT_FILES_COUNT_TITLE, IDS_OPT_RECENT_FILES_COUNT_HELP,
     L"15", 0, 50, IDS_SETUNIT_FILES, {}},
    {L"RecentPathMaxChars", nullptr, OptionKind::Int, {SettingsGroup::General}, IDS_OPT_RECENT_PATH_MAX_CHARS_TITLE, IDS_OPT_RECENT_PATH_MAX_CHARS_HELP,
     L"50", 20, 260, IDS_SETUNIT_CHARACTERS, {}},
    {L"ConfigAutoReload", nullptr, OptionKind::Bool, {SettingsGroup::General}, IDS_OPT_CONFIG_AUTO_RELOAD_TITLE, IDS_OPT_CONFIG_AUTO_RELOAD_HELP,
     L"1", 0, 0, 0, {}},
    {L"ConfigReloadNotice", nullptr, OptionKind::Choice, {SettingsGroup::General}, IDS_OPT_CONFIG_RELOAD_NOTICE_TITLE, IDS_OPT_CONFIG_RELOAD_NOTICE_HELP,
     L"Toast", 0, 0, 0, {{L"Toast", IDS_OPT_CONFIG_RELOAD_NOTICE_C0}, {L"Log", IDS_OPT_CONFIG_RELOAD_NOTICE_C1}}},
    {L"DialogInitialSize", nullptr, OptionKind::Choice, {SettingsGroup::General}, IDS_OPT_DIALOG_INITIAL_SIZE_TITLE, IDS_OPT_DIALOG_INITIAL_SIZE_HELP,
     L"Minimal", 0, 0, 0, {{L"Minimal", IDS_OPT_DIALOG_INITIAL_SIZE_C0}, {L"Optimized", IDS_OPT_DIALOG_INITIAL_SIZE_C1}}},
    // [23] Hilfe und Cheat-Sheets.
    {L"HelpZoomPercent", nullptr, OptionKind::Int, {SettingsGroup::General}, IDS_OPT_HELP_ZOOM_PERCENT_TITLE, IDS_OPT_HELP_ZOOM_PERCENT_HELP,
     L"100", 50, 300, IDS_SETUNIT_PERCENT, {}},
    {L"CheatSheetsOnTop", nullptr, OptionKind::Bool, {SettingsGroup::General}, IDS_OPT_CHEAT_SHEETS_ON_TOP_TITLE, IDS_OPT_CHEAT_SHEETS_ON_TOP_HELP,
     L"0", 0, 0, 0, {}},
    {L"HelpEscCloses", nullptr, OptionKind::Bool, {SettingsGroup::General}, IDS_OPT_HELP_ESC_CLOSES_TITLE, IDS_OPT_HELP_ESC_CLOSES_HELP,
     L"1", 0, 0, 0, {}},
    {L"FollowTailOnOpen", nullptr, OptionKind::Bool, {SettingsGroup::Opening, SettingsGroup::FollowTail}, IDS_OPT_FOLLOW_TAIL_ON_OPEN_TITLE, IDS_OPT_FOLLOW_TAIL_ON_OPEN_HELP,
     L"1", 0, 0, 0, {}},
    {L"AskForDuplicates", L"Open", OptionKind::Bool, {SettingsGroup::Opening}, IDS_OPT_OPEN_ASK_FOR_DUPLICATES_TITLE, IDS_OPT_OPEN_ASK_FOR_DUPLICATES_HELP,
     L"0", 0, 0, 0, {}},
    {L"ConfirmThreshold", L"Open", OptionKind::Int, {SettingsGroup::Opening}, IDS_OPT_OPEN_CONFIRM_THRESHOLD_TITLE, IDS_OPT_OPEN_CONFIRM_THRESHOLD_HELP,
     L"50", 0, 100000, IDS_SETUNIT_FILES, {}},
    {L"FontFace", nullptr, OptionKind::Font, {SettingsGroup::Display}, IDS_OPT_FONT_FACE_TITLE, IDS_OPT_FONT_FACE_HELP,
     L"", 0, 0, 0, {}},
    {L"FontSize", nullptr, OptionKind::Int, {SettingsGroup::Display}, IDS_OPT_FONT_SIZE_TITLE, IDS_OPT_FONT_SIZE_HELP,
     L"10", 4, 99, IDS_SETUNIT_PT, {}},
    {L"LineSpacing", nullptr, OptionKind::Int, {SettingsGroup::Display}, IDS_OPT_LINE_SPACING_TITLE, IDS_OPT_LINE_SPACING_HELP,
     L"0", 0, 20, IDS_SETUNIT_PX, {}},
    {L"TextColor", nullptr, OptionKind::OptColor, {SettingsGroup::Display}, IDS_OPT_TEXT_COLOR_TITLE, IDS_OPT_TEXT_COLOR_HELP,
     L"", 0, 0, 0, {}},
    {L"BackgroundColor", nullptr, OptionKind::OptColor, {SettingsGroup::Display}, IDS_OPT_BACKGROUND_COLOR_TITLE, IDS_OPT_BACKGROUND_COLOR_HELP,
     L"", 0, 0, 0, {}},
    {L"WordWrap", nullptr, OptionKind::Bool, {SettingsGroup::Display}, IDS_OPT_WORD_WRAP_TITLE, IDS_OPT_WORD_WRAP_HELP,
     L"0", 0, 0, 0, {}},
    {L"FilterWordWrap", nullptr, OptionKind::Bool, {SettingsGroup::Display, SettingsGroup::Filter}, IDS_OPT_FILTER_WORD_WRAP_TITLE, IDS_OPT_FILTER_WORD_WRAP_HELP,
     L"0", 0, 0, 0, {}},
    {L"WrapIndent", nullptr, OptionKind::Int, {SettingsGroup::Display}, IDS_OPT_WRAP_INDENT_TITLE, IDS_OPT_WRAP_INDENT_HELP,
     L"2", 0, 20, IDS_SETUNIT_CHARACTERS, {}},
    {L"TabWidth", nullptr, OptionKind::Int, {SettingsGroup::Display}, IDS_OPT_TAB_WIDTH_TITLE, IDS_OPT_TAB_WIDTH_HELP,
     L"4", 0, 24, IDS_SETUNIT_SPACES, {}},
    // [24] Phase 6: echte Tabstopps (Standard) oder feste Breite.
    {L"TabMode", nullptr, OptionKind::Choice, {SettingsGroup::Display}, IDS_OPT_TAB_MODE_TITLE, IDS_OPT_TAB_MODE_HELP,
     L"TabStops", 0, 0, 0, {{L"TabStops", IDS_OPT_TAB_MODE_C0}, {L"FixedWidth", IDS_OPT_TAB_MODE_C1}}},
    // [24] Anzeige von Steuerzeichen.
    {L"ControlChars", nullptr, OptionKind::Choice, {SettingsGroup::Display}, IDS_OPT_CONTROL_CHARS_TITLE, IDS_OPT_CONTROL_CHARS_HELP,
     L"Abbreviation", 0, 0, 0, {{L"Off", IDS_OPT_CONTROL_CHARS_C0}, {L"Replacement", IDS_OPT_CONTROL_CHARS_C1}, {L"Abbreviation", IDS_OPT_CONTROL_CHARS_C2}}},
    {L"ControlCharReplacement", nullptr, OptionKind::Text, {SettingsGroup::Display}, IDS_OPT_CONTROL_CHAR_REPLACEMENT_TITLE, IDS_OPT_CONTROL_CHAR_REPLACEMENT_HELP,
     L"\u00BF", 0, 0, 0, {}},
    {L"ShowUnicodeFormatChars", nullptr, OptionKind::Bool, {SettingsGroup::Display}, IDS_OPT_SHOW_UNICODE_FORMAT_CHARS_TITLE, IDS_OPT_SHOW_UNICODE_FORMAT_CHARS_HELP,
     L"1", 0, 0, 0, {}},
    {L"ShowTabArrows", nullptr, OptionKind::Bool, {SettingsGroup::Display}, IDS_OPT_SHOW_TAB_ARROWS_TITLE, IDS_OPT_SHOW_TAB_ARROWS_HELP,
     L"0", 0, 0, 0, {}},
    {L"ShowLineEnds", nullptr, OptionKind::Bool, {SettingsGroup::Display}, IDS_OPT_SHOW_LINE_ENDS_TITLE, IDS_OPT_SHOW_LINE_ENDS_HELP,
     L"0", 0, 0, 0, {}},
    {L"WholeLineToEdge", nullptr, OptionKind::Bool, {SettingsGroup::Display, SettingsGroup::Highlighting}, IDS_OPT_WHOLE_LINE_TO_EDGE_TITLE, IDS_OPT_WHOLE_LINE_TO_EDGE_HELP,
     L"1", 0, 0, 0, {}},
    {L"VerticalAlignment", nullptr, OptionKind::Choice, {SettingsGroup::Display, SettingsGroup::Highlighting}, IDS_OPT_VERTICAL_ALIGNMENT_TITLE, IDS_OPT_VERTICAL_ALIGNMENT_HELP,
     L"Baseline", 0, 0, 0, {{L"Baseline", IDS_OPT_VERTICAL_ALIGNMENT_C0}, {L"Centered", IDS_OPT_VERTICAL_ALIGNMENT_C1}}},
    {L"FollowColor", nullptr, OptionKind::Color, {SettingsGroup::FollowTail}, IDS_OPT_FOLLOW_COLOR_TITLE, IDS_OPT_FOLLOW_COLOR_HELP,
     L"#4CAF50", 0, 0, 0, {}},
    {L"PausedColor", nullptr, OptionKind::Color, {SettingsGroup::FollowTail}, IDS_OPT_PAUSED_COLOR_TITLE, IDS_OPT_PAUSED_COLOR_HELP,
     L"#FFC107", 0, 0, 0, {}},
    {L"PausedBanner", nullptr, OptionKind::Bool, {SettingsGroup::FollowTail}, IDS_OPT_PAUSED_BANNER_TITLE, IDS_OPT_PAUSED_BANNER_HELP,
     L"1", 0, 0, 0, {}},
    {L"PausedTabMarker", nullptr, OptionKind::Bool, {SettingsGroup::FollowTail}, IDS_OPT_PAUSED_TAB_MARKER_TITLE, IDS_OPT_PAUSED_TAB_MARKER_HELP,
     L"1", 0, 0, 0, {}},
    {L"FollowFilterTail", nullptr, OptionKind::Choice, {SettingsGroup::FollowTail, SettingsGroup::Filter}, IDS_OPT_FOLLOW_FILTER_TAIL_TITLE, IDS_OPT_FOLLOW_FILTER_TAIL_HELP,
     L"Auto", 0, 0, 0, {{L"Auto", IDS_OPT_FOLLOW_FILTER_TAIL_C0}, {L"Always", IDS_OPT_FOLLOW_FILTER_TAIL_C1}, {L"Never", IDS_OPT_FOLLOW_FILTER_TAIL_C2}}},
    {L"ToolbarLayout", nullptr, OptionKind::Toolbar, {SettingsGroup::Toolbar}, IDS_OPT_TOOLBAR_LAYOUT_TITLE, IDS_OPT_TOOLBAR_LAYOUT_HELP,
     L"", 0, 0, 0, {}},
    // Kopfzeile der Filteransicht: je Button (bis 1.8.3 gemeinsam:
    // FilterHeaderLabels).
    {L"FilterButtonStart", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_BUTTON_START_TITLE, IDS_OPT_FILTER_BUTTON_START_HELP,
     L"both", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_HEADER_LABELS_C0}, {L"text", IDS_OPT_FILTER_HEADER_LABELS_C1}, {L"both", IDS_OPT_FILTER_HEADER_LABELS_C2}}, L"FilterHeaderLabels"},
    {L"FilterButtonPause", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_BUTTON_PAUSE_TITLE, IDS_OPT_FILTER_BUTTON_PAUSE_HELP,
     L"both", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_HEADER_LABELS_C0}, {L"text", IDS_OPT_FILTER_HEADER_LABELS_C1}, {L"both", IDS_OPT_FILTER_HEADER_LABELS_C2}}, L"FilterHeaderLabels"},
    {L"FilterButtonStop", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_BUTTON_STOP_TITLE, IDS_OPT_FILTER_BUTTON_STOP_HELP,
     L"both", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_HEADER_LABELS_C0}, {L"text", IDS_OPT_FILTER_HEADER_LABELS_C1}, {L"both", IDS_OPT_FILTER_HEADER_LABELS_C2}}, L"FilterHeaderLabels"},
    {L"FilterButtonClear", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_BUTTON_CLEAR_TITLE, IDS_OPT_FILTER_BUTTON_CLEAR_HELP,
     L"both", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_HEADER_LABELS_C0}, {L"text", IDS_OPT_FILTER_HEADER_LABELS_C1}, {L"both", IDS_OPT_FILTER_HEADER_LABELS_C2}}, L"FilterHeaderLabels"},
    {L"FilterButtonTail", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_BUTTON_TAIL_TITLE, IDS_OPT_FILTER_BUTTON_TAIL_HELP,
     L"both", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_HEADER_LABELS_C0}, {L"text", IDS_OPT_FILTER_HEADER_LABELS_C1}, {L"both", IDS_OPT_FILTER_HEADER_LABELS_C2}}, L"FilterHeaderLabels"},
    {L"FilterButtonFollow", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_BUTTON_FOLLOW_TITLE, IDS_OPT_FILTER_BUTTON_FOLLOW_HELP,
     L"both", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_HEADER_LABELS_C0}, {L"text", IDS_OPT_FILTER_HEADER_LABELS_C1}, {L"both", IDS_OPT_FILTER_HEADER_LABELS_C2}}, L"FilterHeaderLabels"},
    {L"FilterButtonWordWrap", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_BUTTON_WORD_WRAP_TITLE, IDS_OPT_FILTER_BUTTON_WORD_WRAP_HELP,
     L"icon", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_HEADER_LABELS_C0}, {L"text", IDS_OPT_FILTER_HEADER_LABELS_C1}, {L"both", IDS_OPT_FILTER_HEADER_LABELS_C2}}},
    {L"FilterInputLabels", nullptr, OptionKind::Choice, {SettingsGroup::Toolbar, SettingsGroup::Filter}, IDS_OPT_FILTER_INPUT_LABELS_TITLE, IDS_OPT_FILTER_INPUT_LABELS_HELP,
     L"icon", 0, 0, 0, {{L"icon", IDS_OPT_FILTER_INPUT_LABELS_C0}, {L"text", IDS_OPT_FILTER_INPUT_LABELS_C1}, {L"both", IDS_OPT_FILTER_INPUT_LABELS_C2}}},
    {L"FilterHistorySize", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_FILTER_HISTORY_SIZE_TITLE, IDS_OPT_FILTER_HISTORY_SIZE_HELP,
     L"50", 0, 500, IDS_SETUNIT_ENTRIES, {}},
    {L"FilterSyncContext", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_FILTER_SYNC_CONTEXT_TITLE, IDS_OPT_FILTER_SYNC_CONTEXT_HELP,
     L"3", 0, 20, IDS_SETUNIT_LINES, {}},
    {L"FilterViewKeyF4", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_FILTER_VIEW_KEY_F4_TITLE, IDS_OPT_FILTER_VIEW_KEY_F4_HELP,
     L"0", 0, 0, 0, {}},
    {L"CollapsedKeepsHeader", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_COLLAPSED_KEEPS_HEADER_TITLE, IDS_OPT_COLLAPSED_KEEPS_HEADER_HELP,
     L"1", 0, 0, 0, {}},
    {L"PausedChangeHighlightsRestart", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_PAUSED_CHANGE_HIGHLIGHTS_RESTART_TITLE, IDS_OPT_PAUSED_CHANGE_HIGHLIGHTS_RESTART_HELP,
     L"0", 0, 0, 0, {}},
    {L"FilterMaxResultsMiB", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_FILTER_MAX_RESULTS_MI_B_TITLE, IDS_OPT_FILTER_MAX_RESULTS_MI_B_HELP,
     L"8", 1, 256, IDS_SETUNIT_MIB, {}},
    // [16] Spalten der Filteransicht.
    {L"FilterColumnLine", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_FILTER_COLUMN_LINE_TITLE, IDS_OPT_FILTER_COLUMN_LINE_HELP,
     L"1", 0, 0, 0, {}},
    {L"FilterColumnTime", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_FILTER_COLUMN_TIME_TITLE, IDS_OPT_FILTER_COLUMN_TIME_HELP,
     L"1", 0, 0, 0, {}},
    {L"FilterColumnGroups", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_FILTER_COLUMN_GROUPS_TITLE, IDS_OPT_FILTER_COLUMN_GROUPS_HELP,
     L"1", 0, 0, 0, {}},
    {L"FilterTextOnly", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_FILTER_TEXT_ONLY_TITLE, IDS_OPT_FILTER_TEXT_ONLY_HELP,
     L"0", 0, 0, 0, {}},
    {L"FilterCopyLineTextOnly", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_FILTER_COPY_LINE_TEXT_ONLY_TITLE, IDS_OPT_FILTER_COPY_LINE_TEXT_ONLY_HELP,
     L"0", 0, 0, 0, {}},
    {L"FilterLineCountPass", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_FILTER_LINE_COUNT_PASS_TITLE, IDS_OPT_FILTER_LINE_COUNT_PASS_HELP,
     L"1", 0, 0, 0, {}},
    {L"FilterGroupScope", nullptr, OptionKind::Choice, {SettingsGroup::Filter}, IDS_OPT_FILTER_GROUP_SCOPE_TITLE, IDS_OPT_FILTER_GROUP_SCOPE_HELP,
     L"all", 0, 0, 0, {{L"all", IDS_OPT_FILTER_GROUP_SCOPE_C0}, {L"main", IDS_OPT_FILTER_GROUP_SCOPE_C1}}},
    {L"FilterMaxGroupColumns", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_FILTER_MAX_GROUP_COLUMNS_TITLE, IDS_OPT_FILTER_MAX_GROUP_COLUMNS_HELP,
     L"6", 0, 50, IDS_SETUNIT_COLUMNS, {}},
    {L"FilterTimeFormat", nullptr, OptionKind::Choice, {SettingsGroup::Filter}, IDS_OPT_FILTER_TIME_FORMAT_TITLE, IDS_OPT_FILTER_TIME_FORMAT_HELP,
     L"dateTime", 0, 0, 0, {{L"dateTime", IDS_OPT_FILTER_TIME_FORMAT_C0}, {L"time", IDS_OPT_FILTER_TIME_FORMAT_C1}}},
    {L"FilterTimeStep", nullptr, OptionKind::Choice, {SettingsGroup::Filter}, IDS_OPT_FILTER_TIME_STEP_TITLE, IDS_OPT_FILTER_TIME_STEP_HELP,
     L"1s", 0, 0, 0, {{L"1s", IDS_OPT_FILTER_TIME_STEP_C0}, {L"100ms", IDS_OPT_FILTER_TIME_STEP_C1}}},
    {L"FilterColumnWidth", nullptr, OptionKind::Choice, {SettingsGroup::Filter}, IDS_OPT_FILTER_COLUMN_WIDTH_TITLE, IDS_OPT_FILTER_COLUMN_WIDTH_HELP,
     L"optimal", 0, 0, 0, {{L"minimal", IDS_OPT_FILTER_COLUMN_WIDTH_C0}, {L"optimal", IDS_OPT_FILTER_COLUMN_WIDTH_C1}, {L"pixels", IDS_OPT_FILTER_COLUMN_WIDTH_C2}}},
    {L"FilterColumnWidthPx", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_FILTER_COLUMN_WIDTH_PX_TITLE, IDS_OPT_FILTER_COLUMN_WIDTH_PX_HELP,
     L"80", 8, 2000, IDS_SETUNIT_PX, {}},
    // [20] Scoped group.
    {L"ScopedMaxLines", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_SCOPED_MAX_LINES_TITLE, IDS_OPT_SCOPED_MAX_LINES_HELP,
     L"1000", 1, 10000000, IDS_SETUNIT_LINES, {}},
    {L"ScopedMaxOpenGroups", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_SCOPED_MAX_OPEN_GROUPS_TITLE, IDS_OPT_SCOPED_MAX_OPEN_GROUPS_HELP,
     L"20", 1, 1000, IDS_SETUNIT_GROUPS, {}},
    {L"ScopedAbortToast", nullptr, OptionKind::Bool, {SettingsGroup::Filter}, IDS_OPT_SCOPED_ABORT_TOAST_TITLE, IDS_OPT_SCOPED_ABORT_TOAST_HELP,
     L"1", 0, 0, 0, {}},
    // [18] Sicherungen des Spools.
    {L"SpoolMaxFileMiB", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_SPOOL_MAX_FILE_MIB_TITLE, IDS_OPT_SPOOL_MAX_FILE_MIB_HELP,
     L"100", 1, 4096, IDS_SETUNIT_MIB, {}},
    {L"SpoolMaxHours", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_SPOOL_MAX_HOURS_TITLE, IDS_OPT_SPOOL_MAX_HOURS_HELP,
     L"24", 0, 720, IDS_SETUNIT_HOURS, {}},
    {L"SpoolMinFreeDiskMiB", nullptr, OptionKind::Int, {SettingsGroup::Filter}, IDS_OPT_SPOOL_MIN_FREE_DISK_MIB_TITLE, IDS_OPT_SPOOL_MIN_FREE_DISK_MIB_HELP,
     L"10240", 0, 1000000, IDS_SETUNIT_MIB, {}},
    {L"HighlightHistorySize", nullptr, OptionKind::Int, {SettingsGroup::Highlighting}, IDS_OPT_HIGHLIGHT_HISTORY_SIZE_TITLE, IDS_OPT_HIGHLIGHT_HISTORY_SIZE_HELP,
     L"50", 0, 500, IDS_SETUNIT_ENTRIES, {}},
    // [22] Find Text.
    {L"FindCacheSize", nullptr, OptionKind::Int, {SettingsGroup::Highlighting}, IDS_OPT_FIND_CACHE_SIZE_TITLE, IDS_OPT_FIND_CACHE_SIZE_HELP,
     L"100", 0, 10000, IDS_SETUNIT_ENTRIES, {}},
    {L"SelectionMatchBackground", nullptr, OptionKind::Color, {SettingsGroup::Highlighting}, IDS_OPT_SELECTION_MATCH_BACKGROUND_TITLE, IDS_OPT_SELECTION_MATCH_BACKGROUND_HELP,
     L"#E2F5A3", 0, 0, 0, {}},
    {L"FindMatchBackground", nullptr, OptionKind::Color, {SettingsGroup::Highlighting}, IDS_OPT_FIND_MATCH_BACKGROUND_TITLE, IDS_OPT_FIND_MATCH_BACKGROUND_HELP,
     L"#FFC87A", 0, 0, 0, {}},
    {L"WordSeparators", nullptr, OptionKind::Text, {SettingsGroup::Highlighting, SettingsGroup::Filter}, IDS_OPT_WORD_SEPARATORS_TITLE, IDS_OPT_WORD_SEPARATORS_HELP,
     L" !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~", 0, 0, 0, {}},
    {L"SeparatorWhitespace", nullptr, OptionKind::Bool, {SettingsGroup::Highlighting, SettingsGroup::Filter}, IDS_OPT_SEPARATOR_WHITESPACE_TITLE, IDS_OPT_SEPARATOR_WHITESPACE_HELP,
     L"1", 0, 0, 0, {}},
    {L"SeparatorPunctuation", nullptr, OptionKind::Bool, {SettingsGroup::Highlighting, SettingsGroup::Filter}, IDS_OPT_SEPARATOR_PUNCTUATION_TITLE, IDS_OPT_SEPARATOR_PUNCTUATION_HELP,
     L"1", 0, 0, 0, {}},
    {L"SeparatorControl", nullptr, OptionKind::Bool, {SettingsGroup::Highlighting, SettingsGroup::Filter}, IDS_OPT_SEPARATOR_CONTROL_TITLE, IDS_OPT_SEPARATOR_CONTROL_HELP,
     L"1", 0, 0, 0, {}},
    {L"DefaultEncoding", nullptr, OptionKind::Encoding, {SettingsGroup::Encoding}, IDS_OPT_DEFAULT_ENCODING_TITLE, IDS_OPT_DEFAULT_ENCODING_HELP,
     L"Auto", 0, 0, 0, {}},
    {L"FallbackEncoding", nullptr, OptionKind::Choice, {SettingsGroup::Encoding}, IDS_OPT_FALLBACK_ENCODING_TITLE, IDS_OPT_FALLBACK_ENCODING_HELP,
     L"Ansi", 0, 0, 0, {{L"Ansi", IDS_OPT_FALLBACK_ENCODING_C0}, {L"Utf8", IDS_OPT_FALLBACK_ENCODING_C1}}},
    {L"AnsiCodePage", nullptr, OptionKind::Int, {SettingsGroup::Encoding}, IDS_OPT_ANSI_CODE_PAGE_TITLE, IDS_OPT_ANSI_CODE_PAGE_HELP,
     L"0", 0, 65535, 0, {}},
    {L"LineEnding", nullptr, OptionKind::Choice, {SettingsGroup::Encoding}, IDS_OPT_LINE_ENDING_TITLE, IDS_OPT_LINE_ENDING_HELP,
     L"CrLf", 0, 0, 0, {{L"CrLf", IDS_OPT_LINE_ENDING_C0}, {L"Lf", IDS_OPT_LINE_ENDING_C1}, {L"Cr", IDS_OPT_LINE_ENDING_C2}}},
    {L"CopyConfirmMB", nullptr, OptionKind::Int, {SettingsGroup::Copy}, IDS_OPT_COPY_CONFIRM_MB_TITLE, IDS_OPT_COPY_CONFIRM_MB_HELP,
     L"100", 1, 4096, IDS_SETUNIT_MIB, {}},
    {L"CopyHtmlMaxMB", nullptr, OptionKind::Int, {SettingsGroup::Copy}, IDS_OPT_COPY_HTML_MAX_MB_TITLE, IDS_OPT_COPY_HTML_MAX_MB_HELP,
     L"10", 1, 256, IDS_SETUNIT_MIB, {}},
    {L"Enabled", L"Logging", OptionKind::Bool, {SettingsGroup::Logging}, IDS_OPT_LOGGING_ENABLED_TITLE, IDS_OPT_LOGGING_ENABLED_HELP,
     L"0", 0, 0, 0, {}},
    {L"Level", L"Logging", OptionKind::Choice, {SettingsGroup::Logging}, IDS_OPT_LOGGING_LEVEL_TITLE, IDS_OPT_LOGGING_LEVEL_HELP,
     L"Inf", 0, 0, 0, {{L"Err", IDS_OPT_LOGGING_LEVEL_C0}, {L"Wrn", IDS_OPT_LOGGING_LEVEL_C1}, {L"Inf", IDS_OPT_LOGGING_LEVEL_C2}, {L"Dbg", IDS_OPT_LOGGING_LEVEL_C3}, {L"Trc", IDS_OPT_LOGGING_LEVEL_C4}, {L"Vbs", IDS_OPT_LOGGING_LEVEL_C5}}},
    {L"File", L"Logging", OptionKind::LogFile, {SettingsGroup::Logging}, IDS_OPT_LOGGING_FILE_TITLE, IDS_OPT_LOGGING_FILE_HELP,
     L"", 0, 0, 0, {}},
    {L"Generations", L"Logging", OptionKind::Int, {SettingsGroup::Logging}, IDS_OPT_LOGGING_GENERATIONS_TITLE, IDS_OPT_LOGGING_GENERATIONS_HELP,
     L"3", 0, 100, IDS_SETUNIT_FILES, {}},
    {L"MaxSize", L"Logging", OptionKind::ByteSize, {SettingsGroup::Logging}, IDS_OPT_LOGGING_MAX_SIZE_TITLE, IDS_OPT_LOGGING_MAX_SIZE_HELP,
     L"10MB", 0, 0, 0, {}},
    {L"Overwrite", L"Logging", OptionKind::Bool, {SettingsGroup::Logging}, IDS_OPT_LOGGING_OVERWRITE_TITLE, IDS_OPT_LOGGING_OVERWRITE_HELP,
     L"0", 0, 0, 0, {}},
    {L"OpenErrorNotice", L"Logging", OptionKind::Choice, {SettingsGroup::Logging}, IDS_OPT_LOGGING_OPEN_ERROR_NOTICE_TITLE, IDS_OPT_LOGGING_OPEN_ERROR_NOTICE_HELP,
     L"Dialog", 0, 0, 0, {{L"Dialog", IDS_OPT_LOGGING_OPEN_ERROR_NOTICE_C0}, {L"Toast", IDS_OPT_LOGGING_OPEN_ERROR_NOTICE_C1}}},
    {L"CrashDump", L"Logging", OptionKind::Bool, {SettingsGroup::Logging}, IDS_OPT_LOGGING_CRASH_DUMP_TITLE, IDS_OPT_LOGGING_CRASH_DUMP_HELP,
     L"1", 0, 0, 0, {}},
    // --- Advanced ([14] Stufe C) ---
    {L"FollowWindowKiB", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_FOLLOW_WINDOW_KI_B_TITLE, IDS_OPT_FOLLOW_WINDOW_KI_B_HELP,
     L"1024", 64, 65536, IDS_SETUNIT_KIB, {}},
    {L"FollowLinesBudgetKiB", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_FOLLOW_LINES_BUDGET_KI_B_TITLE, IDS_OPT_FOLLOW_LINES_BUDGET_KI_B_HELP,
     L"4096", 256, 262144, IDS_SETUNIT_KIB, {}},
    {L"ManualWindowKiB", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_MANUAL_WINDOW_KI_B_TITLE, IDS_OPT_MANUAL_WINDOW_KI_B_HELP,
     L"1024", 64, 65536, IDS_SETUNIT_KIB, {}},
    {L"ManualReloadMarginKiB", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_MANUAL_RELOAD_MARGIN_KI_B_TITLE, IDS_OPT_MANUAL_RELOAD_MARGIN_KI_B_HELP,
     L"100", 4, 16384, IDS_SETUNIT_KIB, {}},
    {L"ManualMaxEmptyReloads", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_MANUAL_MAX_EMPTY_RELOADS_TITLE, IDS_OPT_MANUAL_MAX_EMPTY_RELOADS_HELP,
     L"5", 1, 100, IDS_SETUNIT_ATTEMPTS, {}},
    {L"MaxLineMiB", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_MAX_LINE_MI_B_TITLE, IDS_OPT_MAX_LINE_MI_B_HELP,
     L"8", 1, 16, IDS_SETUNIT_MIB, {}},
    {L"FilterViewWindowHits", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_FILTER_VIEW_WINDOW_HITS_TITLE, IDS_OPT_FILTER_VIEW_WINDOW_HITS_HELP,
     L"600", 100, 100000, IDS_SETUNIT_ENTRIES, {}},
    {L"FilterViewTextBudgetKiB", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_FILTER_VIEW_TEXT_BUDGET_KI_B_TITLE, IDS_OPT_FILTER_VIEW_TEXT_BUDGET_KI_B_HELP,
     L"2048", 256, 262144, IDS_SETUNIT_KIB, {}},
    {L"FilterViewReloadMarginRows", nullptr, OptionKind::Int, {SettingsGroup::AdvancedBuffers}, IDS_OPT_FILTER_VIEW_RELOAD_MARGIN_ROWS_TITLE, IDS_OPT_FILTER_VIEW_RELOAD_MARGIN_ROWS_HELP,
     L"100", 10, 10000, IDS_SETUNIT_LINES, {}},
    {L"PollIntervalMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_POLL_INTERVAL_MS_TITLE, IDS_OPT_POLL_INTERVAL_MS_HELP,
     L"100", 10, 10000, IDS_SETUNIT_MS, {}},
    {L"DeletedDebounceCycles", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_DELETED_DEBOUNCE_CYCLES_TITLE, IDS_OPT_DELETED_DEBOUNCE_CYCLES_HELP,
     L"3", 1, 100, IDS_SETUNIT_CYCLES, {}},
    {L"IndicatorRefreshMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_INDICATOR_REFRESH_MS_TITLE, IDS_OPT_INDICATOR_REFRESH_MS_HELP,
     L"500", 100, 5000, IDS_SETUNIT_MS, {}},
    {L"ToastVisibleMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_TOAST_VISIBLE_MS_TITLE, IDS_OPT_TOAST_VISIBLE_MS_HELP,
     L"6000", 1000, 60000, IDS_SETUNIT_MS, {}},
    {L"SelectionDragScrollMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_SELECTION_DRAG_SCROLL_MS_TITLE, IDS_OPT_SELECTION_DRAG_SCROLL_MS_HELP,
     L"60", 10, 1000, IDS_SETUNIT_MS, {}},
    {L"TabDragScrollMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_TAB_DRAG_SCROLL_MS_TITLE, IDS_OPT_TAB_DRAG_SCROLL_MS_HELP,
     L"150", 10, 1000, IDS_SETUNIT_MS, {}},
    {L"DoubleEscapeMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_DOUBLE_ESCAPE_MS_TITLE, IDS_OPT_DOUBLE_ESCAPE_MS_HELP,
     L"1000", 200, 5000, IDS_SETUNIT_MS, {}},
    {L"TripleEscapeMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_TRIPLE_ESCAPE_MS_TITLE, IDS_OPT_TRIPLE_ESCAPE_MS_HELP,
     L"1500", 200, 5000, IDS_SETUNIT_MS, {}},
    {L"ConfigReloadDelayMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_CONFIG_RELOAD_DELAY_MS_TITLE, IDS_OPT_CONFIG_RELOAD_DELAY_MS_HELP,
     L"300", 50, 5000, IDS_SETUNIT_MS, {}},
    {L"ActivityWindowMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_ACTIVITY_WINDOW_MS_TITLE, IDS_OPT_ACTIVITY_WINDOW_MS_HELP,
     L"3000", 500, 60000, IDS_SETUNIT_MS, {}},
    {L"ActivityIdleMs", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_ACTIVITY_IDLE_MS_TITLE, IDS_OPT_ACTIVITY_IDLE_MS_HELP,
     L"10000", 1000, 600000, IDS_SETUNIT_MS, {}},
    {L"ActivityLevel1", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_ACTIVITY_LEVEL1_TITLE, IDS_OPT_ACTIVITY_LEVEL1_HELP,
     L"10", 1, 10000000, IDS_SETUNIT_LINES_PER_S, {}},
    {L"ActivityLevel2", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_ACTIVITY_LEVEL2_TITLE, IDS_OPT_ACTIVITY_LEVEL2_HELP,
     L"20", 1, 10000000, IDS_SETUNIT_LINES_PER_S, {}},
    {L"ActivityLevel3", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_ACTIVITY_LEVEL3_TITLE, IDS_OPT_ACTIVITY_LEVEL3_HELP,
     L"50", 1, 10000000, IDS_SETUNIT_LINES_PER_S, {}},
    {L"ActivityLevel4", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_ACTIVITY_LEVEL4_TITLE, IDS_OPT_ACTIVITY_LEVEL4_HELP,
     L"100", 1, 10000000, IDS_SETUNIT_LINES_PER_S, {}},
    {L"FilterActivityLevel1", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_FILTER_ACTIVITY_LEVEL1_TITLE, IDS_OPT_FILTER_ACTIVITY_LEVEL1_HELP,
     L"10", 1, 10000000, IDS_SETUNIT_HITS_PER_S, {}},
    {L"FilterActivityLevel2", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_FILTER_ACTIVITY_LEVEL2_TITLE, IDS_OPT_FILTER_ACTIVITY_LEVEL2_HELP,
     L"20", 1, 10000000, IDS_SETUNIT_HITS_PER_S, {}},
    {L"FilterActivityLevel3", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_FILTER_ACTIVITY_LEVEL3_TITLE, IDS_OPT_FILTER_ACTIVITY_LEVEL3_HELP,
     L"50", 1, 10000000, IDS_SETUNIT_HITS_PER_S, {}},
    {L"FilterActivityLevel4", nullptr, OptionKind::Int, {SettingsGroup::AdvancedTiming}, IDS_OPT_FILTER_ACTIVITY_LEVEL4_TITLE, IDS_OPT_FILTER_ACTIVITY_LEVEL4_HELP,
     L"100", 1, 10000000, IDS_SETUNIT_HITS_PER_S, {}},
    {L"GutterColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_GUTTER_COLOR_TITLE, IDS_OPT_GUTTER_COLOR_HELP,
     L"#606060", 0, 0, 0, {}},
    {L"GutterLineColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_GUTTER_LINE_COLOR_TITLE, IDS_OPT_GUTTER_LINE_COLOR_HELP,
     L"#000000", 0, 0, 0, {}},
    {L"MarkerBorderColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_MARKER_BORDER_COLOR_TITLE, IDS_OPT_MARKER_BORDER_COLOR_HELP,
     L"#000000", 0, 0, 0, {}},
    {L"MarkerFillColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_MARKER_FILL_COLOR_TITLE, IDS_OPT_MARKER_FILL_COLOR_HELP,
     L"#D3D3D3", 0, 0, 0, {}},
    {L"GutterWidthPx", nullptr, OptionKind::Int, {SettingsGroup::AdvancedAppearance}, IDS_OPT_GUTTER_WIDTH_PX_TITLE, IDS_OPT_GUTTER_WIDTH_PX_HELP,
     L"17", 4, 48, IDS_SETUNIT_PX, {}},
    {L"MarkerDiameterPx", nullptr, OptionKind::Int, {SettingsGroup::AdvancedAppearance}, IDS_OPT_MARKER_DIAMETER_PX_TITLE, IDS_OPT_MARKER_DIAMETER_PX_HELP,
     L"11", 2, 48, IDS_SETUNIT_PX, {}},
    {L"LineMarkerDiameterPx", nullptr, OptionKind::Int, {SettingsGroup::AdvancedAppearance}, IDS_OPT_LINE_MARKER_DIAMETER_PX_TITLE, IDS_OPT_LINE_MARKER_DIAMETER_PX_HELP,
     L"6", 2, 48, IDS_SETUNIT_PX, {}},
    {L"TextPaddingPx", nullptr, OptionKind::Int, {SettingsGroup::AdvancedAppearance}, IDS_OPT_TEXT_PADDING_PX_TITLE, IDS_OPT_TEXT_PADDING_PX_HELP,
     L"3", 0, 20, IDS_SETUNIT_PX, {}},
    // [24] Kuerzel-Kaestchen und Tab-Pfeil.
    {L"ControlBoxFontPercent", nullptr, OptionKind::Int, {SettingsGroup::AdvancedAppearance}, IDS_OPT_CONTROL_BOX_FONT_PERCENT_TITLE, IDS_OPT_CONTROL_BOX_FONT_PERCENT_HELP,
     L"75", 50, 100, IDS_SETUNIT_PERCENT, {}},
    {L"ControlBoxBackground", nullptr, OptionKind::OptColor, {SettingsGroup::AdvancedAppearance}, IDS_OPT_CONTROL_BOX_BACKGROUND_TITLE, IDS_OPT_CONTROL_BOX_BACKGROUND_HELP,
     L"", 0, 0, 0, {}},
    {L"ControlBoxForeground", nullptr, OptionKind::OptColor, {SettingsGroup::AdvancedAppearance}, IDS_OPT_CONTROL_BOX_FOREGROUND_TITLE, IDS_OPT_CONTROL_BOX_FOREGROUND_HELP,
     L"", 0, 0, 0, {}},
    {L"TabArrowColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_TAB_ARROW_COLOR_TITLE, IDS_OPT_TAB_ARROW_COLOR_HELP,
     L"#FF8C00", 0, 0, 0, {}},
    {L"HitMarkerColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_HIT_MARKER_COLOR_TITLE, IDS_OPT_HIT_MARKER_COLOR_HELP,
     L"#808080", 0, 0, 0, {}},
    {L"HitSymbolColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_HIT_SYMBOL_COLOR_TITLE, IDS_OPT_HIT_SYMBOL_COLOR_HELP,
     L"#4080E0", 0, 0, 0, {}},
    {L"TriggerSymbolColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_TRIGGER_SYMBOL_COLOR_TITLE, IDS_OPT_TRIGGER_SYMBOL_COLOR_HELP,
     L"#28AA46", 0, 0, 0, {}},
    {L"TerminatorSymbolColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_TERMINATOR_SYMBOL_COLOR_TITLE, IDS_OPT_TERMINATOR_SYMBOL_COLOR_HELP,
     L"#DC3232", 0, 0, 0, {}},
    {L"ReferenceSymbolColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_REFERENCE_SYMBOL_COLOR_TITLE, IDS_OPT_REFERENCE_SYMBOL_COLOR_HELP,
     L"#195ABE", 0, 0, 0, {}},
    {L"ReferencedSymbolColor", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_REFERENCED_SYMBOL_COLOR_TITLE, IDS_OPT_REFERENCED_SYMBOL_COLOR_HELP,
     L"#A51E8C", 0, 0, 0, {}},
    {L"ReferenceTint", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_REFERENCE_TINT_TITLE, IDS_OPT_REFERENCE_TINT_HELP,
     L"#DDECFF", 0, 0, 0, {}},
    {L"ReferencedTint", nullptr, OptionKind::Color, {SettingsGroup::AdvancedAppearance}, IDS_OPT_REFERENCED_TINT_TITLE, IDS_OPT_REFERENCED_TINT_HELP,
     L"#FAE2F6", 0, 0, 0, {}},
};

std::wstring Trim(const std::wstring& text) {
    const std::size_t begin = text.find_first_not_of(L" \t");
    if (begin == std::wstring::npos) {
        return {};
    }
    const std::size_t end = text.find_last_not_of(L" \t");
    return text.substr(begin, end - begin + 1);
}

bool EqualsIgnoreCase(const std::wstring& a, const wchar_t* b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b, -1, TRUE) == CSTR_EQUAL;
}

const OptionChoice* FindChoice(const OptionDef& option, const std::wstring& value) {
    const std::wstring trimmed = Trim(value);
    for (const OptionChoice& choice : option.choices) {
        if (EqualsIgnoreCase(trimmed, choice.value)) {
            return &choice;
        }
    }
    return nullptr;
}

std::wstring WithUnit(const OptionDef& option, const std::wstring& number) {
    return option.unitId ? number + L" " + LoadStr(option.unitId) : number;
}

std::wstring KeyPath(const OptionDef& option) {
    return std::wstring(kAppKey) + (option.subkey ? option.subkey : kSettingsSubkey);
}

bool StoredAsDword(const OptionDef& option) {
    return option.kind == OptionKind::Bool || option.kind == OptionKind::Int;
}

// Textwert aus der Registry; ERROR_FILE_NOT_FOUND = nicht vorhanden.
LSTATUS ReadTextValue(const std::wstring& path, const wchar_t* key, std::wstring& text) {
    constexpr DWORD kFlags = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND;
    DWORD bytes = 0;
    LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, path.c_str(), key, kFlags, nullptr, nullptr, &bytes);
    if (status != ERROR_SUCCESS) {
        return status;
    }
    std::wstring buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    bytes = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
    status = RegGetValueW(HKEY_CURRENT_USER, path.c_str(), key, kFlags, nullptr, buffer.data(), &bytes);
    if (status == ERROR_SUCCESS) {
        buffer.resize(wcsnlen(buffer.c_str(), buffer.size()));
        text = buffer;
    }
    return status;
}

}  // namespace

UINT SettingsGroupTitleId(SettingsGroup group) {
    switch (group) {
        case SettingsGroup::AdvancedBuffers: return IDS_SETGROUP_ADVANCED_BUFFERS;
        case SettingsGroup::AdvancedTiming: return IDS_SETGROUP_ADVANCED_TIMING;
        case SettingsGroup::AdvancedAppearance: return IDS_SETGROUP_ADVANCED_APPEARANCE;
        default: return IDS_SETGROUP_GENERAL + static_cast<UINT>(group);
    }
}

bool IsAdvancedGroup(SettingsGroup group) {
    return group >= SettingsGroup::AdvancedBuffers;
}

const std::vector<OptionDef>& SettingsCatalog() {
    return kCatalog;
}

const OptionDef* FindOption(const std::wstring& key) {
    for (const OptionDef& option : kCatalog) {
        if (key == option.key) {
            return &option;
        }
    }
    return nullptr;
}

std::vector<const OptionDef*> OptionsOfGroup(SettingsGroup group) {
    std::vector<const OptionDef*> result;
    for (const OptionDef& option : kCatalog) {
        if (std::find(option.groups.begin(), option.groups.end(), group) != option.groups.end()) {
            result.push_back(&option);
        }
    }
    return result;
}

std::wstring OptionDisplayValue(const OptionDef& option, const std::wstring& value) {
    switch (option.kind) {
        case OptionKind::Bool:
            return LoadStr(value == L"1" ? IDS_SET_ON : IDS_SET_OFF);
        case OptionKind::Int:
            return WithUnit(option, Trim(value));
        case OptionKind::Choice:
            if (const OptionChoice* choice = FindChoice(option, value)) {
                return LoadStr(choice->labelId);
            }
            return value;
        case OptionKind::OptColor:
            return value.empty() ? LoadStr(IDS_SET_SYSTEM_COLOR) : value;
        case OptionKind::Font:
            return value.empty() ? LoadStr(IDS_SET_AUTOMATIC_FONT) : value;
        case OptionKind::Toolbar:
            return LoadStr(NormalizeOptionValue(option, value).empty() ? IDS_SET_TOOLBAR_STANDARD
                                                                       : IDS_SET_TOOLBAR_CUSTOM);
        case OptionKind::LogFile:
            return value.empty() ? LoadStr(IDS_SET_DEFAULT_LOG_FILE) : value;
        case OptionKind::Text:
            return L"\"" + value + L"\"";
        case OptionKind::Color:
        case OptionKind::Encoding:
        case OptionKind::ByteSize:
            break;
    }
    return value;
}

std::wstring OptionRangeText(const OptionDef& option) {
    if (option.kind != OptionKind::Int) {
        return {};
    }
    return WithUnit(option, std::to_wstring(option.minValue) + L" - " + std::to_wstring(option.maxValue));
}

std::wstring OptionHelpText(const OptionDef& option) {
    std::wstring text = LoadStr(option.helpId);
    text += L"\r\n\r\n" + FormatStr(IDS_SET_DEFAULT_IS, OptionDisplayValue(option, option.defaultValue));
    if (const std::wstring range = OptionRangeText(option); !range.empty()) {
        text += L"\r\n" + FormatStr(IDS_SET_RANGE_IS, range);
    }
    return text;
}

std::optional<std::wstring> ValidateOptionValue(const OptionDef& option, const std::wstring& value) {
    switch (option.kind) {
        case OptionKind::Bool:
            if (value == L"0" || value == L"1") {
                return std::nullopt;
            }
            return LoadStr(IDS_SETERR_GENERIC);
        case OptionKind::Int: {
            const auto number = ParseIntInRange(value, option.minValue, option.maxValue);
            if (!number) {
                return FormatStr(IDS_SETERR_RANGE, OptionRangeText(option));
            }
            // Codepage: 0 (System) oder eine auf diesem System vorhandene.
            if (std::wstring(option.key) == L"AnsiCodePage" && *number != 0 &&
                !IsValidCodePage(static_cast<UINT>(*number))) {
                return FormatStr(IDS_SETERR_CODEPAGE, std::to_wstring(*number));
            }
            return std::nullopt;
        }
        case OptionKind::Choice:
            if (FindChoice(option, value)) {
                return std::nullopt;
            }
            return LoadStr(IDS_SETERR_GENERIC);
        case OptionKind::Color:
            if (ParseColorText(value)) {
                return std::nullopt;
            }
            return LoadStr(IDS_SETERR_COLOR);
        case OptionKind::OptColor:
            if (value.empty() || ParseColorText(value)) {
                return std::nullopt;
            }
            return LoadStr(IDS_SETERR_COLOR);
        case OptionKind::Encoding: {
            const std::optional<EncodingChoice> choice = ParseEncodingChoice(value);
            if (!choice) {
                return LoadStr(IDS_SETERR_ENCODING);
            }
            if (choice->kind == EncodingChoice::Kind::CodePage && !IsValidCodePage(choice->codePage)) {
                return FormatStr(IDS_SETERR_CODEPAGE, std::to_wstring(choice->codePage));
            }
            return std::nullopt;
        }
        case OptionKind::ByteSize:
            if (log::ParseByteSize(value)) {
                return std::nullopt;
            }
            return LoadStr(IDS_SETERR_BYTESIZE);
        case OptionKind::LogFile:
            if (Trim(value).find_first_of(L"<>\"|?*") != std::wstring::npos) {
                return LoadStr(IDS_SETERR_PATH);
            }
            return std::nullopt;
        case OptionKind::Text:
            // [24] Ersatzzeichen: genau ein sichtbares Zeichen.
            if (std::wstring(option.key) == L"ControlCharReplacement") {
                if (!specialchars::IsValidReplacement(value)) {
                    return LoadStr(IDS_SETERR_REPLACEMENT);
                }
                return std::nullopt;
            }
            for (wchar_t c : value) {
                if (c < 0x20) {
                    return LoadStr(IDS_SETERR_CONTROL_CHAR);
                }
            }
            return std::nullopt;
        case OptionKind::Font:
        case OptionKind::Toolbar:
            return std::nullopt;
    }
    return std::nullopt;
}

std::wstring NormalizeOptionValue(const OptionDef& option, const std::wstring& value) {
    switch (option.kind) {
        case OptionKind::Int:
            if (const auto number = ParseIntInRange(value, option.minValue, option.maxValue)) {
                return std::to_wstring(*number);
            }
            return value;
        case OptionKind::Choice:
            if (const OptionChoice* choice = FindChoice(option, value)) {
                return choice->value;
            }
            return value;
        case OptionKind::Color:
        case OptionKind::OptColor:
            if (const auto color = ParseColorText(value)) {
                return ColorText(*color);
            }
            return value;
        case OptionKind::Encoding:
            if (const auto choice = ParseEncodingChoice(value)) {
                return EncodingChoiceLabel(*choice);
            }
            return value;
        case OptionKind::Toolbar: {
            const std::optional<ToolbarLayout> layout = ParseToolbarLayout(value);
            if (!layout || *layout == DefaultToolbarLayout()) {
                return {};
            }
            return SerializeToolbarLayout(*layout);
        }
        case OptionKind::Font:
        case OptionKind::LogFile:
        case OptionKind::ByteSize:
            return Trim(value);
        case OptionKind::Bool:
        case OptionKind::Text:
            break;
    }
    return value;
}

SettingsValues DefaultSettingsValues() {
    SettingsValues values;
    for (const OptionDef& option : kCatalog) {
        values[option.key] = option.defaultValue;
    }
    return values;
}

namespace reg {

SettingsValues LoadSettingsValues() {
    SettingsValues values = DefaultSettingsValues();
    for (const OptionDef& option : kCatalog) {
        const std::wstring path = KeyPath(option);
        std::wstring text;
        bool present = false;
        if (StoredAsDword(option)) {
            DWORD data = 0;
            DWORD bytes = sizeof(data);
            const LSTATUS status =
                RegGetValueW(HKEY_CURRENT_USER, path.c_str(), option.key, RRF_RT_REG_DWORD, nullptr, &data, &bytes);
            if (status == ERROR_SUCCESS) {
                present = true;
                text = option.kind == OptionKind::Bool ? (data != 0 ? L"1" : L"0") : std::to_wstring(data);
            } else if (status != ERROR_FILE_NOT_FOUND) {
                AVTAIL_LOG_WRN(L"Setting " + path + L"\\" + option.key + L" has the wrong type, default used");
            }
        } else {
            LSTATUS status = ReadTextValue(path, option.key, text);
            if (status == ERROR_FILE_NOT_FOUND && option.legacyKey) {
                status = ReadTextValue(path, option.legacyKey, text);
            }
            if (status == ERROR_SUCCESS) {
                present = true;
            } else if (status != ERROR_FILE_NOT_FOUND) {
                AVTAIL_LOG_WRN(L"Setting " + path + L"\\" + option.key + L" has the wrong type, default used");
            }
        }
        if (!present) {
            continue;
        }
        if (ValidateOptionValue(option, text)) {
            AVTAIL_LOG_WRN(L"Setting " + path + L"\\" + option.key + L" has an invalid value \"" + text +
                           L"\", default used");
            continue;
        }
        values[option.key] = NormalizeOptionValue(option, text);
    }
    return values;
}

bool SaveSettingsValues(const SettingsValues& values) {
    bool ok = true;
    std::set<std::pair<std::wstring, std::wstring>> legacyKeys;
    for (const OptionDef& option : kCatalog) {
        const auto it = values.find(option.key);
        if (it == values.end()) {
            continue;
        }
        const std::wstring path = KeyPath(option);
        const std::wstring value = NormalizeOptionValue(option, it->second);
        LSTATUS status = ERROR_SUCCESS;
        if (value == NormalizeOptionValue(option, option.defaultValue)) {
            status = RegDeleteKeyValueW(HKEY_CURRENT_USER, path.c_str(), option.key);
            if (status == ERROR_FILE_NOT_FOUND) {
                status = ERROR_SUCCESS;
            }
        } else if (StoredAsDword(option)) {
            const auto number = ParseIntInRange(value, 0, 0xFFFFFFFFll);
            const DWORD data = static_cast<DWORD>(number.value_or(0));
            status = RegSetKeyValueW(HKEY_CURRENT_USER, path.c_str(), option.key, REG_DWORD, &data, sizeof(data));
        } else {
            status = RegSetKeyValueW(HKEY_CURRENT_USER, path.c_str(), option.key, REG_SZ, value.c_str(),
                                     static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
        }
        if (status != ERROR_SUCCESS) {
            AVTAIL_LOG_ERR(L"Setting " + path + L"\\" + option.key + L" could not be saved (error " +
                           std::to_wstring(status) + L")");
            ok = false;
        }
        // Der fruehere Wert ist jetzt uebernommen - er darf einen auf den
        // Standard zurueckgesetzten (also geloeschten) nicht wieder aufleben
        // lassen (geloescht wird erst, wenn alles gespeichert ist).
        if (option.legacyKey) {
            legacyKeys.emplace(path, option.legacyKey);
        }
    }
    if (ok) {
        for (const auto& [path, key] : legacyKeys) {
            RegDeleteKeyValueW(HKEY_CURRENT_USER, path.c_str(), key.c_str());
        }
    }
    return ok;
}

namespace {
constexpr wchar_t kDialogSearchModeValue[] = L"OptionsSearchMode";
constexpr wchar_t kDialogHideValue[] = L"OptionsHideNonMatches";
}  // namespace

SettingsSearchMode LoadDialogSearchMode() {
    wchar_t value[16] = {};
    DWORD bytes = sizeof(value) - sizeof(wchar_t);
    const std::wstring path = std::wstring(kAppKey) + kSettingsSubkey;
    if (RegGetValueW(HKEY_CURRENT_USER, path.c_str(), kDialogSearchModeValue, RRF_RT_REG_SZ, nullptr, value, &bytes) ==
        ERROR_SUCCESS) {
        return ParseSearchMode(value).value_or(SettingsSearchMode::AnyWord);
    }
    return SettingsSearchMode::AnyWord;
}

bool LoadDialogHideNonMatches() {
    DWORD data = 1;
    DWORD bytes = sizeof(data);
    const std::wstring path = std::wstring(kAppKey) + kSettingsSubkey;
    if (RegGetValueW(HKEY_CURRENT_USER, path.c_str(), kDialogHideValue, RRF_RT_REG_DWORD, nullptr, &data, &bytes) !=
        ERROR_SUCCESS) {
        return true;  // [14]: "Nur Suchtreffer anzeigen" ist der Standard.
    }
    return data != 0;
}

void SaveDialogSearchState(SettingsSearchMode mode, bool hideNonMatches) {
    const std::wstring path = std::wstring(kAppKey) + kSettingsSubkey;
    const std::wstring name = SearchModeName(mode);
    RegSetKeyValueW(HKEY_CURRENT_USER, path.c_str(), kDialogSearchModeValue, REG_SZ, name.c_str(),
                    static_cast<DWORD>((name.size() + 1) * sizeof(wchar_t)));
    const DWORD data = hideNonMatches ? 1 : 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, path.c_str(), kDialogHideValue, REG_DWORD, &data, sizeof(data));
}

}  // namespace reg

}  // namespace avtail
