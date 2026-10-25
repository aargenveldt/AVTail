#pragma once

// Resource IDs shared by resources/AVTail.rc and the C++ code. Plain
// #defines only - rc.exe's preprocessor understands nothing else.

#define IDI_APP 101
#define IDR_MAINMENU 200
#define IDR_ACCELERATORS 201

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
