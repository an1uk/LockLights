#pragma once
#include <windows.h>
#include "settings.h"
#include "icons.h"

#define APP_NAME L"LockLights"
#define APP_URL  L"https://github.com/an1uk/LockLights"

#define WM_APP_TRAY          (WM_APP + 1)
#define WM_APP_SHOWSETTINGS  (WM_APP + 2)

extern HINSTANCE g_hInst;
extern Settings  g_settings;

/* Adopt new settings: save them, update autostart and the tray icons. */
void App_Apply(const Settings *s, BOOL autostart);

/* String in the current UI language (cached; never NULL). Copy it
 * before the next language change. */
const wchar_t *App_Str(UINT id);

/* Forget cached strings (after a language change). */
void App_ClearStrings(void);

/* Icon size (pixels) the taskbar currently uses for tray icons. */
int App_TrayIconSize(void);

/* Taskbar background colour: grey for the light/dark theme, the accent
 * colour when "Show accent colour on Start and taskbar" is on, or the
 * system colour in high-contrast mode. */
COLORREF App_TaskbarColor(void);

/* TRUE if the taskbar is dark (judged from its colour). */
BOOL App_TaskbarIsDark(void);

/* TRUE while a Windows high-contrast theme is active. */
BOOL App_HighContrast(void);

/* Windows accent colour (for the colour presets). */
COLORREF App_AccentColor(void);

/* The look to draw icons with: the settings, adjusted for the taskbar
 * and for high-contrast mode. */
void App_GetLook(const Settings *s, IconLook *look);

/* About box with a link to the project page. owner may be NULL. */
void App_ShowAbout(HWND owner);

/* Register the SysLink control class. comctl32 is loaded on first use
 * only, so it costs nothing until Settings or About is opened. */
void App_InitLinkControl(void);

/* Settings window (dialog.c). */
void Dialog_Show(void);
void Dialog_Close(void);
