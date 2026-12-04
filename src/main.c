/* LockLights - keyboard lock indicators for the Windows notification area.
 *
 * Design notes:
 *  - Fully event driven: the thread sleeps in GetMessage until something
 *    happens, so idle CPU use is zero. Nothing polls (unless Raw Input
 *    cannot be registered, when a 1 s check is the fallback).
 *  - Key presses arrive through Raw Input (RIDEV_INPUTSINK). Unlike a
 *    low-level keyboard hook this is not in the system input chain, so it
 *    cannot slow down typing.
 *  - Toggles we may not see (an elevated window had focus, sleep, remote
 *    sessions) are caught by re-reading the state when the foreground
 *    window changes, on resume and on session unlock.
 *  - The window is a hidden *top-level* window rather than a message-only
 *    one, because only top-level windows receive the "TaskbarCreated"
 *    broadcast sent when Explorer restarts.
 *
 * Command line:  --settings  open Settings (in the running copy if any)
 *                --exit      close a running copy and wait for it to end */

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <wtsapi32.h>
#include <strsafe.h>
#include "app.h"
#include "icons.h"
#include "osd.h"
#include "lang.h"
#include "theme.h"
#include "update.h"
#include "band.h"
#include "exitlog.h"
#include "resource.h"

#ifdef LOCKLIGHTS_WINDOW_TEST
#define WND_CLASS     L"LockLightsWindowTestWnd"
#ifdef LOCKLIGHTS_FEEDBACK_TEST
#include "../tests/feedback_fixture.h"
#endif
#define MUTEX_NAME    L"Local\\LockLights.WindowTest"
#define WM_APP_TEST_POPUP (WM_APP + 40)
#define WM_APP_TEST_CRASH (WM_APP + 41)
#else
#define WND_CLASS     L"LockLightsWnd"
#define MUTEX_NAME    L"Local\\LockLights.SingleInstance"
#endif

#define COMBINED_ID   100 /* tray icon id in combined mode (separate: lock index) */
#define APP_ID        101 /* plain app icon while the taskbar band shows the locks */
#define BAND_ID       102 /* not a tray icon: a click on the taskbar band */

#define TIMER_REFRESH 1   /* one-shot: read lock states shortly after an event */
#define TIMER_RETRY   2   /* retry adding tray icons if Explorer is not ready  */
#define TIMER_POLL    3   /* fallback only: Raw Input could not be registered  */
#define TIMER_UPDATE  4   /* is a weekly update check due? (only if enabled)   */

#define TIMER_SPEAK   5   /* coalesce rapid changes into one spoken update */
#define TIMER_SPEECH_END 6 /* active only until Windows finishes speaking */
#define TIMER_CLICK   7   /* a single click waits this out: was it a double? */
#define REFRESH_DELAY_MS   30
#define RETRY_MAX          30
#define POLL_MS            1000
#define UPDATE_FIRST_MS    (2 * 60 * 1000)        /* not right at logon */
#define UPDATE_EVERY_MS    (6 * 60 * 60 * 1000)   /* look again every 6 h */

HINSTANCE g_hInst;
Settings  g_settings;

static HWND     g_hwnd;
static UINT     g_msgTaskbarCreated;
static HICON    g_icons[LOCK_COUNT][2]; /* separate mode: [lock][0 off, 1 on] */
static HICON    g_combined;             /* combined mode                       */
static int      g_iconSize;
static COLORREF g_tbColor;              /* taskbar colour the icons suit       */
static BOOL     g_hc;                   /* high contrast when icons were built */
static BOOL     g_state[LOCK_COUNT];
static UINT     g_speechPending;
static BOOL     g_added[LOCK_COUNT];
static BOOL     g_hidden[LOCK_COUNT];
static BOOL     g_combinedAdded, g_combinedHidden;
static BOOL     g_appAdded, g_appHidden;
static BOOL     g_bandShown;            /* the taskbar band is on screen       */
static BOOL     g_bandWaiting, g_trayWaiting, g_retryPending, g_exiting;
static HICON    g_appIcon;
static int      g_cellLock[LOCK_COUNT]; /* combined: lock shown in each cell   */
static int      g_cellCount, g_cols, g_rows;
static int      g_retries;
static HWINEVENTHOOK g_fgHook;
static BOOL     g_balloonIsUpdate;      /* clicking the balloon installs */
static UINT     g_msgToggle;            /* add-on asks: toggle lock wParam */
static UINT     g_msgExit;              /* LockLights --exit asks us to close */

/* ---- strings ----------------------------------------------------------- */

static struct { UINT id; wchar_t *s; } g_strings[256];
static int g_stringCount;
/* Past the cache's end, strings are still looked up (text must never
 * vanish), each into the oldest of a few reused slots: callers copy a
 * string straight away, and never hold more than a couple at once. */
static wchar_t *g_overflow[16];
static int g_overflowNext;

/* Find string `id` in one language's string table. String tables are
 * stored in blocks of 16 length-prefixed (not NUL-terminated) strings. */
static const wchar_t *FindString(UINT id, LANGID lang, int *len)
{
    HRSRC r = FindResourceExW(g_hInst, (LPCWSTR)RT_STRING, MAKEINTRESOURCEW(id / 16 + 1), lang);
    if (!r) return NULL;
    const WCHAR *p = (const WCHAR *)LockResource(LoadResource(g_hInst, r));
    if (!p) return NULL;
    for (UINT i = 0; i < (id & 15); i++) p += 1 + *p;
    *len = *p;
    return *len ? p + 1 : NULL;
}

const wchar_t *App_Str(UINT id)
{
    for (int i = 0; i < g_stringCount; i++)
        if (g_strings[i].id == id) return g_strings[i].s;

    /* The chosen language, else English. */
    int len = 0;
    const wchar_t *res = FindString(id, Lang_Current(), &len);
    if (!res) res = FindString(id, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), &len);
    if (!res) len = 0;

    wchar_t *s = HeapAlloc(GetProcessHeap(), 0, ((size_t)len + 1) * sizeof(wchar_t));
    if (!s) return L"";
    if (len > 0) memcpy(s, res, (size_t)len * sizeof(wchar_t));
    s[len] = 0;
    if (g_stringCount == (int)ARRAYSIZE(g_strings)) {
        wchar_t **slot = &g_overflow[g_overflowNext];
        g_overflowNext = (g_overflowNext + 1) % (int)ARRAYSIZE(g_overflow);
        if (*slot) HeapFree(GetProcessHeap(), 0, *slot);
        return *slot = s;
    }
    g_strings[g_stringCount].id = id;
    g_strings[g_stringCount].s  = s;
    g_stringCount++;
    return s;
}

void App_ClearStrings(void)
{
    /* Callers copy strings straight away (into controls, menus, tips),
     * so nothing still points at these. */
    for (int i = 0; i < g_stringCount; i++)
        HeapFree(GetProcessHeap(), 0, g_strings[i].s);
    g_stringCount = 0;
    for (int i = 0; i < (int)ARRAYSIZE(g_overflow); i++) {
        if (g_overflow[i]) HeapFree(GetProcessHeap(), 0, g_overflow[i]);
        g_overflow[i] = NULL;
    }
    g_overflowNext = 0;
}

