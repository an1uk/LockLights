#include "settings.h"
#include "app.h"
#include <strsafe.h>
#include <stdlib.h>

#define RUN_KEY      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define APPROVED_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run"
#define INI_NAME     L"LockLights.ini"

const wchar_t *const STYLE_NAMES[STYLE_COUNT] = { L"Flat", L"Lit", L"Glow" };
const wchar_t *const OFF_NAMES[OFF_COUNT]     = { L"Flat", L"Unlit", L"Outline", L"Struck" };
const wchar_t *const KEEP_NAMES[KEEP_COUNT]   = { L"Any", L"On", L"Off" };
const wchar_t *const POS_NAMES[POS_COUNT]     = { L"Top", L"Third", L"Centre", L"TwoThirds", L"Bottom" };
const wchar_t *const BANDON_NAMES[BANDON_COUNT] = { L"Main", L"All", L"Monitor" };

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

static void ExePath(wchar_t *buf, DWORD cch)
{
    DWORD n = GetModuleFileNameW(NULL, buf, cch);
    if (n == 0 || n >= cch) buf[0] = 0;
}

/* Portable mode if LockLights.ini sits next to the exe, otherwise
 * %APPDATA%\LockLights\LockLights.ini. */
static const wchar_t *IniPath(void)
{
    if (g_ini[0]) return g_ini;

    wchar_t dir[MAX_PATH];
    ExePath(dir, MAX_PATH);
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (slash) {
        slash[1] = 0;
        wchar_t portable[MAX_PATH];
        if (SUCCEEDED(StringCchPrintfW(portable, MAX_PATH, L"%s%s", dir, INI_NAME)) &&
            GetFileAttributesW(portable) != INVALID_FILE_ATTRIBUTES) {
            StringCchCopyW(g_ini, MAX_PATH, portable);
            return g_ini;
        }
    }

    wchar_t appdata[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        /* No APPDATA (very unusual): fall back to the exe folder. */
        StringCchPrintfW(g_ini, MAX_PATH, L"%s%s", dir, INI_NAME);
        return g_ini;
    }
    StringCchPrintfW(g_iniDir, MAX_PATH, L"%s\\LockLights", appdata);
    StringCchPrintfW(g_ini, MAX_PATH, L"%s\\%s", g_iniDir, INI_NAME);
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
static BOOL WriteColor(const wchar_t *section, const wchar_t *key, COLORREF c)
{
    if (c == CLR_INVALID) return WritePrivateProfileStringW(section, key, NULL, IniPath());
    wchar_t b[16];
    StringCchPrintfW(b, 16, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
    return WritePrivateProfileStringW(section, key, b, IniPath());
}

COLORREF Settings_LockColor(const Settings *s, int i)
{
    return s->lock[i].color != CLR_INVALID ? s->lock[i].color : s->onColor;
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
    s->combine     = FALSE;
    s->taskbarBand = FALSE;
    s->bandOn      = BANDON_MAIN;
    s->bandMonitor[0] = s->bandMonitorName[0] = 0;
    s->updateCheck = TRUE;
    StringCchCopyW(s->lang, ARRAYSIZE(s->lang), L"auto");
    for (int i = 0; i < LOCK_COUNT; i++) {
        s->lock[i].show    = LOCKS[i].defShow;
        s->lock[i].hideOff = FALSE;
        s->lock[i].keep    = KEEP_ANY;
        s->lock[i].color   = CLR_INVALID;
        StringCchCopyW(s->lock[i].on,  LABEL_MAX, LOCKS[i].defOn);
        StringCchCopyW(s->lock[i].off, LABEL_MAX, LOCKS[i].defOff);
    }
}

void Settings_Sanitize(Settings *s)
{
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!s->lock[i].on[0])  StringCchCopyW(s->lock[i].on,  LABEL_MAX, LOCKS[i].defOn);
        if (!s->lock[i].off[0]) StringCchCopyW(s->lock[i].off, LABEL_MAX, LOCKS[i].defOff);
        if (!LOCKS[i].canKeep || s->lock[i].keep < 0 || s->lock[i].keep >= KEEP_COUNT)
            s->lock[i].keep = KEEP_ANY;
    }
}

