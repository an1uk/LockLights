/* Settings and About windows. They only exist while open, so they cost
 * nothing the rest of the time. Both follow light/dark mode and high
 * contrast through theme.c. */

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include "app.h"
#include "icons.h"
#include "theme.h"
#include "resource.h"

#define PRESET_COUNT  4 /* green, blue, amber, Windows accent */
#define HEADING_COUNT 4

static HWND     g_dlg;
static Settings g_edit;      /* working copy shown in the dialog */
static BOOL     g_loading;   /* ignore change notifications while filling */
static COLORREF g_custom[16];
static HFONT    g_headingFont;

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

static void OpenLink(const NMHDR *nh)
{
    const NMLINK *nl = (const NMLINK *)nh;
    /* Only ever open our own https links. */
    if (wcsncmp(nl->item.szUrl, L"https://", 8) == 0)
        ShellExecuteW(NULL, L"open", nl->item.szUrl, NULL, NULL, SW_SHOWNORMAL);
}

/* ---- About window -------------------------------------------------------- */

static INT_PTR CALLBACK AboutProc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    static HFONT titleFont;
    static HICON bigIcon;
    INT_PTR ret;
    if (ThemeMessage(d, msg, wp, lp, &ret)) return ret;

    switch (msg) {
    case WM_INITDIALOG: {
        UINT dpi = GetDpiForWindow(d);
        int  isz = MulDiv(32, (int)(dpi ? dpi : 96), 96);
        bigIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, isz, isz, 0);
        SendDlgItemMessageW(d, IDC_ABOUT_ICON, STM_SETICON, (WPARAM)bigIcon, 0);
        titleFont = DeriveFont(d, FW_SEMIBOLD, 150);
        if (titleFont) SendDlgItemMessageW(d, IDC_ABOUT_TITLE, WM_SETFONT, (WPARAM)titleFont, TRUE);

        wchar_t version[64];
        wsprintfW(version, App_Str(IDS_ABOUT_VERSION), L"" APP_VERSION);
        SetDlgItemTextW(d, IDC_ABOUT_VERSION, version);
        SetDlgItemTextW(d, IDC_ABOUT_TEXT, App_Str(IDS_ABOUT_TEXT));
        SetDlgItemTextW(d, IDC_ABOUT_FOOTER, App_Str(IDS_ABOUT_FOOTER));
        Theme_ApplyDialog(d);
        SetForegroundWindow(d);
        return TRUE;
    }
    case WM_NOTIFY: {
        const NMHDR *nh = (const NMHDR *)lp;
        if ((nh->idFrom == IDC_LINK_GITHUB || nh->idFrom == IDC_LINK_KOFI) &&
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
        if (titleFont) { DeleteObject(titleFont); titleFont = NULL; }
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
    DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_ABOUT), owner, AboutProc, 0);
    open = FALSE;
}

/* ---- Settings window ----------------------------------------------------- */

static void LoadControls(HWND d, const Settings *s, BOOL autostart)
{
    g_loading = TRUE;
    for (int i = 0; i < LOCK_COUNT; i++) {
        SetDlgItemTextW(d, IDC_SHOW_BASE + i, Locks_Name(i));
        Check(d, IDC_SHOW_BASE + i, s->lock[i].show);
        Check(d, IDC_HIDE_BASE + i, s->lock[i].hideOff);
        SendDlgItemMessageW(d, IDC_ON_BASE + i,  EM_SETLIMITTEXT, LABEL_MAX - 1, 0);
        SendDlgItemMessageW(d, IDC_OFF_BASE + i, EM_SETLIMITTEXT, LABEL_MAX - 1, 0);
        SetDlgItemTextW(d, IDC_ON_BASE + i,  s->lock[i].on);
        SetDlgItemTextW(d, IDC_OFF_BASE + i, s->lock[i].off);
    }
    HWND onCombo = GetDlgItem(d, IDC_STYLE), offCombo = GetDlgItem(d, IDC_OFFSTYLE);
    if (SendMessageW(onCombo, CB_GETCOUNT, 0, 0) == 0) {
        for (int k = 0; k < STYLE_COUNT; k++)
            SendMessageW(onCombo, CB_ADDSTRING, 0, (LPARAM)App_Str(IDS_STYLE_BASE + (UINT)k));
        for (int k = 0; k < OFF_COUNT; k++)
            SendMessageW(offCombo, CB_ADDSTRING, 0, (LPARAM)App_Str(IDS_OFFSTYLE_BASE + (UINT)k));
    }
    SendMessageW(onCombo,  CB_SETCURSEL, (WPARAM)s->style, 0);
    SendMessageW(offCombo, CB_SETCURSEL, (WPARAM)s->offStyle, 0);
    Check(d, IDC_CLICKTOGGLE, s->clickToggle);
    Check(d, IDC_POPUP,       s->popup);
    Check(d, IDC_COMBINE,     s->combine);
    Check(d, IDC_UPDATES,     s->updateCheck);
    Check(d, IDC_AUTOSTART,   autostart);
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
        GetDlgItemTextW(d, IDC_ON_BASE + i,  g_edit.lock[i].on,  LABEL_MAX);
        GetDlgItemTextW(d, IDC_OFF_BASE + i, g_edit.lock[i].off, LABEL_MAX);
    }
    LRESULT sel = SendDlgItemMessageW(d, IDC_STYLE, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < STYLE_COUNT) g_edit.style = (int)sel;
    sel = SendDlgItemMessageW(d, IDC_OFFSTYLE, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < OFF_COUNT) g_edit.offStyle = (int)sel;
    g_edit.clickToggle = Checked(d, IDC_CLICKTOGGLE);
    g_edit.popup       = Checked(d, IDC_POPUP);
    g_edit.combine     = Checked(d, IDC_COMBINE);
    g_edit.updateCheck = Checked(d, IDC_UPDATES);
}

