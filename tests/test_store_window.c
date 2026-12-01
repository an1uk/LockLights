/* Exercise the actual Store binary on a private Windows desktop. The test
 * never switches the input desktop or sends keyboard input. */
#define COBJMACROS
#include <windows.h>
#include <oleacc.h>
#include <strsafe.h>
#include <stdio.h>
#include "resource.h"

static PROCESS_INFORMATION child;
static HWND controller;

static HWND FindOwned(const wchar_t *className)
{
    HWND w = NULL;
    while ((w = FindWindowExW(NULL, w, className, NULL)) != NULL) {
        DWORD pid;
        GetWindowThreadProcessId(w, &pid);
        if (pid == child.dwProcessId) return w;
    }
    return NULL;
}

static HWND WaitWindow(const wchar_t *className)
{
    for (int i = 0; i < 150; i++) {
        HWND w = FindOwned(className);
        if (w) return w;
        if (WaitForSingleObject(child.hProcess, 40) != WAIT_TIMEOUT) break;
    }
    return NULL;
}

static BOOL Start(const wchar_t *exe, wchar_t *desktop)
{
    STARTUPINFOW si = { .cb = sizeof si, .lpDesktop = desktop };
    if (!CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &child)) return FALSE;
    controller = WaitWindow(L"LockLightsWindowTestWnd");
    return controller != NULL;
}

static void Stop(void)
{
    if (!child.hProcess) return;
    if (controller) PostMessageW(controller, WM_CLOSE, 0, 0);
    if (WaitForSingleObject(child.hProcess, 4000) == WAIT_TIMEOUT)
        TerminateProcess(child.hProcess, 1); /* this test's own process */
    WaitForSingleObject(child.hProcess, 2000);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    ZeroMemory(&child, sizeof child);
    controller = NULL;
}

static BOOL CheckName(HWND control, const wchar_t *expected)
{
    IAccessible *acc = NULL;
    if (FAILED(AccessibleObjectFromWindow(control, OBJID_CLIENT, &IID_IAccessible, (void **)&acc)))
        return FALSE;
    VARIANT self = { .vt = VT_I4 };
    BSTR name = NULL;
    HRESULT hr = IAccessible_get_accName(acc, self, &name);
    BOOL ok = SUCCEEDED(hr) && name && !wcscmp(name, expected);
    if (!ok) fwprintf(stderr, L"Expected '%ls', got '%ls'\n", expected, name ? name : L"");
    SysFreeString(name);
    IAccessible_Release(acc);
    return ok;
}

#define CHECK(expr) do { if (!(expr)) { fwprintf(stderr, L"Line %d failed (Windows error %lu)\n", __LINE__, GetLastError()); goto done; } } while (0)

