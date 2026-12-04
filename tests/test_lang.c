#include <windows.h>
#include <stdio.h>
#include "lang.h"

/* lang.c's other dependencies, unused by matching. */
const wchar_t *App_Str(UINT id) { (void)id; return L""; }
void App_ClearStrings(void) {}

static int failures;

static const wchar_t *CodeOf(LANGID id)
{
    for (int i = 0; i < LANG_COUNT; i++)
        if (LANGS[i].id == id) return LANGS[i].code;
    return L"(none)";
}

/* What Automatic picks for a Windows locale name, as FromWindows does. */
static void Expect(const wchar_t *locale, const wchar_t *code)
{
    LANGID got = Lang_TestMatch(LANGIDFROMLCID(LocaleNameToLCID(locale, 0)));
    const wchar_t *gotCode = got ? CodeOf(got) : L"(none)";
    if (lstrcmpW(gotCode, code) != 0) {
        fwprintf(stderr, L"%ls: expected %ls, got %ls\n", locale, code, gotCode);
        failures++;
    }
}

int main(void)
{
    /* Every translation is its own exact match, with a unique code and id. */
    for (int i = 0; i < LANG_COUNT; i++) {
        if (Lang_TestMatch(LANGS[i].id) != LANGS[i].id) {
            fwprintf(stderr, L"%ls does not match itself\n", LANGS[i].code);
            failures++;
        }
        for (int j = 0; j < i; j++)
            if (LANGS[j].id == LANGS[i].id || lstrcmpiW(LANGS[j].code, LANGS[i].code) == 0) {
                fwprintf(stderr, L"%ls and %ls clash\n", LANGS[j].code, LANGS[i].code);
                failures++;
            }
    }

    Expect(L"en-US", L"en");
    Expect(L"en-GB", L"en");
    Expect(L"de-AT", L"de");
    Expect(L"es-MX", L"es");
    Expect(L"zh-HK", L"zh-TW");
    Expect(L"zh-SG", L"zh-CN");
    Expect(L"cy-GB", L"cy");
    Expect(L"ca-ES", L"ca");
    Expect(L"ca-ES-valencia", L"ca");
    Expect(L"bg-BG", L"bg");
    Expect(L"et-EE", L"et");
    Expect(L"lt-LT", L"lt");
    Expect(L"lv-LV", L"lv");
    Expect(L"ro-RO", L"ro");
    Expect(L"ro-MD", L"ro");
    Expect(L"sk-SK", L"sk");
    Expect(L"sl-SI", L"sl");
    Expect(L"th-TH", L"th");
    Expect(L"vi-VN", L"vi");
    Expect(L"id-ID", L"id");
    /* Croatian, Serbian and Bosnian share primary language 0x1A. */
    Expect(L"hr-HR", L"hr");
    Expect(L"hr-BA", L"hr");
    Expect(L"sr-Latn-RS", L"sr-Latn");
    Expect(L"sr-Cyrl-RS", L"sr-Latn");
    Expect(L"sr-Latn-ME", L"sr-Latn");
    Expect(L"bs-Latn-BA", L"sr-Latn");
    Expect(L"pt-BR", L"pt-BR");
    Expect(L"pt-PT", L"pt-PT");
    Expect(L"sw-KE", L"(none)");

    if (failures) {
        fwprintf(stderr, L"%d language test(s) failed\n", failures);
        return 1;
    }
    wprintf(L"language matching tests passed (%d languages)\n", LANG_COUNT);
    return 0;
}