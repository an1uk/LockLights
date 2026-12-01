#pragma once
#include <windows.h>

/* Experimental taskbar band (band.c): lock indicators with words, drawn on
 * the taskbar(s) beside the notification area. */

/* Settings, display or theme changed: work out which taskbars get a band
 * (Settings.bandOn), then create, place and draw them. FALSE asks for a
 * bounded retry while Explorer's taskbar is unavailable. */
BOOL Band_Sync(const BOOL *states);

/* A lock changed: redraw. Cheap; also starts the bands if needed. */
void Band_Update(const BOOL *states);

/* Remove every band (option off, or exiting). */
void Band_Destroy(void);