int wmain(int argc, wchar_t **argv)
{
    if (argc != 3) return 2; /* unpackaged Store exe, fresh fixture directory */
    HANDLE running = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\LockLights.WindowTest");
    if (running) { CloseHandle(running); puts("Another LockLights window test is running."); return 77; }
    int result = 1;
    wchar_t desktopName[64], title[512], summary[512], ini[MAX_PATH];
    StringCchPrintfW(desktopName, ARRAYSIZE(desktopName), L"LockLightsTest-%lu", GetCurrentProcessId());
    HDESK original = GetThreadDesktop(GetCurrentThreadId());
    HDESK desktop = CreateDesktopW(desktopName, NULL, NULL, 0, GENERIC_ALL, NULL);
    BOOL com = FALSE;
    CHECK(desktop && SetThreadDesktop(desktop));
    com = SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED));
    CHECK(com && SetEnvironmentVariableW(L"LOCALAPPDATA", argv[2]));
    CHECK(SUCCEEDED(StringCchPrintfW(ini, ARRAYSIZE(ini), L"%ls\\LockLightsStore", argv[2])));
    CHECK(CreateDirectoryW(ini, NULL));
    CHECK(SUCCEEDED(StringCchCatW(ini, ARRAYSIZE(ini), L"\\LockLights.ini")));
    CHECK(WritePrivateProfileStringW(L"General", L"Language", L"en", ini));

    CHECK(Start(argv[1], desktopName));
    CHECK(!FindOwned(L"#32770"));
    PostMessageW(controller, WM_APP + 2, 0, 0);
    HWND d = WaitWindow(L"#32770");
    CHECK(d && SendMessageW(d, WM_NULL, 0, 0) == 0);
    for (int i = 0; i < 120 && !IsWindowVisible(d); i++) Sleep(25);
    CHECK(IsWindowVisible(d) && !IsIconic(d));
    CHECK(IsDlgButtonChecked(d, IDC_TASKBUTTON) == BST_UNCHECKED);
    /* WM_GETTEXT on the child is marshalled by Windows across processes. */
    SendDlgItemMessageW(d, IDC_STATUS, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"Caps Lock") && wcsstr(summary, L"Kana"));
    CHECK(CheckName(GetDlgItem(d, IDC_KEEP_BASE + 1), L"Num Lock, Keep"));
    CHECK(CheckName(GetDlgItem(d, IDC_ON_BASE + 1), L"Num Lock, Label when on"));
    CHECK(CheckName(GetDlgItem(d, IDC_STATUS), L"Current state"));
    CHECK((GetWindowLongPtrW(GetDlgItem(d, IDC_LBL_KEEP), GWL_STYLE) & WS_TABSTOP) != 0);
    RECT field;
    GetWindowRect(GetDlgItem(d, IDC_ON_BASE), &field);
    CHECK(field.bottom - field.top >= MulDiv(27, (int)GetDpiForWindow(d), 96));
    HWND help = GetDlgItem(d, IDC_LBL_KEEP);
    SendMessageW(d, WM_NEXTDLGCTL, (WPARAM)help, TRUE);
    PostMessageW(help, WM_KEYDOWN, VK_RETURN, 0);
    HWND explanation = NULL;
    for (int i = 0; i < 120 && !explanation; i++) {
        HWND popup = GetLastActivePopup(d);
        if (popup != d && IsWindowVisible(popup)) explanation = popup;
        else Sleep(25);
    }
    CHECK(explanation);
    SendMessageW(explanation, WM_COMMAND, IDOK, 0);
    SendDlgItemMessageW(d, IDC_TASKBUTTON, BM_CLICK, 0, 0);
    SendMessageW(d, WM_COMMAND, IDOK, 0);
    CHECK(IsIconic(d));
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarButton", 0, ini) == 1);
    GetWindowTextW(d, title, ARRAYSIZE(title));
    CHECK(wcsstr(title, L"Caps ") && wcsstr(title, L"Num "));
    Stop();
    HWND foreground = GetForegroundWindow();
    CHECK(Start(argv[1], desktopName));
    d = WaitWindow(L"#32770");
    CHECK(d);
    for (int i = 0; i < 120 && !IsIconic(d); i++) Sleep(25);
    CHECK(IsIconic(d) && GetWindow(d, GW_OWNER) == NULL && GetForegroundWindow() == foreground);
    PostMessageW(controller, WM_APP + 2, 0, 0);
    for (int i = 0; i < 120 && IsIconic(d); i++) Sleep(25);
    CHECK(!IsIconic(d));
    SendDlgItemMessageW(d, IDC_TASKBUTTON, BM_CLICK, 0, 0);
    SendMessageW(d, WM_CLOSE, 0, 0);
    CHECK(IsIconic(d) && IsDlgButtonChecked(d, IDC_TASKBUTTON) == BST_CHECKED);
    SendMessageW(controller, WM_APP + 2, 0, 0);
    SendDlgItemMessageW(d, IDC_TASKBUTTON, BM_CLICK, 0, 0);
    SendMessageW(d, WM_COMMAND, IDOK, 0);
    CHECK(!IsWindow(d) && IsWindow(controller));
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarButton", 1, ini) == 0);
    Stop();
    CHECK(WritePrivateProfileStringW(L"General", L"Language", L"he", ini));
    CHECK(Start(argv[1], desktopName));
    SendMessageW(controller, WM_APP + 2, 0, 0);
    d = WaitWindow(L"#32770");
    CHECK(d && (GetWindowLongPtrW(d, GWL_EXSTYLE) & WS_EX_LAYOUTRTL));
    puts("Store window, quiet restart, restore, cancel, screen-reader names, keyboard help, 200% text, RTL and opt-out passed");
    result = 0;
done:
    Stop();
    if (com) CoUninitialize();
    SetThreadDesktop(original);
    if (desktop) CloseDesktop(desktop);
    return result;
}
