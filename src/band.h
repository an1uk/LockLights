#pragma once
#include <windows.h>

/* Experimental taskbar band (band.c): lock indicators with words, drawn on
 * the taskbar left of the notification area. */

/* Create or update the band with the current lock states (and settings).
 * Cheap to call on every change; re-places it if the taskbar moved. */
void Band_Update(const BOOL *states);

/* Remove the band (option off, or exiting). */
void Band_Destroy(void);
