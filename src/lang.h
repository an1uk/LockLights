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

/* Format the name and on/off state using the tooltip or pop-up template. */
void Lang_LockState(wchar_t *text, size_t count, UINT templateId,
                    const wchar_t *name, BOOL on);

/* TRUE if the UI language is written right to left (Arabic, Hebrew).
 * Lang_Set then mirrors windows created afterwards (SetProcessDefaultLayout). */
BOOL Lang_IsRtl(void);

/* For right-to-left languages, wrap text in Unicode right-to-left embedding
 * marks (U+202B ... U+202C) so mixed text such as "Caps Lock" + Arabic
 * reads in the right order in any font and any window (DrawText's
 * DT_RTLREADING only works with an Arabic or Hebrew font). No-op otherwise,
 * or if the buffer is too small. */
void Lang_Embed(wchar_t *text, size_t cch);

/* DrawText flag for the UI language's reading order (0 or DT_RTLREADING). */
UINT Lang_DrawTextFlags(void);

/* Flags for TrackPopupMenuEx so menus read in the UI language's direction
 * (alignTo is the side of the anchor the menu lines up with in a left-to-
 * right layout; it is swapped for right to left). */
UINT Lang_MenuFlags(UINT alignTo);

/* Draw icons and bitmaps the right way round in a mirrored window's DC.
 * Mirroring flips bitmaps too, which would turn an "A" back to front. */
void Lang_KeepBitmapsUnmirrored(HDC dc);

#ifdef LOCKLIGHTS_LANG_TEST
/* Tests: the translation Automatic would pick for a Windows language. */
LANGID Lang_TestMatch(LANGID want);
#endif
