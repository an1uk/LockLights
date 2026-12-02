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
    CHECK(original.textLabels && original.indicatorStyle == INDICATOR_DOT);
    for (int i = 0; i < LOCK_COUNT; i++) CHECK(!original.lock[i].speak && !original.lock[i].label[0]);
    original.lock[1].speak = TRUE;
    original.popupActiveWindow = TRUE;
    original.taskbarBand = TRUE;
    original.bandOn = BANDON_MAIN;
    wcscpy(original.lock[0].on, L"\x039b");
    original.textLabels = FALSE;
    original.indicatorStyle = INDICATOR_ICON;
    wcscpy(original.lock[0].label, L"\x0391\x0392\x0393");
    wcscpy(original.lock[2].label, L"Scroll");
    CHECK(Settings_Save(&original));
    CHECK(GetFileAttributesW(ini) != INVALID_FILE_ATTRIBUTES);
    CHECK(GetPrivateProfileIntW(L"General", L"TaskbarBand", 0, ini) == 1);
    wchar_t value[16];
    CHECK(GetPrivateProfileStringW(L"General", L"IndicatorStyle", L"", value, ARRAYSIZE(value), ini));
    CHECK(wcscmp(value, L"Icon") == 0);
    CHECK(GetPrivateProfileIntW(L"General", L"TextLabels", 1, ini) == 0);
    /* An empty label means the translated default: no key is stored. */
    CHECK(!GetPrivateProfileStringW(L"Num", L"Label", L"", value, ARRAYSIZE(value), ini));
    Settings_Load(&loaded);
    CHECK(loaded.taskbarBand && loaded.bandOn == BANDON_MAIN);
    CHECK(wcscmp(loaded.lock[0].on, L"\x039b") == 0);
    CHECK(loaded.popupActiveWindow && loaded.lock[1].speak && !loaded.lock[0].speak);
    CHECK(!loaded.textLabels && loaded.indicatorStyle == INDICATOR_ICON);
    CHECK(wcscmp(loaded.lock[0].label, L"\x0391\x0392\x0393") == 0);
    CHECK(wcscmp(loaded.lock[2].label, L"Scroll") == 0 && !loaded.lock[1].label[0]);
    CHECK(wcscmp(Settings_LockLabel(&loaded, 2), L"Scroll") == 0);

    /* Hand-edited values: an unknown style falls back to Dot, spaces are
     * trimmed (all spaces = the default) and long labels are cut to fit. */
    CHECK(WritePrivateProfileStringW(L"General", L"IndicatorStyle", L"Square", ini));
    CHECK(WritePrivateProfileStringW(L"Caps", L"Label", L"  Caps  ", ini));
    CHECK(WritePrivateProfileStringW(L"Num", L"Label", L"   ", ini));
    CHECK(WritePrivateProfileStringW(L"Scroll", L"Label", L"ScrollLockKey", ini));
    Settings_Load(&loaded);
    CHECK(loaded.indicatorStyle == INDICATOR_DOT);
    CHECK(wcscmp(loaded.lock[0].label, L"Caps") == 0 && !loaded.lock[1].label[0]);
    CHECK(wcscmp(loaded.lock[2].label, L"ScrollLo") == 0);
    /* A surrogate pair cut in half at the limit is dropped, not half kept. */
    CHECK(WritePrivateProfileStringW(L"Caps", L"Label", L"1234567\xD83D\xDD12", ini));
    Settings_Load(&loaded);
    CHECK(wcscmp(loaded.lock[0].label, L"1234567") == 0);
    /* Only zero-width or format characters: nothing to see, so the default. */
    CHECK(WritePrivateProfileStringW(L"Caps", L"Label", L"\x200B\x200D \xFEFF\x2060", ini));
    CHECK(WritePrivateProfileStringW(L"Num", L"Label", L"\x200B" L"N", ini));
    Settings_Load(&loaded);
    CHECK(!loaded.lock[0].label[0]);
    CHECK(wcscmp(loaded.lock[1].label, L"\x200B" L"N") == 0);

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
    CHECK(!loaded.textLabels && loaded.indicatorStyle == INDICATOR_ICON);
    CHECK(wcscmp(loaded.lock[2].label, L"Scroll") == 0 && !loaded.lock[1].label[0]);
    puts("Settings save, reload, failed replacement, and retry passed");
    return 0;
}
