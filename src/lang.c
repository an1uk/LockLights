#include "lang.h"
#include "app.h"

#define LANG_EN MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US)

/* Native names use \u escapes so the source stays plain ASCII for every
 * compiler. Keep in step with the LANGUAGE lines in src/lang/ *.rc. */
const LangDef LANGS[] = {
    { L"en",    L"English",                                MAKELANGID(LANG_ENGLISH,    SUBLANG_ENGLISH_US) },
    { L"cs",    L"Čeština",                      MAKELANGID(LANG_CZECH,      SUBLANG_CZECH_CZECH_REPUBLIC) },
    { L"da",    L"Dansk",                                  MAKELANGID(LANG_DANISH,     SUBLANG_DANISH_DENMARK) },
    { L"de",    L"Deutsch",                                MAKELANGID(LANG_GERMAN,     SUBLANG_GERMAN) },
    { L"el",    L"Ελληνικά", MAKELANGID(LANG_GREEK, SUBLANG_GREEK_GREECE) },
    { L"es",    L"Español",                           MAKELANGID(LANG_SPANISH,    SUBLANG_SPANISH_MODERN) },
    { L"fi",    L"Suomi",                                  MAKELANGID(LANG_FINNISH,    SUBLANG_FINNISH_FINLAND) },
    { L"fr",    L"Français",                          MAKELANGID(LANG_FRENCH,     SUBLANG_FRENCH) },
    { L"hu",    L"Magyar",                                 MAKELANGID(LANG_HUNGARIAN,  SUBLANG_HUNGARIAN_HUNGARY) },
    { L"it",    L"Italiano",                               MAKELANGID(LANG_ITALIAN,    SUBLANG_ITALIAN) },
    { L"ja",    L"日本語",                     MAKELANGID(LANG_JAPANESE,   SUBLANG_JAPANESE_JAPAN) },
    { L"ko",    L"한국어",                     MAKELANGID(LANG_KOREAN,     SUBLANG_KOREAN) },
    { L"nb",    L"Norsk bokmål",                      MAKELANGID(LANG_NORWEGIAN,  SUBLANG_NORWEGIAN_BOKMAL) },
    { L"nl",    L"Nederlands",                             MAKELANGID(LANG_DUTCH,      SUBLANG_DUTCH) },
    { L"pl",    L"Polski",                                 MAKELANGID(LANG_POLISH,     SUBLANG_POLISH_POLAND) },
    { L"pt-BR", L"Português (Brasil)",                MAKELANGID(LANG_PORTUGUESE, SUBLANG_PORTUGUESE_BRAZILIAN) },
    { L"ru",    L"Русский", MAKELANGID(LANG_RUSSIAN, SUBLANG_RUSSIAN_RUSSIA) },
    { L"sv",    L"Svenska",                                MAKELANGID(LANG_SWEDISH,    SUBLANG_SWEDISH) },
    { L"tr",    L"Türkçe",                       MAKELANGID(LANG_TURKISH,    SUBLANG_TURKISH_TURKEY) },
    { L"uk",    L"Українська", MAKELANGID(LANG_UKRAINIAN, SUBLANG_UKRAINIAN_UKRAINE) },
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
    }
    for (int i = 0; i < LANG_COUNT; i++)
        if (PRIMARYLANGID(LANGS[i].id) == primary) return LANGS[i].id;
    return 0;
}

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
}

LANGID Lang_Current(void) { return g_lang; }
