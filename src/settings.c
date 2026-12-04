#include "settings.h"
#include "app.h"
#include "resource.h"
#include <strsafe.h>
#include <appmodel.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdlib.h>
#include <string.h>

#define RUN_KEY      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define APPROVED_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run"
#define INI_NAME     L"LockLights.ini"

const wchar_t *const STYLE_NAMES[STYLE_COUNT] = { L"Flat", L"Lit", L"Glow" };
const wchar_t *const OFF_NAMES[OFF_COUNT]     = { L"Flat", L"Unlit", L"Outline", L"Struck" };
const wchar_t *const KEEP_NAMES[KEEP_COUNT]   = { L"Any", L"On", L"Off" };
const wchar_t *const POS_NAMES[POS_COUNT]     = { L"Top", L"Third", L"Centre", L"TwoThirds", L"Bottom" };
const wchar_t *const BANDON_NAMES[BANDON_COUNT] = { L"Main", L"All", L"Monitor" };
const wchar_t *const INDICATOR_NAMES[INDICATOR_COUNT] = { L"Dot", L"Icon" };

/* Index of `name` in `names`, or `def` if it is not there. */
static int LookupName(const wchar_t *name, const wchar_t *const *names, int count, int def)
{
    for (int k = 0; k < count; k++)
        if (CompareStringOrdinal(name, -1, names[k], -1, TRUE) == CSTR_EQUAL)
            return k;
    return def;
}

static wchar_t g_ini[MAX_PATH];
static wchar_t g_iniDir[MAX_PATH];
static SRWLOCK g_iniWriteLock = SRWLOCK_INIT;

static void ExePath(wchar_t *buf, DWORD cch)
{
    DWORD n = GetModuleFileNameW(NULL, buf, cch);
    if (n == 0 || n >= cch) buf[0] = 0;
}

/* The folder Windows keeps for `id` (Roaming or Local AppData). Asked of
 * Windows itself, which follows folder redirection and can't be pointed
 * elsewhere through this process's environment. Test builds read the
 * environment variable instead, so tests can use a scratch profile. */
static BOOL KnownFolder(REFKNOWNFOLDERID id, const wchar_t *envName, wchar_t *out, DWORD cch)
{
    out[0] = 0;
#if defined(LOCKLIGHTS_WINDOW_TEST) || defined(LOCKLIGHTS_SETTINGS_TEST)
    (void)id;
    DWORD n = GetEnvironmentVariableW(envName, out, cch);
    if (n && n < cch) return TRUE;
    out[0] = 0;
    return FALSE;
#else
    (void)envName;
    PWSTR path = NULL;
    BOOL ok = SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, NULL, &path)) &&
              SUCCEEDED(StringCchCopyW(out, cch, path));
    CoTaskMemFree(path);
    if (!ok) out[0] = 0;
    return ok;
#endif
}

/* Portable mode if LockLights.ini sits next to the exe, otherwise
 * %APPDATA%\LockLights\LockLights.ini. */
static const wchar_t *IniPath(void)
{
    if (g_ini[0]) return g_ini;

    if (STORE_EDITION) {
        wchar_t local[MAX_PATH], family[MAX_PATH];
        UINT32 len = ARRAYSIZE(family);
        if (!KnownFolder(&FOLDERID_LocalAppData, L"LOCALAPPDATA", local, ARRAYSIZE(local))) return g_ini;
        LONG result = GetCurrentPackageFamilyName(&len, family);
        HRESULT pathResult;
        if (result == ERROR_SUCCESS)
            pathResult = StringCchPrintfW(g_iniDir, MAX_PATH, L"%s\\Packages\\%s\\LocalState", local, family);
        else if (result == APPMODEL_ERROR_NO_PACKAGE)
            pathResult = StringCchPrintfW(g_iniDir, MAX_PATH, L"%s\\LockLightsStore", local);
        else return g_ini;
        if (FAILED(pathResult) || FAILED(StringCchPrintfW(g_ini, MAX_PATH, L"%s\\%s", g_iniDir, INI_NAME)))
            g_ini[0] = g_iniDir[0] = 0;
        return g_ini;
    }

    wchar_t dir[MAX_PATH];
    ExePath(dir, MAX_PATH);
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (slash) {
        slash[1] = 0;
        wchar_t portable[MAX_PATH];
        if (SUCCEEDED(StringCchPrintfW(portable, MAX_PATH, L"%s%s", dir, INI_NAME))) {
            DWORD attr = GetFileAttributesW(portable);
            if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
                StringCchCopyW(g_ini, MAX_PATH, portable);
                return g_ini;
            }
        }
    } else dir[0] = 0;

    wchar_t appdata[MAX_PATH];
    if (!KnownFolder(&FOLDERID_RoamingAppData, L"APPDATA", appdata, MAX_PATH)) {
        /* No AppData folder (very unusual): fall back to the exe folder. */
        if (dir[0]) StringCchPrintfW(g_ini, MAX_PATH, L"%s%s", dir, INI_NAME);
        return g_ini;
    }
    if (FAILED(StringCchPrintfW(g_iniDir, MAX_PATH, L"%s\\LockLights", appdata)) ||
        FAILED(StringCchPrintfW(g_ini, MAX_PATH, L"%s\\%s", g_iniDir, INI_NAME)))
        g_ini[0] = g_iniDir[0] = 0;
    return g_ini;
}

