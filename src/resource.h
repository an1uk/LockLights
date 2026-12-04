#pragma once

#define APP_VER_MAJOR   1
#define APP_VER_MINOR   8
#define APP_VER_PATCH   1
#ifndef APP_VERSION     /* test builds may override, e.g. to exercise updates */
#define APP_VERSION     "1.8.1"
#endif

#define IDI_APP         1

#define IDD_SETTINGS    100
#define IDD_ABOUT       101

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
#define IDC_UPDATES     1061
#define IDC_HDR_BASE    1070   /* + 0..5: page and section headings (bold); +4 Taskbar page, +5 Pop-up and sound */

/* Labels (given ids so their text can be translated). */
#define IDC_LBL_SHOW     1090
#define IDC_LBL_ONLABEL  1091
#define IDC_LBL_OFFLABEL 1092
#define IDC_LBL_HIDE     1093
#define IDC_LBL_ON       1094
#define IDC_LBL_OFF      1095
#define IDC_LBL_TEXT     1096
#define IDC_LBL_ONSTYLE  1097
#define IDC_LBL_OFFSTYLE 1098
#define IDC_LBL_LANGUAGE 1099
#define IDC_LANGUAGE     1100
#define IDC_DIVIDER      1101   /* line between the two columns */
#define IDC_DIVIDER2     1102   /* line above the buttons */
#define IDC_LBL_COLOR    1103
#define IDC_LBL_KEEP     1104
#define IDC_LCOLOR_BASE  1110   /* + lock index: own "on" colour swatch */
#define IDC_KEEP_BASE    1120   /* + lock index: Keep combo box */
#define IDC_POPUPPOS     1130
#define IDC_LBL_POPUPPOS 1131
#define IDC_TASKBARBAND  1132
#define IDC_BANDON       1133
#define IDC_LBL_BANDON   1134
#define IDC_TRAY_SETTINGS 1135
#define IDC_STATUS        1136
#define IDC_STATUS_LABEL  1137
#define IDC_TASKBUTTON    1138
#define IDC_SURFACE       1139
#define IDC_POPUP_ACTIVE  1140
#define IDC_TEST_POPUP    1141
#define IDC_SPEAK_LABEL   1142
#define IDC_SPEECH_HINT   1143
#define IDC_TEST_VOICE    1144
#define IDC_SPEECH_SETTINGS 1145
#define IDC_SPEAK_BASE    1150   /* + lock index */
/* Settings navigation and the Taskbar page's text-label controls. */
#define IDC_TLABEL_BASE     1015   /* + lock index: text label edit (band, pop-up, Dock); 1015-1019 */
#define IDC_LBL_TLABEL_BASE 1025   /* + lock index: short lock name above it; 1025-1029 */
#define IDC_NAV             1034   /* Settings page list */
#define IDC_TEXTLABELS      1035   /* GitHub build only */
#define IDC_INDSTYLE        1036
#define IDC_LBL_INDSTYLE    1037
#define IDC_TLABEL_HINT     1038
#define IDC_CLICK_HINT      1039   /* "Double-click an indicator to open Settings." */

/* Settings pages, in nav order. The same in both editions so the window
 * tests (built without LOCKLIGHTS_STORE) can use them. */
#define SETPAGE_INDICATORS 0
#define SETPAGE_APPEARANCE 1
#define SETPAGE_TASKBAR    2
#define SETPAGE_POPUP      3
#define SETPAGE_GENERAL    4
#define SETPAGE_COUNT      5

/* About window. */
#define IDC_LINK_FEEDBACK 1079
#define IDC_ABOUT_ICON    1080
#define IDC_ABOUT_TITLE   1081
#define IDC_ABOUT_VERSION 1082
#define IDC_ABOUT_TEXT    1083
#define IDC_LINK_GITHUB   1084
#define IDC_LINK_KOFI     1085
#define IDC_ABOUT_FOOTER  1086
#define IDC_ABOUT_LINKS_HDR 1087
#define IDC_ABOUT_DIV1    1088
#define IDC_ABOUT_DIV2    1089

