/* Native Settings and About windows. The optional Store taskbar button
 * is the real Settings window, minimised while the user is elsewhere. */

#define COBJMACROS
#include <string.h>
#include <windows.h>
#include <oleacc.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <strsafe.h>
#include "app.h"
#include "icons.h"
#include "osd.h"
#include "lang.h"
#include "theme.h"
#include "resource.h"

#define PRESET_COUNT  4 /* green, blue, amber, Windows accent */
#define HEADING_COUNT 6

/* The Store build has no taskbar band, and the Dock add-on comes only
 * with the GitHub installer, so its Taskbar page says less. */
#ifdef LOCKLIGHTS_STORE
#define TASKBAR_PAGE_STR IDS_PAGE_TASKBAR_STORE
#define TLABEL_HINT_STR  IDS_TLABEL_HINT_STORE
#else
#define TASKBAR_PAGE_STR IDS_PAGE_TASKBAR
#define TLABEL_HINT_STR  IDS_TLABEL_HINT
#endif

/* The colour presets (the fourth is the Windows accent colour). Blue and
 * amber stay distinct from the grey "off" icons for people who cannot
 * easily tell green apart. */
static const COLORREF PRESETS[3] = {
    DEFAULT_ON_COLOR,          /* green */
    RGB(0x2F, 0x81, 0xF7),     /* blue  */
    RGB(0xC9, 0x7A, 0x0A),     /* amber */
};

static HWND     g_dlg;
static Settings g_edit;      /* working copy shown in the dialog */
static BOOL     g_loading;   /* ignore change notifications while filling */
static BOOL     g_reopen;    /* Apply changed the reading direction        */
static COLORREF g_custom[16];
static HFONT    g_headingFont;
static HFONT    g_navBoldFont; /* the selected page's title */
static IAccPropServices *g_acc;
static BOOL g_comInitialized, g_fitOnRestore;
static BOOL g_soundHelp, g_recheckSpeech;

/* ---- shared helpers ------------------------------------------------------ */

static void Check(HWND d, int id, BOOL on)
{
    CheckDlgButton(d, id, on ? BST_CHECKED : BST_UNCHECKED);
}

static BOOL Checked(HWND d, int id)
{
    return IsDlgButtonChecked(d, id) == BST_CHECKED;
}

/* The dialog font with another weight and size (percent). */
static HFONT DeriveFont(HWND d, int weight, int scalePct)
{
    LOGFONTW lf;
    HFONT base = (HFONT)SendMessageW(d, WM_GETFONT, 0, 0);
    if (!base || !GetObjectW(base, sizeof lf, &lf)) return NULL;
    lf.lfWeight = weight;
    lf.lfHeight = MulDiv(lf.lfHeight, scalePct, 100);
    return CreateFontIndirectW(&lf);
}

/* Route theme messages; TRUE if the dialog procedure should return *ret. */
static BOOL ThemeMessage(HWND d, UINT msg, WPARAM wp, LPARAM lp, INT_PTR *ret)
{
    INT_PTR r;
    if (!Theme_DialogMessage(d, msg, wp, lp, &r)) return FALSE;
    if (msg == WM_NOTIFY) {
        /* Notification results go through DWLP_MSGRESULT in dialogs. */
        SetWindowLongPtrW(d, DWLP_MSGRESULT, r);
        *ret = TRUE;
    } else {
        *ret = r;   /* WM_CTLCOLOR*: the brush itself */
    }
    return TRUE;
}

/* A SysLink's text: the translated words wrapped in a link. */
static void SetLinkText(HWND d, int id, const wchar_t *href, const wchar_t *text)
{
    wchar_t buf[512];
    if (href) StringCchPrintfW(buf, ARRAYSIZE(buf), L"<a href=\"%s\">%s</a>", href, text);
    else      StringCchPrintfW(buf, ARRAYSIZE(buf), L"<a>%s</a>", text);
    SetDlgItemTextW(d, id, buf);
}

static void OpenLink(const NMHDR *nh)
{
    const NMLINK *nl = (const NMLINK *)nh;
    /* Only ever open our own https links. */
    if (wcsncmp(nl->item.szUrl, L"https://", 8) == 0)
        ShellExecuteW(NULL, L"open", nl->item.szUrl, NULL, NULL, SW_SHOWNORMAL);
}

/* A link whose translation needs more than one line: make it as tall as
 * its text and move whatever sits below it down by the same amount. */
