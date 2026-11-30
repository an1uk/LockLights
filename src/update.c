/* Update checks and self-update.
 *
 * - Automatic checks are weekly at most (not on every start), and only
 *   while the setting is on. A check is one HTTPS request to the GitHub
 *   API for the latest release's tag.
 * - Installing downloads the release's installer and SHA256SUMS.txt over
 *   HTTPS from github.com, refuses the file unless its SHA-256 matches,
 *   then runs it silently. The installer closes and restarts LockLights.
 * - Everything network-related runs on a worker thread; results are
 *   posted back to the tray window, so the app never stalls. */

#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <strsafe.h>
#include <stdlib.h>
#include <string.h>
#include "update.h"
#include "app.h"
#include "resource.h"

#define API_LATEST   L"https://api.github.com/repos/an1uk/LockLights/releases/latest"
#define DOWNLOAD_URL L"https://github.com/an1uk/LockLights/releases/download/v"
#define RELEASES_URL L"https://github.com/an1uk/LockLights/releases/latest"

#define CHECK_INTERVAL_S (7LL * 24 * 60 * 60)   /* a week */
#define MAX_JSON_BYTES   (1024 * 1024)
#define MAX_SUMS_BYTES   (64 * 1024)
#define MAX_SETUP_BYTES  (32 * 1024 * 1024)

static volatile LONG g_busy;
static HWND    g_notify;
static wchar_t g_latest[32];
static wchar_t g_setupPath[MAX_PATH];

static LONGLONG NowUnix(void)
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart  = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (LONGLONG)(u.QuadPart / 10000000ULL) - 11644473600LL;
}

BOOL Update_Due(void)
{
    if (!g_settings.updateCheck) return FALSE;
    LONGLONG last = Settings_GetLastUpdateCheck(), now = NowUnix();
    if (last <= 0 || last > now) {
        /* First run (or a clock that went backwards): start the clock. */
        Settings_SetLastUpdateCheck(now);
        return FALSE;
    }
    return now - last >= CHECK_INTERVAL_S;
}

const wchar_t *Update_Latest(void) { return g_latest; }

/* ---- HTTPS -------------------------------------------------------------- */

/* GET an https URL into a NUL-terminated buffer (caller frees). Follows
 * HTTPS redirects (release downloads redirect to GitHub's file host). */
static BOOL HttpGet(const wchar_t *url, char **out, DWORD *outLen, DWORD maxLen)
{
    *out = NULL;
    *outLen = 0;

    wchar_t host[256], path[2048];
    URL_COMPONENTS uc;
    ZeroMemory(&uc, sizeof uc);
    uc.dwStructSize     = sizeof uc;
    uc.lpszHostName     = host;
    uc.dwHostNameLength = ARRAYSIZE(host);
    uc.lpszUrlPath      = path;
    uc.dwUrlPathLength  = ARRAYSIZE(path);
    if (!WinHttpCrackUrl(url, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS)
        return FALSE;

    BOOL ok = FALSE;
    HINTERNET s = WinHttpOpen(L"LockLights/" APP_VERSION L" (+https://github.com/an1uk/LockLights)",
                              WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = NULL, r = NULL;
    char *buf = NULL;
    DWORD len = 0;
    if (!s) goto done;
    WinHttpSetTimeouts(s, 15000, 15000, 30000, 60000);
    c = WinHttpConnect(s, host, uc.nPort, 0);
    if (!c) goto done;
    r = WinHttpOpenRequest(c, L"GET", path, NULL, WINHTTP_NO_REFERER,
                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!r) goto done;
    if (!WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", (DWORD)-1L,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(r, NULL))
        goto done;

    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != 200)
        goto done;

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(r, &avail)) goto done;
        if (avail == 0) break;
        if (len + avail > maxLen) goto done;
        char *grown = realloc(buf, (size_t)len + avail + 1);
        if (!grown) goto done;
        buf = grown;
        DWORD read = 0;
        if (!WinHttpReadData(r, buf + len, avail, &read)) goto done;
        len += read;
    }
    if (!buf) buf = calloc(1, 1);
    if (!buf) goto done;
    buf[len] = 0;
    *out = buf;
    *outLen = len;
    buf = NULL;
    ok = TRUE;

done:
    free(buf);
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
}

