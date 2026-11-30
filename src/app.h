#pragma once
#include <windows.h>
#include "settings.h"

#define APP_NAME L"LockLights"
#define APP_URL  L"https://github.com/an1uk/LockLights"

#define WM_APP_TRAY          (WM_APP + 1)
#define WM_APP_SHOWSETTINGS  (WM_APP + 2)

extern HINSTANCE g_hInst;
extern Settings  g_settings;

/* Adopt new settings: save them, update autostart and the tray icons. */
void App_Apply(const Settings *s, BOOL autostart);

/* Icon size (pixels) the taskbar currently uses for tray icons. */
int App_TrayIconSize(void);

/* TRUE if the taskbar uses the dark theme (Windows' "system" theme, which
 * is separate from the app theme). */
BOOL App_TaskbarIsDark(void);

/* Approximate taskbar background colour, for previews. */
COLORREF App_TaskbarColor(void);

/* About box with a link to the project page. owner may be NULL. */
void App_ShowAbout(HWND owner);

/* Register the SysLink control class. comctl32 is loaded on first use
 * only, so it costs nothing until Settings or About is opened. */
void App_InitLinkControl(void);

/* Settings window (dialog.c). */
void Dialog_Show(void);
