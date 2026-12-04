/* A private desktop lets us replace and crowd shell-shaped windows without
 * restarting Explorer or disturbing a user's taskbar or keyboard state. */
#include <windows.h>
#include <strsafe.h>
#include <stdio.h>
#include <string.h>
#include "../src/resource.h"

static HWND host, secondary, tasks, controller;
static PROCESS_INFORMATION child;

static LRESULT CALLBACK HostProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_COPYDATA) return TRUE;
    return DefWindowProcW(h, msg, wp, lp);
}

static HWND MakeWindow(const wchar_t *cls, HWND parent, int x, int y, int w, int h)
{
    WNDCLASSW wc = { .lpfnWndProc = HostProc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = cls };
    RegisterClassW(&wc);
    return CreateWindowExW(0, cls, L"", (parent ? WS_CHILD : WS_POPUP) | WS_VISIBLE,
                           x, y, w, h, parent, NULL, wc.hInstance, NULL);
}

static BOOL MakeTaskbar(void)
{
    host = MakeWindow(L"Shell_TrayWnd", NULL, 0, 400, 1000, 48);
    HWND box = MakeWindow(L"ReBarWindow32", host, 0, 0, 820, 48);
    tasks = MakeWindow(L"MSTaskSwWClass", box, 0, 0, 430, 48);
    return host && tasks && MakeWindow(L"TrayNotifyWnd", host, 820, 0, 180, 48);
}

/* The fake shell must service cross-thread window and accessibility calls. */
static void Pump(DWORD ms)
{
    DWORD start = GetTickCount();
    do {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        Sleep(5);
    } while (GetTickCount() - start < ms);
}

static BOOL WaitForBand(HWND bar, BOOL visible)
{
    DWORD start = GetTickCount();
    do {
        HWND band = FindWindowExW(bar, NULL, L"LockLightsBand", NULL);
        if (band && (!!IsWindowVisible(band) == !!visible)) return TRUE;
        if (WaitForSingleObject(child.hProcess, 0) != WAIT_TIMEOUT) return FALSE;
        Pump(30);
    } while (GetTickCount() - start < 8000);
    return FALSE;
}

static BOOL WaitForSurface(HWND dialog, const wchar_t *expected)
{
    wchar_t text[256] = L"";
    for (int i = 0; i < 100; i++) {
        SendDlgItemMessageW(dialog, IDC_SURFACE, WM_GETTEXT, ARRAYSIZE(text), (LPARAM)text);
        if (wcsstr(text, L"GitHub edition") && wcsstr(text, expected)) return TRUE;
        Pump(30);
    }
    fwprintf(stderr, L"Expected surface '%ls', got '%ls'\n", expected, text);
    return FALSE;
}

static HWND SettingsWindow(void)
{
    HWND d = FindWindowW(L"#32770", NULL);
    return d && IsWindowVisible(d) ? d : NULL;
}

/* Settings within `ms`, or NULL. */
static HWND WaitForSettings(DWORD ms)
{
    DWORD start = GetTickCount();
    do {
        HWND d = SettingsWindow();
        if (d) return d;
        Pump(20);
    } while (GetTickCount() - start < ms);
    return NULL;
}

static BOOL CloseSettings(void)
{
    HWND d = SettingsWindow();
    if (d) PostMessageW(d, WM_CLOSE, 0, 0);
    for (int i = 0; i < 100 && SettingsWindow(); i++) Pump(20);
    return !SettingsWindow();
}

/* What the shell sends for a tray icon (NOTIFYICON_VERSION_4). */
#define TRAY_APP_ID 101 /* main.c APP_ID: the plain icon while the band shows */
static void TrayEvent(UINT event)
{
    PostMessageW(controller, WM_APP + 1, MAKEWPARAM(5, 5), MAKELPARAM(event, TRAY_APP_ID));
}

/* Choose a Settings page the way a click on the page list does. */
static void SelectPage(HWND d, int page)
{
    HWND nav = GetDlgItem(d, IDC_NAV);
    SendMessageW(nav, LB_SETCURSEL, (WPARAM)page, 0);
    SendMessageW(d, WM_COMMAND, MAKEWPARAM(IDC_NAV, LBN_SELCHANGE), (LPARAM)nav);
}

static BOOL Shown(HWND d, int id)
{
    HWND h = GetDlgItem(d, id);
    return h && IsWindowVisible(h);
}

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "Line %d failed (Windows error %lu)\n", __LINE__, GetLastError()); goto done; } } while (0)