static void GrowLink(HWND d, int id)
{
    HWND link = GetDlgItem(d, id);
    RECT r;
    if (!link || !GetWindowRect(link, &r)) return;
    MapWindowPoints(NULL, d, (POINT *)&r, 2);
    int width = r.right - r.left, height = r.bottom - r.top;
    int need = (int)SendMessageW(link, LM_GETIDEALHEIGHT, (WPARAM)width, 0);
    int grow = need - height;
    if (grow <= 0) return;
    SetWindowPos(link, NULL, 0, 0, width, need, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    for (HWND c = GetWindow(d, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        RECT cr;
        if (c == link || !GetWindowRect(c, &cr)) continue;
        MapWindowPoints(NULL, d, (POINT *)&cr, 2);
        if (cr.top >= r.bottom)
            SetWindowPos(c, NULL, cr.left, cr.top + grow, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    RECT win;
    GetWindowRect(d, &win);
    SetWindowPos(d, NULL, 0, 0, win.right - win.left, win.bottom - win.top + grow,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void DrawDivider(const DRAWITEMSTRUCT *di);

/* Both in-app DIALOGEX resources use default menu/class and DS_SETFONT. */
static void ScaleTemplateFont(BYTE *copy, DWORD size, UINT percent)
{
    if (size < 34 || percent == 100) return;
    WORD *words = (WORD *)(copy + 26), *end = (WORD *)(copy + (size & ~1U));
    if (words[0] || words[1]) return;
    words += 2;
    while (words < end && *words) words++;
    if (end - words >= 2) words[1] = (WORD)MulDiv(words[1], (int)percent, 100);
}

/* At large text sizes a dialog may exceed the work area. Keep its
 * full-size controls and let the user reach them by scroll bar or Tab. */
static void FitDialog(HWND d)
{
    RECT win, client;
    MONITORINFO mi = { .cbSize = sizeof mi };
    if (!GetMonitorInfoW(MonitorFromWindow(d, MONITOR_DEFAULTTONEAREST), &mi)) return;
    GetWindowRect(d, &win);
    GetClientRect(d, &client);
    int w = min(win.right - win.left, mi.rcWork.right - mi.rcWork.left);
    int h = min(win.bottom - win.top, mi.rcWork.bottom - mi.rcWork.top);
    if (w == win.right - win.left && h == win.bottom - win.top) return;
    BOOL horizontal = w < win.right - win.left, vertical = h < win.bottom - win.top;
    int dpi = (int)GetDpiForWindow(d);
    if (vertical && w - GetSystemMetricsForDpi(SM_CXVSCROLL, dpi) < win.right - win.left) horizontal = TRUE;
    if (horizontal && h - GetSystemMetricsForDpi(SM_CYHSCROLL, dpi) < win.bottom - win.top) vertical = TRUE;
    SetWindowLongPtrW(d, GWL_STYLE, GetWindowLongPtrW(d, GWL_STYLE) |
                      (horizontal ? WS_HSCROLL : 0) | (vertical ? WS_VSCROLL : 0));
    SetWindowPos(d, NULL, max(mi.rcWork.left, min(win.left, mi.rcWork.right - w)),
                 max(mi.rcWork.top, min(win.top, mi.rcWork.bottom - h)), w, h,
                 SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT view;
    GetClientRect(d, &view);
    SCROLLINFO info = { .cbSize = sizeof info, .fMask = SIF_RANGE | SIF_PAGE };
    if (horizontal) {
        info.nMax = client.right - 1; info.nPage = (UINT)view.right;
        SetScrollInfo(d, SB_HORZ, &info, TRUE);
    }
    if (vertical) {
        info.nMax = client.bottom - 1; info.nPage = (UINT)view.bottom;
        SetScrollInfo(d, SB_VERT, &info, TRUE);
    }
}

static void ScrollBy(HWND d, int bar, int delta)
{
    int before = GetScrollPos(d, bar);
    SetScrollPos(d, bar, before + delta, TRUE);
    int move = before - GetScrollPos(d, bar);
    if (move) ScrollWindowEx(d, bar == SB_HORZ ? move : 0, bar == SB_VERT ? move : 0,
                             NULL, NULL, NULL, NULL, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
}

static BOOL ScrollDialog(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg != WM_HSCROLL && msg != WM_VSCROLL && msg != WM_MOUSEWHEEL) return FALSE;
    int bar = msg == WM_HSCROLL ? SB_HORZ : SB_VERT;
    if (!(GetWindowLongPtrW(d, GWL_STYLE) & (bar == SB_HORZ ? WS_HSCROLL : WS_VSCROLL))) return FALSE;
    int step = MulDiv(24, (int)GetDpiForWindow(d), 96);
    if (msg == WM_MOUSEWHEEL) {
        ScrollBy(d, bar, -GET_WHEEL_DELTA_WPARAM(wp) * step / WHEEL_DELTA);
        return TRUE;
    }
    if (lp) return FALSE; /* a child control's own scrollbar */
    SCROLLINFO si = { .cbSize = sizeof si, .fMask = SIF_ALL };
    GetScrollInfo(d, bar, &si);
    int delta = 0;
    switch (LOWORD(wp)) {
    case SB_LINEUP: delta = -step; break;
    case SB_LINEDOWN: delta = step; break;
    case SB_PAGEUP: delta = -(int)si.nPage; break;
    case SB_PAGEDOWN: delta = (int)si.nPage; break;
    case SB_THUMBTRACK: case SB_THUMBPOSITION: delta = si.nTrackPos - si.nPos; break;
    case SB_TOP: delta = -si.nPos; break;
    case SB_BOTTOM: delta = si.nMax - si.nPos; break;
    }
    ScrollBy(d, bar, delta);
    return TRUE;
}

/* Run a dialog, mirrored for right-to-left languages. Windows' process
 * default layout doesn't reach dialogs made from a template, so set
 * WS_EX_LAYOUTRTL in a copy of the template; the controls inherit it. */
static INT_PTR RunDialog(int id, HWND owner, DLGPROC proc, BOOL quiet)
{
    BOOL modeless = id == IDD_SETTINGS;
    HRSRC   res  = FindResourceW(g_hInst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_DIALOG);
    DWORD   size = res ? SizeofResource(g_hInst, res) : 0;
    const void *tpl = res ? LockResource(LoadResource(g_hInst, res)) : NULL;
    UINT scale = App_TextScale();
    void   *copy = (quiet || Lang_IsRtl() || scale != 100) && size ? HeapAlloc(GetProcessHeap(), 0, size) : NULL;
    if (!tpl || !copy || size < 16) {
        if (copy) HeapFree(GetProcessHeap(), 0, copy);
        if (quiet) return 0; /* Keep the tray usable if a quiet window cannot be prepared. */
        if (modeless) return (INT_PTR)CreateDialogParamW(g_hInst, MAKEINTRESOURCEW(id), owner, proc, 0);
        return DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(id), owner, proc, 0);
    }
    memcpy(copy, tpl, size);
    /* DLGTEMPLATEEX: dlgVer, signature (WORDs), helpID, exStyle (DWORDs). */
    DWORD exStyle;
    memcpy(&exStyle, (BYTE *)copy + 8, sizeof exStyle);
    if (Lang_IsRtl()) exStyle |= WS_EX_LAYOUTRTL;
    if (quiet) {
        /* The package activation contract may supply its own first
         * ShowWindow command. Create the window minimised and explicitly
         * non-activating before Windows creates any of its controls. */
        DWORD style;
        memcpy(&style, (BYTE *)copy + 12, sizeof style);
        style |= WS_MINIMIZE;
        memcpy((BYTE *)copy + 12, &style, sizeof style);
        exStyle |= WS_EX_NOACTIVATE;
    }
    ScaleTemplateFont((BYTE *)copy, size, scale);
    memcpy((BYTE *)copy + 8, &exStyle, sizeof exStyle);
    INT_PTR r = modeless ? (INT_PTR)CreateDialogIndirectParamW(g_hInst, (LPCDLGTEMPLATEW)copy, owner, proc, quiet)
                         : DialogBoxIndirectParamW(g_hInst, (LPCDLGTEMPLATEW)copy, owner, proc, 0);
    HeapFree(GetProcessHeap(), 0, copy);
    return r;
}

/* ---- About window --------------------------------------------------------
 * Styled like Settings: same margins, bold section heading and dividers. */

static INT_PTR CALLBACK AboutProc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    static HFONT titleFont, headingFont;
    static HICON bigIcon;
    INT_PTR ret;
    if (ScrollDialog(d, msg, wp, lp)) return TRUE;
    if (ThemeMessage(d, msg, wp, lp, &ret)) return ret;

    switch (msg) {
    case WM_INITDIALOG: {
        UINT dpi = GetDpiForWindow(d);
        int  isz = MulDiv(32, (int)(dpi ? dpi : 96), 96);
        bigIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, isz, isz, 0);
        SendDlgItemMessageW(d, IDC_ABOUT_ICON, STM_SETICON, (WPARAM)bigIcon, 0);
        /* In a mirrored (right-to-left) window the icon would be drawn back
         * to front; keep its place but draw it unmirrored. */
        HWND iconCtl = GetDlgItem(d, IDC_ABOUT_ICON);
        SetWindowLongW(iconCtl, GWL_EXSTYLE, GetWindowLongW(iconCtl, GWL_EXSTYLE) & ~WS_EX_LAYOUTRTL);
        titleFont = DeriveFont(d, FW_SEMIBOLD, 150);
        if (titleFont) SendDlgItemMessageW(d, IDC_ABOUT_TITLE, WM_SETFONT, (WPARAM)titleFont, TRUE);
        /* Same heading style as the Settings sections. */
        headingFont = DeriveFont(d, FW_SEMIBOLD, 115);
        if (headingFont) SendDlgItemMessageW(d, IDC_ABOUT_LINKS_HDR, WM_SETFONT, (WPARAM)headingFont, TRUE);
        SetDlgItemTextW(d, IDC_ABOUT_LINKS_HDR, App_Str(IDS_ABOUT_LINKS));

        wchar_t version[64];
        StringCchPrintfW(version, ARRAYSIZE(version), App_Str(IDS_ABOUT_VERSION), L"" APP_VERSION);
        SetWindowTextW(d, App_Str(IDS_ABOUT_TITLE));
        SetDlgItemTextW(d, IDC_ABOUT_VERSION, version);
        SetDlgItemTextW(d, IDC_ABOUT_TEXT, App_Str(IDS_ABOUT_TEXT));
        SetDlgItemTextW(d, IDC_ABOUT_FOOTER, App_Str(IDS_ABOUT_FOOTER));
        SetDlgItemTextW(d, IDOK, App_Str(IDS_BTN_OK));
        SetLinkText(d, IDC_LINK_GITHUB, APP_URL, App_Str(IDS_ABOUT_GITHUB));
        SetLinkText(d, IDC_LINK_FEEDBACK, FEEDBACK_URL, App_Str(IDS_ABOUT_FEEDBACK));
        SetLinkText(d, IDC_LINK_KOFI, L"https://ko-fi.com/V7G62BKPFF", App_Str(IDS_ABOUT_KOFI));
        GrowLink(d, IDC_LINK_GITHUB);
        GrowLink(d, IDC_LINK_FEEDBACK);
        GrowLink(d, IDC_LINK_KOFI);
        Theme_ApplyDialog(d);
        FitDialog(d);
        SetForegroundWindow(d);
        return TRUE;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)lp;
        if (di->CtlID == IDC_ABOUT_DIV1 || di->CtlID == IDC_ABOUT_DIV2) {
            DrawDivider(di);
            return TRUE;
        }
        break;
    }
    case WM_NOTIFY: {
        const NMHDR *nh = (const NMHDR *)lp;
        if ((nh->idFrom == IDC_LINK_GITHUB || nh->idFrom == IDC_LINK_FEEDBACK || nh->idFrom == IDC_LINK_KOFI) &&
            (nh->code == NM_CLICK || nh->code == NM_RETURN)) {
            OpenLink(nh);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
            EndDialog(d, IDOK);
            return TRUE;
        }
        break;
    case WM_DESTROY:
        if (titleFont)   { DeleteObject(titleFont);   titleFont = NULL; }
        if (headingFont) { DeleteObject(headingFont); headingFont = NULL; }
        if (bigIcon)   { DestroyIcon(bigIcon);    bigIcon = NULL; }
        break;
    }
    return FALSE;
}

void App_ShowAbout(HWND owner)
{
    static BOOL open;
    if (open) return;
    open = TRUE;
    App_InitLinkControl();
    RunDialog(IDD_ABOUT, owner, AboutProc, FALSE);
    open = FALSE;
    if (!owner) App_Trim(); /* opened from the tray; Settings trims itself */
}

/* ---- Settings window ----------------------------------------------------- */

/* Every fixed label, so the window can be shown in any language. */
static const struct { int ctl; UINT str; } SETTINGS_TEXT[] = {
    { IDC_HDR_BASE + 0, IDS_HDR_INDICATORS }, { IDC_HDR_BASE + 1, IDS_HDR_APPEARANCE },
    { IDC_HDR_BASE + 2, IDS_HDR_BEHAVIOUR },  { IDC_HDR_BASE + 3, IDS_HDR_PREVIEW },
    { IDC_LBL_SHOW, IDS_COL_SHOW },  { IDC_LBL_ONLABEL, IDS_COL_ON },
    { IDC_LBL_OFFLABEL, IDS_COL_OFF }, { IDC_LBL_HIDE, IDS_COL_HIDE },
    { IDC_LBL_COLOR, IDS_COL_COLOR }, { IDC_STATUS_LABEL, IDS_STATUS },
    { IDC_TASKBUTTON, IDS_TASKBUTTON }, { IDC_SPEAK_LABEL, IDS_SPEAK_CHANGES },
    { IDC_TEST_VOICE, IDS_TEST_VOICE },
    { IDC_POPUP_ACTIVE, IDS_POPUP_ACTIVE }, { IDC_TEST_POPUP, IDS_TEST_POPUP },
    { IDC_LBL_ON, IDS_LBL_ON }, { IDC_LBL_OFF, IDS_LBL_OFF }, { IDC_LBL_TEXT, IDS_LBL_TEXT },
    { IDC_PRESETS, IDS_BTN_PRESETS },
    { IDC_LBL_ONSTYLE, IDS_LBL_ONSTYLE }, { IDC_LBL_OFFSTYLE, IDS_LBL_OFFSTYLE },
    { IDC_CLICKTOGGLE, IDS_CHK_CLICK }, { IDC_POPUP, IDS_CHK_POPUP },
    { IDC_LBL_POPUPPOS, IDS_LBL_POPUPPOS }, { IDC_COMBINE, IDS_CHK_COMBINE },
    { IDC_TASKBARBAND, IDS_CHK_BAND },   { IDC_LBL_BANDON, IDS_LBL_BANDON },
    { IDC_AUTOSTART, STORE_EDITION ? IDS_LINK_STARTUP : IDS_CHK_STARTUP },
    { IDC_UPDATES, IDS_CHK_UPDATES },   { IDC_LBL_LANGUAGE, IDS_LBL_LANGUAGE },
    { IDC_RESET, IDS_BTN_RESET }, { IDOK, IDS_BTN_OK },
    { IDCANCEL, IDS_BTN_CANCEL }, { IDC_APPLY, IDS_BTN_APPLY },
    { IDC_HDR_BASE + 4, TASKBAR_PAGE_STR }, { IDC_HDR_BASE + 5, IDS_PAGE_POPUP },
    { IDC_TEXTLABELS, IDS_CHK_TEXTLABELS }, { IDC_LBL_INDSTYLE, IDS_LBL_INDSTYLE },
    { IDC_TLABEL_HINT, TLABEL_HINT_STR },   { IDC_CLICK_HINT, IDS_CLICK_HINT },
};

/* ---- pages ----------------------------------------------------------------
 * One template holds every page; a page is shown by showing its controls
 * and hiding the rest. Runs are id .. id+count-1. Edition-only ids are
 * listed for both editions: GetDlgItem finds nothing for the missing ones. */
typedef struct { WORD id, count; } CtlRun;
static const CtlRun PG_INDICATORS[] = {
    {IDC_HDR_BASE + 0, 1}, {IDC_LBL_SHOW, 4} /* 1090-1093 */, {IDC_LBL_COLOR, 2} /* 1103-1104 */,
    {IDC_SHOW_BASE, LOCK_COUNT}, {IDC_ON_BASE, LOCK_COUNT}, {IDC_OFF_BASE, LOCK_COUNT},
    {IDC_LCOLOR_BASE, LOCK_COUNT}, {IDC_HIDE_BASE, LOCK_COUNT}, {IDC_KEEP_BASE, LOCK_COUNT},
    {IDC_TRAY_SETTINGS, 1}, {0, 0} };
static const CtlRun PG_APPEARANCE[] = {
    {IDC_HDR_BASE + 1, 1}, {IDC_PRESETS, 1}, {IDC_LBL_ON, 5} /* 1094-1098 */,
    {IDC_COLOR_ON, 4} /* ON, OFF, TEXT, PREVIEW */, {IDC_STYLE, 2} /* STYLE, OFFSTYLE */,
    {IDC_COMBINE, 1}, {IDC_HDR_BASE + 3, 1}, {0, 0} };
static const CtlRun PG_TASKBAR[] = {
    {IDC_HDR_BASE + 4, 1}, {IDC_TASKBARBAND, 1}, {IDC_BANDON, 2} /* BANDON, LBL_BANDON */,
    {IDC_TASKBUTTON, 1},
    {IDC_TEXTLABELS, 4} /* TEXTLABELS, INDSTYLE, LBL_INDSTYLE, TLABEL_HINT */,
    {IDC_LBL_TLABEL_BASE, LOCK_COUNT}, {IDC_TLABEL_BASE, LOCK_COUNT}, {0, 0} };
static const CtlRun PG_POPUP[] = {
    {IDC_HDR_BASE + 5, 1}, {IDC_POPUP, 1}, {IDC_POPUPPOS, 2} /* POPUPPOS, LBL_POPUPPOS */,
    {IDC_POPUP_ACTIVE, 2} /* POPUP_ACTIVE, TEST_POPUP */,
    {IDC_SPEAK_LABEL, 4} /* SPEAK_LABEL, SPEECH_HINT, TEST_VOICE, SPEECH_SETTINGS */,
    {IDC_SPEAK_BASE, LOCK_COUNT}, {IDC_TOGGLEKEYS, 1}, {0, 0} };
static const CtlRun PG_GENERAL[] = {
    {IDC_HDR_BASE + 2, 1}, {IDC_CLICKTOGGLE, 1}, {IDC_CLICK_HINT, 1}, {IDC_AUTOSTART, 1},
    {IDC_UPDATES, 1}, {IDC_LBL_LANGUAGE, 2} /* LBL_LANGUAGE, LANGUAGE */,
    {IDC_STATUS, 2} /* STATUS, STATUS_LABEL */, {IDC_SURFACE, 1}, {0, 0} };
static const struct { UINT title; const CtlRun *runs; } PAGES[SETPAGE_COUNT] = {
    {IDS_HDR_INDICATORS, PG_INDICATORS}, {IDS_HDR_APPEARANCE, PG_APPEARANCE},
    {TASKBAR_PAGE_STR, PG_TASKBAR}, {IDS_PAGE_POPUP, PG_POPUP}, {IDS_PAGE_GENERAL, PG_GENERAL} };
/* The page on show. Kept for the life of the process, so it survives the
 * window being rebuilt (reading direction) or relabelled (language). */
static int g_page;

static void ShowPage(HWND d, int page, BOOL focusContent)
{
    if (page < 0 || page >= SETPAGE_COUNT) page = 0;
    g_page = page;
    HWND focus = GetFocus();
    /* Large text may have given the window scroll bars. Scroll back to
     * the origin first: scrolling moves hidden controls too, so every
     * page stays aligned and each opens at its top. */
    LONG_PTR style = GetWindowLongPtrW(d, GWL_STYLE);
    if (style & WS_VSCROLL) ScrollBy(d, SB_VERT, -GetScrollPos(d, SB_VERT));
    if (style & WS_HSCROLL) ScrollBy(d, SB_HORZ, -GetScrollPos(d, SB_HORZ));
    /* Show and hide in one pass. Not WM_SETREDRAW: turning redraw back
     * on would make a hidden (quiet Store) window visible. */
    HDWP dwp = BeginDeferWindowPos(128);
    for (int p = 0; p < SETPAGE_COUNT; p++) {
        for (const CtlRun *r = PAGES[p].runs; r->count; r++) {
            for (int k = 0; k < r->count; k++) {
                HWND h = GetDlgItem(d, r->id + k);
                if (!h) continue;
                UINT show = p == page ? SWP_SHOWWINDOW : SWP_HIDEWINDOW;
                if (dwp) dwp = DeferWindowPos(dwp, h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE |
                                              SWP_NOZORDER | SWP_NOACTIVATE | show);
                if (!dwp) ShowWindow(h, p == page ? SW_SHOWNA : SW_HIDE);
            }
        }
    }
    if (dwp) EndDeferWindowPos(dwp);
    HWND nav = GetDlgItem(d, IDC_NAV);
    /* LB_SETCURSEL sends no LBN_SELCHANGE, so this cannot loop. */
    if (SendMessageW(nav, LB_GETCURSEL, 0, 0) != page) SendMessageW(nav, LB_SETCURSEL, (WPARAM)page, 0);
    /* Never leave the keyboard on a control that just went away. */
    /* (Its own style: IsWindowVisible is FALSE while the window is.) */
    if (focus && IsChild(d, focus) && !(GetWindowLongPtrW(focus, GWL_STYLE) & WS_VISIBLE)) {
        HWND to = focusContent ? GetNextDlgTabItem(d, nav, FALSE) : nav;
        SendMessageW(d, WM_NEXTDLGCTL, (WPARAM)(to ? to : nav), TRUE);
    }
}

#ifdef LOCKLIGHTS_WINDOW_TEST
/* Every control must be on exactly one page, or on all of them (the
 * global list). The window tests check the property this sets. */
/* On every page: the list, the lines and the bottom bar. */
static const WORD GLOBAL_CTLS[] = { IDC_NAV, IDC_DIVIDER, IDC_DIVIDER2, IDC_ABOUT,
                                    IDC_RESET, IDOK, IDCANCEL, IDC_APPLY };

static void CheckPages(HWND d)
{
    BOOL ok = TRUE;
    for (HWND h = GetWindow(d, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(h), hits = 0;
        for (int p = 0; p < SETPAGE_COUNT; p++)
            for (const CtlRun *r = PAGES[p].runs; r->count; r++)
                if (id >= r->id && id < r->id + r->count) hits++;
        for (size_t k = 0; k < ARRAYSIZE(GLOBAL_CTLS); k++)
            if (id == GLOBAL_CTLS[k]) hits++;
        if (hits != 1) ok = FALSE;
    }
    for (int p = 0; p < SETPAGE_COUNT; p++) {
        BOOL any = FALSE;
        for (const CtlRun *r = PAGES[p].runs; r->count && !any; r++)
            for (int k = 0; k < r->count && !any; k++)
                if (GetDlgItem(d, r->id + k)) any = TRUE;
        if (!any) ok = FALSE;
    }
    if (ok) SetPropW(d, L"LockLights.TestPagesOk", (HANDLE)1);
}
#endif

/* Tooltip explaining the Keep column, on its header and its boxes. */
static HWND g_tip;

static void SetKeepTip(HWND d)
{
    BOOL fresh = FALSE;
    if (!g_tip) {
        fresh = TRUE;
        g_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                d, NULL, g_hInst, NULL);
        if (!g_tip) return;
        SendMessageW(g_tip, TTM_SETMAXTIPWIDTH, 0, MulDiv(320, (int)GetDpiForWindow(d), 96));
        SendMessageW(g_tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);
    }
    if (Theme_IsDark()) SetWindowTheme(g_tip, L"DarkMode_Explorer", NULL);
    else                SetWindowTheme(g_tip, NULL, NULL);
    int ids[3 + LOCK_COUNT];
    ids[0] = IDC_LBL_KEEP;
    for (int i = 0; i < LOCK_COUNT; i++) ids[1 + i] = IDC_KEEP_BASE + i;
    ids[1 + LOCK_COUNT] = IDC_COMBINE;
    ids[2 + LOCK_COUNT] = IDC_BANDON;
    for (size_t k = 0; k < ARRAYSIZE(ids); k++) {
        TTTOOLINFOW ti;
        ZeroMemory(&ti, sizeof ti);
        ti.cbSize = sizeof ti;
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS | (Lang_IsRtl() ? TTF_RTLREADING : 0);
        ti.hwnd = d;
        ti.uId = (UINT_PTR)GetDlgItem(d, ids[k]);
        ti.lpszText = (LPWSTR)App_Str(ids[k] == IDC_COMBINE ? IDS_TIP_COMBINE :
                                      ids[k] == IDC_BANDON ? IDS_TIP_DISPLAY : IDS_TIP_KEEP);
        if (!ti.uId) continue;
        /* Add once; afterwards just change the text (language switch). */
        SendMessageW(g_tip, fresh ? TTM_ADDTOOLW : TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    }
}

/* Native controls supply their own role, value and state. Supply the
 * row/column names that Windows cannot infer from this grid. */
static void Describe(HWND d, int id, MSAAPROPID property, const wchar_t *text)
{
    HWND h = GetDlgItem(d, id);
    if (h && g_acc) IAccPropServices_SetHwndPropStr(g_acc, h, OBJID_CLIENT, CHILDID_SELF, property, text);
}

static BOOL CALLBACK ClearAnnotations(HWND h, LPARAM unused)
{
    (void)unused;
    const MSAAPROPID props[] = { PROPID_ACC_NAME, PROPID_ACC_DESCRIPTION };
    IAccPropServices_ClearHwndProps(g_acc, h, OBJID_CLIENT, CHILDID_SELF, props, ARRAYSIZE(props));
    return TRUE;
}

/* A translated template with one "%s" filled in (e.g. "Default: %s").
 * Substituted by hand, never passed to a printf-style format, so a
 * translation's stray "%" codes can't read arguments that aren't there. */
static void FillTemplate(wchar_t *out, size_t cch, const wchar_t *tmpl, const wchar_t *arg)
{
    const wchar_t *mark = wcsstr(tmpl, L"%s");
    if (!mark) { StringCchCopyW(out, cch, tmpl); return; }
    StringCchCopyNW(out, cch, tmpl, (size_t)(mark - tmpl));
    StringCchCatW(out, cch, arg);
    StringCchCatW(out, cch, mark + 2);
}

/* A field label as an accessible name: without its mnemonic ("&I" or
 * "(&I)") or a trailing colon. */
static void PlainLabel(const wchar_t *label, wchar_t *out, size_t cch)
{
    size_t n = 0, i = 0;
    while (label[i] && n + 1 < cch) {
        const wchar_t *p = label + i;
        if (p[0] == L'(' && p[1] == L'&' && p[2] && p[3] == L')') { i += 4; continue; }  /* "(&X)" */
        if (p[0] == L'&' && p[1] != L'&') { i += 1; continue; }                           /* "&X"   */
        if (p[0] == L'&') { out[n++] = L'&'; i += 2; continue; }                          /* "&&"   */
        out[n++] = p[0];
        i += 1;
    }
    while (n && (out[n - 1] == L':' || out[n - 1] == 0xFF1A /* fullwidth */ || out[n - 1] == L' ')) n--;
    out[n] = 0;
}

static void DescribeSwatch(HWND d, int id, COLORREF color)
{
    wchar_t value[16];
    StringCchPrintfW(value, ARRAYSIZE(value), L"#%02X%02X%02X",
                     GetRValue(color), GetGValue(color), GetBValue(color));
    Describe(d, id, PROPID_ACC_DESCRIPTION, value);
}

static void DescribeColors(HWND d)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        DescribeSwatch(d, IDC_LCOLOR_BASE + i, Settings_LockColor(&g_edit, i));
    DescribeSwatch(d, IDC_COLOR_ON, g_edit.onColor);
    DescribeSwatch(d, IDC_COLOR_OFF, g_edit.offColor);
    DescribeSwatch(d, IDC_COLOR_TEXT, g_edit.textColor);
}

static void DescribeControls(HWND d)
{
    static const struct { int base; UINT label; } cols[] = {
        {IDC_SPEAK_BASE, IDS_SPEAK_CHANGES}, {IDC_SHOW_BASE, IDS_COL_SHOW},
        {IDC_ON_BASE, IDS_COL_ON}, {IDC_OFF_BASE, IDS_COL_OFF},
        {IDC_HIDE_BASE, IDS_COL_HIDE}, {IDC_LCOLOR_BASE, IDS_COL_COLOR}, {IDC_KEEP_BASE, IDS_COL_KEEP},
        {IDC_TLABEL_BASE, IDS_COL_TLABEL}
    };
    for (int i = 0; i < LOCK_COUNT; i++) {
        for (size_t k = 0; k < ARRAYSIZE(cols); k++) {
            wchar_t name[128];
            StringCchPrintfW(name, ARRAYSIZE(name), L"%s, %s", Locks_Name(i), App_Str(cols[k].label));
            Describe(d, cols[k].base + i, PROPID_ACC_NAME, name);
        }
        Describe(d, IDC_KEEP_BASE + i, PROPID_ACC_DESCRIPTION, App_Str(IDS_TIP_KEEP));
        /* An empty label box means the standard label: say which. */
        wchar_t def[64];
        FillTemplate(def, ARRAYSIZE(def), App_Str(IDS_TLABEL_DEFAULT), App_Str(IDS_TEXT_LABEL_BASE + (UINT)i));
        Describe(d, IDC_TLABEL_BASE + i, PROPID_ACC_DESCRIPTION, def);
    }
    static const struct { int id; UINT label; } named[] = {
        {IDC_STYLE, IDS_LBL_ONSTYLE}, {IDC_OFFSTYLE, IDS_LBL_OFFSTYLE}, {IDC_LANGUAGE, IDS_LBL_LANGUAGE},
        {IDC_POPUPPOS, IDS_LBL_POPUPPOS}, {IDC_BANDON, IDS_LBL_BANDON}, {IDC_STATUS, IDS_STATUS},
        {IDC_INDSTYLE, IDS_LBL_INDSTYLE}
    };
    for (size_t k = 0; k < ARRAYSIZE(named); k++) {
        wchar_t name[128];
        PlainLabel(App_Str(named[k].label), name, ARRAYSIZE(name));
        Describe(d, named[k].id, PROPID_ACC_NAME, name);
    }
    static const UINT swatches[] = { IDS_LBL_ON, IDS_LBL_OFF, IDS_LBL_TEXT };
    for (size_t k = 0; k < ARRAYSIZE(swatches); k++) {
        wchar_t label[96];
        StringCchPrintfW(label, ARRAYSIZE(label), L"%s %s", App_Str(IDS_COL_COLOR), App_Str(swatches[k]));
        Describe(d, IDC_COLOR_ON + (int)k, PROPID_ACC_NAME, label);
    }
    Describe(d, IDC_SURFACE, PROPID_ACC_NAME, App_Str(IDS_HDR_INDICATORS));
    Describe(d, IDC_LBL_KEEP, PROPID_ACC_DESCRIPTION, App_Str(IDS_TIP_KEEP));
    Describe(d, IDC_BANDON, PROPID_ACC_DESCRIPTION, App_Str(IDS_TIP_DISPLAY));
    Describe(d, IDC_COMBINE, PROPID_ACC_DESCRIPTION, App_Str(IDS_TIP_COMBINE));
    Describe(d, IDC_CLICKTOGGLE, PROPID_ACC_DESCRIPTION, App_Str(IDS_CLICK_HINT));
    Describe(d, IDC_NAV, PROPID_ACC_NAME, App_Str(IDS_NAV_NAME));
}

void Dialog_UpdateStatus(void)
{
    if (!g_dlg) return;
    wchar_t text[512], current[512];
    App_StatusText(text, ARRAYSIZE(text), FALSE);
    GetDlgItemTextW(g_dlg, IDC_STATUS, current, ARRAYSIZE(current));
    if (lstrcmpW(text, current)) SetDlgItemTextW(g_dlg, IDC_STATUS, text);
    StringCchPrintfW(text, ARRAYSIZE(text), L"%s \x00b7 %s",
                     App_Str(STORE_EDITION ? IDS_STORE_EDITION : IDS_GITHUB_EDITION),
                     App_Str(App_SurfaceStatus()));
    GetDlgItemTextW(g_dlg, IDC_SURFACE, current, ARRAYSIZE(current));
    if (lstrcmpW(text, current)) SetDlgItemTextW(g_dlg, IDC_SURFACE, text);
    if (STORE_EDITION && g_settings.taskButton) {
        wchar_t compact[384];
        App_StatusText(compact, ARRAYSIZE(compact), TRUE);
        StringCchPrintfW(text, ARRAYSIZE(text), L"%s \x2013 %s", compact, App_Str(IDS_DLG_TITLE));
    } else StringCchCopyW(text, ARRAYSIZE(text), App_Str(IDS_DLG_TITLE));
    GetWindowTextW(g_dlg, current, ARRAYSIZE(current));
    if (lstrcmpW(text, current)) SetWindowTextW(g_dlg, text);
}

static SpeechAvailability UpdateSpeechControls(HWND d, BOOL playbackFailed)
{
    SpeechAvailability availability = App_CheckSpeech();
    g_soundHelp = availability == SPEECH_NO_OUTPUT || (availability == SPEECH_READY && playbackFailed);
    UINT hint = availability == SPEECH_NO_VOICE ? IDS_SPEECH_NO_VOICE :
                g_soundHelp ? IDS_SPEECH_OUTPUT : IDS_SPEECH_HINT;
    SetDlgItemTextW(d, IDC_SPEECH_HINT, App_Str(hint));
    SetLinkText(d, IDC_SPEECH_SETTINGS, NULL, App_Str(g_soundHelp ? IDS_SOUND_SETTINGS : IDS_SPEECH_SETTINGS));
    for (int i = 0; i < LOCK_COUNT; i++) {
        EnableWindow(GetDlgItem(d, IDC_SPEAK_BASE + i), availability == SPEECH_READY);
        Describe(d, IDC_SPEAK_BASE + i, PROPID_ACC_DESCRIPTION, App_Str(hint));
    }
    Describe(d, IDC_TEST_VOICE, PROPID_ACC_DESCRIPTION, App_Str(hint));
    return availability;
}

void Dialog_SpeechFailed(void)
{
    if (g_dlg && !IsIconic(g_dlg)) UpdateSpeechControls(g_dlg, TRUE);
}

static void SetSettingsText(HWND d)
{
    Dialog_UpdateStatus();
    for (size_t k = 0; k < ARRAYSIZE(SETTINGS_TEXT); k++)
        SetDlgItemTextW(d, SETTINGS_TEXT[k].ctl, App_Str(SETTINGS_TEXT[k].str));
    SetLinkText(d, IDC_TOGGLEKEYS, NULL, App_Str(IDS_LINK_TOGGLEKEYS));
    SetLinkText(d, IDC_ABOUT, NULL, App_Str(IDS_LINK_ABOUT));
    wchar_t help[96];
    StringCchPrintfW(help, ARRAYSIZE(help), L"%s (?)", App_Str(IDS_COL_KEEP));
    SetLinkText(d, IDC_LBL_KEEP, NULL, help);
    SetLinkText(d, IDC_TRAY_SETTINGS, NULL, App_Str(IDS_TRAY_SETTINGS));
    SetKeepTip(d);
    DescribeControls(d);
    /* The page list, refilled in the new language on the same page. */
    HWND nav = GetDlgItem(d, IDC_NAV);
    SendMessageW(nav, LB_RESETCONTENT, 0, 0);
    for (int k = 0; k < SETPAGE_COUNT; k++)
        SendMessageW(nav, LB_ADDSTRING, 0, (LPARAM)App_Str(PAGES[k].title));
    SendMessageW(nav, LB_SETCURSEL, (WPARAM)g_page, 0);
}

static void FillCombo(HWND combo, UINT firstStr, int count, int sel)
{
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (int k = 0; k < count; k++)
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)App_Str(firstStr + (UINT)k));
    SendMessageW(combo, CB_SETCURSEL, (WPARAM)sel, 0);
}
/* "Show on" for the taskbar indicators: item data is BANDON_MAIN,
 * BANDON_ALL, BANDON_MONITOR + index into g_mons, or BANDON_GONE for a
 * saved monitor that isn't connected now (kept so it isn't lost). */
#define BANDON_GONE (-1)
static MonInfo *g_mons;
static int     g_nMons;

static void EnableBandOn(HWND d, BOOL on)
{
    EnableWindow(GetDlgItem(d, IDC_BANDON), on);
    EnableWindow(GetDlgItem(d, IDC_LBL_BANDON), on);
}

static void AddBandItem(HWND combo, const wchar_t *text, int data, BOOL select)
{
    LRESULT k = SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)text);
    if (k < 0) return;
    SendMessageW(combo, CB_SETITEMDATA, (WPARAM)k, (LPARAM)data);
    if (select) SendMessageW(combo, CB_SETCURSEL, (WPARAM)k, 0);
}

