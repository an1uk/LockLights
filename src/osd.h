#pragma once
#include "settings.h"

/* Brief on-screen pop-up ("Caps Lock On") on the screen the mouse (or the
 * active window) is on. Several stack up, one per lock at most: the newest
 * at the chosen position, older ones beside it. Windows exist only while
 * visible, and are skipped while a full-screen app, game or presentation
 * is running (unless `preview`). */
void Osd_Show(int lock, BOOL on, const Settings *settings, BOOL preview);
void Osd_Close(void);

#ifdef LOCKLIGHTS_WINDOW_TEST
/* Tests only: -1 follows Windows' "Animation effects", 0 off, 1 on. */
void Osd_TestAnimations(int mode);
#endif
