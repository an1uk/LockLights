/* Light/dark/high-contrast styling for LockLights' dialogs.
 *
 * Win32 dialogs have no built-in dark mode, so it is assembled from:
 *   - DWMWA_USE_IMMERSIVE_DARK_MODE for the title bar (documented),
 *   - the "DarkMode_Explorer" / "DarkMode_CFD" visual-style classes that
 *     File Explorer uses, for buttons, combo boxes and edits,
 *   - WM_CTLCOLOR* for backgrounds and text,
 *   - custom-drawn checkboxes, because a themed checkbox ignores the text
 *     colour a dialog asks for and would draw black text on dark grey.
 * In high contrast none of this runs and Windows' own colours apply. */

#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <dwmapi.h>
#include "theme.h"
#include "app.h"
#include "lang.h"

#define DARK_BG     RGB(0x20, 0x20, 0x20)
#define DARK_EDIT   RGB(0x2D, 0x2D, 0x2D)
#define DARK_TEXT   RGB(0xFF, 0xFF, 0xFF)
#define DARK_DIM    RGB(0x9D, 0x9D, 0x9D)
#define DARK_LINK   RGB(0x99, 0xEB, 0xFF)
#define LIGHT_LINK  RGB(0x00, 0x5F, 0xB8)

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

static HBRUSH g_bgBrush, g_editBrush;

static HBRUSH Brush(HBRUSH *b, COLORREF c)
{
    if (!*b) *b = CreateSolidBrush(c);
    return *b;
}

BOOL Theme_IsDark(void)
{
    if (App_HighContrast()) return FALSE;
#ifdef LOCKLIGHTS_FORCE_DARK
    return LOCKLIGHTS_FORCE_DARK != 0; /* preview either theme without changing Windows */
#endif
    DWORD light = 1, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size);
    return light == 0;
}

COLORREF Theme_Background(void) { return Theme_IsDark() ? DARK_BG : GetSysColor(COLOR_BTNFACE); }
COLORREF Theme_Text(void)       { return Theme_IsDark() ? DARK_TEXT : GetSysColor(COLOR_BTNTEXT); }

static COLORREF LinkColor(void)
{
    if (App_HighContrast()) return GetSysColor(COLOR_HOTLIGHT);
    return Theme_IsDark() ? DARK_LINK : LIGHT_LINK;
}

COLORREF Theme_AccentColor(void) { return LinkColor(); }

HBRUSH Theme_BackgroundBrush(void)
{
    return Theme_IsDark() ? Brush(&g_bgBrush, DARK_BG) : GetSysColorBrush(COLOR_BTNFACE);
}

void Theme_UpdateMenus(void)
{
    /* uxtheme ordinal 135 is SetPreferredAppMode on Windows 10 1903 and
     * later (on 1809 the same ordinal takes a BOOL, which is compatible
     * enough: non-zero allows dark). 136 is FlushMenuThemes. */
    typedef int  (WINAPI *SetModeFn)(int);
    typedef void (WINAPI *FlushFn)(void);
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    if (!ux) return;
    SetModeFn setMode = (SetModeFn)(void (*)(void))GetProcAddress(ux, MAKEINTRESOURCEA(135));
    FlushFn   flush   = (FlushFn)(void (*)(void))GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (!setMode) return;
    setMode(App_HighContrast() ? 0 /* default */ : Theme_IsDark() ? 2 /* force dark */ : 3 /* force light */);
    if (flush) flush();
}

static BOOL ClassIs(HWND h, const wchar_t *name)
{
    wchar_t cls[32];
    return GetClassNameW(h, cls, ARRAYSIZE(cls)) && lstrcmpiW(cls, name) == 0;
}

static BOOL IsCheckbox(HWND h)
{
    if (!ClassIs(h, WC_BUTTONW)) return FALSE;
    LONG type = GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK;
    return type == BS_CHECKBOX || type == BS_AUTOCHECKBOX ||
           type == BS_3STATE || type == BS_AUTO3STATE;
}

static BOOL CALLBACK StyleChild(HWND h, LPARAM lp)
{
    BOOL dark = (BOOL)lp;
    if (ClassIs(h, WC_BUTTONW)) {
        SetWindowTheme(h, dark ? L"DarkMode_Explorer" : NULL, NULL);
    } else if (ClassIs(h, WC_COMBOBOXW) || ClassIs(h, WC_EDITW)) {
        SetWindowTheme(h, dark ? L"DarkMode_CFD" : NULL, NULL);
    } else if (ClassIs(h, WC_LINK)) {
        /* Let the link take its colour from WM_CTLCOLORSTATIC. */
        LITEM item;
        ZeroMemory(&item, sizeof item);
        item.mask      = LIF_ITEMINDEX | LIF_STATE;
        item.state     = LIS_DEFAULTCOLORS;
        item.stateMask = LIS_DEFAULTCOLORS;
        for (item.iLink = 0; SendMessageW(h, LM_SETITEM, 0, (LPARAM)&item); item.iLink++) {}
    }
    return TRUE;
}