static void FillBandOn(HWND d, const Settings *s)
{
    HWND c = GetDlgItem(d, IDC_BANDON);
    SendMessageW(c, CB_RESETCONTENT, 0, 0);
    if (s->taskbarBand && !g_mons)
        g_mons = HeapAlloc(GetProcessHeap(), 0, MON_MAX * sizeof *g_mons);
    g_nMons = s->taskbarBand && g_mons ? Mon_List(g_mons, MON_MAX) : 0;
    int saved = s->bandOn == BANDON_MONITOR
              ? Mon_Find(g_mons, g_nMons, s->bandMonitor, s->bandMonitorName) : -1;
    AddBandItem(c, App_Str(IDS_BANDON_MAIN), BANDON_MAIN, s->bandOn == BANDON_MAIN);
    AddBandItem(c, App_Str(IDS_BANDON_ALL),  BANDON_ALL,  s->bandOn == BANDON_ALL);
    /* Monitors left to right, by model name; "Display n" if it has none,
     * and a number after the name when two are the same model. */
    for (int k = 0; k < g_nMons; k++) {
        wchar_t text[MON_NAME_MAX + 16];
        BOOL twin = FALSE;
        for (int j = 0; j < g_nMons; j++)
            if (j != k && g_mons[k].name[0] && lstrcmpW(g_mons[j].name, g_mons[k].name) == 0) twin = TRUE;
        if (!g_mons[k].name[0] && g_mons[k].builtIn)
            StringCchCopyW(text, ARRAYSIZE(text), App_Str(IDS_BANDON_BUILTIN));
        else if (!g_mons[k].name[0])
            StringCchPrintfW(text, ARRAYSIZE(text), App_Str(IDS_BANDON_DISPLAY), k + 1);
        else if (twin)
            StringCchPrintfW(text, ARRAYSIZE(text), L"%s (%d)", g_mons[k].name, k + 1);
        else
            StringCchCopyW(text, ARRAYSIZE(text), g_mons[k].name);
        AddBandItem(c, text, BANDON_MONITOR + k, k == saved);
    }
    if (s->bandOn == BANDON_MONITOR && saved < 0) {
        wchar_t text[MON_NAME_MAX + 48];
        StringCchPrintfW(text, ARRAYSIZE(text), App_Str(IDS_BANDON_GONE),
                         s->bandMonitorName[0] ? s->bandMonitorName : App_Str(IDS_BANDON_BUILTIN));
        AddBandItem(c, text, BANDON_GONE, TRUE);
    }
    if (SendMessageW(c, CB_GETCURSEL, 0, 0) < 0) SendMessageW(c, CB_SETCURSEL, 0, 0);
    EnableBandOn(d, s->taskbarBand);
}

