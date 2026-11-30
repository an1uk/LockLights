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

/* Windows' display language mapped onto our translations. */
static LANGID FromWindows(void)
{
    LANGID ui = GetUserDefaultUILanguage();
    for (int i = 0; i < LANG_COUNT; i++)
        if (LANGS[i].id == ui) return ui;
    WORD primary = PRIMARYLANGID(ui), sub = SUBLANGID(ui);
    if (primary == LANG_CHINESE) {
        /* Taiwan, Hong Kong and Macau use Traditional characters. */
        BOOL traditional = sub == SUBLANG_CHINESE_TRADITIONAL || sub == SUBLANG_CHINESE_HONGKONG ||
                           sub == SUBLANG_CHINESE_MACAU;
        return MAKELANGID(LANG_CHINESE, traditional ? SUBLANG_CHINESE_TRADITIONAL : SUBLANG_CHINESE_SIMPLIFIED);
    }
    for (int i = 0; i < LANG_COUNT; i++)
        if (PRIMARYLANGID(LANGS[i].id) == primary) return LANGS[i].id;
    return LANG_EN;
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
