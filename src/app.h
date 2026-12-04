#pragma once
#include <windows.h>
#include "settings.h"
#include "icons.h"
#include "speech.h"

#define APP_NAME L"LockLights"
#define APP_URL  L"https://github.com/an1uk/LockLights"
#define FEEDBACK_URL APP_URL L"/issues/new/choose" /* report a bug or suggest an idea */

#ifdef LOCKLIGHTS_STORE
#define STORE_EDITION 1
#else
#define STORE_EDITION 0
#endif

#define WM_APP_TRAY          (WM_APP + 1)
#define WM_APP_SHOWSETTINGS  (WM_APP + 2)

extern HINSTANCE g_hInst;
extern Settings  g_settings;

/* Adopt new settings: save them, update autostart and the tray icons. */
enum { APPLY_OK, APPLY_SAVE_FAILED, APPLY_STARTUP_FAILED };
int App_Apply(const Settings *s, BOOL autostart);

/* String in the current UI language (cached; never NULL). Copy it
 * before the next language change. */
const wchar_t *App_Str(UINT id);

/* Forget cached strings (after a language change). */
void App_ClearStrings(void);

/* Icon size (pixels) the taskbar currently uses for tray icons. */
int App_TrayIconSize(void);
UINT App_TextScale(void);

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

/* The same for lock i alone, with its own "on" colour (if any). */
void App_GetLockLook(const Settings *s, int i, IconLook *look);

/* Colours for lock i's text label and round light on background bg, lit
 * (`on`) or not: the lock's own colour (the label made legible against
 * bg) or a dim grey; the system's colours in high-contrast mode. */
COLORREF App_LabelColor(const Settings *s, int i, BOOL on, COLORREF bg);
COLORREF App_DotColor(const Settings *s, int i, BOOL on, COLORREF bg);

/* About box with a link to the project page. owner may be NULL. */
void App_ShowAbout(HWND owner);

/* Register the SysLink control class. comctl32 is loaded on first use
 * only, so it costs nothing until Settings or About is opened. */
void App_InitLinkControl(void);

/* Hand memory no longer in use back to Windows (after one-off work such
 * as a window closing or an update check). */
void App_Trim(void);

/* Taskbar band (band.c) callbacks: a single click on lock "lock" (-1:
 * between locks), a double click anywhere on the band, a right-click at
 * screen point (x, y), and whether the band is showing (while it is, the
 * tray holds one plain LockLights icon instead of the indicators). */
void App_IndicatorClick(int lock);
void App_IndicatorDoubleClick(void);
void App_IndicatorMenu(int x, int y);
void App_BandShown(BOOL shown);

/* Settings window (dialog.c). */
void Dialog_Show(void);
void Dialog_StartMinimized(void);
BOOL Dialog_HandleMessage(MSG *msg);
void Dialog_UpdateStatus(void);
void Dialog_SpeechFailed(void);
SpeechAvailability App_CheckSpeech(void);
void App_TestVoice(int lock);
UINT App_SurfaceStatus(void);
void App_StatusText(wchar_t *text, size_t count, BOOL compact);
void Dialog_Close(void);
