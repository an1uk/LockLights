#pragma once
#include <windows.h>

/* Update checks against the project's GitHub releases.
 *
 * Checks run on a worker thread and report back with WM_APP_UPDATE
 * (wParam = UPD_*, lParam = TRUE for a check the user asked for). */

#define WM_APP_UPDATE (WM_APP + 3)

enum {
    UPD_AVAILABLE,        /* a newer version exists (Update_Latest)          */
    UPD_LATEST,           /* this is the newest version                      */
    UPD_FAILED,           /* the check could not be completed                */
    UPD_READY,            /* installer downloaded and checksum verified      */
    UPD_DOWNLOAD_FAILED   /* download failed or did not match its checksum   */
};

/* TRUE if automatic checks are on and the last check was a week or more
 * ago. The first call after installing only starts the clock. */
BOOL Update_Due(void);

/* Start a check in the background (ignored if one is already running). */
void Update_Check(HWND notify, BOOL manual);

/* Newest version found by the last check ("" if none newer). */
const wchar_t *Update_Latest(void);

/* TRUE if this copy was installed by the installer (so it can update
 * itself); FALSE for portable copies. */
BOOL Update_IsInstalledCopy(void);

/* Download the newest installer and verify it against the release's
 * SHA256SUMS.txt, in the background. Reports UPD_READY or
 * UPD_DOWNLOAD_FAILED. */
void Update_Download(HWND notify);

/* Run the downloaded installer silently. TRUE if it started; the caller
 * then exits so the files can be replaced. */
BOOL Update_RunInstaller(void);

/* Open the latest release page in the browser (portable copies). */
void Update_OpenReleasePage(void);