/* ---- resource use ------------------------------------------------------ */

void App_Trim(void)
{
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

/* LockLights does a few microseconds of work per key press, so tell Windows
 * it never needs speed: "efficiency mode" (EcoQoS) runs it on efficient
 * cores at low clock speed, and low memory priority lets Windows reclaim
 * its pages first when memory is short. Both are hints; older Windows
 * versions ignore them. */
static void UseFewResources(void)
{
    PROCESS_POWER_THROTTLING_STATE pt;
    ZeroMemory(&pt, sizeof pt);
    pt.Version     = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    pt.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    pt.StateMask   = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pt, sizeof pt);

    MEMORY_PRIORITY_INFORMATION mp = { MEMORY_PRIORITY_LOW };
    SetProcessInformation(GetCurrentProcess(), ProcessMemoryPriority, &mp, sizeof mp);
}

/* ---- taskbar and theme ------------------------------------------------- */

int App_TrayIconSize(void)
{
    /* Use the DPI of the monitor the taskbar is on. */
    HWND tray = FindWindowW(L"Shell_TrayWnd", NULL);
    UINT dpi = tray ? GetDpiForWindow(tray) : 0;
    if (!dpi) dpi = GetDpiForSystem();
    return GetSystemMetricsForDpi(SM_CXSMICON, dpi);
}

static DWORD RegDword(const wchar_t *key, const wchar_t *value, DWORD def)
{
    DWORD v = 0, size = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, key, value, RRF_RT_REG_DWORD, NULL, &v, &size) != ERROR_SUCCESS)
        return def;
    return v;
}

static UINT g_textScale;

UINT App_TextScale(void)
{
#ifdef LOCKLIGHTS_TEST_TEXT_SCALE
    g_textScale = LOCKLIGHTS_TEST_TEXT_SCALE;
    return g_textScale;
#else
    if (!g_textScale) {
        DWORD value = RegDword(L"Software\\Microsoft\\Accessibility", L"TextScaleFactor", 100);
        g_textScale = max(100U, min(value, 225U));
    }
    return g_textScale;
#endif
}


BOOL App_HighContrast(void)
{
    HIGHCONTRASTW hc = { sizeof hc, 0, NULL };
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) &&
           (hc.dwFlags & HCF_HIGHCONTRASTON);
}

COLORREF App_TaskbarColor(void)
{
    if (App_HighContrast()) return GetSysColor(COLOR_WINDOW);
#ifdef LOCKLIGHTS_FORCE_TASKBAR_DARK
    /* Test builds only (never defined by a release build): force the dark (1)
     * or light (0) taskbar without changing Windows, so the README's pop-up
     * screenshots of both themes can be regenerated. */
    return LOCKLIGHTS_FORCE_TASKBAR_DARK ? RGB(0x20, 0x20, 0x20) : RGB(0xEE, 0xEE, 0xEE);
#else
    const wchar_t *pers = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    /* SystemUsesLightTheme is the taskbar/Start theme (AppsUseLightTheme is
     * for apps). Absent means Windows' default: a dark taskbar. */
    BOOL light = RegDword(pers, L"SystemUsesLightTheme", 0) != 0;
    if (!light && RegDword(pers, L"ColorPrevalence", 0)) {
        /* "Show accent colour on Start and taskbar": the taskbar uses the
         * accent palette's menu shade (stored as 0xAABBGGRR). */
        DWORD abgr = RegDword(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                              L"AccentColorMenu", 0);
        if (abgr) return abgr & 0x00FFFFFF;
    }
    return light ? RGB(0xEE, 0xEE, 0xEE) : RGB(0x20, 0x20, 0x20);
#endif
}

BOOL App_TaskbarIsDark(void)
{
    COLORREF c = App_TaskbarColor();
    return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000 < 128;
}

COLORREF App_AccentColor(void)
{
    DWORD abgr = RegDword(L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", 0);
    return abgr ? (abgr & 0x00FFFFFF) : DEFAULT_ON_COLOR;
}

void App_GetLook(const Settings *s, IconLook *lk)
{
    lk->darkTaskbar  = App_TaskbarIsDark();
    lk->highContrast = App_HighContrast();
    if (lk->highContrast) {
        /* Use the theme's own colours: highlight for on, plain text-colour
         * outline for off. */
        lk->onColor   = GetSysColor(COLOR_HIGHLIGHT);
        lk->textColor = GetSysColor(COLOR_HIGHLIGHTTEXT);
        lk->offColor  = GetSysColor(COLOR_WINDOWTEXT);
        lk->onStyle   = STYLE_FLAT;
        lk->offStyle  = OFF_OUTLINE;
    } else {
        lk->onColor   = s->onColor;
        lk->offColor  = s->offColor;
        lk->textColor = s->textColor;
        lk->onStyle   = s->style;
        lk->offStyle  = s->offStyle;
    }
}

void App_GetLockLook(const Settings *s, int i, IconLook *lk)
{
    App_GetLook(s, lk);
    /* High contrast keeps the theme's own colours for every lock. */
    if (!lk->highContrast) lk->onColor = Settings_LockColor(s, i);
}

COLORREF App_LabelColor(const Settings *s, int i, BOOL on, COLORREF bg)
{
    if (App_HighContrast()) return GetSysColor(on ? COLOR_HIGHLIGHT : COLOR_GRAYTEXT);
    /* 3:1 is the minimum for large or bold text; only lift the colour as
     * far as that, so it stays the colour the user chose. */
    return on ? Icon_LegibleColor(Settings_LockColor(s, i), bg, 3.0f) : Icon_DimColor(bg);
}

COLORREF App_DotColor(const Settings *s, int i, BOOL on, COLORREF bg)
{
    if (App_HighContrast()) return GetSysColor(on ? COLOR_HIGHLIGHT : COLOR_GRAYTEXT);
    /* Lifted like the label (3:1 for a state graphic), or a lit dot in the
     * accent colour on an accent taskbar would vanish beside the grey
     * "off" ring and read as the dimmer of the two. */
    return on ? Icon_LegibleColor(Settings_LockColor(s, i), bg, 3.0f) : Icon_DimColor(bg);
}

/* ---- icons ------------------------------------------------------------- */

/* `why` goes in LockLights.log, so an unexpected close can be traced. */
static void App_Exit(const char *why)
{
    ExitLog_Exit(why);
    g_exiting = TRUE;
    if (!STORE_EDITION) Band_Destroy();
    Dialog_Close();
    Osd_Close();
    if (!STORE_EDITION) RemovePropW(g_hwnd, L"LockLights.Lang"); /* set in NotifyAddon */
    DestroyWindow(g_hwnd);
}

static BOOL Visible(int i)
{
    return g_settings.lock[i].show && !(g_settings.lock[i].hideOff && !g_state[i]);
}

static void DestroyIcons(void)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        for (int s = 0; s < 2; s++)
            if (g_icons[i][s]) { DestroyIcon(g_icons[i][s]); g_icons[i][s] = NULL; }
    if (g_combined) { DestroyIcon(g_combined); g_combined = NULL; }
    if (g_appIcon)  { DestroyIcon(g_appIcon); g_appIcon = NULL; }
}

