#include "settings.h"
#include "app.h"
#include <stdio.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%d: %s failed (Windows error %lu)\n", __LINE__, #condition, (unsigned long)GetLastError()); \
        return 1; \
    } \
} while (0)

/* The test only uses the lock definitions and never displays strings. */
const wchar_t *App_Str(UINT id)
{
    (void)id;
    return L"";
}

int wmain(int argc, wchar_t **argv)
{
    CHECK(argc == 2);
    const wchar_t *ini = argv[1];
    Settings original, loaded;
    Settings_Load(&original);
    CHECK(!original.taskbarBand);
    CHECK(!original.popupActiveWindow);
    for (int i = 0; i < LOCK_COUNT; i++) CHECK(!original.lock[i].speak);
    original.lock[1].speak = TRUE;
    original.popupActiveWindow = TRUE;
    original.taskbarBand = TRUE;
    original.bandOn = BANDON_MAIN;
    wcscpy(original.lock[0].on, L"\x039b");
    CHECK(Settings_Save(&original));
    CHECK(GetFileAttributesW(ini) != INVALID_FILE_ATTRIBUTES);
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarBand", 0, ini) == 1);
    Settings_Load(&loaded);
    CHECK(loaded.taskbarBand && loaded.bandOn == BANDON_MAIN);
    CHECK(wcscmp(loaded.lock[0].on, L"\x039b") == 0);
    CHECK(loaded.popupActiveWindow && loaded.lock[1].speak && !loaded.lock[0].speak);

    CHECK(WritePrivateProfileStringW(L"Test", L"Unknown", L"Keep me", ini));
    Settings_SetLastUpdateCheck(1234567);
    original.bandOn = BANDON_ALL;
    CHECK(Settings_Save(&original));
    CHECK(Settings_GetLastUpdateCheck() == 1234567);
    wchar_t unrelated[16];
    CHECK(GetPrivateProfileStringW(L"Test", L"Unknown", L"", unrelated, ARRAYSIZE(unrelated), ini));
    CHECK(wcscmp(unrelated, L"Keep me") == 0);
    Settings_Load(&loaded);
    CHECK(loaded.taskbarBand && loaded.bandOn == BANDON_ALL);

    /* The replacement is denied even though the existing file is readable. */
    HANDLE held = CreateFileW(ini, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(held != INVALID_HANDLE_VALUE);
    original.taskbarBand = FALSE;
    original.popupActiveWindow = original.lock[1].speak = FALSE;
    BOOL saved = Settings_Save(&original);
    CloseHandle(held);
    CHECK(!saved);
    Settings_Load(&loaded);
    CHECK(loaded.taskbarBand && loaded.bandOn == BANDON_ALL);
    CHECK(Settings_Save(&original));
    Settings_Load(&loaded);
    CHECK(!loaded.taskbarBand && !loaded.popupActiveWindow && !loaded.lock[1].speak);
    puts("Settings save, reload, failed replacement, and retry passed");
    return 0;
}
