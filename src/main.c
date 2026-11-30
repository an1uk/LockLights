/* LockLights - keyboard lock indicators for the Windows notification area.
 *
 * Design notes:
 *  - Fully event driven: the thread sleeps in GetMessage until something
 *    happens, so idle CPU use is zero. Nothing polls.
 *  - Key presses arrive through Raw Input (RIDEV_INPUTSINK). Unlike a
 *    low-level keyboard hook this is not in the system input chain, so it
 *    cannot slow down typing.
 *  - Toggles we may not see (an elevated window had focus, sleep, remote
 *    sessions) are caught by re-reading the state when the foreground
 *    window changes, on resume and on session unlock.
 *  - The window is a hidden *top-level* window rather than a message-only
 *    one, because only top-level windows receive the "TaskbarCreated"
 *    broadcast sent when Explorer restarts. */

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <wtsapi32.h>
#include <strsafe.h>
#include "app.h"
#include "icons.h"
#include "resource.h"

#define WND_CLASS     L"LockLightsWnd"
#define MUTEX_NAME    L"Local\\LockLights.SingleInstance"

#define TIMER_REFRESH 1  /* one-shot: read lock states shortly after an event */
#define TIMER_RETRY   2  /* retry adding tray icons if Explorer is not ready  */

#define REFRESH_DELAY_MS 30
#define RETRY_DELAY_MS   2000
#define RETRY_MAX        30

HINSTANCE g_hInst;
Settings  g_settings;

static HWND  g_hwnd;
static UINT  g_msgTaskbarCreated;
static HICON g_icons[LOCK_COUNT][2]; /* [lock][0 = off, 1 = on] */
static int   g_iconSize;
static BOOL  g_state[LOCK_COUNT];
static BOOL  g_added[LOCK_COUNT];
static int   g_retries;
static HWINEVENTHOOK g_fgHook;

/* ---- icons ------------------------------------------------------------- */

int App_TrayIconSize(void)
{
    /* Use the DPI of the monitor the taskbar is on. */
    HWND tray = FindWindowW(L"Shell_TrayWnd", NULL);
    UINT dpi = tray ? GetDpiForWindow(tray) : 0;
    if (!dpi) dpi = GetDpiForSystem();
    return GetSystemMetricsForDpi(SM_CXSMICON, dpi);
}

static void DestroyIcons(void)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        for (int s = 0; s < 2; s++)
            if (g_icons[i][s]) { DestroyIcon(g_icons[i][s]); g_icons[i][s] = NULL; }
}

static void BuildIcons(void)
{
    DestroyIcons();
    g_iconSize = App_TrayIconSize();
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_settings.lock[i].show) continue;
        g_icons[i][0] = Icon_Create(g_settings.lock[i].off, g_settings.offColor,
                                    g_settings.textColor, g_iconSize);
        g_icons[i][1] = Icon_Create(g_settings.lock[i].on, g_settings.onColor,
                                    g_settings.textColor, g_iconSize);
    }
}

/* ---- tray -------------------------------------------------------------- */

static void FillNid(NOTIFYICONDATAW *nid, int i)
{
    ZeroMemory(nid, sizeof *nid);
    nid->cbSize           = sizeof *nid;
    nid->hWnd             = g_hwnd;
    nid->uID              = (UINT)i;
    nid->uFlags           = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP;
    nid->uCallbackMessage = WM_APP_TRAY;
    nid->hIcon            = g_icons[i][g_state[i] ? 1 : 0];
    StringCchPrintfW(nid->szTip, ARRAYSIZE(nid->szTip), L"%s: %s",
                     LOCKS[i].name, g_state[i] ? L"On" : L"Off");
}

/* Deletes unconditionally: after a DPI change Explorer may still hold
 * icons we think are gone, and deleting a missing icon is harmless. */
static void TrayRemoveAll(void)
{
    for (int i = 0; i < LOCK_COUNT; i++) {
        NOTIFYICONDATAW nid;
        ZeroMemory(&nid, sizeof nid);
        nid.cbSize = sizeof nid;
        nid.hWnd   = g_hwnd;
        nid.uID    = (UINT)i;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_added[i] = FALSE;
    }
}

/* Add every enabled icon that is not yet in the tray, in table order so
 * the icons tend to end up next to each other. */
static void TrayAddMissing(void)
{
    BOOL failed = FALSE;
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_settings.lock[i].show || g_added[i]) continue;
        NOTIFYICONDATAW nid;
        FillNid(&nid, i);
        if (Shell_NotifyIconW(NIM_ADD, &nid)) {
            nid.uVersion = NOTIFYICON_VERSION_4;
            Shell_NotifyIconW(NIM_SETVERSION, &nid);
            g_added[i] = TRUE;
        } else {
            failed = TRUE;
        }
    }
    /* At logon we can start before Explorer's tray exists. */
    if (failed && g_retries < RETRY_MAX) {
        g_retries++;
        SetTimer(g_hwnd, TIMER_RETRY, RETRY_DELAY_MS, NULL);
    }
}