void Settings_Load(Settings *s)
{
    const wchar_t *ini = IniPath();
    Settings_Defaults(s);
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
    s->combine     = GetPrivateProfileIntW(L"General", L"Combine",     s->combine,     ini) != 0;
    s->taskbarBand = GetPrivateProfileIntW(L"General", L"TaskbarBand", s->taskbarBand, ini) != 0;
    GetPrivateProfileStringW(L"General", L"TaskbarBandOn", L"Main", name, 16, ini);
    s->bandOn      = LookupName(name, BANDON_NAMES, BANDON_COUNT, BANDON_MAIN);
    GetPrivateProfileStringW(L"General", L"TaskbarBandMonitor", L"", s->bandMonitor, MON_PATH_MAX, ini);
    GetPrivateProfileStringW(L"General", L"TaskbarBandMonitorName", L"", s->bandMonitorName, MON_NAME_MAX, ini);
    if (s->bandOn == BANDON_MONITOR && !s->bandMonitor[0] && !s->bandMonitorName[0]) s->bandOn = BANDON_MAIN;
    s->updateCheck = GetPrivateProfileIntW(L"General", L"CheckForUpdates", s->updateCheck, ini) != 0;
    GetPrivateProfileStringW(L"General", L"Language", L"auto", s->lang, ARRAYSIZE(s->lang), ini);
    for (int i = 0; i < LOCK_COUNT; i++) {
        LockCfg *c = &s->lock[i];
        c->show    = GetPrivateProfileIntW(LOCKS[i].key, L"Show", c->show, ini) != 0;
        c->hideOff = GetPrivateProfileIntW(LOCKS[i].key, L"HideWhenOff", c->hideOff, ini) != 0;
        c->color   = ReadColor(LOCKS[i].key, L"OnColor", CLR_INVALID);
        GetPrivateProfileStringW(LOCKS[i].key, L"Keep", L"", name, 16, ini);
        c->keep    = LookupName(name, KEEP_NAMES, KEEP_COUNT, KEEP_ANY);
        GetPrivateProfileStringW(LOCKS[i].key, L"OnLabel",  LOCKS[i].defOn,  c->on,  LABEL_MAX, ini);
        GetPrivateProfileStringW(LOCKS[i].key, L"OffLabel", LOCKS[i].defOff, c->off, LABEL_MAX, ini);
    }
    Settings_Sanitize(s);
}

/* Create the INI file if needed. The profile API writes an ANSI file
 * unless the file already starts with a UTF-16 byte-order mark, so create
 * it that way to keep non-ASCII labels (e.g. arrows) intact. */
static void EnsureIniFile(void)
{
    const wchar_t *ini = IniPath();
    if (g_iniDir[0])
        CreateDirectoryW(g_iniDir, NULL); /* fine if it already exists */
    /* OPEN_ALWAYS + size check: an empty file (e.g. one created by hand
     * to switch on portable mode) gets the marker too. */
    HANDLE h = CreateFileW(ini, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size;
        if (GetFileSizeEx(h, &size) && size.QuadPart == 0) {
            static const BYTE bom[2] = { 0xFF, 0xFE };
            DWORD written;
            WriteFile(h, bom, sizeof bom, &written, NULL);
        }
        CloseHandle(h);
    }
}

