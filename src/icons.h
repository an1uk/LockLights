#pragma once
#include <windows.h>

/* Looks for a lit ("on") icon. */
enum {
    STYLE_FLAT,   /* solid rounded square                              */
    STYLE_LIT,    /* full-size square shaded like a lit LED             */
    STYLE_GLOW,   /* lit square, slightly smaller, with a soft halo     */
    STYLE_COUNT
};

/* Looks for an unlit ("off") icon. */
enum {
    OFF_FLAT,     /* solid square in the off colour                     */
    OFF_UNLIT,    /* dim, recessed LED with a faint glassy reflection    */
    OFF_OUTLINE,  /* hollow square and label, transparent inside        */
    OFF_COUNT
};

/* Render a size x size "on" icon: a rounded square in `bg` with `label`
 * centred in `fg`. `darkTaskbar` picks a halo (dark) or soft shadow
 * (light) for STYLE_GLOW. Caller owns the returned icon (DestroyIcon). */
HICON Icon_CreateOn(const wchar_t *label, COLORREF bg, COLORREF fg,
                    int size, int style, BOOL darkTaskbar);

/* Render an "off" icon. Unlit and Outline derive their shades from `bg`
 * so they recede into a dark or light taskbar. */
HICON Icon_CreateOff(const wchar_t *label, COLORREF bg, COLORREF fg,
                     int size, int look, BOOL darkTaskbar);