static void ReadBandOn(HWND d)
{
    HWND c = GetDlgItem(d, IDC_BANDON);
    LRESULT sel = SendMessageW(c, CB_GETCURSEL, 0, 0);
    if (sel < 0) return;
    int data = (int)SendMessageW(c, CB_GETITEMDATA, (WPARAM)sel, 0);
    if (data == BANDON_GONE) return;              /* unchanged */
    if (data >= BANDON_MONITOR && data - BANDON_MONITOR < g_nMons) {
        const MonInfo *m = &g_mons[data - BANDON_MONITOR];
        g_edit.bandOn = BANDON_MONITOR;
        StringCchCopyW(g_edit.bandMonitor, MON_PATH_MAX, m->path);
        StringCchCopyW(g_edit.bandMonitorName, MON_NAME_MAX, m->name);
    } else if (data == BANDON_MAIN || data == BANDON_ALL) {
        g_edit.bandOn = data;
    }
}
/* Let each Keep list open wide enough for its longest (translated) item,
 * though the box itself is narrow. */
static void FitKeepLists(HWND d)
{
    HWND first = GetDlgItem(d, IDC_KEEP_BASE);
    HDC dc = first ? GetDC(first) : NULL;
    if (!dc) return;
    HGDIOBJ of = SelectObject(dc, (HFONT)SendMessageW(first, WM_GETFONT, 0, 0));
    static const UINT items[] = { IDS_KEEP_FREE, IDS_ON, IDS_OFF };
    int w = 0;
    for (size_t k = 0; k < ARRAYSIZE(items); k++) {
        SIZE sz = { 0, 0 };
        const wchar_t *t = App_Str(items[k]);
        GetTextExtentPoint32W(dc, t, lstrlenW(t), &sz);
        if (sz.cx > w) w = sz.cx;
    }
    SelectObject(dc, of);
    ReleaseDC(first, dc);
    w += MulDiv(16, (int)GetDpiForWindow(d), 96);  /* item padding and border */
    for (int i = 0; i < LOCK_COUNT; i++)
        SendDlgItemMessageW(d, IDC_KEEP_BASE + i, CB_SETDROPPEDWIDTH, (WPARAM)w, 0);
}

