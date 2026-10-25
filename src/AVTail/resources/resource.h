#pragma once

// Resource IDs shared by resources/AVTail.rc and the C++ code. Plain
// #defines only - rc.exe's preprocessor understands nothing else.

#define IDI_APP 101
#define IDR_MAINMENU 200
#define IDR_ACCELERATORS 201
#define IDR_TAB_CONTEXT_MENU 202

// --- About dialog ---
#define IDD_ABOUT 300
#define IDC_ABOUT_ICON 301
#define IDC_ABOUT_NAME 302
#define IDC_ABOUT_VERSION 303
#define IDC_ABOUT_AUTHOR 304
#define IDC_ABOUT_CREDIT 305
#define IDC_ABOUT_MODULES_LABEL 306
#define IDC_ABOUT_MODULES 307

// --- Menu / accelerator commands (WM_COMMAND) ---
#define ID_FILE_OPEN 40001
#define ID_FILE_CLOSE 40002
#define ID_FILE_CLOSE_OTHERS 40003
#define ID_FILE_CLOSE_RIGHT 40004
#define ID_FILE_CLOSE_LEFT 40005
#define ID_FILE_CLOSE_ALL 40006
#define ID_FILE_EXIT 40007
// Placeholder item of the (then greyed) "Open Recent Files" submenu - a
// popup menu cannot be empty.
#define ID_FILE_RECENT_NONE 40008
#define ID_TAB_NEXT 40010
#define ID_TAB_PREVIOUS 40011
#define ID_HELP_ABOUT 40020
// Tab context menu ([12] GUI, Phase 2) - the close entries reuse the
// ID_FILE_CLOSE* commands above, applied to the right-clicked tab.
#define ID_TAB_COPY_NAME 40030
#define ID_TAB_COPY_FOLDER 40031
#define ID_TAB_COPY_PATH 40032
#define ID_TAB_OPEN_LOCATION 40033
#define ID_TAB_OPEN_CONSOLE 40034
#define ID_TAB_OPEN_TERMINAL 40035
// Recent files: ID_FILE_RECENT_FIRST + list index (see RecentFiles).
#define ID_FILE_RECENT_FIRST 41000
#define ID_FILE_RECENT_LAST 41099

// --- String table (English; LANG_NEUTRAL = fallback, see Strings.h) ---
#define IDS_APP_NAME 1000
#define IDS_ERROR_OPEN_FILE 1001
#define IDS_FILTER_TEXT_FILES 1002
#define IDS_FILTER_LOG_FILES 1003
#define IDS_FILTER_ALL_FILES 1004
#define IDS_OPEN_FOLLOW_TAIL 1005
#define IDS_ALREADY_OPEN 1006
#define IDS_RECENT_EMPTY 1007
#define IDS_ABOUT_VERSION 1010
#define IDS_ABOUT_COL_COMPONENT 1011
#define IDS_ABOUT_COL_VERSION 1012
#define IDS_ABOUT_COL_LICENSE 1013
#define IDS_ABOUT_COL_WEBSITE 1014
#define IDS_ABOUT_SYSTEM 1015
#define IDS_ERROR_TAB_ACTION 1020
