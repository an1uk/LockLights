/* Settings window. It only exists while open, so it costs nothing the
 * rest of the time. */

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include "app.h"
#include "icons.h"
#include "resource.h"

static HWND     g_dlg;
static Settings g_edit;      /* working copy shown in the dialog */
static BOOL     g_loading;   /* ignore change notifications while filling */
static COLORREF g_custom[16];

static void LoadControls(HWND d, const Settings *s, BOOL autostart)
{
    g_loading = TRUE;
    for (int i = 0; i < LOCK_COUNT; i++) {
        SetDlgItemTextW(d, IDC_SHOW_BASE + i, LOCKS[i].name);
        CheckDlgButton(d, IDC_SHOW_BASE + i, s->lock[i].show ? BST_CHECKED : BST_UNCHECKED);
        SendDlgItemMessageW(d, IDC_ON_BASE + i,  EM_SETLIMITTEXT, LABEL_MAX - 1, 0);
        SendDlgItemMessageW(d, IDC_OFF_BASE + i, EM_SETLIMITTEXT, LABEL_MAX - 1, 0);
        SetDlgItemTextW(d, IDC_ON_BASE + i,  s->lock[i].on);
        SetDlgItemTextW(d, IDC_OFF_BASE + i, s->lock[i].off);
    }
    HWND onCombo = GetDlgItem(d, IDC_STYLE), offCombo = GetDlgItem(d, IDC_OFFSTYLE);
    if (SendMessageW(onCombo, CB_GETCOUNT, 0, 0) == 0) {
        for (int k = 0; k < STYLE_COUNT; k++)
            SendMessageW(onCombo, CB_ADDSTRING, 0, (LPARAM)STYLE_NAMES[k]);
        for (int k = 0; k < OFF_COUNT; k++)
            SendMessageW(offCombo, CB_ADDSTRING, 0, (LPARAM)OFF_NAMES[k]);
    }
    SendMessageW(onCombo,  CB_SETCURSEL, (WPARAM)s->style, 0);
    SendMessageW(offCombo, CB_SETCURSEL, (WPARAM)s->offStyle, 0);
    CheckDlgButton(d, IDC_MATCHSIZE, s->matchSize ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(d, IDC_AUTOSTART, autostart ? BST_CHECKED : BST_UNCHECKED);
    g_loading = FALSE;
    InvalidateRect(GetDlgItem(d, IDC_COLOR_ON), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_OFF), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_COLOR_TEXT), NULL, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
}

/* Copy checkbox and label values into g_edit (colours are kept there). */
static void ReadControls(HWND d)
{
    for (int i = 0; i < LOCK_COUNT; i++) {
        g_edit.lock[i].show = IsDlgButtonChecked(d, IDC_SHOW_BASE + i) == BST_CHECKED;
        GetDlgItemTextW(d, IDC_ON_BASE + i,  g_edit.lock[i].on,  LABEL_MAX);
        GetDlgItemTextW(d, IDC_OFF_BASE + i, g_edit.lock[i].off, LABEL_MAX);
    }
    LRESULT sel = SendDlgItemMessageW(d, IDC_STYLE, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < STYLE_COUNT) g_edit.style = (int)sel;
    sel = SendDlgItemMessageW(d, IDC_OFFSTYLE, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < OFF_COUNT) g_edit.offStyle = (int)sel;
    g_edit.matchSize = IsDlgButtonChecked(d, IDC_MATCHSIZE) == BST_CHECKED;
}

static BOOL Apply(HWND d)
{
    ReadControls(d);
    int shown = 0;
    for (int i = 0; i < LOCK_COUNT; i++) shown += g_edit.lock[i].show;
    if (!shown) {
        MessageBoxW(d, L"Choose at least one indicator to show, otherwise LockLights "
                       L"would have no icon to click.", L"LockLights",
                    MB_OK | MB_ICONINFORMATION);
        return FALSE;
    }
    Settings_Sanitize(&g_edit);
    App_Apply(&g_edit, IsDlgButtonChecked(d, IDC_AUTOSTART) == BST_CHECKED);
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

/* Draw each shown lock's on and off icon at real tray size, on a strip
 * coloured like the taskbar so the looks are judged in context. */
static void DrawPreview(const DRAWITEMSTRUCT *di)
{
    BOOL   dark  = App_TaskbarIsDark();
    HBRUSH strip = CreateSolidBrush(App_TaskbarColor());
    FillRect(di->hDC, &di->rcItem, strip);
    DeleteObject(strip);
    int s   = App_TrayIconSize();
    int gap = s / 4 + 1;
    int x   = di->rcItem.left + gap * 2;
    int y   = di->rcItem.top + (di->rcItem.bottom - di->rcItem.top - s) / 2;
    for (int i = 0; i < LOCK_COUNT; i++) {
        if (!g_edit.lock[i].show) continue;
        IconPairSpec spec = {
            g_edit.lock[i].on[0]  ? g_edit.lock[i].on  : LOCKS[i].defOn,
            g_edit.lock[i].off[0] ? g_edit.lock[i].off : LOCKS[i].defOff,
            g_edit.onColor, g_edit.offColor, g_edit.textColor,
            g_edit.style, g_edit.offStyle, dark, g_edit.matchSize
        };
        HICON pair[2];
        Icon_CreatePair(&spec, s, &pair[0], &pair[1]);
        for (int k = 0; k < 2; k++) {
            HICON ic = pair[k];
            if (ic) {
                DrawIconEx(di->hDC, x, y, ic, s, s, 0, NULL, DI_NORMAL);
                DestroyIcon(ic);
            }
            x += s + gap;
        }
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
        if (nh->idFrom == IDC_ABOUT && (nh->code == NM_CLICK || nh->code == NM_RETURN)) {
            App_ShowAbout(d);
            return TRUE;
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (g_loading) break;
        if ((id >= IDC_SHOW_BASE && id < IDC_SHOW_BASE + LOCK_COUNT && code == BN_CLICKED) ||
            (id >= IDC_ON_BASE && id < IDC_OFF_BASE + LOCK_COUNT && code == EN_CHANGE) ||
            ((id == IDC_STYLE || id == IDC_OFFSTYLE) && code == CBN_SELCHANGE) ||
            (id == IDC_MATCHSIZE && code == BN_CLICKED)) {
            ReadControls(d);
            InvalidateRect(GetDlgItem(d, IDC_PREVIEW), NULL, TRUE);
            return TRUE;
        }
        switch (id) {
        case IDC_COLOR_ON:   PickColor(d, &g_edit.onColor);   InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_COLOR_OFF:  PickColor(d, &g_edit.offColor);  InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_COLOR_TEXT: PickColor(d, &g_edit.textColor); InvalidateRect((HWND)lp, NULL, TRUE); return TRUE;
        case IDC_RESET:
            Settings_Defaults(&g_edit);
            LoadControls(d, &g_edit, IsDlgButtonChecked(d, IDC_AUTOSTART) == BST_CHECKED);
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