static void BuildIcons(void)
{
    DestroyIcons();
    g_iconSize = App_TrayIconSize();
    g_tbColor  = App_TaskbarColor();
    g_hc       = App_HighContrast();
    if (g_settings.combine) return; /* built per update: cells come and go */

    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_settings.lock[i].show) continue;
        IconLook lk;
        App_GetLockLook(&g_settings, i, &lk);
        Icon_CreatePair(&lk, g_settings.lock[i].on, g_settings.lock[i].off,
                        g_iconSize, &g_icons[i][1], &g_icons[i][0]);
    }
}

static void BuildCombined(void)
{
    if (g_combined) { DestroyIcon(g_combined); g_combined = NULL; }
    const wchar_t *onL[LOCK_COUNT], *offL[LOCK_COUNT];
    COLORREF col[LOCK_COUNT];
    BOOL st[LOCK_COUNT];
    int n = 0;
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!Visible(i)) continue;
        g_cellLock[n] = i;
        onL[n]  = g_settings.lock[i].on;
        offL[n] = g_settings.lock[i].off;
        col[n]  = Settings_LockColor(&g_settings, i);
        st[n]   = g_state[i];
        n++;
    }
    g_cellCount = n;
    if (!n) return;
    Icon_CombinedGrid(n, &g_cols, &g_rows);
    IconLook lk;
    App_GetLook(&g_settings, &lk);
    g_combined = Icon_CreateCombined(&lk, n, onL, offL, lk.highContrast ? NULL : col,
                                     st, g_iconSize);
}

/* ---- tray -------------------------------------------------------------- */

static void InitNid(NOTIFYICONDATAW *nid, UINT id)
{
    ZeroMemory(nid, sizeof *nid);
    nid->cbSize = sizeof *nid;
    nid->hWnd   = g_hwnd;
    nid->uID    = id;
}

static void FillNid(NOTIFYICONDATAW *nid, UINT id)
{
    InitNid(nid, id);
    nid->uFlags           = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP | NIF_STATE;
    nid->uCallbackMessage = WM_APP_TRAY;
    nid->dwStateMask      = NIS_HIDDEN;

    if (id == COMBINED_ID || id == APP_ID) {
        if (id == APP_ID) {
            if (!g_appIcon)
                g_appIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                              g_iconSize, g_iconSize, 0);
            nid->hIcon   = g_appIcon;
            nid->dwState = 0;
        } else {
            nid->hIcon   = g_combined ? g_combined : LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP));
            nid->dwState = g_cellCount ? 0 : NIS_HIDDEN;
        }
        /* One line per indicator. */
        for (int i = 0; i < LOCK_COUNT; i++) {
            if (!g_settings.lock[i].show) continue;
            wchar_t line[64];
            Lang_LockState(line, ARRAYSIZE(line), IDS_TIP_FMT, Locks_Name(i), g_state[i]);
            Lang_Embed(line, ARRAYSIZE(line));
            if (nid->szTip[0]) StringCchCatW(nid->szTip, ARRAYSIZE(nid->szTip), L"\n");
            StringCchCatW(nid->szTip, ARRAYSIZE(nid->szTip), line);
        }
    } else {
        int i = (int)id;
        nid->hIcon   = g_icons[i][g_state[i] ? 1 : 0];
        nid->dwState = Visible(i) ? 0 : NIS_HIDDEN;
        Lang_LockState(nid->szTip, ARRAYSIZE(nid->szTip), IDS_TIP_FMT, Locks_Name(i), g_state[i]);
        Lang_Embed(nid->szTip, ARRAYSIZE(nid->szTip));
    }
}

static void TrayRemoveAll(void)
{
    NOTIFYICONDATAW nid;
    for (int i = 0; i < LOCK_COUNT; i++) {
        InitNid(&nid, (UINT)i);
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_added[i] = FALSE;
    }
    InitNid(&nid, COMBINED_ID);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_combinedAdded = FALSE;
    InitNid(&nid, APP_ID);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_appAdded = FALSE;
}

static BOOL TrayAdd(UINT id)
{
    NOTIFYICONDATAW nid;
    FillNid(&nid, id);
    if (!Shell_NotifyIconW(NIM_ADD, &nid)) return FALSE;
    /* Milliseconds from process creation to Explorer accepting our first icon.
     * Offset by one so a missing window property means "not registered". */
    static BOOL recorded;
    if (!recorded) {
        FILETIME start, exitTime, kernel, user, now;
        if (GetProcessTimes(GetCurrentProcess(), &start, &exitTime, &kernel, &user)) {
            GetSystemTimePreciseAsFileTime(&now);
            ULARGE_INTEGER a = { .LowPart = start.dwLowDateTime, .HighPart = start.dwHighDateTime };
            ULARGE_INTEGER b = { .LowPart = now.dwLowDateTime, .HighPart = now.dwHighDateTime };
            if (b.QuadPart >= a.QuadPart)
                recorded = SetPropW(g_hwnd, L"LockLights.FirstTrayMsPlusOne",
                                    (HANDLE)(UINT_PTR)(1 + (b.QuadPart - a.QuadPart) / 10000));
        }
    }
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
    return TRUE;
}

static void ScheduleRecovery(void)
{
    if (!g_trayWaiting && !g_bandWaiting) {
        if (g_retryPending) KillTimer(g_hwnd, TIMER_RETRY);
        g_retryPending = FALSE;
        g_retries = 0;
        return;
    }
    if (g_retryPending || g_retries >= RETRY_MAX) return;
    /* Try quickly at logon, then back off if Explorer is still starting. */
    static const UINT delays[] = { 150, 300, 600, 1000, 2000 };
    UINT delay = delays[min(g_retries, (int)ARRAYSIZE(delays) - 1)];
    if (SetTimer(g_hwnd, TIMER_RETRY, delay, NULL)) {
        g_retryPending = TRUE;
        g_retries++;
    }
}

static BOOL TrayModify(UINT id)
{
    NOTIFYICONDATAW nid;
    FillNid(&nid, id);
    nid.uFlags &= ~(UINT)NIF_MESSAGE;
    return Shell_NotifyIconW(NIM_MODIFY, &nid);
}

/* Keep registrations when changing display mode. Explorer controls which
 * icons the user promotes from overflow, so avoid delete/add churn. */
static BOOL TrayShowIcon(UINT id, BOOL *added, BOOL *hidden)
{
    /* A failed modify also detects a new Explorer after TaskbarCreated. */
    *added = (*added && TrayModify(id)) || TrayAdd(id);
    *hidden = FALSE;
    return *added;
}

