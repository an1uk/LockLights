/* Exercise the actual Store binary on a private Windows desktop. The test
 * never switches the input desktop or sends keyboard input. */
#define COBJMACROS
#include <windows.h>
#include <oleacc.h>
#include <strsafe.h>
#include <stdio.h>
#include "resource.h"
#include "speech.h"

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

/* LB_GETTEXT is marshalled across processes for lists with strings. */
static BOOL NavItemIs(HWND d, int item, const wchar_t *expected)
{
    wchar_t text[128] = L"";
    HWND nav = GetDlgItem(d, IDC_NAV);
    LRESULT len = SendMessageW(nav, LB_GETTEXTLEN, (WPARAM)item, 0);
    if (len < 0 || len >= (LRESULT)ARRAYSIZE(text)) return FALSE;
    SendMessageW(nav, LB_GETTEXT, (WPARAM)item, (LPARAM)text);
    if (wcscmp(text, expected)) fwprintf(stderr, L"Expected page '%ls', got '%ls'\n", expected, text);
    return !wcscmp(text, expected);
}

static LRESULT Page(HWND d)
{
    return SendDlgItemMessageW(d, IDC_NAV, LB_GETCURSEL, 0, 0);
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
    /* Pages: every control on exactly one (checked inside the app), the
     * list named and in order, and only the chosen page's controls shown. */
    CHECK(GetPropW(d, L"LockLights.TestPagesOk"));
    HWND nav = GetDlgItem(d, IDC_NAV);
    CHECK(SendMessageW(nav, LB_GETCOUNT, 0, 0) == SETPAGE_COUNT && Page(d) == SETPAGE_INDICATORS);
    CHECK(NavItemIs(d, SETPAGE_INDICATORS, L"Indicators") && NavItemIs(d, SETPAGE_TASKBAR, L"Taskbar and labels"));
    CHECK(CheckName(nav, L"Settings pages"));
    CHECK(Shown(d, IDC_KEEP_BASE) && Shown(d, IDOK) && Shown(d, IDC_NAV));
    CHECK(!Shown(d, IDC_TEST_VOICE) && !Shown(d, IDC_PREVIEW) && !Shown(d, IDC_TASKBUTTON));
    SelectPage(d, SETPAGE_APPEARANCE);
    CHECK(Shown(d, IDC_PREVIEW) && !Shown(d, IDC_KEEP_BASE));
    SelectPage(d, SETPAGE_TASKBAR);
    CHECK(GetDlgItem(d, IDC_TEXTLABELS) == NULL && Shown(d, IDC_TASKBUTTON));
    for (int i = 0; i < 5; i++)
        CHECK(Shown(d, IDC_TLABEL_BASE + i) && IsWindowEnabled(GetDlgItem(d, IDC_TLABEL_BASE + i)));
    CHECK(SendDlgItemMessageW(d, IDC_INDSTYLE, CB_GETCOUNT, 0, 0) == 2);
    CHECK(CheckName(GetDlgItem(d, IDC_INDSTYLE), L"Indicator"));
    CHECK(CheckName(GetDlgItem(d, IDC_TLABEL_BASE + 1), L"Num Lock, Text label"));
    {
        /* Tab from the list walks this page, then the bottom bar, then back. */
        static const int order[] = { IDC_TASKBUTTON, IDC_INDSTYLE, IDC_TLABEL_BASE, IDC_TLABEL_BASE + 1,
                                     IDC_TLABEL_BASE + 2, IDC_TLABEL_BASE + 3, IDC_TLABEL_BASE + 4,
                                     IDC_ABOUT, IDC_RESET, IDOK, IDCANCEL, IDC_APPLY, IDC_NAV };
        HWND at = nav;
        for (size_t k = 0; k < ARRAYSIZE(order); k++) {
            at = GetNextDlgTabItem(d, at, FALSE);
            if (GetDlgCtrlID(at) != order[k]) fwprintf(stderr, L"Tab stop %u is %d\n", (unsigned)k, GetDlgCtrlID(at));
            CHECK(GetDlgCtrlID(at) == order[k]);
        }
    }
    /* Mnemonics reach only the page on show: Alt+P toggles "Show a pop-up"
     * at once, which it would not if the hidden "Presets" shared it. */
    SelectPage(d, SETPAGE_POPUP);
    CHECK(Shown(d, IDC_TEST_VOICE) && !Shown(d, IDC_KEEP_BASE) && !Shown(d, IDC_PRESETS));
    {
        UINT before = IsDlgButtonChecked(d, IDC_POPUP);
        SendMessageW(d, WM_NEXTDLGCTL, (WPARAM)nav, TRUE);
        for (int pass = 0; pass < 2; pass++) {
            PostMessageW(nav, WM_SYSCHAR, L'p', 0x20000000);
            for (int i = 0; i < 40 && (IsDlgButtonChecked(d, IDC_POPUP) == before) == (pass == 0); i++) Sleep(25);
            HWND menu = FindOwned(L"#32768");
            CHECK(!menu || !IsWindowVisible(menu));
            if ((IsDlgButtonChecked(d, IDC_POPUP) == before) != (pass == 1))
                fwprintf(stderr, L"Alt+P pass %d left the pop-up box wrong\n", pass);
            CHECK((IsDlgButtonChecked(d, IDC_POPUP) == before) == (pass == 1));
        }
    }
    /* WM_GETTEXT on the child is marshalled by Windows across processes. */
    SendDlgItemMessageW(d, IDC_STATUS, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"Caps Lock") && wcsstr(summary, L"Kana"));
    CHECK(CheckName(GetDlgItem(d, IDC_KEEP_BASE + 1), L"Num Lock, Keep"));
    CHECK(CheckName(GetDlgItem(d, IDC_ON_BASE + 1), L"Num Lock, Label when on"));
    CHECK(CheckName(GetDlgItem(d, IDC_STATUS), L"Current state"));
    CHECK(CheckName(GetDlgItem(d, IDC_SPEAK_BASE + 1), L"Num Lock, Speak changes to these locks"));
    SendDlgItemMessageW(d, IDC_SURFACE, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"Microsoft Store edition"));
    CHECK(IsDlgButtonChecked(d, IDC_SPEAK_BASE) == BST_UNCHECKED);
    CHECK(IsWindowEnabled(GetDlgItem(d, IDC_SPEAK_BASE)));
    SendDlgItemMessageW(d, IDC_TEST_VOICE, BM_CLICK, 0, 0);
    GetWindowTextW(controller, title, ARRAYSIZE(title));
    CHECK(!wcscmp(title, L"Caps Lock Off"));
    CHECK((UINT_PTR)RemovePropW(controller, L"LockLights.TestSpeechCount") == 1);
    CHECK(IsDlgButtonChecked(d, IDC_SPEAK_BASE) == BST_UNCHECKED);
    CHECK(SetPropW(controller, L"LockLights.TestSpeechAvailability", (HANDLE)(UINT_PTR)SPEECH_NO_VOICE));
    SendDlgItemMessageW(d, IDC_TEST_VOICE, BM_CLICK, 0, 0);
    CHECK(!IsWindowEnabled(GetDlgItem(d, IDC_SPEAK_BASE)));
    SendDlgItemMessageW(d, IDC_SPEECH_HINT, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"Add a Windows text-to-speech voice"));
    CHECK(SetPropW(controller, L"LockLights.TestSpeechAvailability", (HANDLE)(UINT_PTR)SPEECH_NO_OUTPUT));
    SendDlgItemMessageW(d, IDC_TEST_VOICE, BM_CLICK, 0, 0);
    CHECK(!IsWindowEnabled(GetDlgItem(d, IDC_SPEAK_BASE + 1)));
    SendDlgItemMessageW(d, IDC_SPEECH_SETTINGS, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"Windows sound settings"));
    CHECK(!GetPropW(controller, L"LockLights.TestSpeechCount"));
    RemovePropW(controller, L"LockLights.TestSpeechAvailability");
    SendDlgItemMessageW(d, IDC_TEST_VOICE, BM_CLICK, 0, 0);
    CHECK(IsWindowEnabled(GetDlgItem(d, IDC_SPEAK_BASE + 1)));
    CHECK(SetPropW(controller, L"LockLights.TestPlaybackError", (HANDLE)(UINT_PTR)1));
    SendMessageW(controller, WM_TIMER, 6, 0);
    SendDlgItemMessageW(d, IDC_SPEECH_HINT, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"sound output and volume"));
    RemovePropW(controller, L"LockLights.TestPlaybackError");
    RemovePropW(controller, L"LockLights.TestSpeechCount");
    HWND beforePreview = GetForegroundWindow();
    SHORT beforeCaps = GetKeyState(VK_CAPITAL) & 1;
    SendDlgItemMessageW(d, IDC_POPUP_ACTIVE, BM_CLICK, 0, 0);
    SendDlgItemMessageW(d, IDC_TEST_POPUP, BM_CLICK, 0, 0);
    HWND osd = WaitWindow(L"LockLightsOsd");
    CHECK(osd && IsWindowVisible(osd));
    GetWindowTextW(osd, title, ARRAYSIZE(title));
    CHECK(wcsstr(title, L"Caps Lock On") && (GetWindowLongPtrW(osd, GWL_EXSTYLE) & WS_EX_NOACTIVATE));
    CHECK(GetForegroundWindow() == beforePreview && (GetKeyState(VK_CAPITAL) & 1) == beforeCaps);
    POINT pointer = {0};
    GetCursorPos(&pointer);
    HMONITOR expected = beforePreview ? MonitorFromWindow(beforePreview, MONITOR_DEFAULTTONULL) : NULL;
    if (!expected) expected = MonitorFromPoint(pointer, MONITOR_DEFAULTTOPRIMARY);
    CHECK(MonitorFromWindow(osd, MONITOR_DEFAULTTONEAREST) == expected);
    CHECK(!GetPrivateProfileIntW(L"General", L"PopupActiveWindow", 0, ini));
    SelectPage(d, SETPAGE_INDICATORS);
    CHECK((GetWindowLongPtrW(GetDlgItem(d, IDC_LBL_KEEP), GWL_STYLE) & WS_TABSTOP) != 0);
    RECT field;
    GetWindowRect(GetDlgItem(d, IDC_ON_BASE), &field);
    CHECK(field.bottom - field.top >= MulDiv(27, (int)GetDpiForWindow(d), 96));
    RECT swatch, hide, keep;
    GetWindowRect(GetDlgItem(d, IDC_LCOLOR_BASE), &swatch);
    GetWindowRect(GetDlgItem(d, IDC_HIDE_BASE), &hide);
    GetWindowRect(GetDlgItem(d, IDC_KEEP_BASE), &keep);
    CHECK(swatch.right <= hide.left && hide.right <= keep.left);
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
    SelectPage(d, SETPAGE_POPUP);
    SendDlgItemMessageW(d, IDC_SPEAK_BASE, BM_CLICK, 0, 0);
    SendDlgItemMessageW(d, IDC_SPEAK_BASE + 1, BM_CLICK, 0, 0);
    SendDlgItemMessageW(d, IDC_KEEP_BASE, CB_SETCURSEL, 1, 0);
    SendMessageW(d, WM_COMMAND, IDC_APPLY, 0);
    for (int i = 0; i < 100 && !GetPropW(controller, L"LockLights.TestRejected"); i++) Sleep(20);
    CHECK((UINT_PTR)GetPropW(controller, L"LockLights.TestRejected") == 1);
    SendDlgItemMessageW(d, IDC_STATUS, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"Caps Lock: Off (Keep on requested)"));
    CHECK(GetPrivateProfileIntW(L"General", L"PopupActiveWindow", 0, ini));
    CHECK(!GetPropW(controller, L"LockLights.TestSpeechCount"));
    SelectPage(d, SETPAGE_TASKBAR);
    SendDlgItemMessageW(d, IDC_TASKBUTTON, BM_CLICK, 0, 0);
    SendMessageW(d, WM_COMMAND, IDOK, 0);
    CHECK(IsIconic(d));
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarButton", 0, ini) == 1);
    /* While another window has focus, deliver several observed states before
     * the speech timer fires. Scroll is unselected and must stay silent. */
    HWND beforeSpeech = GetForegroundWindow();
    for (UINT_PTR mask = 1; mask <= 7; mask += 3) {
        CHECK(SetPropW(controller, L"LockLights.TestStates", (HANDLE)mask));
        SendMessageW(controller, WM_TIMER, 1, 0);
    }
    for (int i = 0; i < 100 && !GetPropW(controller, L"LockLights.TestSpeechCount"); i++) Sleep(20);
    CHECK((UINT_PTR)GetPropW(controller, L"LockLights.TestSpeechCount") == 1);
    GetWindowTextW(controller, title, ARRAYSIZE(title));
    CHECK(!wcscmp(title, L"Caps Lock On. Num Lock On"));
    CHECK(IsIconic(d) && GetForegroundWindow() == beforeSpeech);
    SendMessageW(controller, WM_TIMER, 1, 0);
    Sleep(250);
    CHECK((UINT_PTR)GetPropW(controller, L"LockLights.TestSpeechCount") == 1);
    SendDlgItemMessageW(d, IDC_STATUS, WM_GETTEXT, ARRAYSIZE(summary), (LPARAM)summary);
    CHECK(wcsstr(summary, L"Caps Lock: On") && !wcsstr(summary, L"Keep on requested"));
    GetWindowTextW(d, title, ARRAYSIZE(title));
    CHECK(wcsstr(title, L"Caps ") && wcsstr(title, L"Num "));
    /* The minimised window comes back on the page it was left on. */
    PostMessageW(controller, WM_APP + 2, 0, 0);
    for (int i = 0; i < 120 && IsIconic(d); i++) Sleep(25);
    CHECK(!IsIconic(d) && Page(d) == SETPAGE_TASKBAR && Shown(d, IDC_TASKBUTTON));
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
    CHECK(Page(d) == SETPAGE_INDICATORS);  /* a new process starts on the first page */
    CHECK(IsDlgButtonChecked(d, IDC_SPEAK_BASE) == BST_CHECKED);
    SelectPage(d, SETPAGE_POPUP);
    SendDlgItemMessageW(d, IDC_SPEAK_BASE, BM_CLICK, 0, 0);
    SendDlgItemMessageW(d, IDC_SPEAK_BASE + 1, BM_CLICK, 0, 0);
    SendMessageW(d, WM_COMMAND, IDC_APPLY, 0);
    CHECK(SetPropW(controller, L"LockLights.TestStates", (HANDLE)(UINT_PTR)3));
    SendMessageW(controller, WM_TIMER, 1, 0);
    Sleep(250);
    CHECK(!GetPropW(controller, L"LockLights.TestSpeechCount"));
    SelectPage(d, SETPAGE_TASKBAR);
    SendDlgItemMessageW(d, IDC_TASKBUTTON, BM_CLICK, 0, 0);
    SendMessageW(d, WM_CLOSE, 0, 0);
    CHECK(IsIconic(d) && IsDlgButtonChecked(d, IDC_TASKBUTTON) == BST_CHECKED);
    SendMessageW(controller, WM_APP + 2, 0, 0);
    SendDlgItemMessageW(d, IDC_TASKBUTTON, BM_CLICK, 0, 0);
    SendMessageW(d, WM_COMMAND, IDOK, 0);
    CHECK(!IsWindow(d) && IsWindow(controller));
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarButton", 1, ini) == 0);
    /* Switching to Hebrew rebuilds the window mirrored, on the same page. */
    SendMessageW(controller, WM_APP + 2, 0, 0);
    d = WaitWindow(L"#32770");
    CHECK(d);
    SelectPage(d, SETPAGE_GENERAL);
    {
        LRESULT he = SendDlgItemMessageW(d, IDC_LANGUAGE, CB_FINDSTRINGEXACT, (WPARAM)-1,
                                         (LPARAM)L"\u05E2\u05D1\u05E8\u05D9\u05EA");
        CHECK(he > 0);
        SendDlgItemMessageW(d, IDC_LANGUAGE, CB_SETCURSEL, (WPARAM)he, 0);
    }
    SendMessageW(d, WM_COMMAND, IDC_APPLY, 0);
    CHECK(!IsWindow(d));
    d = WaitWindow(L"#32770");
    CHECK(d && (GetWindowLongPtrW(d, GWL_EXSTYLE) & WS_EX_LAYOUTRTL));
    CHECK(Page(d) == SETPAGE_GENERAL && Shown(d, IDC_STATUS) && !Shown(d, IDC_KEEP_BASE));
    Stop();
    CHECK(WritePrivateProfileStringW(L"General", L"Language", L"he", ini));
    CHECK(Start(argv[1], desktopName));
    SendMessageW(controller, WM_APP + 2, 0, 0);
    d = WaitWindow(L"#32770");
    CHECK(d && (GetWindowLongPtrW(d, GWL_EXSTYLE) & WS_EX_LAYOUTRTL));
    CHECK(Page(d) == SETPAGE_INDICATORS);
    puts("Store window, pages, popup preview, rejected Keep, coalesced speech, opt-out, accessible names, 200% text and RTL passed");
    result = 0;
done:
    Stop();
    if (com) CoUninitialize();
    SetThreadDesktop(original);
    if (desktop) CloseDesktop(desktop);
    return result;
}