static COLORREF ReadColor(const wchar_t *section, const wchar_t *key, COLORREF def)
{
    wchar_t b[16];
    GetPrivateProfileStringW(section, key, L"", b, 16, IniPath());
    if (b[0] != L'#' || wcslen(b) != 7) return def;
    wchar_t *end;
    unsigned long v = wcstoul(b + 1, &end, 16);
    if (*end) return def;
    return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}

/* CLR_INVALID removes the key (no colour of its own). */
static BOOL WriteKey(const wchar_t *ini, const wchar_t *section, const wchar_t *key, const wchar_t *value)
{
    if (!value) {
        wchar_t existing[2];
        if (!GetPrivateProfileStringW(section, key, L"", existing, ARRAYSIZE(existing), ini)) return TRUE;
    }
    return WritePrivateProfileStringW(section, key, value, ini);
}

static BOOL WriteColor(const wchar_t *ini, const wchar_t *section, const wchar_t *key, COLORREF c)
{
    if (c == CLR_INVALID) return WriteKey(ini, section, key, NULL);
    wchar_t b[16];
    StringCchPrintfW(b, 16, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
    return WriteKey(ini, section, key, b);
}

COLORREF Settings_LockColor(const Settings *s, int i)
{
    return s->lock[i].color != CLR_INVALID ? s->lock[i].color : s->onColor;
}

const wchar_t *Settings_LockLabel(const Settings *s, int i)
{
    return s->lock[i].label[0] ? s->lock[i].label : App_Str(IDS_TEXT_LABEL_BASE + (UINT)i);
}

/* Characters that draw nothing: spaces, zero-width and format marks. */
static BOOL InvisibleChar(wchar_t c)
{
    return c == L' ' || c == L'\t' || c == 0x00A0 || c == 0x00AD || c == 0x034F
        || c == 0x180E || (c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F)
        || (c >= 0x205F && c <= 0x206F) || c == 0x3000
        || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF;
}

/* Trim spaces from a text label, and never leave half a surrogate pair
 * where a long value was cut to fit. A label with nothing visible (only
 * spaces or zero-width marks) means "the default": it would otherwise
 * show as a light with no text. */
static void TidyTextLabel(wchar_t *t)
{
    size_t n = 0;
    while (n < TEXT_LABEL_MAX - 1 && t[n]) n++;
    t[n] = 0;
    if (n && IS_HIGH_SURROGATE(t[n - 1])) t[--n] = 0;
    while (n && (t[n - 1] == L' ' || t[n - 1] == L'\t')) t[--n] = 0;
    size_t lead = 0;
    while (t[lead] == L' ' || t[lead] == L'\t') lead++;
    if (lead) memmove(t, t + lead, (n - lead + 1) * sizeof *t);
    BOOL visible = FALSE;
    for (size_t i = 0; t[i] && !visible; i++) visible = !InvisibleChar(t[i]);
    if (!visible) t[0] = 0;
}

void Settings_Defaults(Settings *s)
{
    s->onColor   = DEFAULT_ON_COLOR;
    s->offColor  = DEFAULT_OFF_COLOR;
    s->textColor = DEFAULT_TEXT_COLOR;
    s->style     = STYLE_LIT;
    s->offStyle  = OFF_UNLIT;
    s->clickToggle = FALSE;
    s->popup       = FALSE;
    s->popupPos    = POS_BOTTOM;
    s->popupActiveWindow = FALSE;
    s->combine     = FALSE;
    s->taskbarBand = FALSE;
    s->taskButton  = FALSE;
    s->bandOn      = BANDON_MAIN;
    s->bandMonitor[0] = s->bandMonitorName[0] = 0;
    s->textLabels  = TRUE;
    s->indicatorStyle = INDICATOR_DOT;
    s->updateCheck = !STORE_EDITION;
    StringCchCopyW(s->lang, ARRAYSIZE(s->lang), L"auto");
    for (int i = 0; i < LOCK_COUNT; i++) {
        s->lock[i].show    = LOCKS[i].defShow;
        s->lock[i].hideOff = FALSE;
        s->lock[i].speak = FALSE;
        s->lock[i].keep    = KEEP_ANY;
        s->lock[i].color   = CLR_INVALID;
        StringCchCopyW(s->lock[i].on,  LABEL_MAX, LOCKS[i].defOn);
        StringCchCopyW(s->lock[i].off, LABEL_MAX, LOCKS[i].defOff);
        s->lock[i].label[0] = 0;
    }
}

void Settings_Sanitize(Settings *s)
{
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!s->lock[i].on[0])  StringCchCopyW(s->lock[i].on,  LABEL_MAX, LOCKS[i].defOn);
        if (!s->lock[i].off[0]) StringCchCopyW(s->lock[i].off, LABEL_MAX, LOCKS[i].defOff);
        if (!LOCKS[i].canKeep || s->lock[i].keep < 0 || s->lock[i].keep >= KEEP_COUNT)
            s->lock[i].keep = KEEP_ANY;
        TidyTextLabel(s->lock[i].label);
    }
    if (s->indicatorStyle < 0 || s->indicatorStyle >= INDICATOR_COUNT)
        s->indicatorStyle = INDICATOR_DOT;
}