static void LoadControls(HWND d, const Settings *s, BOOL autostart)
{
    g_loading = TRUE;
    for (int i = 0; i < LOCK_COUNT; i++) {
        SetDlgItemTextW(d, IDC_SHOW_BASE + i, Locks_Name(i));
        Check(d, IDC_SHOW_BASE + i, s->lock[i].show);
        Check(d, IDC_HIDE_BASE + i, s->lock[i].hideOff);
        SetDlgItemTextW(d, IDC_SPEAK_BASE + i, Locks_ShortName(i));
        Check(d, IDC_SPEAK_BASE + i, s->lock[i].speak);
        SendDlgItemMessageW(d, IDC_ON_BASE + i,  EM_SETLIMITTEXT, LABEL_MAX - 1, 0);
        SendDlgItemMessageW(d, IDC_OFF_BASE + i, EM_SETLIMITTEXT, LABEL_MAX - 1, 0);
        SetDlgItemTextW(d, IDC_ON_BASE + i,  s->lock[i].on);
        SetDlgItemTextW(d, IDC_OFF_BASE + i, s->lock[i].off);
        /* Free, On, Off. Only safe-to-hold keys enable the selector. */
        HWND keep = GetDlgItem(d, IDC_KEEP_BASE + i);
        SendMessageW(keep, CB_RESETCONTENT, 0, 0);
        SendMessageW(keep, CB_ADDSTRING, 0, (LPARAM)App_Str(IDS_KEEP_FREE));
        SendMessageW(keep, CB_ADDSTRING, 0, (LPARAM)App_Str(IDS_ON));
        SendMessageW(keep, CB_ADDSTRING, 0, (LPARAM)App_Str(IDS_OFF));
        SendMessageW(keep, CB_SETCURSEL, (WPARAM)s->lock[i].keep, 0);
        EnableWindow(keep, LOCKS[i].canKeep);
        InvalidateRect(GetDlgItem(d, IDC_LCOLOR_BASE + i), NULL, TRUE);
        /* Text label: an empty box (the default) shows the standard label
         * greyed, so it is clear what will appear. */
        SetDlgItemTextW(d, IDC_LBL_TLABEL_BASE + i, Locks_ShortName(i));
        SendDlgItemMessageW(d, IDC_TLABEL_BASE + i, EM_SETLIMITTEXT, SETTINGS_TEXT_LABEL_CHARS, 0);
        SendDlgItemMessageW(d, IDC_TLABEL_BASE + i, EM_SETCUEBANNER, TRUE,
                            (LPARAM)App_Str(IDS_TEXT_LABEL_BASE + (UINT)i));
        SetDlgItemTextW(d, IDC_TLABEL_BASE + i, s->lock[i].label);
    }
    FitKeepLists(d);
    FillCombo(GetDlgItem(d, IDC_STYLE),    IDS_STYLE_BASE,    STYLE_COUNT, s->style);
    FillCombo(GetDlgItem(d, IDC_OFFSTYLE), IDS_OFFSTYLE_BASE, OFF_COUNT,   s->offStyle);
    FillCombo(GetDlgItem(d, IDC_INDSTYLE), IDS_INDSTYLE_BASE, INDICATOR_COUNT, s->indicatorStyle);

    /* Language: "Automatic" then each language by its own name. */
    HWND lang = GetDlgItem(d, IDC_LANGUAGE);
    SendMessageW(lang, CB_RESETCONTENT, 0, 0);
    SendMessageW(lang, CB_ADDSTRING, 0, (LPARAM)App_Str(IDS_LANG_AUTO));
    int langSel = 0;
    for (int k = 0; k < LANG_COUNT; k++) {
        SendMessageW(lang, CB_ADDSTRING, 0, (LPARAM)LANGS[k].name);
        if (lstrcmpiW(s->lang, LANGS[k].code) == 0) langSel = k + 1;
    }
    SendMessageW(lang, CB_SETCURSEL, (WPARAM)langSel, 0);
    Check(d, IDC_CLICKTOGGLE, s->clickToggle);
    Check(d, IDC_POPUP,       s->popup);
    HWND pos = GetDlgItem(d, IDC_POPUPPOS);
    SendMessageW(pos, CB_RESETCONTENT, 0, 0);
    /* Listed top to bottom, matching POS_*. */
    static const UINT posStr[POS_COUNT] = { IDS_POS_TOP, IDS_POS_THIRD, IDS_POS_CENTRE,
                                              IDS_POS_TWOTHIRDS, IDS_POS_BOTTOM };
    for (int k = 0; k < POS_COUNT; k++)
        SendMessageW(pos, CB_ADDSTRING, 0, (LPARAM)App_Str(posStr[k]));
    SendMessageW(pos, CB_SETCURSEL, (WPARAM)s->popupPos, 0);
    Check(d, IDC_POPUP_ACTIVE, s->popupActiveWindow);

    Check(d, IDC_COMBINE,     s->combine);
    if (STORE_EDITION) Check(d, IDC_TASKBUTTON, s->taskButton);
    DescribeColors(d);
    if (!STORE_EDITION) {
        Check(d, IDC_TASKBARBAND, s->taskbarBand);
        Check(d, IDC_TEXTLABELS,  s->textLabels);
        FillBandOn(d, s);
        Check(d, IDC_UPDATES,     s->updateCheck);
        Check(d, IDC_AUTOSTART,   autostart);
    }
    g_loading = FALSE;
    InvalidateRect(GetDlgItem(d, IDC_COLOR_ON), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_OFF), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_TEXT), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
}

/* Copy control values into g_edit (colours are kept there directly). */
static void ReadControls(HWND d)
{
    for (int i = 0; i < LOCK_COUNT; i++) {
        g_edit.lock[i].show    = Checked(d, IDC_SHOW_BASE + i);
        g_edit.lock[i].hideOff = Checked(d, IDC_HIDE_BASE + i);
        g_edit.lock[i].speak   = Checked(d, IDC_SPEAK_BASE + i);
        GetDlgItemTextW(d, IDC_ON_BASE + i,  g_edit.lock[i].on,  LABEL_MAX);
        GetDlgItemTextW(d, IDC_OFF_BASE + i, g_edit.lock[i].off, LABEL_MAX);
        /* As typed; empty means the standard label (Settings_Sanitize tidies). */
        GetDlgItemTextW(d, IDC_TLABEL_BASE + i, g_edit.lock[i].label, TEXT_LABEL_MAX);
        LRESULT k = SendDlgItemMessageW(d, IDC_KEEP_BASE + i, CB_GETCURSEL, 0, 0);
        g_edit.lock[i].keep = LOCKS[i].canKeep && k > 0 && k < KEEP_COUNT ? (int)k : KEEP_ANY;
    }
    LRESULT sel = SendDlgItemMessageW(d, IDC_STYLE, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < STYLE_COUNT) g_edit.style = (int)sel;
    sel = SendDlgItemMessageW(d, IDC_OFFSTYLE, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < OFF_COUNT) g_edit.offStyle = (int)sel;
    sel = SendDlgItemMessageW(d, IDC_INDSTYLE, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < INDICATOR_COUNT) g_edit.indicatorStyle = (int)sel;
    g_edit.clickToggle = Checked(d, IDC_CLICKTOGGLE);
    g_edit.popup       = Checked(d, IDC_POPUP);
    g_edit.popupActiveWindow = Checked(d, IDC_POPUP_ACTIVE);
    sel = SendDlgItemMessageW(d, IDC_POPUPPOS, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < POS_COUNT) g_edit.popupPos = (int)sel;
    g_edit.combine     = Checked(d, IDC_COMBINE);
    if (STORE_EDITION) g_edit.taskButton = Checked(d, IDC_TASKBUTTON);
    if (!STORE_EDITION) {
        g_edit.taskbarBand = Checked(d, IDC_TASKBARBAND);
        if (g_edit.taskbarBand) ReadBandOn(d);
        g_edit.textLabels  = Checked(d, IDC_TEXTLABELS);
        g_edit.updateCheck = Checked(d, IDC_UPDATES);
    }
    sel = SendDlgItemMessageW(d, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
    StringCchCopyW(g_edit.lang, ARRAYSIZE(g_edit.lang),
                   sel > 0 && sel <= LANG_COUNT ? LANGS[sel - 1].code : L"auto");
}

static BOOL Apply(HWND d)
{
    ReadControls(d);
    int shown = 0;
    for (int i = 0; i < LOCK_COUNT; i++) shown += g_edit.lock[i].show;
    if (!shown) {
        /* Show the boxes the message is about. */
        ShowPage(d, SETPAGE_INDICATORS, FALSE);
        SendMessageW(d, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(d, IDC_SHOW_BASE), TRUE);
        MessageBoxW(d, App_Str(IDS_NEED_ONE), APP_NAME, MB_OK | MB_ICONINFORMATION |
                    (Lang_IsRtl() ? MB_RTLREADING | MB_RIGHT : 0));
        return FALSE;
    }
    Settings_Sanitize(&g_edit);
    BOOL langChanged = lstrcmpiW(g_edit.lang, g_settings.lang) != 0;
    BOOL wasRtl = Lang_IsRtl();
    int result = App_Apply(&g_edit, !STORE_EDITION && Checked(d, IDC_AUTOSTART));
    if (result == APPLY_SAVE_FAILED) {
        MessageBoxW(d, App_Str(IDS_SAVE_FAILED), APP_NAME, MB_OK | MB_ICONERROR |
                    (Lang_IsRtl() ? MB_RTLREADING | MB_RIGHT : 0));
        return FALSE;
    }
    /* Switching between left-to-right and right-to-left needs the window
     * rebuilt (mirroring is fixed when a window is created). */
    g_reopen = Lang_IsRtl() != wasRtl;
    if (langChanged) {
        /* Switch the open window to the new language straight away. */
        SetSettingsText(d);
        UpdateSpeechControls(d, FALSE);
        Theme_ApplyDialog(d);
    }
    LoadControls(d, &g_edit, Autostart_IsEnabled()); /* show sanitised values */
    if (result == APPLY_STARTUP_FAILED)
        MessageBoxW(d, App_Str(IDS_STARTUP_FAILED), APP_NAME, MB_OK | MB_ICONWARNING |
                    (Lang_IsRtl() ? MB_RTLREADING | MB_RIGHT : 0));
    return TRUE;
}

static void InvalidateLockColors(HWND d)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        InvalidateRect(GetDlgItem(d, IDC_LCOLOR_BASE + i), NULL, TRUE);
}

static void PickColor(HWND d, COLORREF *c)
{
    CHOOSECOLORW cc;
    ZeroMemory(&cc, sizeof cc);
    cc.lStructSize  = sizeof cc;
    cc.hwndOwner    = d;
    cc.rgbResult    = *c;
    cc.lpCustColors = g_custom;
    cc.Flags        = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&cc)) {
        *c = cc.rgbResult;
        InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
    }
}

/* Colour presets for the shared "on" colour. */
static void ShowPresets(HWND d)
{
    HMENU m = CreatePopupMenu();
    if (!m) return;
    for (int k = 0; k < PRESET_COUNT; k++)
        AppendMenuW(m, MF_STRING, IDM_PRESET_BASE + (UINT)k, App_Str(IDS_PRESET_BASE + (UINT)k));
    RECT r;
    GetWindowRect(GetDlgItem(d, IDC_PRESETS), &r);
    UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_TOPALIGN | Lang_MenuFlags(TPM_LEFTALIGN),
                                      Lang_IsRtl() ? r.right : r.left, r.bottom, d, NULL);
    DestroyMenu(m);
    if (cmd < IDM_PRESET_BASE || cmd >= IDM_PRESET_BASE + PRESET_COUNT) return;

    int k = (int)(cmd - IDM_PRESET_BASE);
    g_edit.onColor   = k < 3 ? PRESETS[k] : App_AccentColor();
    g_edit.offColor  = DEFAULT_OFF_COLOR;
    g_edit.textColor = DEFAULT_TEXT_COLOR;
    InvalidateRect(GetDlgItem(d, IDC_COLOR_ON), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_OFF), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_TEXT), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
    InvalidateLockColors(d); /* those using the shared colour change too */
}