/* ---- versions ----------------------------------------------------------- */

/* Pull "1.2.3" out of the release JSON's "tag_name": "v1.2.3". */
static BOOL ParseTag(const char *json, wchar_t *tag, size_t cch)
{
    const char *p = strstr(json, "\"tag_name\"");
    if (!p) return FALSE;
    p = strchr(p + 10, ':');
    if (!p) return FALSE;
    p = strchr(p, '"');
    if (!p) return FALSE;
    p++;
    if (*p == 'v' || *p == 'V') p++;
    /* Accept only "N", "N.N" or "N.N.N" (up to 5 digits each). The
     * version becomes part of a download URL and file name, so nothing
     * else may get through. */
    size_t n = 0;
    int parts = 1, digits = 0;
    while (p[n] && p[n] != '"' && n + 1 < cch) {
        if (p[n] >= '0' && p[n] <= '9') {
            if (++digits > 5) return FALSE;
        } else if (p[n] == '.' && digits > 0 && parts < 3) {
            parts++;
            digits = 0;
        } else {
            return FALSE;
        }
        tag[n] = (wchar_t)p[n];
        n++;
    }
    tag[n] = 0;
    return digits > 0 && p[n] == '"';
}

static int CompareVersions(const wchar_t *a, const wchar_t *b)
{
    for (int i = 0; i < 3; i++) {
        long va = wcstol(a, (wchar_t **)&a, 10), vb = wcstol(b, (wchar_t **)&b, 10);
        if (va != vb) return va < vb ? -1 : 1;
        if (*a == L'.') a++;
        if (*b == L'.') b++;
    }
    return 0;
}

static void Finish(int code, BOOL manual)
{
    InterlockedExchange(&g_busy, 0);
    PostMessageW(g_notify, WM_APP_UPDATE, (WPARAM)code, (LPARAM)manual);
}

static DWORD WINAPI CheckThread(LPVOID param)
{
    BOOL manual = (BOOL)(INT_PTR)param;
    int code = UPD_FAILED;
    char *json;
    DWORD n;
    if (HttpGet(API_LATEST, &json, &n, MAX_JSON_BYTES)) {
        wchar_t tag[32];
        if (ParseTag(json, tag, ARRAYSIZE(tag))) {
            if (CompareVersions(tag, L"" APP_VERSION) > 0) {
                StringCchCopyW(g_latest, ARRAYSIZE(g_latest), tag);
                code = UPD_AVAILABLE;
            } else {
                code = UPD_LATEST;
            }
        }
        free(json);
    }
    Finish(code, manual);
    return 0;
}

void Update_Check(HWND notify, BOOL manual)
{
    if (InterlockedExchange(&g_busy, 1)) return;
    g_notify = notify;
    Settings_SetLastUpdateCheck(NowUnix());
    HANDLE t = CreateThread(NULL, 0, CheckThread, (LPVOID)(INT_PTR)manual, 0, NULL);
    if (t) CloseHandle(t);
    else   InterlockedExchange(&g_busy, 0);
}

/* ---- download and verify ------------------------------------------------ */

static BOOL Sha256Hex(const BYTE *data, DWORD len, char hex[65])
{
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    BYTE digest[32];
    BOOL ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
              BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) >= 0 &&
              BCryptHashData(h, (PUCHAR)data, len, 0) >= 0 &&
              BCryptFinishHash(h, digest, sizeof digest, 0) >= 0;
    if (h)   BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return FALSE;
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        hex[i * 2]     = digits[digest[i] >> 4];
        hex[i * 2 + 1] = digits[digest[i] & 15];
    }
    hex[64] = 0;
    return TRUE;
}