static void TrayUpdate(int i)
{
    if (!g_added[i]) return;
    NOTIFYICONDATAW nid;
    FillNid(&nid, i);
    nid.uFlags = NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

/* ---- state ------------------------------------------------------------- */

static void Refresh(BOOL force)
{
    BOOL now[LOCK_COUNT];
    Locks_Read(now);
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (force || now[i] != g_state[i]) {
            g_state[i] = now[i];
            TrayUpdate(i);
        }
    }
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

static void Rebuild(void)
{
    BuildIcons();
    TrayRemoveAll();
    g_retries = 0;
    Locks_Read(g_state);
    TrayAddMissing();
}

void App_Apply(const Settings *s, BOOL autostart)
{
    g_settings = *s;
    Settings_Save(&g_settings);
    if (autostart != Autostart_IsEnabled())
        Autostart_Set(autostart);
    Rebuild();
}

/* ---- UI ---------------------------------------------------------------- */

static void ShowAbout(void)
{
    static BOOL open;
    if (open) return;
    open = TRUE;
    MessageBoxW(NULL,
        L"LockLights " L"" APP_VERSION L"\n\n"
        L"Keyboard lock indicators for the Windows notification area.\n"
        L"Green = on, grey = off.\n\n"
        L"Tip: to keep the icons visible, open Settings > Personalization > "
        L"Taskbar > Other system tray icons and switch LockLights on.\n\n"
        L"Free and open source under the MIT License.",
        L"About LockLights", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
    open = FALSE;
}

static void ShowMenu(int x, int y)
{
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, IDM_SETTINGS, L"&Settings...");
    AppendMenuW(m, MF_STRING, IDM_ABOUT,    L"&About LockLights");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_EXIT,     L"E&xit");
    SetMenuDefaultItem(m, IDM_SETTINGS, FALSE);

    /* Required so the menu closes when the user clicks elsewhere. */
    SetForegroundWindow(g_hwnd);
    UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON |
                                      TPM_NONOTIFY, x, y, g_hwnd, NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);

    switch (cmd) {
    case IDM_SETTINGS: Dialog_Show(); break;
    case IDM_ABOUT:    ShowAbout(); break;
    case IDM_EXIT:     DestroyWindow(g_hwnd); break;
    }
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
            KillTimer(hwnd, TIMER_RETRY);
            TrayAddMissing();
        }
        return 0;

    case WM_APP_TRAY:
        /* NOTIFYICON_VERSION_4: event in LOWORD(lp), anchor point in wp. */
        switch (LOWORD(lp)) {
        case WM_CONTEXTMENU:
            ShowMenu(GET_X_LPARAM(wp), GET_Y_LPARAM(wp));
            break;
        case WM_LBUTTONDBLCLK:
        case NIN_KEYSELECT:
            Dialog_Show();
            break;
        }
        return 0;

    case WM_APP_SHOWSETTINGS:
        Dialog_Show();
        return 0;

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
        /* Scaling may have changed: rebuild icons only if their size did. */
        if (App_TrayIconSize() != g_iconSize) {
            BuildIcons();
            Refresh(TRUE);
        }
        break;

    case WM_DESTROY:
        TrayRemoveAll();
        PostQuitMessage(0);
        return 0;

    default:
        if (msg == g_msgTaskbarCreated && g_msgTaskbarCreated) {
            /* Sent when Explorer restarts (our icons are gone) and also on
             * DPI changes (they still exist). Delete-then-add handles both. */
            Rebuild();
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmdLine, int show)
{
    (void)hPrev; (void)cmdLine; (void)show;
    g_hInst = hInst;

    /* Single instance: a second launch asks the first to open Settings,
     * which also rescues users who hid every icon. */
    HANDLE mutex = CreateMutexW(NULL, FALSE, MUTEX_NAME);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(WND_CLASS, NULL);
        if (other) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, WM_APP_SHOWSETTINGS, 0, 0);
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize        = sizeof wc;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = WND_CLASS;
    wc.hIcon         = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP));
    if (!RegisterClassExW(&wc)) return 1;

    g_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, WND_CLASS, APP_NAME, WS_POPUP,
                             0, 0, 0, 0, NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 1;

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    /* Let the broadcast through even if we are ever run elevated. */
    ChangeWindowMessageFilterEx(g_hwnd, g_msgTaskbarCreated, MSGFLT_ALLOW, NULL);

    Settings_Load(&g_settings);
    Autostart_Repair();

    RAWINPUTDEVICE rid = { 0x01, 0x06, RIDEV_INPUTSINK, g_hwnd }; /* keyboards */
    RegisterRawInputDevices(&rid, 1, sizeof rid);

    g_fgHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                               NULL, ForegroundChanged, 0, 0,
                               WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    WTSRegisterSessionNotification(g_hwnd, NOTIFY_FOR_THIS_SESSION);

    Rebuild();

    /* Start-up work is done; hand unused pages back to Windows. */
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    WTSUnRegisterSessionNotification(g_hwnd);
    if (g_fgHook) UnhookWinEvent(g_fgHook);
    DestroyIcons();
    if (mutex) CloseHandle(mutex);
    return (int)msg.wParam;
}
