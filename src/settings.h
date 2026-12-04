#pragma once
#include <windows.h>
#include "locks.h"
#include "icons.h"
#include "monitors.h"

#define LABEL_MAX 5 /* up to 4 characters + terminator */

/* Text labels beside the indicators on the taskbar, pop-up and Dock
 * ("CAPS"). Short so the band fits; the Dock reads at most 63. */
#define SETTINGS_TEXT_LABEL_CHARS 8
#define TEXT_LABEL_MAX (SETTINGS_TEXT_LABEL_CHARS + 1)

/* Where the pop-up appears, in the order Settings lists them. */
enum { POS_TOP, POS_THIRD, POS_CENTRE, POS_TWOTHIRDS, POS_BOTTOM, POS_COUNT };

/* Hold a lock in one state (LockCfg.keep). */
enum { KEEP_ANY, KEEP_ON, KEEP_OFF, KEEP_COUNT };

/* Which taskbars show the taskbar indicators (Settings.bandOn). */
enum { BANDON_MAIN, BANDON_ALL, BANDON_MONITOR, BANDON_COUNT };

/* What marks each lock on the taskbar band, pop-up and Dock
 * (Settings.indicatorStyle): a plain round light, or the tray icon. */
enum { INDICATOR_DOT, INDICATOR_ICON, INDICATOR_COUNT };

typedef struct {
    BOOL     show;
    BOOL     hideOff;         /* only show the icon while the lock is on */
    BOOL     speak;           /* announce changes to this lock */
    int      keep;            /* KEEP_*; only for locks with canKeep      */
    COLORREF color;           /* own "on" colour, or CLR_INVALID for the
                                 shared one                               */
    wchar_t  on[LABEL_MAX];
    wchar_t  off[LABEL_MAX];
    wchar_t  label[TEXT_LABEL_MAX]; /* text label as typed; empty = the
                                       translated default ("CAPS")      */
} LockCfg;

typedef struct {
    COLORREF onColor;
    COLORREF offColor;
    COLORREF textColor;
    int      style;       /* STYLE_* look of the "on" icons            */
    int      offStyle;    /* OFF_* look of the "off" icons             */
    BOOL     clickToggle; /* clicking an icon toggles its lock          */
    BOOL     popup;       /* brief on-screen pop-up when a lock changes */
    int      popupPos;    /* POS_*: where the pop-up appears            */
    BOOL     popupActiveWindow; /* otherwise use the pointer monitor */
    BOOL     combine;     /* all indicators in one tray icon            */
    BOOL     taskbarBand; /* experimental: indicators on the taskbar    */
    BOOL     taskButton;  /* Store: keep a Settings button on the taskbar */
    int      bandOn;      /* BANDON_*: on which taskbars                */
    BOOL     textLabels;  /* text labels beside the band's indicators   */
    int      indicatorStyle; /* INDICATOR_*: band, pop-up                */
    wchar_t  bandMonitor[MON_PATH_MAX];     /* BANDON_MONITOR: which one */
    wchar_t  bandMonitorName[MON_NAME_MAX]; /* its model name           */
    BOOL     updateCheck; /* check for a new version (weekly at most)   */
    wchar_t  lang[12];    /* UI language code, or "auto"                */
    LockCfg  lock[LOCK_COUNT];
} Settings;

#define DEFAULT_ON_COLOR   RGB(0x2E, 0xA0, 0x43)
#define DEFAULT_OFF_COLOR  RGB(0x6E, 0x76, 0x81)
#define DEFAULT_TEXT_COLOR RGB(0xFF, 0xFF, 0xFF)

/* INI names of the looks, indexed by STYLE_* and OFF_*. */
extern const wchar_t *const STYLE_NAMES[STYLE_COUNT];
extern const wchar_t *const OFF_NAMES[OFF_COUNT];
extern const wchar_t *const KEEP_NAMES[KEEP_COUNT];
extern const wchar_t *const POS_NAMES[POS_COUNT];
extern const wchar_t *const BANDON_NAMES[BANDON_COUNT];
extern const wchar_t *const INDICATOR_NAMES[INDICATOR_COUNT];

/* The "on" colour lock i is drawn with. */
COLORREF Settings_LockColor(const Settings *s, int i);

/* Lock i's text label: what the user typed, else the translated default. */
const wchar_t *Settings_LockLabel(const Settings *s, int i);

void Settings_Defaults(Settings *s);
void Settings_Load(Settings *s);
BOOL Settings_Save(const Settings *s);
/* Replace empty icon labels with the defaults; tidy text labels. */
void Settings_Sanitize(Settings *s);

/* When the last update check ran (Unix seconds; 0 = never). */
LONGLONG Settings_GetLastUpdateCheck(void);
void     Settings_SetLastUpdateCheck(LONGLONG when);

/* Path of another file kept beside LockLights.ini (same folder, portable
 * mode included), creating the folder if needed. FALSE if there is none. */
BOOL Settings_DataFile(const wchar_t *name, wchar_t *out, size_t cch);

BOOL Autostart_IsEnabled(void);
BOOL Autostart_Set(BOOL enable);
/* If autostart is on but points at an old exe path, point it here. */
void Autostart_Repair(void);