void Settings_Load(Settings *s)
{
    const wchar_t *ini = IniPath();
    Settings_Defaults(s);
    if (!ini[0]) return;
    s->onColor   = ReadColor(L"General", L"OnColor",   s->onColor);
    s->offColor  = ReadColor(L"General", L"OffColor",  s->offColor);
    s->textColor = ReadColor(L"General", L"TextColor", s->textColor);
    wchar_t name[16];
    GetPrivateProfileStringW(L"General", L"OnStyle", L"", name, 16, ini);
    s->style = LookupName(name, STYLE_NAMES, STYLE_COUNT, s->style);
    GetPrivateProfileStringW(L"General", L"OffStyle", L"", name, 16, ini);
    s->offStyle = LookupName(name, OFF_NAMES, OFF_COUNT, s->offStyle);
    s->clickToggle = GetPrivateProfileIntW(L"General", L"ClickToggle", s->clickToggle, ini) != 0;
    s->popup       = GetPrivateProfileIntW(L"General", L"Popup",       s->popup,       ini) != 0;
    GetPrivateProfileStringW(L"General", L"PopupPosition", L"Bottom", name, 16, ini);
    s->popupPos    = LookupName(name, POS_NAMES, POS_COUNT, POS_BOTTOM);
    s->popupActiveWindow = GetPrivateProfileIntW(L"General", L"PopupActiveWindow", 0, ini) != 0;
    s->combine     = GetPrivateProfileIntW(L"General", L"Combine",     s->combine,     ini) != 0;
    s->taskbarBand = GetPrivateProfileIntW(L"General", L"TaskbarBand", s->taskbarBand, ini) != 0;
    GetPrivateProfileStringW(L"General", L"TaskbarBandOn", L"Main", name, 16, ini);
    s->bandOn      = LookupName(name, BANDON_NAMES, BANDON_COUNT, BANDON_MAIN);
    GetPrivateProfileStringW(L"General", L"TaskbarBandMonitor", L"", s->bandMonitor, MON_PATH_MAX, ini);
    GetPrivateProfileStringW(L"General", L"TaskbarBandMonitorName", L"", s->bandMonitorName, MON_NAME_MAX, ini);
    if (s->bandOn == BANDON_MONITOR && !s->bandMonitor[0] && !s->bandMonitorName[0]) s->bandOn = BANDON_MAIN;
    s->textLabels  = GetPrivateProfileIntW(L"General", L"TextLabels", s->textLabels, ini) != 0;
    GetPrivateProfileStringW(L"General", L"IndicatorStyle", L"", name, 16, ini);
    s->indicatorStyle = LookupName(name, INDICATOR_NAMES, INDICATOR_COUNT, s->indicatorStyle);
    s->updateCheck = GetPrivateProfileIntW(L"General", L"CheckForUpdates", s->updateCheck, ini) != 0;
    if (STORE_EDITION) {
        s->taskbarBand = s->updateCheck = FALSE;
        s->taskButton = GetPrivateProfileIntW(L"General", L"TaskbarButton", 0, ini) != 0;
    }
    GetPrivateProfileStringW(L"General", L"Language", L"auto", s->lang, ARRAYSIZE(s->lang), ini);
    for (int i = 0; i < LOCK_COUNT; i++) {
        LockCfg *c = &s->lock[i];
        c->show    = GetPrivateProfileIntW(LOCKS[i].key, L"Show", c->show, ini) != 0;
        c->hideOff = GetPrivateProfileIntW(LOCKS[i].key, L"HideWhenOff", c->hideOff, ini) != 0;
        c->speak = GetPrivateProfileIntW(LOCKS[i].key, L"Speak", 0, ini) != 0;
        c->color   = ReadColor(LOCKS[i].key, L"OnColor", CLR_INVALID);
        GetPrivateProfileStringW(LOCKS[i].key, L"Keep", L"", name, 16, ini);
        c->keep    = LookupName(name, KEEP_NAMES, KEEP_COUNT, KEEP_ANY);
        GetPrivateProfileStringW(LOCKS[i].key, L"OnLabel",  LOCKS[i].defOn,  c->on,  LABEL_MAX, ini);
        GetPrivateProfileStringW(LOCKS[i].key, L"OffLabel", LOCKS[i].defOff, c->off, LABEL_MAX, ini);
        GetPrivateProfileStringW(LOCKS[i].key, L"Label", L"", c->label, TEXT_LABEL_MAX, ini);
    }
    Settings_Sanitize(s);
}

