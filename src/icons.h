#pragma once
#include <windows.h>

/* Looks for a lit ("on") icon. */
enum {
    STYLE_FLAT,   /* solid rounded square                              */
    STYLE_LIT,    /* full-size square shaded like a lit LED             */
    STYLE_GLOW,   /* lit square with a bright bloom along its edge      */
    STYLE_COUNT
};

/* Looks for an unlit ("off") icon. */
enum {
    OFF_FLAT,     /* solid square in the off colour                     */
    OFF_UNLIT,    /* dim, recessed LED with a faint glassy reflection    */
    OFF_OUTLINE,  /* hollow square and label, transparent inside        */
    OFF_COUNT
};

typedef struct {
    const wchar_t *onLabel, *offLabel;
    COLORREF onColor, offColor, textColor;
    int      onStyle;     /* STYLE_* */
    int      offStyle;    /* OFF_*   */
    BOOL     darkTaskbar; /* pick shades that suit the taskbar's theme */
} IconPairSpec;

/* Render a lock's size x size "on" and "off" icons: rounded squares with
 * the labels centred. The letter is the anchor: every look shares one
 * geometry, and both icons use the same font size (the smaller fit if
 * the two labels differ in width), so the letter never changes size when
 * the lock toggles. Caller owns both icons (DestroyIcon). */
void Icon_CreatePair(const IconPairSpec *spec, int size, HICON *on, HICON *off);
