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
    OFF_STRUCK,   /* flat square with a line struck through the label   */
    OFF_COUNT
};

typedef struct {
    COLORREF onColor, offColor, textColor;
    int      onStyle;       /* STYLE_* */
    int      offStyle;      /* OFF_*   */
    BOOL     darkTaskbar;   /* pick shades that suit the taskbar        */
    BOOL     highContrast;  /* use the colours exactly, no shading      */
} IconLook;

/* Render a lock's size x size "on" and "off" icons: rounded squares with
 * the labels centred. The letter is the anchor: every look shares one
 * geometry and both icons use the same font size, so the letter never
 * changes size when the lock toggles. Caller owns both icons. */
void Icon_CreatePair(const IconLook *look, const wchar_t *onLabel,
                     const wchar_t *offLabel, int size, HICON *on, HICON *off);

/* Grid used to combine n indicators into one icon. */
void Icon_CombinedGrid(int n, int *cols, int *rows);

/* Render n indicators side by side in one size x size icon. states[k]
 * picks the on or off label/look of cell k; onColors[k] is cell k's "on"
 * colour (NULL: look->onColor for all). All cells share one font size
 * (fitted to every on and off label), so nothing jumps on toggle. */
HICON Icon_CreateCombined(const IconLook *look, int n,
                          const wchar_t *const *onLabels,
                          const wchar_t *const *offLabels,
                          const COLORREF *onColors,
                          const BOOL *states, int size);

/* Paint one indicator (its on or off look, matching Icon_CreatePair) as a
 * size x size square at (x, y) of a 32-bpp top-down buffer of straight
 * (non-premultiplied) ARGB pixels, stride pixels wide. Used by the
 * taskbar band, which composes its own window image. */
void Icon_PaintIndicator(DWORD *dst, int stride, int x, int y, int size,
                         const IconLook *look, const wchar_t *onLabel,
                         const wchar_t *offLabel, BOOL on);

/* Paint a round indicator light, size x size at (x, y) of a straight-ARGB
 * buffer like Icon_PaintIndicator: lit = a solid disc in `color`; unlit =
 * a ring in `color` with a faint fill, so on and off differ in shape as
 * well as colour. */
void Icon_PaintDot(DWORD *dst, int stride, int x, int y, int size,
                   COLORREF color, BOOL lit);

/* The same as a size x size icon (caller destroys it). */
HICON Icon_CreateDot(int size, COLORREF color, BOOL lit);

/* `fg`, made lighter (on a dark background) or darker (on a light one)
 * just enough to reach a contrast ratio of `ratio` against `bg`, keeping
 * its hue. */
COLORREF Icon_LegibleColor(COLORREF fg, COLORREF bg, float ratio);

/* A dim grey that reads as "off" on background `bg`. */
COLORREF Icon_DimColor(COLORREF bg);
