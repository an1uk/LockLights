#pragma once
#include <windows.h>

/* UI languages. Each language is a STRINGTABLE in src/lang/<code>.rc,
 * compiled into the exe with its own LANGUAGE id. Strings missing from a
 * translation fall back to English. */

typedef struct {
    const wchar_t *code;   /* settings value, e.g. L"de" */
    const wchar_t *name;   /* native name, e.g. L"Deutsch" */
    LANGID         id;     /* resource language */
} LangDef;

extern const LangDef LANGS[];
extern const int     LANG_COUNT;

/* Choose the UI language: a code from LANGS, or "auto"/"" for Windows'
 * display language (English if it isn't translated). Clears the string
 * cache, so App_Str returns the new language from then on. */
void Lang_Set(const wchar_t *code);

/* The resource language in use. */
LANGID Lang_Current(void);