/* A lock's own "on" colour: the shared Appearance colour (the default),
 * a preset, or any colour. */
static void LockColorMenu(HWND d, int i)
{
    HMENU m = CreatePopupMenu();
    if (!m) return;
    COLORREF *c = &g_edit.lock[i].color;
    AppendMenuW(m, MF_STRING | (*c == CLR_INVALID ? MF_CHECKED : 0), IDM_LCOLOR_SHARED,
                App_Str(IDS_LCOLOR_SHARED));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_LCOLOR_PRESET + 0, App_Str(IDS_LCOLOR_GREEN));
    for (int k = 1; k < PRESET_COUNT; k++)
        AppendMenuW(m, MF_STRING, IDM_LCOLOR_PRESET + (UINT)k, App_Str(IDS_PRESET_BASE + (UINT)k));
    AppendMenuW(m, MF_STRING, IDM_LCOLOR_CUSTOM, App_Str(IDS_LCOLOR_CUSTOM));
    RECT r;
    GetWindowRect(GetDlgItem(d, IDC_LCOLOR_BASE + i), &r);
    UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_TOPALIGN | Lang_MenuFlags(TPM_LEFTALIGN),
                                      Lang_IsRtl() ? r.right : r.left, r.bottom, d, NULL);
    DestroyMenu(m);

    if (cmd == IDM_LCOLOR_SHARED) {
        *c = CLR_INVALID;
    } else if (cmd >= IDM_LCOLOR_PRESET && cmd < IDM_LCOLOR_PRESET + PRESET_COUNT) {
        int k = (int)(cmd - IDM_LCOLOR_PRESET);
        *c = k < 3 ? PRESETS[k] : App_AccentColor();
    } else if (cmd == IDM_LCOLOR_CUSTOM) {
        COLORREF pick = Settings_LockColor(&g_edit, i);
        PickColor(d, &pick);
        if (pick != Settings_LockColor(&g_edit, i)) *c = pick;
    } else {
        return;
    }
    InvalidateRect(GetDlgItem(d, IDC_LCOLOR_BASE + i), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
}

static void DrawSwatch(const DRAWITEMSTRUCT *di, COLORREF c)
{
    RECT r = di->rcItem;
    if (Theme_IsDark()) {
        /* A flat dark button: the classic 3D frame looks out of place. */
        HBRUSH bg = CreateSolidBrush((di->itemState & ODS_SELECTED) ? RGB(0x3A, 0x3A, 0x3A) : RGB(0x2D, 0x2D, 0x2D));
        FillRect(di->hDC, &r, bg);
        DeleteObject(bg);
        HBRUSH edge = CreateSolidBrush(RGB(0x5A, 0x5A, 0x5A));
        FrameRect(di->hDC, &r, edge);
        DeleteObject(edge);
    } else {
        DrawFrameControl(di->hDC, &r, DFC_BUTTON,
                         DFCS_BUTTONPUSH | ((di->itemState & ODS_SELECTED) ? DFCS_PUSHED : 0));
    }
    InflateRect(&r, -4, -4);
    HBRUSH b = CreateSolidBrush(c);
    FillRect(di->hDC, &r, b);
    DeleteObject(b);
    FrameRect(di->hDC, &r, GetSysColorBrush(COLOR_BTNSHADOW));
    if (di->itemState & ODS_FOCUS) {
        RECT f = di->rcItem;
        InflateRect(&f, -2, -2);
        DrawFocusRect(di->hDC, &f);
    }
}

/* A 1 px divider line, vertical or horizontal depending on the control's
 * shape: soft grey on light, dark grey on dark, the system's own shadow
 * colour in high contrast. Shared by Settings and About. */
static void DrawDivider(const DRAWITEMSTRUCT *di)
{
    RECT r = di->rcItem;
    HBRUSH bg = CreateSolidBrush(Theme_Background());
    FillRect(di->hDC, &r, bg);
    DeleteObject(bg);
    COLORREF c = App_HighContrast() ? GetSysColor(COLOR_BTNSHADOW)
               : Theme_IsDark()      ? RGB(0x45, 0x45, 0x45) : RGB(0xD0, 0xD0, 0xD0);
    HBRUSH line = CreateSolidBrush(c);
    int midX = (r.left + r.right) / 2, midY = (r.top + r.bottom) / 2;
    RECT l = (r.right - r.left) > (r.bottom - r.top)
        ? (RECT){ r.left, midY, r.right, midY + 1 }     /* horizontal */
        : (RECT){ midX, r.top, midX + 1, r.bottom };    /* vertical   */
    FillRect(di->hDC, &l, line);
    DeleteObject(line);
}

static void DrawIconAt(HDC dc, HICON ic, int *x, int y, int s, int gap)
{
    if (ic) {
        DrawIconEx(dc, *x, y, ic, s, s, 0, NULL, DI_NORMAL);
        DestroyIcon(ic);
    }
    *x += s + gap;
}

/* Draw the icons at real tray size, on and off, across one strip. */
static void DrawStripIcons(HDC dc, const IconLook *lk, int x, int y, int s)
{
    int gap = s / 4 + 1;
    const wchar_t *onL[LOCK_COUNT], *offL[LOCK_COUNT];
    COLORREF col[LOCK_COUNT];
    int n = 0;
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_edit.lock[i].show) continue;
        onL[n]  = g_edit.lock[i].on[0]  ? g_edit.lock[i].on  : LOCKS[i].defOn;
        offL[n] = g_edit.lock[i].off[0] ? g_edit.lock[i].off : LOCKS[i].defOff;
        col[n]  = lk->highContrast ? lk->onColor : Settings_LockColor(&g_edit, i);
        n++;
    }

    if (g_edit.combine) {
        /* Combined icon: all on, then all off. */
        BOOL allOn[LOCK_COUNT]  = { TRUE, TRUE, TRUE, TRUE, TRUE };
        BOOL allOff[LOCK_COUNT] = { FALSE, FALSE, FALSE, FALSE, FALSE };
        DrawIconAt(dc, Icon_CreateCombined(lk, n, onL, offL, col, allOn, s), &x, y, s, gap);
        DrawIconAt(dc, Icon_CreateCombined(lk, n, onL, offL, col, allOff, s), &x, y, s, gap);
        return;
    }
    for (int k = 0; k < n; k++) {
        HICON on, off;
        IconLook cell = *lk;
        cell.onColor = col[k];
        Icon_CreatePair(&cell, onL[k], offL[k], s, &on, &off);
        DrawIconAt(dc, on,  &x, y, s, gap);
        DrawIconAt(dc, off, &x, y, s, gap);
        x += gap * 3;
    }
}

/* Preview: a light and a dark taskbar strip, each labelled, with the
 * user's own taskbar marked, so the looks can be judged in both modes
 * whatever theme this window uses. High contrast shows one strip in the
 * system colours. */
static void DrawPreview(const DRAWITEMSTRUCT *di)
{
    HDC  dc = di->hDC;
    RECT rc = di->rcItem;
    Lang_KeepBitmapsUnmirrored(dc);
    FillRect(dc, &rc, GetSysColorBrush(COLOR_BTNFACE));
    if (Theme_IsDark()) {
        HBRUSH b = CreateSolidBrush(Theme_Background());
        FillRect(dc, &rc, b);
        DeleteObject(b);
    }

    IconLook lk;
    App_GetLook(&g_edit, &lk);
    int  s        = App_TrayIconSize();
    BOOL hc       = App_HighContrast();
    BOOL yoursDark = App_TaskbarIsDark();
    int  strips   = hc ? 1 : 2;
    int  rowH     = (rc.bottom - rc.top - (strips - 1) * 2) / strips;

    HGDIOBJ of = SelectObject(dc, (HFONT)SendMessageW(GetParent(di->hwndItem), WM_GETFONT, 0, 0));
    SetBkMode(dc, TRANSPARENT);

    /* Labels: measure both so the icons line up. */
    wchar_t labels[2][96];
    int labelW = 0;
    for (int k = 0; k < strips; k++) {
        BOOL dark = hc ? yoursDark : (k == 1);
        const wchar_t *name = hc ? L"" : App_Str(dark ? IDS_PREVIEW_DARK : IDS_PREVIEW_LIGHT);
        if (!hc && dark == yoursDark)
            StringCchPrintfW(labels[k], ARRAYSIZE(labels[k]), App_Str(IDS_PREVIEW_YOURS), name);
        else
            StringCchCopyW(labels[k], ARRAYSIZE(labels[k]), name);
        Lang_Embed(labels[k], ARRAYSIZE(labels[k]));
        SIZE ts = { 0, 0 };
        GetTextExtentPoint32W(dc, labels[k], (int)wcslen(labels[k]), &ts);
        if (ts.cx > labelW) labelW = ts.cx;
    }

    for (int k = 0; k < strips; k++) {
        BOOL dark = hc ? yoursDark : (k == 1);
        RECT strip = { rc.left, rc.top + k * (rowH + 2), rc.right, rc.top + k * (rowH + 2) + rowH };
        COLORREF bg = hc ? App_TaskbarColor()
                    : dark ? (yoursDark ? App_TaskbarColor() : RGB(0x20, 0x20, 0x20))
                           : (yoursDark ? RGB(0xEE, 0xEE, 0xEE) : App_TaskbarColor());
        HBRUSH b = CreateSolidBrush(bg);
        FillRect(dc, &strip, b);
        DeleteObject(b);
        /* Hairline edge, so a strip matching the window still reads as one. */
        HBRUSH edge = CreateSolidBrush(Theme_IsDark() ? RGB(0x4A, 0x4A, 0x4A) : RGB(0xC8, 0xC8, 0xC8));
        FrameRect(dc, &strip, edge);
        DeleteObject(edge);

        int pad = s / 2;
        RECT tr = { strip.left + pad, strip.top, strip.left + pad + labelW, strip.bottom };
        SetTextColor(dc, hc ? GetSysColor(COLOR_WINDOWTEXT) : dark ? RGB(0xFF, 0xFF, 0xFF) : RGB(0x1A, 0x1A, 0x1A));
        DrawTextW(dc, labels[k], -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX |
                  Lang_DrawTextFlags());

        lk.darkTaskbar = dark;
        int x = tr.right + (labelW ? pad : 0);
        DrawStripIcons(dc, &lk, x, strip.top + (rowH - s) / 2, s);
    }
    SelectObject(dc, of);
}

/* Item height of the page list: room for a title on two lines. Follows
 * the dialog font, which carries the text size. */
static UINT NavItemHeight(HWND d)
{
    RECT r = { 0, 0, 0, 20 };
    MapDialogRect(d, &r);
    return (UINT)min(max(r.bottom, 1), 255);   /* owner-draw fixed maximum */
}

static COLORREF Mix(COLORREF a, COLORREF b, int pctB)
{
    return RGB((GetRValue(a) * (100 - pctB) + GetRValue(b) * pctB) / 100,
               (GetGValue(a) * (100 - pctB) + GetGValue(b) * pctB) / 100,
               (GetBValue(a) * (100 - pctB) + GetBValue(b) * pctB) / 100);
}

/* One page title in the list, styled like Windows 11 Settings: the
 * selected page gets a soft fill, an accent marker at its leading edge
 * and semibold text, so it never relies on colour alone. High contrast
 * uses the system highlight. A mirrored (right-to-left) window mirrors
 * this DC, so "left" is the leading edge either way. */
