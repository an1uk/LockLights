#include <string.h>
#include <wchar.h>
#include <strsafe.h>
#include "lang.h"
#include "app.h"
#include "resource.h"

#define LANG_EN MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US)

/* Native names use \u escapes so the source stays plain ASCII for every
 * compiler. Keep in step with the LANGUAGE lines in src/lang/ *.rc. */
const LangDef LANGS[] = {
    { L"en",    L"English",                                MAKELANGID(LANG_ENGLISH,    SUBLANG_ENGLISH_US) },
    { L"ar",    L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629", MAKELANGID(LANG_ARABIC, SUBLANG_ARABIC_SAUDI_ARABIA) },
    { L"bg",    L"Български", MAKELANGID(LANG_BULGARIAN, SUBLANG_BULGARIAN_BULGARIA) },
    { L"ca",    L"Català",                           MAKELANGID(LANG_CATALAN,    SUBLANG_CATALAN_CATALAN) },
    { L"cs",    L"Čeština",                      MAKELANGID(LANG_CZECH,      SUBLANG_CZECH_CZECH_REPUBLIC) },
    { L"cy",    L"Cymraeg",                                MAKELANGID(LANG_WELSH,      SUBLANG_WELSH_UNITED_KINGDOM) },
    { L"da",    L"Dansk",                                  MAKELANGID(LANG_DANISH,     SUBLANG_DANISH_DENMARK) },
    { L"de",    L"Deutsch",                                MAKELANGID(LANG_GERMAN,     SUBLANG_GERMAN) },
    { L"el",    L"Ελληνικά", MAKELANGID(LANG_GREEK, SUBLANG_GREEK_GREECE) },
    { L"es",    L"Español",                           MAKELANGID(LANG_SPANISH,    SUBLANG_SPANISH_MODERN) },
    { L"et",    L"Eesti",                                  MAKELANGID(LANG_ESTONIAN,   SUBLANG_ESTONIAN_ESTONIA) },
    { L"fi",    L"Suomi",                                  MAKELANGID(LANG_FINNISH,    SUBLANG_FINNISH_FINLAND) },
    { L"fr",    L"Français",                          MAKELANGID(LANG_FRENCH,     SUBLANG_FRENCH) },
    { L"he",    L"\u05E2\u05D1\u05E8\u05D9\u05EA", MAKELANGID(LANG_HEBREW, SUBLANG_HEBREW_ISRAEL) },
    { L"hr",    L"Hrvatski",                               MAKELANGID(LANG_CROATIAN,   SUBLANG_CROATIAN_CROATIA) },
    { L"hu",    L"Magyar",                                 MAKELANGID(LANG_HUNGARIAN,  SUBLANG_HUNGARIAN_HUNGARY) },
    { L"id",    L"Bahasa Indonesia",                       MAKELANGID(LANG_INDONESIAN, SUBLANG_INDONESIAN_INDONESIA) },
    { L"it",    L"Italiano",                               MAKELANGID(LANG_ITALIAN,    SUBLANG_ITALIAN) },
    { L"ja",    L"日本語",                     MAKELANGID(LANG_JAPANESE,   SUBLANG_JAPANESE_JAPAN) },
    { L"ko",    L"한국어",                     MAKELANGID(LANG_KOREAN,     SUBLANG_KOREAN) },
    { L"lt",    L"Lietuvių",                          MAKELANGID(LANG_LITHUANIAN, SUBLANG_LITHUANIAN) },
    { L"lv",    L"Latviešu",                          MAKELANGID(LANG_LATVIAN,    SUBLANG_LATVIAN_LATVIA) },
    { L"nb",    L"Norsk bokmål",                      MAKELANGID(LANG_NORWEGIAN,  SUBLANG_NORWEGIAN_BOKMAL) },
    { L"nl",    L"Nederlands",                             MAKELANGID(LANG_DUTCH,      SUBLANG_DUTCH) },
    { L"pl",    L"Polski",                                 MAKELANGID(LANG_POLISH,     SUBLANG_POLISH_POLAND) },
    { L"pt-BR", L"Português (Brasil)",                MAKELANGID(LANG_PORTUGUESE, SUBLANG_PORTUGUESE_BRAZILIAN) },
    { L"pt-PT", L"Português (Portugal)",             MAKELANGID(LANG_PORTUGUESE, SUBLANG_PORTUGUESE) },
    { L"ro",    L"Română",                      MAKELANGID(LANG_ROMANIAN,   SUBLANG_ROMANIAN_ROMANIA) },
    { L"ru",    L"Русский", MAKELANGID(LANG_RUSSIAN, SUBLANG_RUSSIAN_RUSSIA) },
    { L"sk",    L"Slovenčina",                        MAKELANGID(LANG_SLOVAK,     SUBLANG_SLOVAK_SLOVAKIA) },
    { L"sl",    L"Slovenščina",                  MAKELANGID(LANG_SLOVENIAN,  SUBLANG_SLOVENIAN_SLOVENIA) },
    { L"sr-Latn", L"Srpski (latinica)",                    MAKELANGID(LANG_SERBIAN,    SUBLANG_SERBIAN_SERBIA_LATIN) },
    { L"sv",    L"Svenska",                                MAKELANGID(LANG_SWEDISH,    SUBLANG_SWEDISH) },
    { L"th",    L"ไทย",                     MAKELANGID(LANG_THAI,       SUBLANG_THAI_THAILAND) },
    { L"tr",    L"Türkçe",                       MAKELANGID(LANG_TURKISH,    SUBLANG_TURKISH_TURKEY) },
    { L"uk",    L"Українська", MAKELANGID(LANG_UKRAINIAN, SUBLANG_UKRAINIAN_UKRAINE) },
    { L"vi",    L"Tiếng Việt",                   MAKELANGID(LANG_VIETNAMESE, SUBLANG_VIETNAMESE_VIETNAM) },
    { L"zh-CN", L"简体中文",               MAKELANGID(LANG_CHINESE,    SUBLANG_CHINESE_SIMPLIFIED) },
    { L"zh-TW", L"繁體中文",               MAKELANGID(LANG_CHINESE,    SUBLANG_CHINESE_TRADITIONAL) },
};
const int LANG_COUNT = (int)(sizeof LANGS / sizeof LANGS[0]);

static LANGID g_lang = LANG_EN;

/* Our translation for a Windows language, or 0 if there is none. */
static LANGID Match(LANGID want)
{
    for (int i = 0; i < LANG_COUNT; i++)
        if (LANGS[i].id == want) return want;
    WORD primary = PRIMARYLANGID(want), sub = SUBLANGID(want);
    if (primary == LANG_CHINESE) {
        /* Taiwan, Hong Kong and Macau use Traditional characters. */
        BOOL traditional = sub == SUBLANG_CHINESE_TRADITIONAL || sub == SUBLANG_CHINESE_HONGKONG ||
                           sub == SUBLANG_CHINESE_MACAU;
        return MAKELANGID(LANG_CHINESE, traditional ? SUBLANG_CHINESE_TRADITIONAL : SUBLANG_CHINESE_SIMPLIFIED);
    }    if (primary == LANG_SERBIAN) {
        /* Windows files Croatian, Serbian and Bosnian under one primary
         * language: Croatian for Croatia (and Bosnian Croats), otherwise
         * Serbian in Latin script, which Cyrillic readers also read. */
        BOOL croatian = sub == SUBLANG_CROATIAN_CROATIA || sub == SUBLANG_CROATIAN_BOSNIA_HERZEGOVINA_LATIN;
        return croatian ? MAKELANGID(LANG_CROATIAN, SUBLANG_CROATIAN_CROATIA)
                        : MAKELANGID(LANG_SERBIAN, SUBLANG_SERBIAN_SERBIA_LATIN);
    }

    for (int i = 0; i < LANG_COUNT; i++)
        if (PRIMARYLANGID(LANGS[i].id) == primary) return LANGS[i].id;
    return 0;
}

#ifdef LOCKLIGHTS_LANG_TEST
LANGID Lang_TestMatch(LANGID want) { return Match(want); }
#endif

/* Windows' languages mapped onto our translations: the first language in
 * the user's preferred list (Settings > Time & language) that we have,
 * so e.g. Catalan then Spanish gives Spanish rather than English. */
static LANGID FromWindows(void)
{
    ULONG count = 0, len = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, NULL, &len) && len) {
        wchar_t *names = HeapAlloc(GetProcessHeap(), 0, len * sizeof(wchar_t));
        if (names && GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names, &len)) {
            for (const wchar_t *p = names; *p; p += lstrlenW(p) + 1) {
                LANGID id = Match(LANGIDFROMLCID(LocaleNameToLCID(p, 0)));
                if (id) {
                    HeapFree(GetProcessHeap(), 0, names);
                    return id;
                }
            }
        }
        if (names) HeapFree(GetProcessHeap(), 0, names);
    }
    LANGID id = Match(GetUserDefaultUILanguage());
    return id ? id : LANG_EN;
}

