#pragma once

#define APP_VER_MAJOR   1
#define APP_VER_MINOR   1
#define APP_VER_PATCH   0
#define APP_VERSION     "1.1.0"

#define IDI_APP         1

#define IDD_SETTINGS    100

/* Per-lock controls: base + lock index (0..LOCK_COUNT-1). */
#define IDC_SHOW_BASE   1000
#define IDC_ON_BASE     1010
#define IDC_OFF_BASE    1020
#define IDC_HIDE_BASE   1050

#define IDC_COLOR_ON    1030
#define IDC_COLOR_OFF   1031
#define IDC_COLOR_TEXT  1032
#define IDC_PREVIEW     1033
#define IDC_AUTOSTART   1040
#define IDC_RESET       1041
#define IDC_APPLY       1042
#define IDC_ABOUT       1043
#define IDC_STYLE       1044
#define IDC_OFFSTYLE    1045
#define IDC_PRESETS     1046
#define IDC_CLICKTOGGLE 1047
#define IDC_POPUP       1048
#define IDC_COMBINE     1049
#define IDC_TOGGLEKEYS  1060

#define IDM_SETTINGS    2001
#define IDM_ABOUT       2002
#define IDM_EXIT        2003
#define IDM_PRESET_BASE 2100   /* + preset index */

/* String table. */
#define IDS_LOCK_BASE       100   /* + lock index: lock names        */
#define IDS_ON              200
#define IDS_OFF             201
#define IDS_TIP_FMT         202   /* "%s: %s"  (lock name, on/off)    */
#define IDS_OSD_FMT         203   /* "%s %s"   (lock name, on/off)    */
#define IDS_MENU_SETTINGS   210
#define IDS_MENU_ABOUT      211
#define IDS_MENU_EXIT       212
#define IDS_ABOUT_TITLE     220
#define IDS_ABOUT_TEXT      221
#define IDS_ABOUT_FOOTER    222
#define IDS_NEED_ONE        230
#define IDS_STYLE_BASE      240   /* + STYLE_*: on-style names       */
#define IDS_OFFSTYLE_BASE   250   /* + OFF_*:   off-style names      */
#define IDS_PRESET_BASE     260   /* + preset index                  */