static void DrawNav(HWND d, const DRAWITEMSTRUCT *di)
{
    HDC  dc = di->hDC;
    RECT rc = di->rcItem;
    BOOL hc = App_HighContrast();
    COLORREF bg = hc ? GetSysColor(COLOR_BTNFACE) : Theme_Background();
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(dc, &rc, b);
    DeleteObject(b);
    int dpi = (int)GetDpiForWindow(d);
    RECT inset = rc;
    InflateRect(&inset, -MulDiv(2, dpi, 96), -MulDiv(1, dpi, 96));
    BOOL focusRect = (di->itemState & ODS_FOCUS) && !(di->itemState & ODS_NOFOCUSRECT);
    if (di->itemID == (UINT)-1) {
        if (focusRect) DrawFocusRect(dc, &inset);
        return;
    }
    BOOL selected = (di->itemState & ODS_SELECTED) != 0;
    COLORREF fg = hc ? GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT) : Theme_Text();
    if (selected && hc) {
        FillRect(dc, &inset, GetSysColorBrush(COLOR_HIGHLIGHT));
    } else if (selected) {
        HBRUSH fill = CreateSolidBrush(Mix(Theme_Background(), Theme_Text(), 10));
        HGDIOBJ ob = SelectObject(dc, fill), op = SelectObject(dc, GetStockObject(NULL_PEN));
        int rad = MulDiv(8, dpi, 96);
        RoundRect(dc, inset.left, inset.top, inset.right + 1, inset.bottom + 1, rad, rad);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(fill);
        int pw = max(3, MulDiv(3, dpi, 96)), ph = (rc.bottom - rc.top) / 2;
        RECT pill = { inset.left, rc.top + (rc.bottom - rc.top - ph) / 2, inset.left + pw, 0 };
        pill.bottom = pill.top + ph;
        HBRUSH accent = CreateSolidBrush(Theme_AccentColor());
        HGDIOBJ oa = SelectObject(dc, accent), op2 = SelectObject(dc, GetStockObject(NULL_PEN));
        RoundRect(dc, pill.left, pill.top, pill.right + 1, pill.bottom + 1, pw, pw);
        SelectObject(dc, oa);
        SelectObject(dc, op2);
        DeleteObject(accent);
    }

    wchar_t text[128] = L"";
    LRESULT len = SendMessageW(di->hwndItem, LB_GETTEXTLEN, di->itemID, 0);
    if (len >= 0 && len < (LRESULT)ARRAYSIZE(text))
        SendMessageW(di->hwndItem, LB_GETTEXT, di->itemID, (LPARAM)text);
    Lang_Embed(text, ARRAYSIZE(text));
    HFONT font = selected && g_navBoldFont ? g_navBoldFont
               : (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0);
    HGDIOBJ of = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    RECT pad = { 3, 0, 8, 0 };   /* trailing (left), leading (right) padding in DLU */
    MapDialogRect(d, &pad);
    RECT tr = { rc.left + pad.right, rc.top, rc.right - pad.left, rc.bottom };
    UINT fmt = DT_LEFT | DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS | DT_NOPREFIX |
               Lang_DrawTextFlags();
    RECT calc = tr;
    DrawTextW(dc, text, -1, &calc, fmt | DT_CALCRECT);
    int h = min(calc.bottom - calc.top, tr.bottom - tr.top);
    tr.top += (tr.bottom - tr.top - h) / 2;
    tr.bottom = tr.top + h;
    DrawTextW(dc, text, -1, &tr, fmt);
    SelectObject(dc, of);
    if (focusRect) DrawFocusRect(dc, &inset);
}

static void SettingsHelp(HWND d, UINT text, UINT title)
{
    MessageBoxW(d, App_Str(text), App_Str(title), MB_OK |
                (Lang_IsRtl() ? MB_RTLREADING | MB_RIGHT : 0));
}

static INT_PTR CALLBACK DlgProc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    INT_PTR ret;
    if (ScrollDialog(d, msg, wp, lp)) return TRUE;
    /* The page list wears the window's background in every theme; combo
     * drop-down lists keep the edit colours Theme_DialogMessage gives. */
    if (msg == WM_CTLCOLORLISTBOX && (HWND)lp == GetDlgItem(d, IDC_NAV)) {
        BOOL hc = App_HighContrast();
        SetBkColor((HDC)wp, hc ? GetSysColor(COLOR_BTNFACE) : Theme_Background());
        SetTextColor((HDC)wp, hc ? GetSysColor(COLOR_BTNTEXT) : Theme_Text());
        return (INT_PTR)Theme_BackgroundBrush();
    }
    if (ThemeMessage(d, msg, wp, lp, &ret)) return ret;

    switch (msg) {
    case WM_MEASUREITEM: {
        /* Sent while the list is created, before WM_INITDIALOG. */
        MEASUREITEMSTRUCT *mi = (MEASUREITEMSTRUCT *)lp;
        if (mi->CtlType != ODT_LISTBOX || mi->CtlID != IDC_NAV) break;
        mi->itemHeight = NavItemHeight(d);
        return TRUE;
    }
    case WM_INITDIALOG: {
        g_dlg  = d;
        g_tip  = NULL;   /* the last window's went with it */
        g_edit = g_settings;
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        g_comInitialized = SUCCEEDED(hr);
        if (g_comInitialized || hr == RPC_E_CHANGED_MODE)
            CoCreateInstance(&CLSID_AccPropServices, NULL, CLSCTX_INPROC_SERVER,
                             &IID_IAccPropServices, (void **)&g_acc);
        HICON big = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                      GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
        /* Not named "small": MSVC's RPC headers #define small as char. */
        HICON smallIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
        SendMessageW(d, WM_SETICON, ICON_BIG, (LPARAM)big);
        SendMessageW(d, WM_SETICON, ICON_SMALL, (LPARAM)smallIcon);
        g_headingFont = DeriveFont(d, FW_SEMIBOLD, 115);
        if (g_headingFont)
            for (int k = 0; k < HEADING_COUNT; k++)
                SendDlgItemMessageW(d, IDC_HDR_BASE + k, WM_SETFONT, (WPARAM)g_headingFont, TRUE);
        g_navBoldFont = DeriveFont(d, FW_SEMIBOLD, 100);
        SetSettingsText(d);
        LoadControls(d, &g_edit, Autostart_IsEnabled());
        SendDlgItemMessageW(d, IDC_NAV, LB_SETITEMHEIGHT, 0, NavItemHeight(d));
        ShowPage(d, g_page, FALSE);
#ifdef LOCKLIGHTS_WINDOW_TEST
        CheckPages(d);
#endif
        g_recheckSpeech = FALSE;
        if (!lp) UpdateSpeechControls(d, FALSE);
        Theme_ApplyDialog(d);
        g_fitOnRestore = lp != 0;
        if (!lp) FitDialog(d);
        return !lp; /* A quiet launch must leave keyboard focus alone. */
    }

    case WM_SIZE:
        if (wp == SIZE_RESTORED && g_fitOnRestore) {
            g_fitOnRestore = FALSE;
            FitDialog(d);
            UpdateSpeechControls(d, FALSE);
        }
        break;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE && !HIWORD(wp) && g_recheckSpeech) {
            g_recheckSpeech = FALSE;
            UpdateSpeechControls(d, FALSE);
        }
        break;
    case WM_HELP: {
        const HELPINFO *info = (const HELPINFO *)lp;
        if (!info || info->iContextType != HELPINFO_WINDOW) break;
        int id = info->iCtrlId;
        if (id == IDC_LBL_KEEP || (id >= IDC_KEEP_BASE && id < IDC_KEEP_BASE + LOCK_COUNT))
            SettingsHelp(d, IDS_TIP_KEEP, IDS_COL_KEEP);
        else if (id == IDC_COMBINE) SettingsHelp(d, IDS_TIP_COMBINE, IDS_HDR_INDICATORS);
        else if (id == IDC_BANDON) SettingsHelp(d, IDS_TIP_DISPLAY, IDS_LBL_BANDON);
        else break;
        return TRUE;
    }
    case WM_SETTINGCHANGE:
        /* The taskbar theme may have changed: redraw the preview strip. */
        InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
        break;

    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)lp;
        if (di->CtlType == ODT_LISTBOX && di->CtlID == IDC_NAV) {
            DrawNav(d, di);
            return TRUE;
        }
        switch (di->CtlID) {
        case IDC_COLOR_ON:   DrawSwatch(di, g_edit.onColor);   return TRUE;
        case IDC_COLOR_OFF:  DrawSwatch(di, g_edit.offColor);  return TRUE;
        case IDC_COLOR_TEXT: DrawSwatch(di, g_edit.textColor); return TRUE;
        case IDC_PREVIEW:    DrawPreview(di);                  return TRUE;
        default:
            if (di->CtlID >= IDC_LCOLOR_BASE && di->CtlID < IDC_LCOLOR_BASE + LOCK_COUNT) {
                DrawSwatch(di, Settings_LockColor(&g_edit, (int)di->CtlID - IDC_LCOLOR_BASE));
                return TRUE;
            }
            break;
        case IDC_DIVIDER:
        case IDC_DIVIDER2:   DrawDivider(di);                  return TRUE;
        }
        break;
    }

    case WM_NOTIFY: {
        const NMHDR *nh = (const NMHDR *)lp;
        if (nh->code != NM_CLICK && nh->code != NM_RETURN) break;
        if (nh->idFrom == IDC_ABOUT) {
            App_ShowAbout(d);
            return TRUE;
        }
        if (nh->idFrom == IDC_LBL_KEEP) {
            SettingsHelp(d, IDS_TIP_KEEP, IDS_COL_KEEP);
            return TRUE;
        }
        if (nh->idFrom == IDC_TRAY_SETTINGS) {
            if ((INT_PTR)ShellExecuteW(d, L"open", L"ms-settings:taskbar", NULL, NULL, SW_SHOWNORMAL) <= 32)
                SettingsHelp(d, IDS_TRAY_GUIDE, IDS_TRAY_SETTINGS);
            return TRUE;
        }
        if (nh->idFrom == IDC_SPEECH_SETTINGS) {
            g_recheckSpeech = TRUE;
            ShellExecuteW(d, L"open", g_soundHelp ? L"ms-settings:sound" : L"ms-settings:speech",
                          NULL, NULL, SW_SHOWNORMAL);
            return TRUE;
        }
        if (nh->idFrom == IDC_TOGGLEKEYS) {
            /* Windows' own Toggle Keys setting (Accessibility > Keyboard)
             * plays a sound for Caps, Num and Scroll Lock. */
            ShellExecuteW(d, L"open", L"ms-settings:easeofaccess-keyboard", NULL, NULL, SW_SHOWNORMAL);
            return TRUE;
        }
        if (STORE_EDITION && nh->idFrom == IDC_AUTOSTART) {
            ShellExecuteW(d, L"open", L"ms-settings:startupapps", NULL, NULL, SW_SHOWNORMAL);
            return TRUE;
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id == IDC_NAV) {
            if (code == LBN_SELCHANGE) {
                LRESULT sel = SendMessageW((HWND)lp, LB_GETCURSEL, 0, 0);
                if (sel >= 0) ShowPage(d, (int)sel, FALSE);
            }
            return TRUE;
        }
        if (g_loading) break;
        /* The label boxes for the tray icons (not the text-label boxes,
         * whose ids sit between them) redraw the preview as you type. */
        if ((id >= IDC_SHOW_BASE && id < IDC_SHOW_BASE + LOCK_COUNT && code == BN_CLICKED) ||
            (id >= IDC_HIDE_BASE && id < IDC_HIDE_BASE + LOCK_COUNT && code == BN_CLICKED) ||
            (((id >= IDC_ON_BASE && id < IDC_ON_BASE + LOCK_COUNT) ||
              (id >= IDC_OFF_BASE && id < IDC_OFF_BASE + LOCK_COUNT)) && code == EN_CHANGE) ||
            ((id == IDC_STYLE || id == IDC_OFFSTYLE) && code == CBN_SELCHANGE) ||
            (id >= IDC_KEEP_BASE && id < IDC_KEEP_BASE + LOCK_COUNT && code == CBN_SELCHANGE) ||
            (id == IDC_COMBINE && code == BN_CLICKED)) {
            ReadControls(d);
            InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
            return TRUE;
        }
        if (id >= IDC_LCOLOR_BASE && id < IDC_LCOLOR_BASE + LOCK_COUNT && code == BN_CLICKED) {
            LockColorMenu(d, id - IDC_LCOLOR_BASE);
            DescribeColors(d);
            return TRUE;
        }
        switch (id) {
        case IDC_COLOR_ON:   PickColor(d, &g_edit.onColor);   InvalidateRect((HWND)lp, NULL, TRUE);
                             InvalidateLockColors(d); DescribeColors(d); return TRUE;
        case IDC_COLOR_OFF:  PickColor(d, &g_edit.offColor);  DescribeColors(d); InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_COLOR_TEXT: PickColor(d, &g_edit.textColor); DescribeColors(d); InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_PRESETS:    ShowPresets(d); DescribeColors(d); return TRUE;
        case IDC_TEST_POPUP:
            ReadControls(d);
            Osd_Show(0, TRUE, &g_edit, TRUE);
            return TRUE;
        case IDC_TEST_VOICE:
            if (UpdateSpeechControls(d, FALSE) == SPEECH_READY) {
                int lock = 0;
                for (int i = 0; i < LOCK_COUNT; i++) {
                    if (Checked(d, IDC_SPEAK_BASE + i)) { lock = i; break; }
                }
                /* A successful submission can still go to muted headphones
                 * or the wrong device. Keep sound settings within reach. */
                g_soundHelp = TRUE;
                SetLinkText(d, IDC_SPEECH_SETTINGS, NULL, App_Str(IDS_SOUND_SETTINGS));
                App_TestVoice(lock);
            }
            return TRUE;
        case IDC_TASKBARBAND:
            if (code == BN_CLICKED) {
                if (g_edit.taskbarBand) ReadBandOn(d);
                g_edit.taskbarBand = Checked(d, IDC_TASKBARBAND);
                FillBandOn(d, &g_edit);
            }
            return TRUE;
        case IDC_RESET:
            Settings_Defaults(&g_edit);
            LoadControls(d, &g_edit, Checked(d, IDC_AUTOSTART));
            return TRUE;
        case IDC_APPLY:
            if (Apply(d) && g_reopen) {
                DestroyWindow(d);
                Dialog_Show();
            }
            return TRUE;
        case IDOK:
        case IDCANCEL:
            if (id == IDOK && !Apply(d)) return TRUE;
            if (STORE_EDITION && g_settings.taskButton && !g_reopen) {
                ShowWindow(d, SW_MINIMIZE);
                g_edit = g_settings;
                LoadControls(d, &g_edit, FALSE);
                App_Trim();
            } else {
                DestroyWindow(d);
                if (STORE_EDITION && g_settings.taskButton) Dialog_StartMinimized();
            }
            return TRUE;
        }
        break;
    }

    case WM_NCDESTROY:
        App_Trim();
        break;
    case WM_CLOSE:
        SendMessageW(d, WM_COMMAND, IDCANCEL, 0);
        return TRUE;
    case WM_DESTROY: {
        g_dlg = NULL;
        if (g_acc) {
            EnumChildWindows(d, ClearAnnotations, 0);
            IAccPropServices_Release(g_acc);
            g_acc = NULL;
        }
        if (g_comInitialized) { CoUninitialize(); g_comInitialized = FALSE; }
        HICON big   = (HICON)SendMessageW(d, WM_GETICON, ICON_BIG, 0);
        HICON smallIcon = (HICON)SendMessageW(d, WM_GETICON, ICON_SMALL, 0);
        if (big)       DestroyIcon(big);
        if (smallIcon) DestroyIcon(smallIcon);
        if (g_headingFont) { DeleteObject(g_headingFont); g_headingFont = NULL; }
        if (g_navBoldFont) { DeleteObject(g_navBoldFont); g_navBoldFont = NULL; }
#ifdef LOCKLIGHTS_WINDOW_TEST
        RemovePropW(d, L"LockLights.TestPagesOk");
#endif
        if (g_mons) { HeapFree(GetProcessHeap(), 0, g_mons); g_mons = NULL; }
        g_nMons = 0;
        break;
    }
    }
    return FALSE;
}