void Lang_Set(const wchar_t *code)
{
    LANGID id = 0;
    for (int i = 0; code && code[0] && i < LANG_COUNT; i++)
        if (lstrcmpiW(code, LANGS[i].code) == 0) id = LANGS[i].id;
    g_lang = id ? id : FromWindows();
    App_ClearStrings();
    /* Mirror every window created from now on (Settings, About, the
     * pop-up), so their layout reads right to left. */
    SetProcessDefaultLayout(Lang_IsRtl() ? LAYOUT_RTL : 0);
}

LANGID Lang_Current(void) { return g_lang; }

void Lang_LockState(wchar_t *text, size_t count, UINT templateId,
                    const wchar_t *name, BOOL on)
{
    /* Translate the punctuation and spacing, and substitute only the two
     * literal %s markers. A translation never becomes a printf format. */
    const wchar_t *pattern = App_Str(templateId);
    const wchar_t *first = wcsstr(pattern, L"%s");
    const wchar_t *second = first ? wcsstr(first + 2, L"%s") : NULL;
    const wchar_t *state = App_Str(on ? IDS_ON : IDS_OFF);
    if (!first || !second) {
        StringCchPrintfW(text, count, L"%s %s", name, state);
        return;
    }
    StringCchPrintfW(text, count, L"%.*s%s%.*s%s%s",
                     (int)(first - pattern), pattern, name,
                     (int)(second - first - 2), first + 2, state, second + 2);
}

