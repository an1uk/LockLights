#pragma once
#include <windows.h>

#define MON_MAX       16
#define MON_PATH_MAX  160
#define MON_NAME_MAX  64

/* A connected monitor, as Settings names it. */
typedef struct {
    HMONITOR mon;
    RECT     rc;
    BOOL     primary;
    BOOL     builtIn;            /* a laptop's own screen            */
    wchar_t  path[MON_PATH_MAX]; /* Windows' device path: identifies it */
    wchar_t  name[MON_NAME_MAX]; /* model name from the monitor, or ""  */
} MonInfo;

/* Connected monitors, left to right. Returns how many. */
int Mon_List(MonInfo *out, int max);

/* Index in `list` of the monitor saved as path/name, or -1. Matches the
 * device path first; if that changed (e.g. a different port), a model name
 * that only one connected monitor has. */
int Mon_Find(const MonInfo *list, int n, const wchar_t *path, const wchar_t *name);
