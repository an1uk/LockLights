#include "exitlog.h"
#include "settings.h"
#include "resource.h"
#include <strsafe.h>

#define LOG_NAME L"LockLights.log"
#define LOG_OLD  L"LockLights.log.old"
#define LOG_MAX  (64 * 1024)

static wchar_t g_path[MAX_PATH];
static LONG g_exitNoted;
static LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter;

/* One line: local time, process id, version, text. ASCII only, so the
 * file reads the same in any editor. Opened per line, so nothing is lost
 * if the process ends straight after. */
static void WriteLine(const char *text)
{
    if (!g_path[0]) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[320];
    if (FAILED(StringCchPrintfA(line, ARRAYSIZE(line), "%04u-%02u-%02u %02u:%02u:%02u  pid %lu  %s  %s\r\n",
                                t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                                GetCurrentProcessId(), APP_VERSION, text)))
        return;
    size_t len = 0;
    if (FAILED(StringCchLengthA(line, ARRAYSIZE(line), &len))) return;
    HANDLE h = CreateFileW(g_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written;
    WriteFile(h, line, (DWORD)len, &written, NULL);
    CloseHandle(h);
}

/* Last stop before Windows Error Reporting: say what failed and where
 * (module and offset, enough to find the line with the release's
 * symbols), then let Windows handle the crash as usual. */
static void NoteCrash(const EXCEPTION_POINTERS *info)
{
    const EXCEPTION_RECORD *rec = info ? info->ExceptionRecord : NULL;
    DWORD code = rec ? rec->ExceptionCode : 0;
    const void *addr = rec ? rec->ExceptionAddress : NULL;
    HMODULE mod = NULL;
    char name[MAX_PATH] = "?";
    if (addr && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)addr, &mod))
        GetModuleFileNameA(mod, name, ARRAYSIZE(name));
    const char *base = name;
    for (const char *p = name; *p; p++)
        if (*p == '\\' || *p == '/') base = p + 1;
    char text[200];
    StringCchPrintfA(text, ARRAYSIZE(text), "Crashed: exception 0x%08lX at %s+0x%llX",
                     (unsigned long)code, base,
                     (unsigned long long)((ULONG_PTR)addr - (ULONG_PTR)mod));
    if (InterlockedExchange(&g_exitNoted, 1) == 0) WriteLine(text);
}

static LONG WINAPI Crashed(EXCEPTION_POINTERS *info)
{
    NoteCrash(info);
    return g_previousFilter ? g_previousFilter(info) : EXCEPTION_CONTINUE_SEARCH;
}

#ifdef LOCKLIGHTS_WINDOW_TEST
void ExitLog_TestCrash(void)
{
    EXCEPTION_RECORD rec;
    ZeroMemory(&rec, sizeof rec);
    rec.ExceptionCode = 0xE0000001;
    rec.ExceptionAddress = (void *)(ULONG_PTR)&ExitLog_TestCrash;
    EXCEPTION_POINTERS info = { &rec, NULL };
    NoteCrash(&info);
}
#endif

void ExitLog_Init(const char *how)
{
    if (!Settings_DataFile(LOG_NAME, g_path, ARRAYSIZE(g_path))) return;
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (GetFileAttributesExW(g_path, GetFileExInfoStandard, &a) &&
        (a.nFileSizeHigh || a.nFileSizeLow > LOG_MAX)) {
        wchar_t old[MAX_PATH];
        if (Settings_DataFile(LOG_OLD, old, ARRAYSIZE(old)))
            MoveFileExW(g_path, old, MOVEFILE_REPLACE_EXISTING);
    }
    char text[96];
    StringCchPrintfA(text, ARRAYSIZE(text), "Started%s%s", how && how[0] ? " " : "", how ? how : "");
    WriteLine(text);
    g_previousFilter = SetUnhandledExceptionFilter(Crashed);
}

void ExitLog_Note(const char *what)
{
    WriteLine(what);
}

void ExitLog_Exit(const char *why)
{
    if (InterlockedExchange(&g_exitNoted, 1) == 0) WriteLine(why);
}

void ExitLog_Ended(int code)
{
    char text[96];
    StringCchPrintfA(text, ARRAYSIZE(text), "Ended without a close request (exit code %d)", code);
    ExitLog_Exit(text);
}