static void TrayHideIcon(UINT id, BOOL *added, BOOL *hidden)
{
    if (!*added || *hidden) return;
    NOTIFYICONDATAW nid;
    InitNid(&nid, id);
    nid.uFlags = NIF_STATE;
    nid.dwStateMask = nid.dwState = NIS_HIDDEN;
    *added = Shell_NotifyIconW(NIM_MODIFY, &nid);
    *hidden = *added;
}

static void TrayUpdateAll(void)
{
    BOOL combined = !g_bandShown && g_settings.combine;
    if (combined) BuildCombined();
    BOOL separate = !g_bandShown && !combined;
    BOOL ready = TRUE;
    if (g_bandShown) ready = TrayShowIcon(APP_ID, &g_appAdded, &g_appHidden);
    if (combined) ready = TrayShowIcon(COMBINED_ID, &g_combinedAdded, &g_combinedHidden);
    if (separate) {
        for (int i = 0; i < LOCK_COUNT; i++)
            if (g_settings.lock[i].show)
                ready &= TrayShowIcon((UINT)i, &g_added[i], &g_hidden[i]);
    }
    /* Keep the previous surface usable if Explorer refuses its replacement. */
    if (ready) {
        if (!g_bandShown) TrayHideIcon(APP_ID, &g_appAdded, &g_appHidden);
        if (!combined) TrayHideIcon(COMBINED_ID, &g_combinedAdded, &g_combinedHidden);
        for (int i = 0; i < LOCK_COUNT; i++)
            if (!separate || !g_settings.lock[i].show)
                TrayHideIcon((UINT)i, &g_added[i], &g_hidden[i]);
    }
    BOOL wasWaiting = g_trayWaiting;
    g_trayWaiting = !ready;
    if (wasWaiting != g_trayWaiting) Dialog_UpdateStatus();
    ScheduleRecovery();
}

/* Show a Windows notification from one of our tray icons. */
static void ShowBalloon(const wchar_t *text, BOOL isUpdateOffer)
{
    UINT id = (UINT)-1;
    if (g_appAdded && !g_appHidden) {
        id = APP_ID;
    } else if (g_settings.combine) {
        if (g_combinedAdded && !g_combinedHidden) id = COMBINED_ID;
    } else {
        for (int i = 0; i < LOCK_COUNT && id == (UINT)-1; i++)
            if (g_added[i] && !g_hidden[i] && Visible(i)) id = (UINT)i;
        for (int i = 0; i < LOCK_COUNT && id == (UINT)-1; i++)
            if (g_added[i] && !g_hidden[i]) id = (UINT)i;
    }
    if (id == (UINT)-1) return;

    NOTIFYICONDATAW nid;
    InitNid(&nid, id);
    nid.uFlags      = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    StringCchCopyW(nid.szInfoTitle, ARRAYSIZE(nid.szInfoTitle), App_Str(IDS_UPDATE_TITLE));
    StringCchCopyW(nid.szInfo, ARRAYSIZE(nid.szInfo), text);
    Lang_Embed(nid.szInfo, ARRAYSIZE(nid.szInfo));
    Lang_Embed(nid.szInfoTitle, ARRAYSIZE(nid.szInfoTitle));
    g_balloonIsUpdate = isUpdateOffer;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

/* Start or stop the (at most weekly) automatic update checks. */
static void ScheduleUpdates(void)
{
    if (g_settings.updateCheck) SetTimer(g_hwnd, TIMER_UPDATE, UPDATE_FIRST_MS, NULL);
    else                        KillTimer(g_hwnd, TIMER_UPDATE);
}

/* Act on an offered update: install it, or open the release page for a
 * portable copy. */
static void TakeUpdate(void)
{
    if (!Update_Latest()[0]) return;
    if (Update_IsInstalledCopy()) {
        wchar_t text[128];
        StringCchPrintfW(text, ARRAYSIZE(text), App_Str(IDS_UPDATE_DOWNLOADING), Update_Latest());
        ShowBalloon(text, FALSE);
        Update_Download(g_hwnd);
    } else {
        Update_OpenReleasePage();
    }
}

static void UpdateResult(int code, BOOL manual)
{
    wchar_t text[256];
    switch (code) {
    case UPD_AVAILABLE:
        StringCchPrintfW(text, ARRAYSIZE(text),
                         App_Str(Update_IsInstalledCopy() ? IDS_UPDATE_AVAILABLE : IDS_UPDATE_AVAILABLE_PORTABLE),
                         Update_Latest());
        ShowBalloon(text, TRUE);
        break;
    case UPD_LATEST:
        if (manual) {
            StringCchPrintfW(text, ARRAYSIZE(text), App_Str(IDS_UPDATE_LATEST), L"" APP_VERSION);
            ShowBalloon(text, FALSE);
        }
        break;
    case UPD_FAILED:
        if (manual) ShowBalloon(App_Str(IDS_UPDATE_FAILED), FALSE);
        break;
    case UPD_READY:
        /* The installer replaces the exe and starts LockLights again. */
        if (Update_RunInstaller()) App_Exit("Closed to install an update");
        else ShowBalloon(App_Str(IDS_UPDATE_DOWNLOAD_FAILED), FALSE);
        break;
    case UPD_DOWNLOAD_FAILED:
        ShowBalloon(App_Str(IDS_UPDATE_DOWNLOAD_FAILED), FALSE);
        break;
    }
}

/* Which lock a click on the combined icon was aimed at, or -1. */
static int CombinedHit(int x, int y)
{
    if (g_cellCount == 1) return g_cellLock[0];
    NOTIFYICONIDENTIFIER nii;
    ZeroMemory(&nii, sizeof nii);
    nii.cbSize = sizeof nii;
    nii.hWnd   = g_hwnd;
    nii.uID    = COMBINED_ID;
    RECT r;
    if (g_cellCount < 1 || FAILED(Shell_NotifyIconGetRect(&nii, &r))) return -1;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return -1;
    int col = (x - r.left) * g_cols / w, row = (y - r.top) * g_rows / h;
    if (col < 0 || col >= g_cols || row < 0 || row >= g_rows) return -1;
    int cell = row * g_cols + col;
    return cell < g_cellCount ? g_cellLock[cell] : -1;
}

/* ---- state ------------------------------------------------------------- */

static void ScheduleRefresh(void);

/* The optional Command Palette Dock add-on creates this event and waits on
 * it; LockLights only opens and sets it when a lock or a setting changes.
 * Without the add-on the event doesn't exist and this costs nothing. */
#define ADDON_EVENT L"Local\\LockLights.Changed"

#define LANG_PROP L"LockLights.Lang"

static void NotifyAddon(void)
{
    /* The add-on reads LockLights' own translations from this exe, in the
     * language in use here (so "Automatic" resolves the same way). */
    SetPropW(g_hwnd, LANG_PROP, (HANDLE)(ULONG_PTR)Lang_Current());
    HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, ADDON_EVENT);
    if (e) { SetEvent(e); CloseHandle(e); }
}

/* A fight with another program toggles many times a second; a person
 * can't press a key that fast, so this never stops a real correction. */
