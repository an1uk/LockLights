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

typedef struct {
    const wchar_t *onLabel, *offLabel;
    COLORREF onColor, offColor, textColor;
    int      onStyle;     /* STYLE_* */
    int      offStyle;    /* OFF_*   */
    BOOL     darkTaskbar; /* Glow: halo (dark) or soft shadow (light); off
                             looks pick shades that suit the taskbar     */
    BOOL     matchSize;   /* same label font size in both icons          */
} IconPairSpec;

/* Render a lock's size x size "on" and "off" icons: rounded squares with
 * the labels centred. Effects that need room (Glow's halo, Outline's
 * ring) shrink the label; with matchSize the other icon's label is drawn
 * at the same smaller size. Caller owns both icons (DestroyIcon). */
void Icon_CreatePair(const IconPairSpec *spec, int size, HICON *on, HICON *off);
