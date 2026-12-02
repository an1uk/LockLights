#pragma once
#include <windows.h>

/* Light/dark/high-contrast styling for LockLights' own windows.
 *
 * Dark mode follows Windows' app theme (AppsUseLightTheme). High contrast
 * always wins: then nothing is recoloured and the system colours apply. */

/* TRUE when our windows should be dark. */
BOOL Theme_IsDark(void);

/* Ask Windows to draw our popup menus to match (best effort; uses an
 * undocumented uxtheme export and does nothing where it is missing).
 * Call at start-up and when the theme changes. */
void Theme_UpdateMenus(void);

/* Style a dialog and its controls for the current theme: title bar,
 * buttons, combo boxes, edits, links. Call from WM_INITDIALOG and again
 * when the theme changes. */
void Theme_ApplyDialog(HWND dlg);

/* Handle the colour and custom-draw messages a themed dialog needs.
 * Returns TRUE if handled; the dialog procedure must then return *result. */
BOOL Theme_DialogMessage(HWND dlg, UINT msg, WPARAM wp, LPARAM lp, INT_PTR *result);

/* Colours for content we paint ourselves. */
COLORREF Theme_Background(void);
COLORREF Theme_Text(void);
/* The link and accent colour (also the selected page's marker). */
COLORREF Theme_AccentColor(void);
/* A brush of Theme_Background(), owned by this module. */
HBRUSH   Theme_BackgroundBrush(void);