/* Create the INI file if needed. The profile API writes an ANSI file
 * unless the file already starts with a UTF-16 byte-order mark, so create
 * it that way to keep non-ASCII labels (e.g. arrows) intact. */
static BOOL EnsureIniFile(const wchar_t *ini)
{
    if (!ini[0]) return FALSE;
    /* OPEN_ALWAYS + size check: an empty file (e.g. one created by hand
     * to switch on portable mode) gets the marker too. */
    HANDLE h = CreateFileW(ini, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    LARGE_INTEGER size;
    BOOL ok = GetFileSizeEx(h, &size);
    if (ok && size.QuadPart == 0) {
        static const BYTE bom[2] = { 0xFF, 0xFE };
        DWORD written;
        ok = WriteFile(h, bom, sizeof bom, &written, NULL) && written == sizeof bom;
    }
    CloseHandle(h);
    return ok;
}

static BOOL WriteSettings(const wchar_t *ini, const Settings *s)
{
    const wchar_t *general = L"General";
    BOOL ok = WriteColor(ini, general, L"OnColor", s->onColor);
    ok &= WriteColor(ini, general, L"OffColor", s->offColor);
    ok &= WriteColor(ini, general, L"TextColor", s->textColor);
    if (s->style >= 0 && s->style < STYLE_COUNT)
        ok &= WriteKey(ini, general, L"OnStyle", STYLE_NAMES[s->style]);
    if (s->offStyle >= 0 && s->offStyle < OFF_COUNT)
        ok &= WriteKey(ini, general, L"OffStyle", OFF_NAMES[s->offStyle]);
    ok &= WriteKey(ini, general, L"ClickToggle", s->clickToggle ? L"1" : L"0");
    ok &= WriteKey(ini, general, L"Popup", s->popup ? L"1" : L"0");
    ok &= WriteKey(ini, general, L"PopupActiveWindow", s->popupActiveWindow ? L"1" : L"0");
    ok &= WriteKey(ini, general, L"PopupPosition", s->popupPos >= 0 && s->popupPos < POS_COUNT ? POS_NAMES[s->popupPos] : L"Bottom");
    ok &= WriteKey(ini, general, L"Combine", s->combine ? L"1" : L"0");
    ok &= WriteKey(ini, general, L"TaskbarBand", s->taskbarBand ? L"1" : L"0");
    if (STORE_EDITION) ok &= WriteKey(ini, general, L"TaskbarButton", s->taskButton ? L"1" : L"0");
    BOOL mon = s->bandOn == BANDON_MONITOR;
    ok &= WriteKey(ini, general, L"TaskbarBandOn", s->bandOn >= 0 && s->bandOn < BANDON_COUNT ? BANDON_NAMES[s->bandOn] : L"Main");
    ok &= WriteKey(ini, general, L"TaskbarBandMonitor", mon ? s->bandMonitor : NULL);
    ok &= WriteKey(ini, general, L"TaskbarBandMonitorName", mon ? s->bandMonitorName : NULL);
    ok &= WriteKey(ini, general, L"TextLabels", s->textLabels ? L"1" : L"0");
    ok &= WriteKey(ini, general, L"IndicatorStyle", s->indicatorStyle >= 0 && s->indicatorStyle < INDICATOR_COUNT
                                                    ? INDICATOR_NAMES[s->indicatorStyle] : INDICATOR_NAMES[INDICATOR_DOT]);
    ok &= WriteKey(ini, general, L"CheckForUpdates", s->updateCheck ? L"1" : L"0");
    ok &= WriteKey(ini, general, L"Language", s->lang);
    /* Remove keys from pre-release builds. */
    ok &= WriteKey(ini, general, L"Style", NULL);
    ok &= WriteKey(ini, general, L"MatchLabelSize", NULL);
    for (int i = 0; i < LOCK_COUNT; i++) {
        const LockCfg *c = &s->lock[i];
        const wchar_t *key = LOCKS[i].key;
        const wchar_t *keep = c->keep > KEEP_ANY && c->keep < KEEP_COUNT ? KEEP_NAMES[c->keep] : NULL;
        ok &= WriteKey(ini, key, L"Show", c->show ? L"1" : L"0");
        ok &= WriteKey(ini, key, L"HideWhenOff", c->hideOff ? L"1" : L"0");
        ok &= WriteKey(ini, key, L"Speak", c->speak ? L"1" : L"0");
        ok &= WriteKey(ini, key, L"Keep", keep);
        ok &= WriteColor(ini, key, L"OnColor", c->color);
        ok &= WriteKey(ini, key, L"OnLabel", c->on);
        ok &= WriteKey(ini, key, L"OffLabel", c->off);
        /* Only what the user typed, so the default follows the language. */
        ok &= WriteKey(ini, key, L"Label", c->label[0] ? c->label : NULL);
    }
    return ok;
}

static BOOL SaveIni(const wchar_t *ini, const Settings *s)
{
    wchar_t dir[MAX_PATH], staged[MAX_PATH];
    StringCchCopyW(dir, ARRAYSIZE(dir), ini);
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (!slash) return FALSE;
    slash[1] = 0;
    if (g_iniDir[0]) CreateDirectoryW(g_iniDir, NULL);

    DWORD attrs = GetFileAttributesW(ini);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return FALSE;
    } else if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)) return FALSE;

    if (!GetTempFileNameW(dir, L"LLS", 0, staged)) return FALSE;
    /* Copy the old file so unknown keys and the update timestamp survive. */
    BOOL ok = (attrs == INVALID_FILE_ATTRIBUTES || CopyFileW(ini, staged, FALSE)) &&
              EnsureIniFile(staged) && WriteSettings(staged, s);
    WritePrivateProfileStringW(NULL, NULL, NULL, staged);
    if (ok) ok = MoveFileExW(staged, ini, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (ok) WritePrivateProfileStringW(NULL, NULL, NULL, ini);
    else    DeleteFileW(staged);
    return ok;
}