int wmain(int argc, wchar_t **argv)
{
    if (argc != 3) return 2; /* isolated build, empty test profile */
    int result = 1;
    wchar_t name[80], ini[MAX_PATH];
    StringCchPrintfW(name, ARRAYSIZE(name), L"LockLightsBandTest-%lu", GetCurrentProcessId());
    HDESK original = GetThreadDesktop(GetCurrentThreadId());
    HDESK desktop = CreateDesktopW(name, NULL, NULL, 0, GENERIC_ALL, NULL);
    CHECK(desktop && SetThreadDesktop(desktop));
    CHECK(SetEnvironmentVariableW(L"APPDATA", argv[2]));
    CHECK(SUCCEEDED(StringCchPrintfW(ini, ARRAYSIZE(ini), L"%s\\LockLights", argv[2])));
    CHECK(CreateDirectoryW(ini, NULL));
    CHECK(SUCCEEDED(StringCchCatW(ini, ARRAYSIZE(ini), L"\\LockLights.ini")));
    CHECK(WritePrivateProfileStringW(L"General", L"Language", L"en", ini));
    CHECK(WritePrivateProfileStringW(L"General", L"TaskbarBand", L"1", ini));
    CHECK(WritePrivateProfileStringW(L"General", L"TaskbarBandOn", L"All", ini));
    CHECK(WritePrivateProfileStringW(L"General", L"CheckForUpdates", L"0", ini));
    STARTUPINFOW si = { .cb = sizeof si, .lpDesktop = name };
    CHECK(CreateProcessW(argv[1], NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &child));
    for (int i = 0; i < 150 && !controller; i++) {
        controller = FindWindowW(L"LockLightsWindowTestWnd", NULL);
        Pump(25);
    }
    CHECK(controller);
    Pump(450);
    CHECK(!GetPropW(controller, L"LockLights.FirstTrayMsPlusOne"));
    SendMessageW(controller, WM_APP + 2, 0, 0);
    HWND dialog = FindWindowW(L"#32770", NULL);
    CHECK(dialog && WaitForSurface(dialog, L"Waiting for the Windows taskbar"));
    CHECK(MakeTaskbar());
    CHECK(WaitForBand(host, TRUE));
    CHECK(WaitForSurface(dialog, L"Labels beside the clock"));
    UINT_PTR registered = (UINT_PTR)GetPropW(controller, L"LockLights.FirstTrayMsPlusOne");
    CHECK(registered >= 450);
    MoveWindow(tasks, 0, 0, 808, 48, TRUE);
    CHECK(WaitForBand(host, FALSE));
    CHECK(WaitForSurface(dialog, L"Tray icons while taskbar labels are unavailable"));
    MoveWindow(tasks, 0, 0, 430, 48, TRUE);
    NotifyWinEvent(EVENT_OBJECT_LOCATIONCHANGE, tasks, OBJID_WINDOW, CHILDID_SELF);
    PostMessageW(FindWindowW(L"LockLightsBandCtl", NULL), RegisterWindowMessageW(L"SHELLHOOK"),
                 HSHELL_WINDOWDESTROYED, 0);
    CHECK(WaitForBand(host, TRUE));
    DestroyWindow(host);
    host = NULL;
    Pump(500);
    CHECK(MakeTaskbar());
    PostMessageW(controller, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
    CHECK(WaitForBand(host, TRUE));
    /* Two taskbars on the fixture desktop. Only the primary initially
     * has room. Removing the secondary leaves the primary available. */
    for (int k = 0; k < 2; k++) {
        secondary = MakeWindow(L"Shell_SecondaryTrayWnd", NULL, 0, 300, 1000, 48);
        CHECK(secondary);
        HWND list = MakeWindow(L"MSTaskListWClass", secondary, 0, 0, 808, 48);
        CHECK(list && MakeWindow(L"ClockButton", secondary, 820, 0, 180, 48));
        PostMessageW(controller, WM_DISPLAYCHANGE, 0, 0);
        CHECK(WaitForBand(secondary, FALSE));
        CHECK(WaitForBand(host, TRUE));
        MoveWindow(list, 0, 0, 430, 48, TRUE);
        PostMessageW(controller, WM_DISPLAYCHANGE, 0, 0);
        CHECK(WaitForBand(secondary, TRUE));
        DestroyWindow(secondary);
        secondary = NULL;
        PostMessageW(controller, WM_DISPLAYCHANGE, 0, 0);
        CHECK(WaitForBand(host, TRUE));
    }
    /* Settings pages in the GitHub build: its own Taskbar page, with the
     * text-label switch, which leaves the label boxes usable either way
     * (the pop-up always shows labels). */
    {
        CHECK(GetPropW(dialog, L"LockLights.TestPagesOk"));
        HWND nav = GetDlgItem(dialog, IDC_NAV);
        wchar_t page[64] = L"";
        CHECK(SendMessageW(nav, LB_GETCOUNT, 0, 0) == SETPAGE_COUNT);
        CHECK(SendMessageW(nav, LB_GETTEXTLEN, SETPAGE_TASKBAR, 0) < (LRESULT)ARRAYSIZE(page));
        SendMessageW(nav, LB_GETTEXT, SETPAGE_TASKBAR, (LPARAM)page);
        CHECK(!wcscmp(page, L"Taskbar and Dock"));
        CHECK(!Shown(dialog, IDC_TEXTLABELS));
        SelectPage(dialog, SETPAGE_TASKBAR);
        CHECK(Shown(dialog, IDC_TEXTLABELS) && Shown(dialog, IDC_TASKBARBAND) && Shown(dialog, IDC_TLABEL_BASE));
        CHECK(!Shown(dialog, IDC_SURFACE) && !Shown(dialog, IDC_KEEP_BASE));
        UINT before = IsDlgButtonChecked(dialog, IDC_TEXTLABELS);
        SendDlgItemMessageW(dialog, IDC_TEXTLABELS, BM_CLICK, 0, 0);
        CHECK(IsDlgButtonChecked(dialog, IDC_TEXTLABELS) != before);
        CHECK(IsWindowEnabled(GetDlgItem(dialog, IDC_TLABEL_BASE)));
        SendDlgItemMessageW(dialog, IDC_TEXTLABELS, BM_CLICK, 0, 0);
        CHECK(IsDlgButtonChecked(dialog, IDC_TEXTLABELS) == before);
        SelectPage(dialog, SETPAGE_GENERAL);
        CHECK(Shown(dialog, IDC_SURFACE) && Shown(dialog, IDC_UPDATES) && !Shown(dialog, IDC_TEXTLABELS));
    }
    /* Clicks (click-to-toggle is off): a single click does nothing, and a
     * double click opens Settings, whichever order the tray's events take. */
    {
        const DWORD quiet = GetDoubleClickTime() + 300;
        const UINT select = WM_USER; /* NIN_SELECT */
        CHECK(CloseSettings());
        HWND band = FindWindowExW(host, NULL, L"LockLightsBand", NULL);
        CHECK(band);
        LPARAM at = MAKELPARAM(2, 10);
        PostMessageW(band, WM_LBUTTONDOWN, MK_LBUTTON, at);
        PostMessageW(band, WM_LBUTTONUP, 0, at);
        CHECK(!WaitForSettings(quiet));
        PostMessageW(band, WM_LBUTTONDOWN, MK_LBUTTON, at);
        PostMessageW(band, WM_LBUTTONUP, 0, at);
        PostMessageW(band, WM_LBUTTONDBLCLK, MK_LBUTTON, at);
        PostMessageW(band, WM_LBUTTONUP, 0, at);
        CHECK(WaitForSettings(2000));
        CHECK(CloseSettings());
        CHECK(!WaitForSettings(quiet)); /* the button-up after it was dropped */

        TrayEvent(select);
        CHECK(!WaitForSettings(quiet));
        TrayEvent(select);              /* the shell's DBLCLK, then select */
        TrayEvent(WM_LBUTTONDBLCLK);
        TrayEvent(select);
        CHECK(WaitForSettings(2000));
        CHECK(CloseSettings());
        CHECK(!WaitForSettings(quiet));
        TrayEvent(select);              /* two selects first, DBLCLK late */
        TrayEvent(select);
        CHECK(WaitForSettings(2000));
        CHECK(CloseSettings());
        TrayEvent(WM_LBUTTONDBLCLK);    /* skipped: that double was handled */
        CHECK(!WaitForSettings(quiet));
    }
    /* About invites bug reports and suggestions: a link to GitHub's issue
     * form, between the project link and Ko-fi, with no overlap. */
    {
        CHECK(!SettingsWindow());
        PostMessageW(controller, WM_COMMAND, 2002 /* IDM_ABOUT */, 0);
        HWND about = WaitForSettings(3000);
        CHECK(about);
        wchar_t text[256] = L"";
        GetDlgItemTextW(about, IDC_LINK_FEEDBACK, text, ARRAYSIZE(text));
        CHECK(wcsstr(text, L"href=\"https://github.com/an1uk/LockLights/issues/new/choose\""));
        CHECK(wcsstr(text, L"Report a bug or suggest an improvement"));
        GetDlgItemTextW(about, IDC_LINK_GITHUB, text, ARRAYSIZE(text));
        CHECK(wcsstr(text, L"href=\"https://github.com/an1uk/LockLights\">LockLights on GitHub</a>"));
        RECT gh, fb, kofi;
        CHECK(GetWindowRect(GetDlgItem(about, IDC_LINK_GITHUB), &gh));
        CHECK(GetWindowRect(GetDlgItem(about, IDC_LINK_FEEDBACK), &fb));
        CHECK(GetWindowRect(GetDlgItem(about, IDC_LINK_KOFI), &kofi));
        CHECK(gh.bottom <= fb.top && fb.bottom <= kofi.top);
        PostMessageW(about, WM_COMMAND, IDOK, 0);
        for (int i = 0; i < 100 && IsWindow(about); i++) Pump(20);
        CHECK(!IsWindow(about));
    }
    CHECK((UINT_PTR)GetPropW(controller, L"LockLights.FirstTrayMsPlusOne") == registered);
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarBand", 0, ini) == 1);
    /* --exit closes the running copy, and LockLights.log (beside the INI)
     * says it started, that Explorer's taskbar was re-created, and why it
     * closed. */
    {
        wchar_t cmd[MAX_PATH + 16];
        CHECK(SUCCEEDED(StringCchPrintfW(cmd, ARRAYSIZE(cmd), L"\"%s\" --exit", argv[1])));
        PROCESS_INFORMATION closer = { 0 };
        CHECK(CreateProcessW(argv[1], cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &closer));
        /* Keep pumping: the band closing talks to this thread's taskbar. */
        for (int i = 0; i < 400 && WaitForSingleObject(child.hProcess, 0) == WAIT_TIMEOUT; i++) Pump(25);
        for (int i = 0; i < 200 && WaitForSingleObject(closer.hProcess, 0) == WAIT_TIMEOUT; i++) Pump(25);
        CloseHandle(closer.hProcess);
        CloseHandle(closer.hThread);
        CHECK(WaitForSingleObject(child.hProcess, 0) == WAIT_OBJECT_0);
        controller = NULL;
        wchar_t logPath[MAX_PATH];
        CHECK(SUCCEEDED(StringCchPrintfW(logPath, ARRAYSIZE(logPath), L"%s\\LockLights\\LockLights.log", argv[2])));
        char log[4096] = "";
        HANDLE f = CreateFileW(logPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        CHECK(f != INVALID_HANDLE_VALUE);
        DWORD got = 0;
        ReadFile(f, log, sizeof log - 1, &got, NULL);
        CloseHandle(f);
        log[got] = 0;
        CHECK(strstr(log, "  Started\r\n"));
        CHECK(strstr(log, "  Taskbar re-created"));
        CHECK(strstr(log, "  Closed by LockLights --exit"));
        CHECK(!strstr(log, "Closed by a close message")); /* the fallback WM_CLOSE found it gone */
        CHECK(!strstr(log, "Ended without"));
    }
    puts("Late taskbar, crowding, shell replacement, secondary taskbar reconnection, Settings pages, clicks, About feedback link and exit log passed");
    result = 0;
done:
    if (child.hProcess) {
        if (controller) PostMessageW(controller, WM_CLOSE, 0, 0);
        for (int i = 0; i < 100 && WaitForSingleObject(child.hProcess, 0) == WAIT_TIMEOUT; i++) Pump(25);
        if (WaitForSingleObject(child.hProcess, 0) == WAIT_TIMEOUT) TerminateProcess(child.hProcess, 1);
        CloseHandle(child.hProcess);
        CloseHandle(child.hThread);
    }
    if (secondary) DestroyWindow(secondary);
    if (host) DestroyWindow(host);
    SetThreadDesktop(original);
    if (desktop) CloseDesktop(desktop);
    return result;
}
