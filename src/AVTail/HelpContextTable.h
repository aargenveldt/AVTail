#pragma once

// Zuordnung der Kontexthilfe ([23] "Kontexthilfe", docs/Decisions.md #53):
// Befehle, Bereiche (Fensterklassen) und Toolbar-Eintraege -> Themen-ID.
// Header-only, damit der Abdeckungs-Test (AVTailSmokeTests) dieselbe Tabelle
// prueft wie die Anwendung: jede Befehls-ID aus den Menues von AVTail.rc und
// jeder Toolbar-Eintrag hat ein Thema, und jedes Thema existiert.

#include "SettingsModel.h"
#include "resource.h"

namespace avtail::help {

struct CommandTopic {
    int first;
    int last;  // Bereich (dynamische Menues); sonst = first.
    const wchar_t* topic;
};

inline constexpr CommandTopic kCommandTopics[] = {
    // File
    {ID_FILE_OPEN, ID_FILE_OPEN, L"files.open"},
    {ID_FILE_RECENT_NONE, ID_FILE_RECENT_NONE, L"files.open"},
    {ID_FILE_RECENT_FIRST, ID_FILE_RECENT_LAST, L"files.open"},
    {ID_FILE_FAST_OPEN_FIRST, ID_FILE_FAST_OPEN_LAST, L"files.fast-open"},
    {ID_FILE_FAST_OPEN_GROUPS, ID_FILE_FAST_OPEN_GROUPS, L"files.fast-open.dialog"},
    {ID_FILE_SAVE_FILTER_RESULTS, ID_FILE_SAVE_FILTER_RESULTS, L"filter.export"},
    {ID_FILE_SPOOL, ID_FILE_SPOOL, L"filter.export"},
    {ID_FILE_CLOSE, ID_FILE_CLOSE, L"files.close"},
    {ID_FILE_CLOSE_OTHERS, ID_FILE_CLOSE_OTHERS, L"files.close"},
    {ID_FILE_CLOSE_RIGHT, ID_FILE_CLOSE_RIGHT, L"files.close"},
    {ID_FILE_CLOSE_LEFT, ID_FILE_CLOSE_LEFT, L"files.close"},
    {ID_FILE_CLOSE_ALL, ID_FILE_CLOSE_ALL, L"files.close"},
    {ID_FILE_EXIT, ID_FILE_EXIT, L"files.close"},
    // Edit
    {ID_EDIT_COPY, ID_EDIT_COPY, L"views.copy"},
    {ID_EDIT_COPY_HIGHLIGHTING, ID_EDIT_COPY_HIGHLIGHTING, L"views.copy"},
    {ID_EDIT_COPY_TEXT_ONLY, ID_EDIT_COPY_TEXT_ONLY, L"views.copy"},
    {ID_EDIT_COPY_CELL, ID_EDIT_COPY_CELL, L"views.copy"},
    {ID_EDIT_SELECT_ALL, ID_EDIT_SELECT_ALL, L"views.copy"},
    {ID_EDIT_COPY_PATH, ID_EDIT_COPY_PATH, L"views.copy"},
    {ID_EDIT_GOTO_LINE, ID_EDIT_GOTO_LINE, L"views.goto"},
    {ID_EDIT_FIND, ID_EDIT_FIND, L"views.find"},
    {ID_EDIT_FIND_NEXT, ID_EDIT_FIND_NEXT, L"views.find"},
    {ID_EDIT_FIND_PREVIOUS, ID_EDIT_FIND_PREVIOUS, L"views.find"},
    // View
    {ID_VIEW_TABS_TOP, ID_VIEW_TABS_TOP, L"overview.tabs"},
    {ID_VIEW_TABS_BOTTOM, ID_VIEW_TABS_BOTTOM, L"overview.tabs"},
    {ID_VIEW_TABS_LEFT, ID_VIEW_TABS_LEFT, L"overview.tabs"},
    {ID_VIEW_TABS_RIGHT, ID_VIEW_TABS_RIGHT, L"overview.tabs"},
    {ID_TAB_NEXT, ID_TAB_NEXT, L"overview.tabs"},
    {ID_TAB_PREVIOUS, ID_TAB_PREVIOUS, L"overview.tabs"},
    {ID_VIEW_SHOW_SECOND, ID_VIEW_SHOW_SECOND, L"overview.second-view"},
    {ID_VIEW_SWITCH_VIEW, ID_VIEW_SWITCH_VIEW, L"overview.second-view"},
    {ID_VIEW_HIDE_VIEW, ID_VIEW_HIDE_VIEW, L"overview.second-view"},
    {ID_VIEW_CLOSE_ALL_HIDE, ID_VIEW_CLOSE_ALL_HIDE, L"overview.second-view"},
    {ID_VIEW_MOVE_ALL_HIDE, ID_VIEW_MOVE_ALL_HIDE, L"overview.second-view"},
    {ID_VIEW_FOLLOW_TAIL, ID_VIEW_FOLLOW_TAIL, L"views.follow-tail"},
    {ID_VIEW_WORD_WRAP, ID_VIEW_WORD_WRAP, L"views.display"},
    {ID_VIEW_FILTER_WORD_WRAP, ID_VIEW_FILTER_WORD_WRAP, L"filter.results"},
    {ID_VIEW_SPECIAL_OFF, ID_VIEW_SPECIAL_RESET, L"views.special-chars"},
    {ID_VIEW_FILTER_TEXT_ONLY, ID_VIEW_FILTER_TEXT_ONLY, L"filter.columns"},
    {ID_VIEW_FILTER_VIEW, ID_VIEW_FILTER_VIEW, L"filter"},
    {ID_VIEW_ENCODING_FIRST, ID_VIEW_ENCODING_LAST, L"files.encoding"},
    {ID_VIEW_CODE_PAGE, ID_VIEW_CODE_PAGE, L"files.encoding"},
    {ID_VIEW_FONT_BIGGER, ID_VIEW_FONT_BIGGER, L"views.display"},
    {ID_VIEW_FONT_SMALLER, ID_VIEW_FONT_SMALLER, L"views.display"},
    {ID_VIEW_FONT_SIZE_FIRST, ID_VIEW_FONT_SIZE_LAST, L"views.display"},
    {ID_VIEW_FONT_FACE, ID_VIEW_FONT_FACE, L"views.display"},
    {ID_VIEW_SPACING_BIGGER, ID_VIEW_SPACING_BIGGER, L"views.display"},
    {ID_VIEW_SPACING_SMALLER, ID_VIEW_SPACING_SMALLER, L"views.display"},
    {ID_VIEW_RESET_DISPLAY, ID_VIEW_RESET_DISPLAY, L"views.display"},
    {ID_VIEW_HIGHLIGHTING, ID_VIEW_HIGHLIGHTING, L"highlighting.dialog"},
    {ID_VIEW_FILTER_FAVORITES, ID_VIEW_FILTER_FAVORITES, L"favorites.dialog"},
    {ID_VIEW_CONFIG_SET_FIRST, ID_VIEW_CONFIG_SET_LAST, L"config-sets"},
    {ID_VIEW_CONFIG_SETS, ID_VIEW_CONFIG_SETS, L"config-sets.dialog"},
    // Tools
    {ID_TOOLS_OPTIONS, ID_TOOLS_OPTIONS, L"options"},
    {ID_TOOLS_EXPORT_CONFIG, ID_TOOLS_EXPORT_CONFIG, L"options.transfer"},
    {ID_TOOLS_IMPORT_CONFIG, ID_TOOLS_IMPORT_CONFIG, L"options.transfer"},
    {ID_TOOLS_RELOAD_CONFIG, ID_TOOLS_RELOAD_CONFIG, L"options.storage"},
    {ID_TOOLS_CONFIG_FROM_FILE, ID_TOOLS_CONFIG_FROM_FILE, L"options.storage"},
    {ID_TOOLS_CONFIG_FROM_REGISTRY, ID_TOOLS_CONFIG_FROM_REGISTRY, L"options.storage"},
    {ID_TOOLS_CLEAR_REGISTRY, ID_TOOLS_CLEAR_REGISTRY, L"options.storage"},
    // Help
    {ID_HELP_CONTENTS, ID_HELP_CONTENTS, L"help.window"},
    {ID_HELP_SEARCH, ID_HELP_SEARCH, L"help.window"},
    {ID_HELP_CONTEXT, ID_HELP_CONTEXT, L"help.context"},
    {ID_HELP_CHEAT_FIRST, ID_HELP_CHEAT_LAST, L"help.cheat-sheets"},
    {ID_HELP_DIAGNOSTIC_STATE, ID_HELP_DIAGNOSTIC_STATE, L"troubleshooting.logging"},
    {ID_HELP_LICENSES, ID_HELP_LICENSES, L"about"},
    {ID_HELP_ABOUT, ID_HELP_ABOUT, L"about"},
    // Kontextmenue eines Reiters
    {ID_TAB_MOVE_OTHER, ID_TAB_MOVE_OTHER, L"overview.second-view"},
    {ID_TAB_DUPLICATE_OTHER, ID_TAB_DUPLICATE_OTHER, L"overview.second-view"},
    {ID_TAB_COPY_NAME, ID_TAB_COPY_NAME, L"overview.tabs"},
    {ID_TAB_COPY_FOLDER, ID_TAB_COPY_FOLDER, L"overview.tabs"},
    {ID_TAB_COPY_PATH, ID_TAB_COPY_PATH, L"overview.tabs"},
    {ID_TAB_OPEN_LOCATION, ID_TAB_OPEN_LOCATION, L"overview.tabs"},
    {ID_TAB_OPEN_CONSOLE, ID_TAB_OPEN_CONSOLE, L"overview.tabs"},
    {ID_TAB_OPEN_TERMINAL, ID_TAB_OPEN_TERMINAL, L"overview.tabs"},
};

// Die Menues der Menueleiste (Position) - fuer den Hilfemodus und F1 auf
// einem Untermenue.
inline constexpr const wchar_t* kMenuBarTopics[] = {
    L"files",        // File
    L"views",        // Edit
    L"views",        // View
    L"options",      // Tools
    L"help",         // Help
};

// Bereiche nach Fensterklasse. Das erste Fenster in der Elternkette mit
// einem Eintrag (bzw. einer Fenstereigenschaft, SetHelpTopic) bestimmt das
// Thema.
struct ClassTopic {
    const wchar_t* className;
    const wchar_t* topic;
};

inline constexpr ClassTopic kClassTopics[] = {
    {L"AVTailMainWindow", L"overview.layout"},
    {L"AVTailFileTab", L"views.main"},
    {L"AVTailTextView", L"views.main"},
    {L"AVTailFilterPanel", L"filter.panel"},
    {L"AVTailSearchInput", L"filter.input"},
    {L"AVTailFilterList", L"filter.input"},
    {L"AVTailFilterColumnHeader", L"filter.columns"},
    {L"AVTailTabStrip", L"overview.tabs"},
    {L"AVTailTabGhost", L"overview.tabs"},
    {L"AVTailToolbarHost", L"overview.toolbar"},
    {L"AVTailFollowBanner", L"views.follow-tail"},
    {L"AVTailFindDialog", L"views.find"},
    {L"AVTailFindActivity", L"views.find"},
    {L"AVTailToast", L"overview.layout"},
    {L"AVTailHighlightRulesDialog", L"highlighting.dialog"},
    {L"AVTailHighlightRulesEditor", L"highlighting.dialog"},
    {L"AVTailFavoritesDialog", L"favorites.dialog"},
    {L"AVTailFavoritesEditor", L"favorites.dialog"},
    {L"AVTailFilterGroupDialog", L"filter.groups.dialog"},
    {L"AVTailFilterGroupMacroInfo", L"filter.groups.dialog"},
    {L"AVTailConfigSetsDialog", L"config-sets.dialog"},
    {L"AVTailConfigSetGeneralEditor", L"config-sets.dialog"},
    {L"AVTailDisplayDefaultsEditor", L"config-sets.dialog"},
    {L"AVTailAddReferencesDialog", L"config-sets.references"},
    {L"AVTailReferencePopup", L"config-sets.references"},
    {L"AVTailFastOpenDialog", L"files.fast-open.dialog"},
    {L"AVTailFastOpenPreview", L"files.fast-open.dialog"},
    {L"AVTailFastOpenMacroInfo", L"files.fast-open.macros"},
    {L"AVTailOptionsDialog", L"options"},
    {L"AVTailToolbarLayoutEditor", L"options.toolbar"},
    {L"AVTailHelpWindow", L"help.window"},
    {L"AVTailCheatSheet", L"help.cheat-sheets"},
};

// Toolbar-Eintraege (Hilfemodus: Klick auf einen Button).
struct ToolbarTopic {
    ToolbarItem item;
    const wchar_t* topic;
};

inline constexpr ToolbarTopic kToolbarTopics[] = {
    {ToolbarItem::Open, L"files.open"},
    {ToolbarItem::Close, L"files.close"},
    {ToolbarItem::FollowTail, L"views.follow-tail"},
    {ToolbarItem::Filter, L"filter"},
    {ToolbarItem::WordWrap, L"views.display"},
    {ToolbarItem::SpecialChars, L"views.special-chars"},
    {ToolbarItem::Highlighting, L"highlighting.dialog"},
    {ToolbarItem::ConfigSet, L"config-sets"},
    {ToolbarItem::Encoding, L"files.encoding"},
    {ToolbarItem::FontFace, L"views.display"},
    {ToolbarItem::FontSize, L"views.display"},
    {ToolbarItem::FontBigger, L"views.display"},
    {ToolbarItem::FontSmaller, L"views.display"},
    {ToolbarItem::SpacingBigger, L"views.display"},
    {ToolbarItem::SpacingSmaller, L"views.display"},
    {ToolbarItem::Reset, L"views.display"},
    {ToolbarItem::Path, L"overview.toolbar"},
};

// Themen, die der Code direkt verwendet (Fenstereigenschaft, Seiten des
// Optionsdialogs, Rueckfall).
inline constexpr const wchar_t* kDirectTopics[] = {
    L"overview",          L"filter.results",     L"about",             L"files.command-line",
    L"views.goto",        L"options.transfer",   L"views.display",     L"files.encoding",
    L"files.open",        L"filter.export",      L"options.general",   L"options.opening",
    L"options.display",   L"options.follow-tail", L"options.toolbar",  L"options.filter",
    L"options.highlighting", L"options.encoding", L"options.copy",     L"options.logging",
    L"options.advanced",  L"help",               L"help.cheat-sheets", L"dialogs",
};

}  // namespace avtail::help