#define KEEP_LIMIT     10    /* corrections allowed per lock...           */
#define KEEP_WINDOW_MS 2000  /* ...within this long, before pausing       */

/* Put lock i back into the state Settings holds it in. Returns TRUE if a
 * key press was sent. Gives up for a while if something keeps changing it
 * back (another app or a keyboard driver), rather than fighting forever. */
static BOOL Enforce(int i, BOOL state)
{
    static DWORD since[LOCK_COUNT];
    static int   count[LOCK_COUNT];
    int keep = g_settings.lock[i].keep;
    if (keep == KEEP_ANY || !LOCKS[i].canKeep || state == (keep == KEEP_ON))
        return FALSE;
    DWORD now = GetTickCount();
    if (!count[i] || now - since[i] > KEEP_WINDOW_MS) { since[i] = now; count[i] = 0; }
    if (count[i] >= KEEP_LIMIT) return FALSE;
    count[i]++;
    return Locks_Press(i);
}

static BOOL AnyKept(void)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        if (g_settings.lock[i].keep != KEEP_ANY && LOCKS[i].canKeep) return TRUE;
    return FALSE;
}

void App_StatusText(wchar_t *text, size_t count, BOOL compact)
{
    text[0] = 0;
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (compact && !g_settings.lock[i].show) continue;
        wchar_t line[96];
        Lang_LockState(line, ARRAYSIZE(line), compact ? IDS_OSD_FMT : IDS_TIP_FMT,
                       compact ? Locks_ShortName(i) : Locks_Name(i), g_state[i]);
        int keep = g_settings.lock[i].keep;
        if (!compact && keep != KEEP_ANY && g_state[i] != (keep == KEEP_ON)) {
            StringCchCatW(line, ARRAYSIZE(line), L" (");
            StringCchCatW(line, ARRAYSIZE(line), App_Str(keep == KEEP_ON ? IDS_KEEP_WANTS_ON : IDS_KEEP_WANTS_OFF));
            StringCchCatW(line, ARRAYSIZE(line), L")");
        }
        Lang_Embed(line, ARRAYSIZE(line));
        if (*text) StringCchCatW(text, count, compact ? L" \x00b7 " : L"   ");
        StringCchCatW(text, count, line);
    }
}

static void Refresh(BOOL force)
{
    BOOL now[LOCK_COUNT];
    Locks_Read(now);
    BOOL sent = FALSE;
    BOOL any = force;
    BOOL changed[LOCK_COUNT] = { FALSE };
    for (int i = 0; i < LOCK_COUNT; i++) {
        /* Windows confirms a correction only on a subsequent state read. */
        if (Enforce(i, now[i])) sent = TRUE;
        if (now[i] != g_state[i]) {
            g_state[i] = now[i];
            any = TRUE;
            changed[i] = g_settings.lock[i].show;
            if (g_settings.lock[i].speak) g_speechPending |= 1U << i;
        }
    }
    if (sent) ScheduleRefresh();
    if (!any) return;
    if (g_speechPending) SetTimer(g_hwnd, TIMER_SPEAK, 180, NULL);
    Dialog_UpdateStatus();
    TrayUpdateAll();
    if (!STORE_EDITION && g_settings.taskbarBand) Band_Update(g_state);
    if (!STORE_EDITION) NotifyAddon();
    /* One pop-up per changed lock, in table order: the last is the newest. */
    for (int i = 0; i < LOCK_COUNT && g_settings.popup; i++)
        if (changed[i]) Osd_Show(i, g_state[i], &g_settings, FALSE);
}

static void ScheduleRefresh(void)
{
    /* Give Windows a moment to flip the toggle bit before reading it. */
    SetTimer(g_hwnd, TIMER_REFRESH, REFRESH_DELAY_MS, NULL);
}

static void CALLBACK ForegroundChanged(HWINEVENTHOOK hook, DWORD event, HWND hwnd,
                                       LONG idObject, LONG idChild,
                                       DWORD thread, DWORD time)
{
    (void)hook; (void)event; (void)hwnd; (void)idObject;
    (void)idChild; (void)thread; (void)time;
    ScheduleRefresh();
}

SpeechAvailability App_CheckSpeech(void)
{
    return Speech_Check();
}

static void Say(const wchar_t *text)
{
    if (FAILED(Speech_Say(text))) {
        KillTimer(g_hwnd, TIMER_SPEECH_END);
        Dialog_SpeechFailed();
    } else SetTimer(g_hwnd, TIMER_SPEECH_END, 400, NULL);
}

void App_TestVoice(int lock)
{
    wchar_t text[96];
    Lang_LockState(text, ARRAYSIZE(text), IDS_OSD_FMT, Locks_Name(lock), g_state[lock]);
    Say(text);
}

static void SpeakChanges(void)
{
    wchar_t text[512] = L"";
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!(g_speechPending & (1U << i)) || !g_settings.lock[i].speak) continue;
        wchar_t line[96];
        Lang_LockState(line, ARRAYSIZE(line), IDS_OSD_FMT, Locks_Name(i), g_state[i]);
        if (*text) StringCchCatW(text, ARRAYSIZE(text), L". ");
        StringCchCatW(text, ARRAYSIZE(text), line);
    }
    g_speechPending = 0;
    if (*text) Say(text);
}

UINT App_SurfaceStatus(void)
{
    if (g_trayWaiting) return IDS_SHELL_WAIT;
    if (STORE_EDITION) return g_settings.taskButton ? IDS_BUTTON_ACTIVE : IDS_TRAY_ACTIVE;
    if (!g_settings.taskbarBand) return IDS_TRAY_ACTIVE;
    if (!g_bandShown) return IDS_BAND_FALLBACK;
    return g_settings.textLabels ? IDS_BAND_ACTIVE : IDS_BAND_ACTIVE_LIGHTS;
}

/* Create, update or remove the taskbar band to match the settings. */
static void SyncBand(void)
{
    if (STORE_EDITION) return;
    if (g_settings.taskbarBand) {
        g_bandWaiting = !Band_Sync(g_state);
    } else {
        g_bandWaiting = FALSE;
        Band_Destroy();
    }
    ScheduleRecovery();
    Dialog_UpdateStatus();
}

void App_BandShown(BOOL shown)
{
    shown = shown && g_settings.taskbarBand;
    if (g_exiting || shown == g_bandShown) return;
    g_bandShown = shown;
    TrayUpdateAll();
    Dialog_UpdateStatus();
}

/* ---- clicks -------------------------------------------------------------- */

/* On the tray icons and the taskbar band a single click toggles the lock
 * under it (if Settings allows) and a double click opens Settings. The
 * point is that a stray click never brings up a big window: a single click
 * that has nothing to toggle does nothing, since the icons already show the
 * state. So that a double click doesn't also toggle, a single click only
 * acts once the double-click time has passed without a second one. */
#define CLICK_NONE (-2)          /* no single click waiting               */
static int   g_clickLock = CLICK_NONE; /* the lock it toggles, or -1      */
static UINT  g_clickId;          /* tray icon id it was on, or BAND_ID    */

