/* Connected monitors with a name and a lasting identity, for "show the
 * taskbar indicators on this screen". HMONITORs and \\.\DISPLAYn names can
 * change whenever displays are added or rearranged, so Settings stores the
 * monitor's device path (from the display configuration API) and its model
 * name as a fallback. */

#include "monitors.h"
#include <strsafe.h>

typedef struct { MonInfo *out; int max, n; } EnumCtx;

static BOOL CALLBACK EnumMon(HMONITOR m, HDC dc, LPRECT r, LPARAM lp)
{
    (void)dc; (void)r;
    EnumCtx *c = (EnumCtx *)lp;
    if (c->n >= c->max) return FALSE;
    MONITORINFOEXW mi;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(m, (MONITORINFO *)&mi)) return TRUE;
    MonInfo *o = &c->out[c->n++];
    ZeroMemory(o, sizeof *o);
    o->mon = m;
    o->rc = mi.rcMonitor;
    o->primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    /* Until the display configuration says better, the GDI name. */
    StringCchCopyW(o->path, MON_PATH_MAX, mi.szDevice);
    return TRUE;
}

/* Replace the GDI names with device paths and model names. */
static void AddDeviceNames(MonInfo *list, int n)
{
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS || !np) return;
    HANDLE heap = GetProcessHeap();
    DISPLAYCONFIG_PATH_INFO *paths = HeapAlloc(heap, 0, np * sizeof *paths);
    DISPLAYCONFIG_MODE_INFO *modes = HeapAlloc(heap, 0, (nm ? nm : 1) * sizeof *modes);
    if (paths && modes &&
        QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths, &nm, modes, NULL) == ERROR_SUCCESS) {
        BOOL done[MON_MAX] = { FALSE };
        for (UINT32 p = 0; p < np; p++) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src;
            ZeroMemory(&src, sizeof src);
            src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            src.header.size = sizeof src;
            src.header.adapterId = paths[p].sourceInfo.adapterId;
            src.header.id = paths[p].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS) continue;

            DISPLAYCONFIG_TARGET_DEVICE_NAME tgt;
            ZeroMemory(&tgt, sizeof tgt);
            tgt.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
            tgt.header.size = sizeof tgt;
            tgt.header.adapterId = paths[p].targetInfo.adapterId;
            tgt.header.id = paths[p].targetInfo.id;
            if (DisplayConfigGetDeviceInfo(&tgt.header) != ERROR_SUCCESS) continue;

            for (int k = 0; k < n && k < MON_MAX; k++) {
                /* Duplicated displays share a source: the first target wins. */
                if (done[k] || lstrcmpiW(list[k].path, src.viewGdiDeviceName) != 0) continue;
                if (tgt.monitorDevicePath[0])
                    StringCchCopyW(list[k].path, MON_PATH_MAX, tgt.monitorDevicePath);
                StringCchCopyW(list[k].name, MON_NAME_MAX, tgt.monitorFriendlyDeviceName);
                DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY t = paths[p].targetInfo.outputTechnology;
                list[k].builtIn = t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL ||
                                  t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED ||
                                  t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED ||
                                  t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS;
                done[k] = TRUE;
                break;
            }
        }
    }
    if (paths) HeapFree(heap, 0, paths);
    if (modes) HeapFree(heap, 0, modes);
}

int Mon_List(MonInfo *out, int max)
{
    if (max > MON_MAX) max = MON_MAX;
    EnumCtx c = { out, max, 0 };
    EnumDisplayMonitors(NULL, NULL, EnumMon, (LPARAM)&c);
    AddDeviceNames(out, c.n);
    /* Left to right, then top to bottom (a short insertion sort). */
    for (int i = 1; i < c.n; i++) {
        MonInfo t = out[i];
        int j = i - 1;
        while (j >= 0 && (out[j].rc.left > t.rc.left ||
                          (out[j].rc.left == t.rc.left && out[j].rc.top > t.rc.top))) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = t;
    }
    return c.n;
}

int Mon_Find(const MonInfo *list, int n, const wchar_t *path, const wchar_t *name)
{
    if (path && path[0])
        for (int k = 0; k < n; k++)
            if (lstrcmpiW(list[k].path, path) == 0) return k;
    if (name && name[0]) {
        int found = -1;
        for (int k = 0; k < n; k++)
            if (lstrcmpW(list[k].name, name) == 0) {
                if (found >= 0) return -1; /* two of that model: can't tell */
                found = k;
            }
        return found;
    }
    return -1;
}
