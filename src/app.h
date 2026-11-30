#pragma once
#include <windows.h>
#include "settings.h"

#define APP_NAME L"LockLights"

#define WM_APP_TRAY          (WM_APP + 1)
#define WM_APP_SHOWSETTINGS  (WM_APP + 2)

extern HINSTANCE g_hInst;
extern Settings  g_settings;

/* Adopt new settings: save them, update autostart and the tray icons. */
void App_Apply(const Settings *s, BOOL autostart);

/* Icon size (pixels) the taskbar currently uses for tray icons. */
int App_TrayIconSize(void);

/* Settings window (dialog.c). */
void Dialog_Show(void);