void Theme_ApplyDialog(HWND dlg)
{
    BOOL dark = Theme_IsDark();
    DwmSetWindowAttribute(dlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    EnumChildWindows(dlg, StyleChild, (LPARAM)dark);
    RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

/* Paint a checkbox ourselves in dark mode: themed glyph, our text colour. */
static LRESULT DrawCheckbox(const NMCUSTOMDRAW *cd)
{
    if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
    HWND h  = cd->hdr.hwndFrom;
    HDC  dc = cd->hdc;
    RECT rc;
    GetClientRect(h, &rc);
    FillRect(dc, &rc, Brush(&g_bgBrush, DARK_BG));

    BOOL checked  = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
    BOOL disabled = (cd->uItemState & CDIS_DISABLED) != 0;
    BOOL pressed  = (cd->uItemState & CDIS_SELECTED) != 0;
    BOOL hot      = (cd->uItemState & CDIS_HOT) != 0;
    int state = checked
        ? (disabled ? CBS_CHECKEDDISABLED : pressed ? CBS_CHECKEDPRESSED : hot ? CBS_CHECKEDHOT : CBS_CHECKEDNORMAL)
        : (disabled ? CBS_UNCHECKEDDISABLED : pressed ? CBS_UNCHECKEDPRESSED : hot ? CBS_UNCHECKEDHOT : CBS_UNCHECKEDNORMAL);

    HTHEME th = OpenThemeData(h, L"Button");
    SIZE gs = { 13, 13 };
    if (th) GetThemePartSize(th, dc, BP_CHECKBOX, state, NULL, TS_DRAW, &gs);
    RECT gr = { rc.left, rc.top + (rc.bottom - rc.top - gs.cy) / 2, 0, 0 };
    gr.right  = gr.left + gs.cx;
    gr.bottom = gr.top + gs.cy;
    if (th) DrawThemeBackground(th, dc, BP_CHECKBOX, state, &gr, NULL);
    else    DrawFrameControl(dc, &gr, DFC_BUTTON, DFCS_BUTTONCHECK | (checked ? DFCS_CHECKED : 0));
    if (th) CloseThemeData(th);

    wchar_t text[256];
    GetWindowTextW(h, text, ARRAYSIZE(text));
    Lang_Embed(text, ARRAYSIZE(text));
    int len = lstrlenW(text);
    if (len > 0) {
        HGDIOBJ of = SelectObject(dc, (HFONT)SendMessageW(h, WM_GETFONT, 0, 0));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, disabled ? DARK_DIM : DARK_TEXT);
        /* BS_MULTILINE checkboxes wrap, like their light-mode versions. */
        BOOL multi = (GetWindowLongW(h, GWL_STYLE) & BS_MULTILINE) != 0;
        UINT fmt = DT_LEFT | DT_NOCLIP | (multi ? DT_WORDBREAK : DT_SINGLELINE) |
                   Lang_DrawTextFlags();
        if (SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) fmt |= DT_HIDEPREFIX;
        RECT tr = rc;
        tr.left = gr.right + gs.cx / 3 + 1;
        RECT calc = tr;
        DrawTextW(dc, text, len, &calc, fmt | DT_CALCRECT);
        int th2 = calc.bottom - calc.top;
        tr.top    = rc.top + (rc.bottom - rc.top - th2) / 2;
        tr.bottom = tr.top + th2;
        DrawTextW(dc, text, len, &tr, fmt);
        if ((cd->uItemState & CDIS_FOCUS) && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
            RECT fr = { tr.left - 1, tr.top, tr.left + (calc.right - calc.left) + 1, tr.bottom };
            DrawFocusRect(dc, &fr);
        }
        SelectObject(dc, of);
    } else if ((cd->uItemState & CDIS_FOCUS) && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        RECT fr = gr;
        InflateRect(&fr, 2, 2);
        DrawFocusRect(dc, &fr);
    }
    return CDRF_SKIPDEFAULT;
}

BOOL Theme_DialogMessage(HWND dlg, UINT msg, WPARAM wp, LPARAM lp, INT_PTR *result)
{
    (void)dlg;
    BOOL dark = Theme_IsDark();
    switch (msg) {
    case WM_CTLCOLORSTATIC: {
        HDC  dc  = (HDC)wp;
        HWND ctl = (HWND)lp;
        if (ClassIs(ctl, WC_LINK)) {
            /* Links need a brush returned in every theme, or the default
             * handling would reset the text colour set here. */
            SetTextColor(dc, LinkColor());
            if (!dark) {
                SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
                *result = (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
                return TRUE;
            }
        } else if (!dark) {
            return FALSE;
        } else {
            SetTextColor(dc, IsWindowEnabled(ctl) ? DARK_TEXT : DARK_DIM);
        }
        SetBkColor(dc, DARK_BG);
        *result = (INT_PTR)Brush(&g_bgBrush, DARK_BG);
        return TRUE;
    }
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORBTN:
        if (!dark) return FALSE;
        SetBkColor((HDC)wp, DARK_BG);
        *result = (INT_PTR)Brush(&g_bgBrush, DARK_BG);
        return TRUE;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        if (!dark) return FALSE;
        SetTextColor((HDC)wp, DARK_TEXT);
        SetBkColor((HDC)wp, DARK_EDIT);
        *result = (INT_PTR)Brush(&g_editBrush, DARK_EDIT);
        return TRUE;
    case WM_NOTIFY: {
        const NMHDR *nh = (const NMHDR *)lp;
        if (dark && nh->code == NM_CUSTOMDRAW && IsCheckbox(nh->hwndFrom)) {
            *result = DrawCheckbox((const NMCUSTOMDRAW *)lp);
            return TRUE;
        }
        return FALSE;
    }
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case WM_THEMECHANGED:
        /* Light/dark or high contrast switched while the window is open. */
        Theme_ApplyDialog(dlg);
        return FALSE;
    }
    return FALSE;
}
