#pragma once
#include <windows.h>

/* Brief on-screen pop-up ("Caps Lock On") near the bottom of the screen
 * the mouse is on. The window exists only while visible, and is skipped
 * while a full-screen app, game or presentation is running. */
void Osd_Show(int lock, BOOL on);
void Osd_Close(void);