BOOL Settings_Save(const Settings *s)
{
    AcquireSRWLockExclusive(&g_iniWriteLock);
    BOOL ok = SaveIni(IniPath(), s);
    ReleaseSRWLockExclusive(&g_iniWriteLock);
    return ok;
}

LONGLONG Settings_GetLastUpdateCheck(void)
{
    const wchar_t *ini = IniPath();
    if (!ini[0]) return 0;
    wchar_t b[32];
    GetPrivateProfileStringW(L"General", L"LastUpdateCheck", L"0", b, ARRAYSIZE(b), ini);
    return _wcstoi64(b, NULL, 10);
}

void Settings_SetLastUpdateCheck(LONGLONG when)
{
    wchar_t b[32];
    StringCchPrintfW(b, ARRAYSIZE(b), L"%lld", when);
    AcquireSRWLockExclusive(&g_iniWriteLock);
    const wchar_t *ini = IniPath();
    if (g_iniDir[0]) CreateDirectoryW(g_iniDir, NULL);
    if (EnsureIniFile(ini)) WriteKey(ini, L"General", L"LastUpdateCheck", b);
    ReleaseSRWLockExclusive(&g_iniWriteLock);
}

BOOL Settings_DataFile(const wchar_t *name, wchar_t *out, size_t cch)
{
    out[0] = 0;
    const wchar_t *ini = IniPath();
    const wchar_t *slash = ini[0] ? wcsrchr(ini, L'\\') : NULL;
    if (!slash) return FALSE;
    if (FAILED(StringCchCopyNW(out, cch, ini, (size_t)(slash - ini) + 1))) { out[0] = 0; return FALSE; }
    if (g_iniDir[0]) CreateDirectoryW(g_iniDir, NULL);
    if (FAILED(StringCchCatW(out, cch, name))) { out[0] = 0; return FALSE; }
    return TRUE;
}