/* A double click on a tray icon comes as two NIN_SELECTs (one per
 * button-up) plus a WM_LBUTTONDBLCLK, in either order; whichever shows the
 * double first handles it, and the other is skipped once. */
enum { SKIP_NONE, SKIP_SELECT, SKIP_DBLCLK };
static int   g_skip;
static DWORD g_skipAt;

/* Whether a click (or the menu) may toggle lock i. A held lock is left
 * alone rather than toggled only for Keep to put it straight back. */
static BOOL CanClickToggle(int i)
{
    return i >= 0 && i < LOCK_COUNT && g_settings.clickToggle &&
           g_settings.lock[i].show && g_settings.lock[i].keep == KEEP_ANY;
}

/* The waiting single click: no second click came, so act on it now. */
static void ClickFire(void)
{
    KillTimer(g_hwnd, TIMER_CLICK);
    int lock = g_clickLock;
    g_clickLock = CLICK_NONE;
    if (CanClickToggle(lock)) {
        Locks_Toggle(lock);
        ScheduleRefresh();
    }
}

static void ClickStart(UINT id, int lock)
{
    if (g_clickLock != CLICK_NONE) ClickFire(); /* quick clicks on two places */
    g_clickLock = lock;
    g_clickId   = id;
    SetTimer(g_hwnd, TIMER_CLICK, GetDoubleClickTime(), NULL);
}

static void ClickDouble(int skip)
{
    KillTimer(g_hwnd, TIMER_CLICK);
    g_clickLock = CLICK_NONE;
    /* Set before Dialog_Show, which may pump the message that's skipped. */
    g_skip   = skip;
    g_skipAt = GetTickCount();
    Dialog_Show();
}

/* TRUE if this event is the other half of a double click already handled.
 * The window allows for the second press being held a little. */
static BOOL Skip(int what)
{
    if (g_skip != what) return FALSE;
    g_skip = SKIP_NONE;
    return GetTickCount() - g_skipAt <= 2 * GetDoubleClickTime();
}

/* NIN_SELECT: a mouse click on tray icon id, anchor (x, y). */
static void TraySelect(UINT id, int x, int y)
{
    if (Skip(SKIP_SELECT)) return;
    if (g_clickLock != CLICK_NONE && g_clickId == id) {
        ClickDouble(SKIP_DBLCLK);   /* second click before the shell's DBLCLK */
        return;
    }
    int lock = id == APP_ID      ? -1 /* the plain icon has no lock */
             : id == COMBINED_ID ? CombinedHit(x, y)
             : (int)id;
    ClickStart(id, lock);
}

static void TrayDoubleClick(void)
{
    if (!Skip(SKIP_DBLCLK)) ClickDouble(SKIP_SELECT);
}

void App_IndicatorClick(int lock)
{
    ClickStart(BAND_ID, lock);
}

void App_IndicatorDoubleClick(void)
{
    ClickDouble(SKIP_NONE);   /* the band itself drops the button-up after it */
}

static void Rebuild(void)
{
    Locks_Read(g_state);
    /* Establish a baseline silently on startup and settings changes. */
    Dialog_UpdateStatus();
    BuildIcons();
    g_retries = 0;
    TrayUpdateAll();
    SyncBand();
    if (!STORE_EDITION) NotifyAddon(); /* started, or Explorer restarted */
    if (AnyKept()) ScheduleRefresh(); /* put held locks right */
}

int App_Apply(const Settings *s, BOOL autostart)
{
    if (!Settings_Save(s)) return APPLY_SAVE_FAILED;
    if (lstrcmpiW(s->lang, g_settings.lang) != 0) Lang_Set(s->lang);
    g_settings = *s;
    KillTimer(g_hwnd, TIMER_SPEAK);
    KillTimer(g_hwnd, TIMER_SPEECH_END);
    g_speechPending = 0;
    Speech_Close();
    BOOL startupOk = autostart == Autostart_IsEnabled() || Autostart_Set(autostart);
    Rebuild();
    if (!STORE_EDITION) ScheduleUpdates();
    return startupOk ? APPLY_OK : APPLY_STARTUP_FAILED;
}

/* ---- UI ---------------------------------------------------------------- */

/* comctl32 v6 (selected by our manifest) is loaded only when needed. */
static FARPROC ComctlProc(const char *name)
{
    static HMODULE mod;
    if (!mod) mod = LoadLibraryW(L"comctl32.dll");
    return mod ? GetProcAddress(mod, name) : NULL;
}

void App_InitLinkControl(void)
{
    typedef BOOL (WINAPI *InitFn)(const INITCOMMONCONTROLSEX *);
    InitFn init = (InitFn)(void (*)(void))ComctlProc("InitCommonControlsEx");
    if (init) {
        INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_LINK_CLASS };
        init(&ic);
    }
}

static void Command(UINT cmd)
{
    if (cmd >= IDM_LOCK_BASE && cmd < IDM_LOCK_BASE + LOCK_COUNT) {
        int i = (int)(cmd - IDM_LOCK_BASE);
        if (CanClickToggle(i)) {
            Locks_Toggle(i);
            ScheduleRefresh();
        } else Dialog_Show();
        return;
    }
    switch (cmd) {
    case IDM_SETTINGS:       Dialog_Show(); break;
    case IDM_ABOUT:          App_ShowAbout(NULL); break;
    case IDM_UPDATE_CHECK:   if (!STORE_EDITION) Update_Check(g_hwnd, TRUE); break;
    case IDM_UPDATE_INSTALL: if (!STORE_EDITION) TakeUpdate(); break;
    case IDM_EXIT:           App_Exit("Closed from the Exit menu"); break;
    }
}

static void ShowMenu(int x, int y);

void App_IndicatorMenu(int x, int y) { ShowMenu(x, y); }

static void ShowMenu(int x, int y)
{
    /* A single click still waiting out the double-click time would toggle
     * inside the menu's modal loop, leaving its items stale and its Toggle
     * item undoing the click. A right click that soon is a different
     * gesture, like a double click, so the waiting click is dropped; the
     * key press it would send can't be read back reliably in time to build
     * the menu from. */
    KillTimer(g_hwnd, TIMER_CLICK);
    g_clickLock = CLICK_NONE;
    HMENU m = CreatePopupMenu();
    if (!m) return;
    if (!STORE_EDITION && Update_Latest()[0]) {
        wchar_t item[64];
        StringCchPrintfW(item, ARRAYSIZE(item), App_Str(IDS_MENU_UPDATE_INSTALL), Update_Latest());
        AppendMenuW(m, MF_STRING, IDM_UPDATE_INSTALL, item);
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    }
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_settings.lock[i].show) continue;
        wchar_t state[128], item[192];
        Lang_LockState(state, ARRAYSIZE(state), IDS_TIP_FMT, Locks_Name(i), g_state[i]);
        BOOL canToggle = CanClickToggle(i);
        if (canToggle)
            StringCchPrintfW(item, ARRAYSIZE(item), L"%s (%s)", state, App_Str(IDS_DOCK_TOGGLE));
        AppendMenuW(m, MF_STRING,
                    IDM_LOCK_BASE + (UINT)i, canToggle ? item : state);
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_SETTINGS,     App_Str(IDS_MENU_SETTINGS));
    if (!STORE_EDITION) AppendMenuW(m, MF_STRING, IDM_UPDATE_CHECK, App_Str(IDS_MENU_UPDATE_CHECK));
    AppendMenuW(m, MF_STRING, IDM_ABOUT,        App_Str(IDS_MENU_ABOUT));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_EXIT,         App_Str(IDS_MENU_EXIT));
    SetMenuDefaultItem(m, IDM_SETTINGS, FALSE);

    /* Required so the menu closes when the user clicks elsewhere. */
    SetForegroundWindow(g_hwnd);
    UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY |
                                      Lang_MenuFlags(TPM_LEFTALIGN), x, y, g_hwnd, NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    Command(cmd);
}