static BOOL Apply(HWND d)
{
    ReadControls(d);
    int shown = 0;
    for (int i = 0; i < LOCK_COUNT; i++) shown += g_edit.lock[i].show;
    if (!shown) {
        MessageBoxW(d, App_Str(IDS_NEED_ONE), APP_NAME, MB_OK | MB_ICONINFORMATION);
        return FALSE;
    }
    Settings_Sanitize(&g_edit);
    App_Apply(&g_edit, Checked(d, IDC_AUTOSTART));
    LoadControls(d, &g_edit, Autostart_IsEnabled()); /* show sanitised values */
    return TRUE;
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

/* Colour presets for the "on" colour. Blue and amber stay distinct from
 * the grey "off" icons for people who cannot easily tell green apart. */
static void ShowPresets(HWND d)
{
    HMENU m = CreatePopupMenu();
    if (!m) return;
    for (int k = 0; k < PRESET_COUNT; k++)
        AppendMenuW(m, MF_STRING, IDM_PRESET_BASE + (UINT)k, App_Str(IDS_PRESET_BASE + (UINT)k));
    RECT r;
    GetWindowRect(GetDlgItem(d, IDC_PRESETS), &r);
    UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
                                      r.left, r.bottom, d, NULL);
    DestroyMenu(m);
    if (cmd < IDM_PRESET_BASE || cmd >= IDM_PRESET_BASE + PRESET_COUNT) return;

    static const COLORREF presets[] = {
        DEFAULT_ON_COLOR,          /* green  */
        RGB(0x2F, 0x81, 0xF7),     /* blue   */
        RGB(0xC9, 0x7A, 0x0A),     /* amber  */
    };
    int k = (int)(cmd - IDM_PRESET_BASE);
    g_edit.onColor   = k < 3 ? presets[k] : App_AccentColor();
    g_edit.offColor  = DEFAULT_OFF_COLOR;
    g_edit.textColor = DEFAULT_TEXT_COLOR;
    InvalidateRect(GetDlgItem(d, IDC_COLOR_ON), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_OFF), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_TEXT), NULL, TRUE);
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

static void DrawIconAt(HDC dc, HICON ic, int *x, int y, int s, int gap)
{
    if (ic) {
        DrawIconEx(dc, *x, y, ic, s, s, 0, NULL, DI_NORMAL);
        DestroyIcon(ic);
    }
    *x += s + gap;
}

/* Draw the icons at real tray size, on and off, on a strip coloured like
 * the taskbar so the looks are judged in context. */
static void DrawPreview(const DRAWITEMSTRUCT *di)
{
    HBRUSH strip = CreateSolidBrush(App_TaskbarColor());
    FillRect(di->hDC, &di->rcItem, strip);
    DeleteObject(strip);

    IconLook lk;
    App_GetLook(&g_edit, &lk);
    int s   = App_TrayIconSize();
    int gap = s / 4 + 1;
    int x   = di->rcItem.left + gap * 2;
    int y   = di->rcItem.top + (di->rcItem.bottom - di->rcItem.top - s) / 2;

    const wchar_t *onL[LOCK_COUNT], *offL[LOCK_COUNT];
    int n = 0;
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_edit.lock[i].show) continue;
        onL[n]  = g_edit.lock[i].on[0]  ? g_edit.lock[i].on  : LOCKS[i].defOn;
        offL[n] = g_edit.lock[i].off[0] ? g_edit.lock[i].off : LOCKS[i].defOff;
        n++;
    }

    if (g_edit.combine) {
        /* Combined icon: all on, then all off. */
        BOOL allOn[LOCK_COUNT]  = { TRUE, TRUE, TRUE, TRUE, TRUE };
        BOOL allOff[LOCK_COUNT] = { FALSE, FALSE, FALSE, FALSE, FALSE };
        DrawIconAt(di->hDC, Icon_CreateCombined(&lk, n, onL, offL, allOn, s), &x, y, s, gap);
        DrawIconAt(di->hDC, Icon_CreateCombined(&lk, n, onL, offL, allOff, s), &x, y, s, gap);
        return;
    }
    for (int k = 0; k < n; k++) {
        HICON on, off;
        Icon_CreatePair(&lk, onL[k], offL[k], s, &on, &off);
        DrawIconAt(di->hDC, on,  &x, y, s, gap);
        DrawIconAt(di->hDC, off, &x, y, s, gap);
        x += gap * 3;
    }
}