BOOL Lang_IsRtl(void)
{
    WORD p = PRIMARYLANGID(g_lang);
    return p == LANG_ARABIC || p == LANG_HEBREW;
}

void Lang_Embed(wchar_t *text, size_t cch)
{
    size_t len = (size_t)lstrlenW(text);
    if (!Lang_IsRtl() || len + 3 > cch) return;
    memmove(text + 1, text, len * sizeof(wchar_t));
    text[0]       = 0x202B; /* RIGHT-TO-LEFT EMBEDDING */
    text[len + 1] = 0x202C; /* POP DIRECTIONAL FORMATTING */
    text[len + 2] = 0;
}

UINT Lang_DrawTextFlags(void) { return Lang_IsRtl() ? DT_RTLREADING : 0; }

UINT Lang_MenuFlags(UINT alignTo)
{
    if (!Lang_IsRtl()) return alignTo;
    UINT swapped = alignTo == TPM_LEFTALIGN ? TPM_RIGHTALIGN
                 : alignTo == TPM_RIGHTALIGN ? TPM_LEFTALIGN : alignTo;
    return swapped | TPM_LAYOUTRTL;
}

void Lang_KeepBitmapsUnmirrored(HDC dc)
{
    if (GetLayout(dc) & LAYOUT_RTL)
        SetLayout(dc, LAYOUT_RTL | LAYOUT_BITMAPORIENTATIONPRESERVED);
}