BOOL Settings_Save(const Settings *s)
{
    const wchar_t *ini = IniPath();
    EnsureIniFile();

    WriteColor(L"General", L"OnColor",   s->onColor);
    WriteColor(L"General", L"OffColor",  s->offColor);
    WriteColor(L"General", L"TextColor", s->textColor);
    if (s->style >= 0 && s->style < STYLE_COUNT)
        WritePrivateProfileStringW(L"General", L"OnStyle", STYLE_NAMES[s->style], ini);
    if (s->offStyle >= 0 && s->offStyle < OFF_COUNT)
        WritePrivateProfileStringW(L"General", L"OffStyle", OFF_NAMES[s->offStyle], ini);
    WritePrivateProfileStringW(L"General", L"ClickToggle", s->clickToggle ? L"1" : L"0", ini);
    WritePrivateProfileStringW(L"General", L"Popup",       s->popup       ? L"1" : L"0", ini);
    WritePrivateProfileStringW(L"General", L"PopupPosition", s->popupPos >= 0 && s->popupPos < POS_COUNT ? POS_NAMES[s->popupPos] : L"Bottom", ini);
    WritePrivateProfileStringW(L"General", L"Combine",     s->combine     ? L"1" : L"0", ini);
    WritePrivateProfileStringW(L"General", L"TaskbarBand", s->taskbarBand ? L"1" : L"0", ini);
    BOOL mon = s->bandOn == BANDON_MONITOR;
    WritePrivateProfileStringW(L"General", L"TaskbarBandOn", s->bandOn >= 0 && s->bandOn < BANDON_COUNT ? BANDON_NAMES[s->bandOn] : L"Main", ini);
    WritePrivateProfileStringW(L"General", L"TaskbarBandMonitor", mon ? s->bandMonitor : NULL, ini);
    WritePrivateProfileStringW(L"General", L"TaskbarBandMonitorName", mon ? s->bandMonitorName : NULL, ini);
    WritePrivateProfileStringW(L"General", L"CheckForUpdates", s->updateCheck ? L"1" : L"0", ini);
    WritePrivateProfileStringW(L"General", L"Language", s->lang, ini);
    /* Remove keys from pre-release builds. */
    WritePrivateProfileStringW(L"General", L"Style", NULL, ini);
    WritePrivateProfileStringW(L"General", L"MatchLabelSize", NULL, ini);
    BOOL ok = TRUE;
    for (int i = 0; i < LOCK_COUNT; i++) {
        const LockCfg *c = &s->lock[i];
        ok &= WritePrivateProfileStringW(LOCKS[i].key, L"Show", c->show ? L"1" : L"0", ini);
        ok &= WritePrivateProfileStringW(LOCKS[i].key, L"HideWhenOff", c->hideOff ? L"1" : L"0", ini);
        if (c->keep > KEEP_ANY && c->keep < KEEP_COUNT)
            ok &= WritePrivateProfileStringW(LOCKS[i].key, L"Keep", KEEP_NAMES[c->keep], ini);
        else
            WritePrivateProfileStringW(LOCKS[i].key, L"Keep", NULL, ini); /* removing a missing key may "fail" */
        if (c->color != CLR_INVALID) ok &= WriteColor(LOCKS[i].key, L"OnColor", c->color);
        else WriteColor(LOCKS[i].key, L"OnColor", CLR_INVALID);
        ok &= WritePrivateProfileStringW(LOCKS[i].key, L"OnLabel",  c->on,  ini);
        ok &= WritePrivateProfileStringW(LOCKS[i].key, L"OffLabel", c->off, ini);
    }
    return ok;
}

LONGLONG Settings_GetLastUpdateCheck(void)
{
    wchar_t b[32];
    GetPrivateProfileStringW(L"General", L"LastUpdateCheck", L"0", b, ARRAYSIZE(b), IniPath());
    return _wcstoi64(b, NULL, 10);
}

void Settings_SetLastUpdateCheck(LONGLONG when)
{
    EnsureIniFile();
    wchar_t b[32];
    StringCchPrintfW(b, ARRAYSIZE(b), L"%lld", when);
    WritePrivateProfileStringW(L"General", L"LastUpdateCheck", b, IniPath());
}

/* ---- Start with Windows ------------------------------------------------ */

static void RunCommand(wchar_t *buf, size_t cch)
{
    wchar_t exe[MAX_PATH];
    ExePath(exe, MAX_PATH);
    StringCchPrintfW(buf, cch, L"\"%s\"", exe);
}

BOOL Autostart_IsEnabled(void)
{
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
    if (enable) {
        wchar_t cmd[MAX_PATH + 3];
        RunCommand(cmd, ARRAYSIZE(cmd));
        LSTATUS st = RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME, REG_SZ,
                                     cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
        /* Clear any "disabled" flag left by Task Manager. */
        RegDeleteKeyValueW(HKEY_CURRENT_USER, APPROVED_KEY, APP_NAME);
        return st == ERROR_SUCCESS;
    }
    LSTATUS st = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME);
    return st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND;
}

void Autostart_Repair(void)
{
    wchar_t cur[MAX_PATH + 3], want[MAX_PATH + 3];
    DWORD size = sizeof cur;
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME, RRF_RT_REG_SZ,
                     NULL, cur, &size) != ERROR_SUCCESS)
        return;
    RunCommand(want, ARRAYSIZE(want));
    if (CompareStringOrdinal(cur, -1, want, -1, TRUE) != CSTR_EQUAL)
        RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME, REG_SZ,
                        want, (DWORD)((wcslen(want) + 1) * sizeof(wchar_t)));
}
