/* Settings window. It only exists while open, so it costs nothing the
 * rest of the time. */

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include "app.h"
#include "icons.h"
#include "resource.h"

#define PRESET_COUNT 4 /* green, blue, amber, Windows accent */

static HWND     g_dlg;
static Settings g_edit;      /* working copy shown in the dialog */
static BOOL     g_loading;   /* ignore change notifications while filling */
static COLORREF g_custom[16];

static void Check(HWND d, int id, BOOL on)
{
    CheckDlgButton(d, id, on ? BST_CHECKED : BST_UNCHECKED);
}

static BOOL Checked(HWND d, int id)
{
    return IsDlgButtonChecked(d, id) == BST_CHECKED;
}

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
    DrawFrameControl(di->hDC, &r, DFC_BUTTON,
                     DFCS_BUTTONPUSH | ((di->itemState & ODS_SELECTED) ? DFCS_PUSHED : 0));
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
        BOOL allOn[LOCK_COUNT] = { TRUE, TRUE, TRUE, TRUE, TRUE };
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
    switch (msg) {
    case WM_INITDIALOG: {
        g_dlg  = d;
        g_edit = g_settings;
        HICON big = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                      GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
        HICON small = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
        SendMessageW(d, WM_SETICON, ICON_BIG, (LPARAM)big);
        SendMessageW(d, WM_SETICON, ICON_SMALL, (LPARAM)small);
        LoadControls(d, &g_edit, Autostart_IsEnabled());
        SetForegroundWindow(d);
        return TRUE;
    }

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
        HICON small = (HICON)SendMessageW(d, WM_GETICON, ICON_SMALL, 0);
        if (big)   DestroyIcon(big);
        if (small) DestroyIcon(small);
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
    App_InitLinkControl(); /* for the "About LockLights" link */
    DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_SETTINGS), NULL, DlgProc, 0);
    g_dlg = NULL;
    /* Return the dialog's memory to Windows now that it is closed. */
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

void Dialog_Close(void)
{
    if (g_dlg) EndDialog(g_dlg, IDCANCEL);
}