#define IDM_SETTINGS        2001
#define IDM_ABOUT           2002
#define IDM_EXIT            2003
#define IDM_UPDATE_CHECK    2004
#define IDM_UPDATE_INSTALL  2005
#define IDM_LOCK_BASE       2020   /* + lock index */
#define IDM_PRESET_BASE     2100   /* + preset index */
#define IDM_LCOLOR_SHARED   2110   /* a lock's colour menu: use the shared one */
#define IDM_LCOLOR_PRESET   2111   /* + preset index */
#define IDM_LCOLOR_CUSTOM   2119

/* ---- string table (src/lang/<code>.rc) -----------------------------------
 * Strings are grouped in blocks of 16 by id; keep ids stable so existing
 * translations stay valid. */
#define IDS_LOCK_BASE       100   /* + lock index: lock names        */
#define IDS_LOCK_SHORT_BASE 105   /* + lock index: short names ("Caps") for the taskbar band */
#define IDS_ON              200
#define IDS_OFF             201
#define IDS_TIP_FMT         202   /* "%s: %s"  (lock name, on/off)    */
#define IDS_OSD_FMT         203   /* "%s %s"   (lock name, on/off)    */
#define IDS_MENU_SETTINGS   210
#define IDS_MENU_ABOUT      211
#define IDS_MENU_EXIT       212
#define IDS_MENU_UPDATE_CHECK   213
#define IDS_MENU_UPDATE_INSTALL 214   /* "Install update %s" */
#define IDS_ABOUT_TITLE     220
#define IDS_ABOUT_TEXT      221
#define IDS_ABOUT_FOOTER    222
#define IDS_ABOUT_VERSION   223   /* "Version %s" */
#define IDS_ABOUT_KOFI      224
#define IDS_ABOUT_LINKS     225
#define IDS_ABOUT_FEEDBACK  226   /* link to the GitHub issue form */
#define IDS_ABOUT_GITHUB    227   /* link to the project on GitHub */
#define IDS_NEED_ONE        230
#define IDS_SAVE_FAILED     231
#define IDS_STARTUP_FAILED  232
#define IDS_LINK_STARTUP    233
#define IDS_STYLE_BASE      240   /* + STYLE_*: on-style names       */
#define IDS_OFFSTYLE_BASE   250   /* + OFF_*:   off-style names      */
#define IDS_PRESET_BASE     260   /* + preset index                  */
#define IDS_UPDATE_TITLE              270
#define IDS_UPDATE_AVAILABLE          271   /* %s = version */
#define IDS_UPDATE_AVAILABLE_PORTABLE 272   /* %s = version */
#define IDS_UPDATE_LATEST             273   /* %s = version */
#define IDS_UPDATE_FAILED             274
#define IDS_UPDATE_DOWNLOAD_FAILED    275
#define IDS_UPDATE_DOWNLOADING        276   /* %s = version */