static INT_PTR CALLBACK DlgProc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    INT_PTR ret;
    if (ThemeMessage(d, msg, wp, lp, &ret)) return ret;

    switch (msg) {
    case WM_INITDIALOG: {
        g_dlg  = d;
        g_edit = g_settings;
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
        LoadControls(d, &g_edit, Autostart_IsEnabled());
        Theme_ApplyDialog(d);
        SetForegroundWindow(d);
        return TRUE;
    }

    case WM_SETTINGCHANGE:
        /* The taskbar theme may have changed: redraw the preview strip. */
        InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
        break;

    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)lp;
        switch (di->CtlID) {
        case IDC_COLOR_ON:   DrawSwatch(di, g_edit.onColor);   return TRUE;
        case IDC_COLOR_OFF:  DrawSwatch(di, g_edit.offColor);  return TRUE;
        case IDC_COLOR_TEXT: DrawSwatch(di, g_edit.textColor); return TRUE;
        case IDC_PREVIEW:    DrawPreview(di);                  return TRUE;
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
        if (nh->idFrom == IDC_TOGGLEKEYS) {
            /* Windows' own Toggle Keys setting (Accessibility > Keyboard)
             * plays a sound for Caps, Num and Scroll Lock. */
            ShellExecuteW(d, L"open", L"ms-settings:easeofaccess-keyboard", NULL, NULL, SW_SHOWNORMAL);
            return TRUE;
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (g_loading) break;
        if ((id >= IDC_SHOW_BASE && id < IDC_SHOW_BASE + LOCK_COUNT && code == BN_CLICKED) ||
            (id >= IDC_HIDE_BASE && id < IDC_HIDE_BASE + LOCK_COUNT && code == BN_CLICKED) ||
            (id >= IDC_ON_BASE && id < IDC_OFF_BASE + LOCK_COUNT && code == EN_CHANGE) ||
            ((id == IDC_STYLE || id == IDC_OFFSTYLE) && code == CBN_SELCHANGE) ||
            (id == IDC_COMBINE && code == BN_CLICKED)) {
            ReadControls(d);
            InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
            return TRUE;
        }
        switch (id) {
        case IDC_COLOR_ON:   PickColor(d, &g_edit.onColor);   InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_COLOR_OFF:  PickColor(d, &g_edit.offColor);  InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_COLOR_TEXT: PickColor(d, &g_edit.textColor); InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_PRESETS:    ShowPresets(d); return TRUE;
        case IDC_RESET:
            Settings_Defaults(&g_edit);
            LoadControls(d, &g_edit, Checked(d, IDC_AUTOSTART));
            return TRUE;
        case IDC_APPLY:
            Apply(d);
            return TRUE;
        case IDOK:
            if (Apply(d)) EndDialog(d, IDOK);
            return TRUE;
        case IDCANCEL:
            EndDialog(d, IDCANCEL);
            return TRUE;
        }
        break;
    }

    case WM_DESTROY: {
        HICON big   = (HICON)SendMessageW(d, WM_GETICON, ICON_BIG, 0);
        HICON smallIcon = (HICON)SendMessageW(d, WM_GETICON, ICON_SMALL, 0);
        if (big)       DestroyIcon(big);
        if (smallIcon) DestroyIcon(smallIcon);
        if (g_headingFont) { DeleteObject(g_headingFont); g_headingFont = NULL; }
        break;
    }
    }
    return FALSE;
}

void Dialog_Show(void)
{
    if (g_dlg) {
        /* Already open (e.g. launched again): bring it forward. */
        ShowWindow(g_dlg, SW_RESTORE);
        SetForegroundWindow(g_dlg);
        return;
    }
    App_InitLinkControl(); /* for the links */
    DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_SETTINGS), NULL, DlgProc, 0);
    g_dlg = NULL;
    /* Return the dialog's memory to Windows now that it is closed. */
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

void Dialog_Close(void)
{
    if (g_dlg) EndDialog(g_dlg, IDCANCEL);
}
