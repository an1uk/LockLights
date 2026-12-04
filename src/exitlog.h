#pragma once
#include <windows.h>

/* A short diary of why LockLights stopped, kept as LockLights.log beside
 * LockLights.ini: one line when it starts, one saying how it closed (the
 * Exit menu, --exit, a close message from another program, Restart
 * Manager, sign-out, an update) and, if it crashes, the exception and
 * where. It holds times and reasons only, never keys or typed text, and
 * stays small (over 64 KB it moves to LockLights.log.old). */

/* Find the log, start a fresh one if it has grown, note the start and
 * catch crashes. `how` says how this copy was started. */
void ExitLog_Init(const char *how);

/* Something worth knowing later that isn't an exit (e.g. Explorer
 * restarted). */
void ExitLog_Note(const char *what);

/* Why LockLights is closing. Only the first reason is kept. */
void ExitLog_Exit(const char *why);

/* The message loop has ended; records an exit nothing explained. */
void ExitLog_Ended(int code);

#ifdef LOCKLIGHTS_WINDOW_TEST
/* Tests: record a made-up exception as a crash would, without crashing. */
void ExitLog_TestCrash(void);
#endif