#pragma once
#include <windows.h>

enum {
    STYLE_FLAT,   /* solid rounded square                              */
    STYLE_LIT,    /* full-size square shaded like a lit LED             */
    STYLE_GLOW,   /* lit square, slightly smaller, with a soft halo     */
    STYLE_COUNT
};

/* Render a size x size icon: a rounded square in `bg` with `label`
 * centred in `fg`, drawn in one of the STYLE_* looks.
 * Caller owns the returned icon (DestroyIcon). */
HICON Icon_Create(const wchar_t *label, COLORREF bg, COLORREF fg, int size, int style);