/* ---- Start with Windows ------------------------------------------------ */

static BOOL RunCommand(wchar_t *buf, size_t cch)
{
    wchar_t exe[MAX_PATH];
    ExePath(exe, MAX_PATH);
    return exe[0] && SUCCEEDED(StringCchPrintfW(buf, cch, L"\"%s\" --startup", exe));
}

BOOL Autostart_IsEnabled(void)
{
    if (STORE_EDITION) return FALSE;  /* Windows manages the packaged startup task. */
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME, RRF_RT_REG_SZ,
                     NULL, NULL, NULL) != ERROR_SUCCESS)
        return FALSE;

    /* Task Manager / Settings > Startup apps can disable the entry without
     * removing it; an odd first byte in StartupApproved means disabled. */
    BYTE data[12];
    DWORD size = sizeof data;
    if (RegGetValueW(HKEY_CURRENT_USER, APPROVED_KEY, APP_NAME, RRF_RT_REG_BINARY,
                     NULL, data, &size) == ERROR_SUCCESS && size > 0 && (data[0] & 1))
        return FALSE;
    return TRUE;
}

BOOL Autostart_Set(BOOL enable)
{
    if (STORE_EDITION) return !enable;
    if (enable) {
        wchar_t cmd[MAX_PATH + 16];
        if (!RunCommand(cmd, ARRAYSIZE(cmd))) return FALSE;
        LSTATUS st = RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME, REG_SZ,
                                     cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
        /* Clear any "disabled" flag left by Task Manager. */
        if (st != ERROR_SUCCESS) return FALSE;
        st = RegDeleteKeyValueW(HKEY_CURRENT_USER, APPROVED_KEY, APP_NAME);
        return st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND || Autostart_IsEnabled();
    }
    LSTATUS st = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME);
    return st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND;
}

void Autostart_Repair(void)
{
    if (STORE_EDITION) return;
    wchar_t cur[MAX_PATH + 16];
    DWORD size = sizeof cur;
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME, RRF_RT_REG_SZ,
                     NULL, cur, &size) != ERROR_SUCCESS)
        return;
    /* A manual launch of a second copy must not take over a working entry. */
    int argc;
    wchar_t **argv = CommandLineToArgvW(cur, &argc);
    if (!argv) return;
    BOOL missing = FALSE;
    if (argc > 0 && argv[0][0]) {
        DWORD attrs = GetFileAttributesW(argv[0]);
        DWORD err = attrs == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_SUCCESS;
        missing = err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND;
    }
    LocalFree(argv);
    if (missing) {
        wchar_t want[MAX_PATH + 16];
        if (RunCommand(want, ARRAYSIZE(want)))
            RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME, REG_SZ,
                            want, (DWORD)((wcslen(want) + 1) * sizeof(wchar_t)));
    }
}
