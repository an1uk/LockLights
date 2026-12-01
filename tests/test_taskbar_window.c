/* A private desktop lets us replace and crowd shell-shaped windows without
 * restarting Explorer or disturbing a user's taskbar or keyboard state. */
#include <windows.h>
#include <strsafe.h>
#include <stdio.h>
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
    CHECK((UINT_PTR)GetPropW(controller, L"LockLights.FirstTrayMsPlusOne") == registered);
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarBand", 0, ini) == 1);
    puts("Late taskbar, crowding, shell replacement and secondary taskbar reconnection passed");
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