/* Find "<64 hex>  <name>" in SHA256SUMS.txt. */
static BOOL FindSum(const char *sums, const char *name, char hex[65])
{
    size_t nameLen = strlen(name);
    for (const char *line = sums; line && *line; ) {
        const char *end = strchr(line, '\n');
        size_t len = end ? (size_t)(end - line) : strlen(line);
        while (len && (line[len - 1] == '\r' || line[len - 1] == ' ')) len--;
        if (len > 66 && len - 66 == nameLen && memcmp(line + 66, name, nameLen) == 0) {
            for (int i = 0; i < 64; i++) {
                char ch = line[i];
                if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')))
                    return FALSE;
                hex[i] = ch;
            }
            hex[64] = 0;
            return TRUE;
        }
        line = end ? end + 1 : NULL;
    }
    return FALSE;
}

static DWORD WINAPI DownloadThread(LPVOID param)
{
    (void)param;
    int code = UPD_DOWNLOAD_FAILED;
    wchar_t name[64], url[256];
    char nameA[64], expect[65], actual[65];
    StringCchPrintfW(name, ARRAYSIZE(name), L"LockLights-%s-setup.exe", g_latest);
    WideCharToMultiByte(CP_ACP, 0, name, -1, nameA, sizeof nameA, NULL, NULL);

    char *sums = NULL, *setup = NULL;
    DWORD sumsLen = 0, setupLen = 0;
    StringCchPrintfW(url, ARRAYSIZE(url), DOWNLOAD_URL L"%s/SHA256SUMS.txt", g_latest);
    if (!HttpGet(url, &sums, &sumsLen, MAX_SUMS_BYTES) || !FindSum(sums, nameA, expect))
        goto done;
    StringCchPrintfW(url, ARRAYSIZE(url), DOWNLOAD_URL L"%s/%s", g_latest, name);
    if (!HttpGet(url, &setup, &setupLen, MAX_SETUP_BYTES) ||
        !Sha256Hex((const BYTE *)setup, setupLen, actual) || lstrcmpiA(actual, expect) != 0)
        goto done;

    wchar_t dir[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, dir);
    if (n == 0 || n >= MAX_PATH) goto done;
    StringCchCatW(dir, MAX_PATH, L"LockLights-update");
    CreateDirectoryW(dir, NULL);
    StringCchPrintfW(g_setupPath, ARRAYSIZE(g_setupPath), L"%s\\%s", dir, name);
    HANDLE f = CreateFileW(g_setupPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) goto done;
    DWORD written = 0;
    BOOL ok = WriteFile(f, setup, setupLen, &written, NULL) && written == setupLen;
    CloseHandle(f);
    if (ok) code = UPD_READY;
    else    DeleteFileW(g_setupPath);

done:
    free(sums);
    free(setup);
    Finish(code, TRUE);
    return 0;
}

void Update_Download(HWND notify)
{
    if (!g_latest[0] || InterlockedExchange(&g_busy, 1)) return;
    g_notify = notify;
    HANDLE t = CreateThread(NULL, 0, DownloadThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    else   InterlockedExchange(&g_busy, 0);
}

/* ---- installing --------------------------------------------------------- */

BOOL Update_IsInstalledCopy(void)
{
    /* The installer puts its uninstaller next to the exe. */
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return FALSE;
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash) return FALSE;
    slash[1] = 0;
    StringCchCatW(path, MAX_PATH, L"unins000.exe");
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

BOOL Update_RunInstaller(void)
{
    if (!g_setupPath[0]) return FALSE;
    /* /SILENT shows progress only. The installer starts LockLights again
     * afterwards (see the [Run] entry for silent installs). */
    HINSTANCE h = ShellExecuteW(NULL, L"open", g_setupPath,
                                L"/SILENT /SUPPRESSMSGBOXES /NORESTART /SP-",
                                NULL, SW_SHOWNORMAL);
    return (INT_PTR)h > 32;
}

void Update_OpenReleasePage(void)
{
    ShellExecuteW(NULL, L"open", RELEASES_URL, NULL, NULL, SW_SHOWNORMAL);
}
