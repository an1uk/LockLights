#pragma once
#include <windows.h>
#include "locks.h"

#define LABEL_MAX 5 /* up to 4 characters + terminator */

typedef struct {
    BOOL    show;
    wchar_t on[LABEL_MAX];
    wchar_t off[LABEL_MAX];
} LockCfg;

typedef struct {
    COLORREF onColor;
    COLORREF offColor;
    COLORREF textColor;
    LockCfg  lock[LOCK_COUNT];
} Settings;

#define DEFAULT_ON_COLOR   RGB(0x2E, 0xA0, 0x43)
#define DEFAULT_OFF_COLOR  RGB(0x6E, 0x76, 0x81)
#define DEFAULT_TEXT_COLOR RGB(0xFF, 0xFF, 0xFF)

void Settings_Defaults(Settings *s);
void Settings_Load(Settings *s);
BOOL Settings_Save(const Settings *s);
/* Replace empty labels with the defaults. */
void Settings_Sanitize(Settings *s);

BOOL Autostart_IsEnabled(void);
BOOL Autostart_Set(BOOL enable);
/* If autostart is on but points at an old exe path, point it here. */
void Autostart_Repair(void);