static void CreateSettings(BOOL quiet)
{
    if (g_dlg) return;
    App_InitLinkControl();
    g_reopen = FALSE;
    RunDialog(IDD_SETTINGS, NULL, DlgProc, quiet);
}

void Dialog_Show(void)
{
    CreateSettings(FALSE);
    if (!g_dlg) return;
    ShowWindow(g_dlg, IsIconic(g_dlg) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(GetLastActivePopup(g_dlg));
}

void Dialog_StartMinimized(void)
{
    CreateSettings(TRUE);
    if (!g_dlg) return;
    SetWindowPos(g_dlg, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE |
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetWindowLongPtrW(g_dlg, GWL_EXSTYLE, GetWindowLongPtrW(g_dlg, GWL_EXSTYLE) & ~WS_EX_NOACTIVATE);
    SetWindowPos(g_dlg, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE |
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/* An open drop-down list owns the keyboard: leave Ctrl+Tab to it. */
static BOOL ComboDropped(HWND h)
{
    for (int k = 0; k < 2 && h; k++, h = GetParent(h)) {
        wchar_t cls[16];
        if (GetClassNameW(h, cls, ARRAYSIZE(cls)) && lstrcmpiW(cls, WC_COMBOBOXW) == 0)
            return SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) != 0;
    }
    return FALSE;
}

/* Does a button's or label's text underline `ch` ("&P")? */
static BOOL HasMnemonic(HWND h, wchar_t ch)
{
    wchar_t cls[16], text[256];
    if (!GetClassNameW(h, cls, ARRAYSIZE(cls))) return FALSE;
    BOOL isStatic = lstrcmpiW(cls, WC_STATICW) == 0;
    if (!isStatic && lstrcmpiW(cls, WC_BUTTONW) != 0) return FALSE;  /* edits hold the user's text */
    LONG style = GetWindowLongW(h, GWL_STYLE);
    if (isStatic && (style & SS_NOPREFIX)) return FALSE;
    if (!isStatic && (style & BS_TYPEMASK) == BS_OWNERDRAW) return FALSE;
    GetWindowTextW(h, text, ARRAYSIZE(text));
    size_t i = 0;
    while (text[i]) {
        if (text[i] != L'&') { i += 1; continue; }
        if (text[i + 1] == L'&') { i += 2; continue; }   /* "&&" is a literal & */
        return text[i + 1] &&
               CharUpperW((LPWSTR)(UINT_PTR)text[i + 1]) == CharUpperW((LPWSTR)(UINT_PTR)ch);
    }
    return FALSE;
}

/* Mnemonics (Alt+letter, or a bare letter while a button has focus) for
 * the page on show only. The dialog manager would also match a control
 * on a hidden page: "&Presets" would answer Alt+P on the Pop-up page. So
 * match visible, enabled controls here, the way it does: the next one
 * after the focus; a label passes on to the control after it; a lone
 * match on a button presses it. TRUE if the key was dealt with. */
static BOOL PageMnemonic(HWND d, wchar_t ch)
{
    HWND focus = GetFocus(), first = NULL, target = NULL;
    BOOL after = !(focus && IsChild(d, focus)), hidden = FALSE;
    int matches = 0;
    /* Search after the focus, then wrap round (the focus itself last). */
    for (int pass = 0; pass < 2 && !first; pass++) {
        for (HWND h = GetWindow(d, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT)) {
            BOOL isFocus = h == focus;
            if (isFocus && pass == 0) after = TRUE;
            if (!HasMnemonic(h, ch)) continue;
            if (!IsWindowVisible(h) || !IsWindowEnabled(h)) { hidden = TRUE; continue; }
            if (pass == 0) matches++;
            if (after && !first && !(isFocus && pass == 0)) first = h;
        }
        after = TRUE;
    }
    if (!first) return hidden;   /* only hidden ones: as if nothing matched */
    wchar_t cls[16];
    GetClassNameW(first, cls, ARRAYSIZE(cls));
    target = lstrcmpiW(cls, WC_STATICW) == 0 ? GetNextDlgTabItem(d, first, FALSE) : first;
    if (!target) return TRUE;
    LONG type = GetWindowLongW(target, GWL_STYLE) & BS_TYPEMASK;
    BOOL button = GetClassNameW(target, cls, ARRAYSIZE(cls)) && lstrcmpiW(cls, WC_BUTTONW) == 0;
    if (button && matches == 1 && (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON)) {
        SendMessageW(target, BM_CLICK, 0, 0);
        return TRUE;
    }
    SendMessageW(d, WM_NEXTDLGCTL, (WPARAM)target, TRUE);
    if (button && matches == 1 && type != BS_GROUPBOX) SendMessageW(target, BM_CLICK, 0, 0);
    return TRUE;
}

/* When large text has given the window scroll bars, keep the focused
 * control in view after a key moves the focus: neither the dialog
 * manager nor our page mnemonics scroll for it. */
static void ScrollFocusIntoView(void)
{
    HWND focus = GetFocus();
    if (!focus || !g_dlg || !IsChild(g_dlg, focus) ||
        !(GetWindowLongPtrW(g_dlg, GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL))) return;
    RECT r, view;
    GetWindowRect(focus, &r);
    MapWindowPoints(NULL, g_dlg, (POINT *)&r, 2);
    GetClientRect(g_dlg, &view);
    if (r.left < 0 || r.right > view.right)
        ScrollBy(g_dlg, SB_HORZ, r.left < 0 ? r.left : r.right - view.right);
    if (r.top < 0 || r.bottom > view.bottom)
        ScrollBy(g_dlg, SB_VERT, r.top < 0 ? r.top : r.bottom - view.bottom);
}

BOOL Dialog_HandleMessage(MSG *msg)
{
    if (g_dlg && (msg->hwnd == g_dlg || IsChild(g_dlg, msg->hwnd))) {
        BOOL alt = msg->message == WM_SYSCHAR;
        BOOL bare = msg->message == WM_CHAR && msg->wParam > L' ' &&
                    !(SendMessageW(msg->hwnd, WM_GETDLGCODE, msg->wParam, (LPARAM)msg) &
                      (DLGC_WANTCHARS | DLGC_WANTALLKEYS | DLGC_HASSETSEL));
        if ((alt || bare) && PageMnemonic(g_dlg, (wchar_t)msg->wParam)) {
            ScrollFocusIntoView();
            return TRUE;
        }
    }
    /* Ctrl+Tab / Ctrl+Shift+Tab (and Ctrl+PgDn / Ctrl+PgUp) step through
     * the pages, as in a tabbed window. Caught before IsDialogMessage,
     * which would treat Ctrl+Tab as Tab. Focus moves into the new page if
     * it was in the old one; on the page list it stays there. */
    if (g_dlg && msg->message == WM_KEYDOWN && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 &&
        (msg->wParam == VK_TAB || msg->wParam == VK_NEXT || msg->wParam == VK_PRIOR) &&
        (msg->hwnd == g_dlg || IsChild(g_dlg, msg->hwnd)) && !ComboDropped(msg->hwnd)) {
        BOOL back = msg->wParam == VK_PRIOR || (msg->wParam == VK_TAB && GetKeyState(VK_SHIFT) < 0);
        HWND nav = GetDlgItem(g_dlg, IDC_NAV);
        ShowPage(g_dlg, (g_page + (back ? SETPAGE_COUNT - 1 : 1)) % SETPAGE_COUNT, msg->hwnd != nav);
        ScrollFocusIntoView();
        return TRUE;
    }
    if (!g_dlg || !IsDialogMessageW(g_dlg, msg)) return FALSE;
    ScrollFocusIntoView();
    return TRUE;
}

void Dialog_Close(void)
{
    if (g_dlg) DestroyWindow(g_dlg);
}
