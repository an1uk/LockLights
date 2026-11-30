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
#include <commctrl.h>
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
static BOOL  g_dark;                 /* taskbar theme the icons were built for */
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

BOOL App_TaskbarIsDark(void)
{
    DWORD light = 0, size = sizeof light;
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size) != ERROR_SUCCESS)
        return TRUE; /* value absent: Windows' default taskbar is dark */
    return light == 0;
}

COLORREF App_TaskbarColor(void)
{
    return App_TaskbarIsDark() ? RGB(0x20, 0x20, 0x20) : RGB(0xEE, 0xEE, 0xEE);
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
    g_dark     = App_TaskbarIsDark();
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_settings.lock[i].show) continue;
        g_icons[i][0] = Icon_CreateOff(g_settings.lock[i].off, g_settings.offColor,
                                       g_settings.textColor, g_iconSize,
                                       g_settings.offStyle, g_dark);
        g_icons[i][1] = Icon_CreateOn(g_settings.lock[i].on, g_settings.onColor,
                                      g_settings.textColor, g_iconSize,
                                      g_settings.style, g_dark);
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

static HRESULT CALLBACK AboutCallback(HWND h, UINT note, WPARAM wp, LPARAM lp, LONG_PTR ref)
{
    (void)wp; (void)ref;
    if (note == TDN_HYPERLINK_CLICKED) {
        const wchar_t *url = (const wchar_t *)lp;
        /* Only ever open our own web links. */
        if (wcsncmp(url, L"https://", 8) == 0)
            ShellExecuteW(h, L"open", url, NULL, NULL, SW_SHOWNORMAL);
    }
    return S_OK;
}

void App_ShowAbout(HWND owner)
{
    static BOOL open;
    if (open) return;
    open = TRUE;

    static const wchar_t content[] =
        L"Keyboard lock indicators for the Windows notification area. "
        L"Green = on, grey = off.\n\n"
        L"Tip: to keep the icons visible, open Windows Settings > Personalization > "
        L"Taskbar > Other system tray icons and switch LockLights on.\n\n"
        L"<a href=\"" APP_URL L"\">github.com/an1uk/LockLights</a>";

    typedef HRESULT (WINAPI *TaskDialogFn)(const TASKDIALOGCONFIG *, int *, int *, BOOL *);
    TaskDialogFn td = (TaskDialogFn)(void (*)(void))ComctlProc("TaskDialogIndirect");
    if (td) {
        TASKDIALOGCONFIG tc;
        ZeroMemory(&tc, sizeof tc);
        tc.cbSize             = sizeof tc;
        tc.hwndParent         = owner;
        tc.hInstance          = g_hInst;
        tc.dwFlags            = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION |
                                (owner ? TDF_POSITION_RELATIVE_TO_WINDOW : 0);
        tc.dwCommonButtons    = TDCBF_OK_BUTTON;
        tc.pszWindowTitle     = L"About LockLights";
        tc.pszMainIcon        = MAKEINTRESOURCEW(IDI_APP);
        tc.pszMainInstruction = L"LockLights " APP_VERSION;
        tc.pszContent         = content;
        tc.pszFooter          = L"Free and open source under the MIT License.";
        tc.pfCallback         = AboutCallback;
        td(&tc, NULL, NULL, NULL);
    } else {
        /* No TaskDialog (should not happen on Windows 10+): plain text. */
        MessageBoxW(owner, L"LockLights " APP_VERSION L"\n\n" APP_URL,
                    L"About LockLights", MB_OK | MB_ICONINFORMATION);
    }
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
    case IDM_ABOUT:    App_ShowAbout(NULL); break;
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
        /* Scaling or the light/dark theme ("ImmersiveColorSet") may have
         * changed: rebuild only if the icon size or taskbar theme did. */
        if (App_TrayIconSize() != g_iconSize || App_TaskbarIsDark() != g_dark) {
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