/* ---- window ------------------------------------------------------------ */

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INPUT: {
        RAWINPUT ri;
        UINT size = sizeof ri;
        if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &ri, &size,
                            sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
            ri.header.dwType == RIM_TYPEKEYBOARD &&
            !(ri.data.keyboard.Flags & RI_KEY_BREAK) &&
            Locks_IsTracked(ri.data.keyboard.VKey))
            ScheduleRefresh();
        break; /* DefWindowProc must still see WM_INPUT */
    }

    case WM_TIMER:
        if (wp == TIMER_REFRESH) {
            KillTimer(hwnd, TIMER_REFRESH);
            Refresh(FALSE);
        } else if (wp == TIMER_RETRY) {
            if (!g_retryPending) return 0;
            KillTimer(hwnd, TIMER_RETRY);
            g_retryPending = FALSE;
            if (g_trayWaiting) TrayUpdateAll();
            if (g_bandWaiting) SyncBand();
        } else if (wp == TIMER_SPEAK) {
            KillTimer(hwnd, TIMER_SPEAK);
            SpeakChanges();
        } else if (wp == TIMER_SPEECH_END) {
            HRESULT hr = Speech_Finish();
            if (hr != S_FALSE) KillTimer(hwnd, TIMER_SPEECH_END);
            if (FAILED(hr)) Dialog_SpeechFailed();
        } else if (wp == TIMER_CLICK) {
            ClickFire();
        } else if (wp == TIMER_POLL) {
            Refresh(FALSE);
        } else if (!STORE_EDITION && wp == TIMER_UPDATE) {
            SetTimer(hwnd, TIMER_UPDATE, UPDATE_EVERY_MS, NULL);
            if (Update_Due()) Update_Check(hwnd, FALSE);
        }
        return 0;

    case WM_APP_UPDATE:
        if (!STORE_EDITION) {
            UpdateResult((int)wp, (BOOL)lp);
            App_Trim(); /* the network code is done for now */
        }
        return 0;

    case WM_APP_TRAY: {
        /* NOTIFYICON_VERSION_4: event in LOWORD(lp), icon id in HIWORD(lp),
         * anchor point in wp. */
        UINT id = HIWORD(lp);
        switch (LOWORD(lp)) {
        case WM_CONTEXTMENU:
            ShowMenu(GET_X_LPARAM(wp), GET_Y_LPARAM(wp));
            break;
        case NIN_SELECT:        /* mouse: each click's button-up */
            TraySelect(id, GET_X_LPARAM(wp), GET_Y_LPARAM(wp));
            break;
        case WM_LBUTTONDBLCLK:
            TrayDoubleClick();
            break;
        case NIN_KEYSELECT:
            /* Enter or Space on a focused icon is deliberate, so it acts at
             * once, and opens Settings when there's nothing to toggle. */
            if (id == APP_ID) {
                Dialog_Show(); /* the plain icon is only for Settings */
            } else if (id == COMBINED_ID && g_settings.clickToggle) {
                ShowMenu(GET_X_LPARAM(wp), GET_Y_LPARAM(wp)); /* which lock? */
            } else if (CanClickToggle((int)id)) {
                Locks_Toggle((int)id);
                ScheduleRefresh();
            } else {
                Dialog_Show();
            }
            break;
        case NIN_BALLOONUSERCLICK:
            if (!STORE_EDITION && g_balloonIsUpdate) TakeUpdate();
            g_balloonIsUpdate = FALSE;
            break;
        case NIN_BALLOONTIMEOUT:
            g_balloonIsUpdate = FALSE;
            break;
        }
        return 0;
    }

    case WM_COMMAND:
        Command(LOWORD(wp));
        return 0;

    case WM_APP_SHOWSETTINGS:
        Dialog_Show();
        return 0;

#ifdef LOCKLIGHTS_WINDOW_TEST
    /* Tests: show lock wParam's pop-up as a preview. lParam bit 0: on;
     * bits 1-2: animations (0 follow Windows, 1 off, 2 on); bit 3: close
     * every pop-up first. */
    case WM_APP_TEST_POPUP:
        if (lp & 8) Osd_Close();
        Osd_TestAnimations((int)((lp >> 1) & 3) - 1);
        if ((int)wp >= 0 && (int)wp < LOCK_COUNT) Osd_Show((int)wp, (lp & 1) != 0, &g_settings, TRUE);
        return 0;

    /* Tests: log a made-up crash, as the crash handler would. */
    case WM_APP_TEST_CRASH:
        ExitLog_TestCrash();
        return 0;
