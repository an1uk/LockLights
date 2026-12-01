#include <windows.h>
#include <strsafe.h>

/* Start launches this stub. The manifest's startup task launches the
 * real executable directly, so sign-in stays quiet. */
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR args, int show)
{
    (void)instance;
    (void)previous;
    (void)args;
    (void)show;

    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, ARRAYSIZE(exe));
    if (!n || n >= ARRAYSIZE(exe)) return 1;
    wchar_t *leaf = wcsrchr(exe, L'\\');
    if (!leaf || FAILED(StringCchCopyW(leaf + 1, ARRAYSIZE(exe) - (leaf + 1 - exe), L"LockLights.exe")))
        return 1;

    wchar_t command[MAX_PATH + 16];
    if (FAILED(StringCchPrintfW(command, ARRAYSIZE(command), L"\"%s\" --settings", exe))) return 1;
    STARTUPINFOW startup = {0};
    PROCESS_INFORMATION process;
    startup.cb = sizeof startup;
    if (!CreateProcessW(exe, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process)) return 1;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 0;
}