/* Settings window text. */
#define IDS_DLG_TITLE       300
#define IDS_HDR_INDICATORS  301
#define IDS_HDR_APPEARANCE  302
#define IDS_HDR_BEHAVIOUR   303
#define IDS_HDR_PREVIEW     304
#define IDS_COL_SHOW        305
#define IDS_COL_ON          306
#define IDS_COL_OFF         307
#define IDS_COL_HIDE        308
#define IDS_LBL_ON          309
#define IDS_LBL_OFF         310
#define IDS_LBL_TEXT        311
#define IDS_BTN_PRESETS     312
#define IDS_LBL_ONSTYLE     313
#define IDS_LBL_OFFSTYLE    314
#define IDS_CHK_CLICK       315
#define IDS_CHK_POPUP       316
#define IDS_CHK_COMBINE     317
#define IDS_CHK_STARTUP     318
#define IDS_CHK_UPDATES     319
#define IDS_LINK_TOGGLEKEYS 320
#define IDS_LBL_LANGUAGE    321
#define IDS_LANG_AUTO       322
#define IDS_LINK_ABOUT      323
#define IDS_BTN_RESET       324
#define IDS_BTN_OK          325
#define IDS_BTN_CANCEL      326
#define IDS_BTN_APPLY       327
#define IDS_PREVIEW_LIGHT   328
#define IDS_PREVIEW_DARK    329
#define IDS_PREVIEW_YOURS   330   /* "%s (yours)" */
#define IDS_COL_COLOR       331
#define IDS_COL_KEEP        332
#define IDS_LCOLOR_SHARED   333   /* "Same as Appearance" */
#define IDS_LCOLOR_GREEN    334
#define IDS_LCOLOR_CUSTOM   335   /* "Other colour..." */
#define IDS_LBL_POPUPPOS    336
#define IDS_POS_BOTTOM      337
#define IDS_POS_TOP         338
#define IDS_POS_THIRD       339   /* "A third down" */
#define IDS_POS_CENTRE      340
#define IDS_POS_TWOTHIRDS   341   /* "Two thirds down" */
#define IDS_CHK_BAND        342   /* taskbar band (experimental) */
#define IDS_LBL_BANDON      343   /* "Show on:" */
#define IDS_BANDON_MAIN     344   /* "Main taskbar" */
#define IDS_BANDON_ALL      345   /* "All taskbars" */
#define IDS_BANDON_DISPLAY  346   /* "Display %d": a monitor with no name */
#define IDS_BANDON_GONE     347   /* "%s (not connected)" */
#define IDS_BANDON_BUILTIN  348   /* "Built-in display": a laptop's own screen */
#define IDS_TIP_KEEP        349   /* tooltip on the Keep column */
/* Used only by the Command Palette Dock add-on (dock/), which reads them
 * from this exe's string tables. */
#define IDS_DOCK_NOTRUNNING 350   /* "Not running" */
#define IDS_DOCK_START      351   /* "Start LockLights" */
#define IDS_DOCK_TOGGLE     352   /* "Turn on or off" */
#define IDS_TRAY_SETTINGS   353
#define IDS_STATUS          354
#define IDS_KEEP_FREE       355
#define IDS_TASKBUTTON      356
#define IDS_TIP_COMBINE     357
#define IDS_TIP_DISPLAY     358
#define IDS_TRAY_GUIDE      359
#define IDS_GITHUB_EDITION  360
#define IDS_STORE_EDITION   361
#define IDS_TRAY_ACTIVE     362
#define IDS_BAND_ACTIVE     363
#define IDS_BAND_FALLBACK   364
#define IDS_SHELL_WAIT      365
#define IDS_BUTTON_ACTIVE   366
#define IDS_KEEP_WANTS_ON   367
#define IDS_KEEP_WANTS_OFF  368
#define IDS_POPUP_ACTIVE    369
#define IDS_TEST_POPUP      370
#define IDS_SPEAK_CHANGES   371
#define IDS_SPEECH_HINT     372
#define IDS_SPEECH_NO_VOICE 373
#define IDS_SPEECH_OUTPUT   374
#define IDS_TEST_VOICE      375
#define IDS_SPEECH_SETTINGS 376
#define IDS_SOUND_SETTINGS  377
#define IDS_TEXT_LABEL_BASE 378   /* + lock index: default text labels ("CAPS") for the taskbar, pop-up and Dock; 378-382 */
#define IDS_BAND_ACTIVE_LIGHTS 383 /* status when the band shows lights without text labels */
/* Settings pages (titles contain no '&': they are not mnemonics). */
#define IDS_PAGE_TASKBAR       384   /* "Taskbar and Dock" (GitHub) */
#define IDS_PAGE_TASKBAR_STORE 385   /* "Taskbar and labels" (Store) */
#define IDS_PAGE_POPUP         386
#define IDS_PAGE_GENERAL       387
#define IDS_NAV_NAME           388   /* accessible name of the page list */
#define IDS_CHK_TEXTLABELS     389
#define IDS_LBL_INDSTYLE       390
#define IDS_INDSTYLE_BASE      391   /* + INDICATOR_*: "Dot", "Icon" (keep consecutive) */
#define IDS_COL_TLABEL         393   /* "Text label": accessible name suffix */
#define IDS_TLABEL_HINT        394
#define IDS_TLABEL_HINT_STORE  395
#define IDS_CLICK_HINT         396
#define IDS_TLABEL_DEFAULT     397   /* "Default: %s": label edit description */