#endif

    case WM_POWERBROADCAST:
        if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND)
            ScheduleRefresh();
        return TRUE;

    case WM_WTSSESSION_CHANGE:
        ScheduleRefresh();
        return 0;

    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
    case WM_DPICHANGED:
    case WM_SYSCOLORCHANGE:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
        /* Scaling, light/dark theme, accent colour or high contrast may
         * have changed: rebuild only if something the icons use did. */
        if (msg == WM_SETTINGCHANGE) g_textScale = 0;
        if (msg == WM_SETTINGCHANGE || msg == WM_SYSCOLORCHANGE) Theme_UpdateMenus();
        if (App_TrayIconSize() != g_iconSize || App_TaskbarColor() != g_tbColor ||
            App_HighContrast() != g_hc) {
            BuildIcons();
            TrayUpdateAll();
            SyncBand();
            App_Trim();
        } else if ((msg == WM_DISPLAYCHANGE || msg == WM_SETTINGCHANGE) && g_settings.taskbarBand) {
            SyncBand();   /* screens added, removed or rearranged */
        }
        break;

    case WM_ENDSESSION:
        /* Restart Manager (e.g. the installer updating us) asks us to go. */
        if (wp && (lp & ENDSESSION_CLOSEAPP))
            App_Exit("Closed by Windows Restart Manager (an installer or update)");
        /* Otherwise Windows ends the process once we return. */
        else if (wp)
            ExitLog_Exit((lp & ENDSESSION_LOGOFF) ? "Windows is signing out" : "Windows is shutting down or restarting");
        return 0;

    case WM_CLOSE:
        /* LockLights' own --exit sends g_msgExit; a bare WM_CLOSE comes from
         * another program (or an older LockLights). */
        App_Exit("Closed by a close message from another program");
        return 0;

    case WM_DESTROY:
        Speech_Close();
        RemovePropW(hwnd, L"LockLights.FirstTrayMsPlusOne");
        TrayRemoveAll();
        if (!STORE_EDITION) NotifyAddon(); /* the add-on re-checks shortly and finds us gone */
        PostQuitMessage(0);
        return 0;

    default:
        if (!STORE_EDITION && msg == g_msgToggle && g_msgToggle) {
            /* From the Dock add-on. Like a click, it leaves alone a lock
             * that Keep holds (toggling would only flicker until Keep
             * put it back); the Dock has no click-to-toggle setting of
             * its own, so that one isn't checked. */
            if (wp < LOCK_COUNT && g_settings.lock[wp].keep == KEEP_ANY) {
                Locks_Toggle((int)wp);
                ScheduleRefresh();
            }
            return 0;
        }
        if (msg == g_msgExit && g_msgExit) {
            App_Exit("Closed by LockLights --exit (e.g. the uninstaller)");
            return 0;
        }
        if (msg == g_msgTaskbarCreated && g_msgTaskbarCreated) {
            /* Explorer may have restarted or changed DPI. Try modify first
             * so surviving registrations keep their tray placement. */
            ExitLog_Note("Taskbar re-created (Explorer restarted or changed); icons added again");
            Rebuild();
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static BOOL HasArg(const wchar_t *cmdLine, const wchar_t *name)
{
    wchar_t buf[256];
    StringCchCopyW(buf, ARRAYSIZE(buf), cmdLine ? cmdLine : L"");
    CharLowerW(buf);
    wchar_t dash[32], slash[32];
    StringCchPrintfW(dash,  ARRAYSIZE(dash),  L"--%s", name);
    StringCchPrintfW(slash, ARRAYSIZE(slash), L"/%s",  name);
    return wcsstr(buf, dash) || wcsstr(buf, slash);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmdLine, int show)
{
    (void)hPrev; (void)show;
    g_hInst = hInst;
    BOOL wantExit     = HasArg(cmdLine, L"exit");
    BOOL wantSettings = HasArg(cmdLine, L"settings");
    /* --startup: start quietly; if a copy is already running, do nothing
     * (used by the installer after a silent update). */
    BOOL quietStart   = HasArg(cmdLine, L"startup") || (STORE_EDITION && !wantSettings);

    /* Single instance: a second launch asks the first to open Settings
     * (which also rescues users who hid every icon), or to exit. */
    HANDLE mutex = CreateMutexW(NULL, FALSE, MUTEX_NAME);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = NULL;
        if (wantExit || !quietStart) {
            /* A sign-in launch may own the mutex before it has a window. */
            for (int k = 0; k < 40 && !other; k++) {
                other = FindWindowW(WND_CLASS, NULL);
                if (!other) Sleep(50);
            }
        }
        if (other) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            if (wantExit) {
                /* Wait so an installer can replace the exe straight after.
                 * Our own message first, so the log can tell it from other
                 * programs' WM_CLOSE; WM_CLOSE too for copies older than
                 * 1.8.1 (a closed copy's window is gone and drops it). */
                HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
                PostMessageW(other, RegisterWindowMessageW(L"LockLights.Exit"), 0, 0);
                PostMessageW(other, WM_CLOSE, 0, 0);
                if (proc) {
                    WaitForSingleObject(proc, 5000);
                    CloseHandle(proc);
                }
            } else if (!quietStart) {
                AllowSetForegroundWindow(pid);
                PostMessageW(other, WM_APP_SHOWSETTINGS, 0, 0);
            }
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }
    if (wantExit) {
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize        = sizeof wc;
    wc.style         = CS_DBLCLKS; /* asks the shell for tray WM_LBUTTONDBLCLK too */
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = WND_CLASS;
    wc.hIcon         = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP));
    if (!RegisterClassExW(&wc)) return 1;

    g_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, WND_CLASS, APP_NAME, WS_POPUP,
                             0, 0, 0, 0, NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 1;

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (!STORE_EDITION) g_msgToggle = RegisterWindowMessageW(L"LockLights.Toggle");
    g_msgExit = RegisterWindowMessageW(L"LockLights.Exit");
    /* Let the broadcast through even if we are ever run elevated. */
    ChangeWindowMessageFilterEx(g_hwnd, g_msgTaskbarCreated, MSGFLT_ALLOW, NULL);

    /* If an installer closes us to update the exe, start us again after. */
    if (!STORE_EDITION)
        RegisterApplicationRestart(L"--startup", RESTART_NO_CRASH | RESTART_NO_HANG | RESTART_NO_REBOOT);

    if (wantSettings)                     ExitLog_Init("(to open Settings)");
    else if (HasArg(cmdLine, L"startup")) ExitLog_Init("(--startup: at sign-in or after an update)");
    else                                  ExitLog_Init("");
    Settings_Load(&g_settings);
    Lang_Set(g_settings.lang);

    RAWINPUTDEVICE rid = { 0x01, 0x06, RIDEV_INPUTSINK, g_hwnd }; /* keyboards */
    if (!RegisterRawInputDevices(&rid, 1, sizeof rid))
        SetTimer(g_hwnd, TIMER_POLL, POLL_MS, NULL);

    Rebuild(); /* Get the first indicators in place before optional startup work. */
    UseFewResources();
    g_fgHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                               NULL, ForegroundChanged, 0, 0,
                               WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    WTSRegisterSessionNotification(g_hwnd, NOTIFY_FOR_THIS_SESSION);

#ifndef LOCKLIGHTS_WINDOW_TEST
    if (!STORE_EDITION) Autostart_Repair();
#endif
    Theme_UpdateMenus();
    if (!STORE_EDITION) ScheduleUpdates();
    if (wantSettings) PostMessageW(g_hwnd, WM_APP_SHOWSETTINGS, 0, 0);

    else if (STORE_EDITION && g_settings.taskButton) Dialog_StartMinimized();

    /* Start-up work is done; hand unused pages back to Windows. */
    App_Trim();

    MSG msg;
    ZeroMemory(&msg, sizeof msg);
    for (;;) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got == -1) {
            char text[80];
            StringCchPrintfA(text, ARRAYSIZE(text), "Message loop failed (Windows error %lu)", GetLastError());
            ExitLog_Exit(text);
            break;
        }
        if (!got) break;
        if (Dialog_HandleMessage(&msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ExitLog_Ended((int)msg.wParam);

    WTSUnRegisterSessionNotification(g_hwnd);
    if (g_fgHook) UnhookWinEvent(g_fgHook);
    DestroyIcons();
    if (mutex) CloseHandle(mutex);
    return (int)msg.wParam;
}
