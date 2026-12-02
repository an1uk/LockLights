/* On-screen pop-up shown briefly when a lock changes: the lock's indicator
 * and its text label in bold ("CAPS"), coloured like the lock while it is
 * on and grey while it is off, as on the taskbar. Its window text is the
 * full sentence ("Caps Lock On") for screen readers.
 *
 * The window is created on demand and destroyed as soon as it has faded
 * out, so it costs nothing while hidden. It never takes focus, lets the
 * mouse click through, and is skipped while a full-screen app, game or
 * presentation is running. */

#include <windows.h>
#include <shellapi.h>
#include <strsafe.h>
#include "app.h"
#include "osd.h"
#include "resource.h"
#include "lang.h"

#define OSD_CLASS   L"LockLightsOsd"
#define TIMER_HOLD  1
#define TIMER_FADE  2
#define HOLD_MS     1100
#define FADE_STEP_MS 16
#define ALPHA_MAX   240
#define ALPHA_STEP  24

static HWND g_osd;
static int  g_lock;
static BOOL g_on;
static int  g_alpha;
static UINT g_dpi = 96;
static Settings g_style; /* includes unapplied choices for a Settings preview */

static int Px(int dip) { return MulDiv(dip, (int)g_dpi, 96); }

static int FontPx(void) { return MulDiv(Px(16), (int)App_TextScale(), 100); }

static HFONT MakeFont(void)
{
    return CreateFontW(-FontPx(), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

/* The indicator's size: large either way. The dot fills its square while
 * the tray-style icon has a margin inside, so a slightly smaller dot looks
 * the same size. */
static int IndicatorPx(void)
{
    return g_style.indicatorStyle == INDICATOR_DOT ? Px(28) : Px(32);
}

/* What the pop-up shows: the lock's text label (always, even with labels
 * off on the taskbar, since it must say which lock changed). */
static void Label(wchar_t *buf, size_t cch)
{
    StringCchCopyW(buf, cch, Settings_LockLabel(&g_style, g_lock));
    Lang_Embed(buf, cch);
}

/* What it says to screen readers: the full sentence. */
static void Sentence(wchar_t *buf, size_t cch)
{
    Lang_LockState(buf, cch, IDS_OSD_FMT, Locks_Name(g_lock), g_on);
    Lang_Embed(buf, cch);
}

static COLORREF Background(void)
{
    return App_HighContrast() ? GetSysColor(COLOR_WINDOW)
         : App_TaskbarIsDark() ? RGB(0x2B, 0x2B, 0x2B) : RGB(0xF9, 0xF9, 0xF9);
}

/* Use the selected monitor and position inside its work area. */
static void Layout(void)
{
    HWND foreground = g_style.popupActiveWindow ? GetForegroundWindow() : NULL;
    HMONITOR monitor = foreground ? MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL) : NULL;
    if (!monitor) {
        POINT pt = {0};
        GetCursorPos(&pt);
        monitor = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    }
    MONITORINFO mi = { sizeof mi, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, 0 };
    if (!GetMonitorInfoW(monitor, &mi)) return;
    RECT wa = mi.rcWork;

    /* Move onto that monitor first so the window takes on its DPI. */
    SetWindowPos(g_osd, NULL, (wa.left + wa.right) / 2, (wa.top + wa.bottom) / 2, 1, 1,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    g_dpi = GetDpiForWindow(g_osd);
    if (!g_dpi) g_dpi = 96;

    wchar_t text[96];
    Sentence(text, ARRAYSIZE(text));
    SetWindowTextW(g_osd, text);
    Label(text, ARRAYSIZE(text));
    HDC dc = GetDC(g_osd);
    HFONT f = MakeFont();
    HGDIOBJ of = SelectObject(dc, f);
    SIZE ts = { 0, 0 };
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &ts);
    SelectObject(dc, of);
    DeleteObject(f);
    ReleaseDC(g_osd, dc);

    int isz = IndicatorPx();
    int w = Px(20) + isz + Px(12) + ts.cx + Px(24);
    int h = max(Px(56), max(ts.cy, isz) + Px(20));
    int x = (wa.left + wa.right - w) / 2;
    /* The work area excludes taskbars. The top sits a little below the edge,
     * clear of title bars' buttons; the bottom leaves room above the taskbar;
     * the others centre the pop-up on their line. */
    int wh = wa.bottom - wa.top, y;
    switch (g_style.popupPos) {
    case POS_TOP:    y = wa.top + Px(48);               break;
    case POS_THIRD:  y = wa.top + wh / 3 - h / 2;       break;
    case POS_CENTRE: y = wa.top + (wh - h) / 2;         break;
    case POS_TWOTHIRDS: y = wa.top + wh * 2 / 3 - h / 2; break;
    default:         y = wa.bottom - h - Px(72);        break;
    }
    SetWindowPos(g_osd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    SetWindowRgn(g_osd, CreateRoundRectRgn(0, 0, w + 1, h + 1, Px(16), Px(16)), TRUE);
}

static void Paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);

    BOOL hc   = App_HighContrast();
    BOOL dark = App_TaskbarIsDark();
    COLORREF bg = Background();
    COLORREF fg = hc ? GetSysColor(COLOR_WINDOWTEXT) : dark ? RGB(0xFF, 0xFF, 0xFF) : RGB(0x1A, 0x1A, 0x1A);
    Lang_KeepBitmapsUnmirrored(dc); /* right to left: mirrored, icon intact */
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(dc, &rc, b);
    DeleteObject(b);

    wchar_t text[96];
    Label(text, ARRAYSIZE(text));
    HFONT f = MakeFont();
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, App_LabelColor(&g_style, g_lock, g_on, bg));
    /* Centre the capitals (not the line box) on the indicator. */
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    OUTLINETEXTMETRICW otm;
    otm.otmSize = sizeof otm;
    int capH = GetOutlineTextMetricsW(dc, sizeof otm, &otm) && otm.otmsCapEmHeight > 0
             ? (int)otm.otmsCapEmHeight : tm.tmAscent - tm.tmInternalLeading;
    int top = (rc.bottom + capH + 1) / 2 - tm.tmAscent;

    /* The indicator: a round light, or the lock's own tray icon, large. */
    int isz = IndicatorPx();
    HICON ic = NULL;
    if (g_style.indicatorStyle == INDICATOR_DOT) {
        ic = Icon_CreateDot(isz, App_DotColor(&g_style, g_lock, g_on, bg), g_on);
    } else {
        IconLook lk;
        App_GetLockLook(&g_style, g_lock, &lk);
        HICON on = NULL, off = NULL;
        Icon_CreatePair(&lk, g_style.lock[g_lock].on, g_style.lock[g_lock].off, isz, &on, &off);
        ic = g_on ? on : off;
        if (on && on != ic)   DestroyIcon(on);
        if (off && off != ic) DestroyIcon(off);
    }
    if (ic) {
        DrawIconEx(dc, Px(20), (rc.bottom - isz) / 2, ic, isz, isz, 0, NULL, DI_NORMAL);
        DestroyIcon(ic);
    }

    RECT tr = { Px(20) + isz + Px(12), top, rc.right, top + tm.tmHeight };
    DrawTextW(dc, text, -1, &tr, DT_SINGLELINE | DT_LEFT | DT_NOPREFIX | DT_NOCLIP |
              Lang_DrawTextFlags());
    SelectObject(dc, of);
    DeleteObject(f);

    /* Hairline border so a light pop-up stands out on light windows. */
    HRGN rgn = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, Px(16), Px(16));
    HBRUSH edge = CreateSolidBrush(hc ? fg : dark ? RGB(0x45, 0x45, 0x45) : RGB(0xD0, 0xD0, 0xD0));
    FrameRgn(dc, rgn, edge, 1, 1);
    DeleteObject(edge);
    DeleteObject(rgn);

    EndPaint(h, &ps);
}

static LRESULT CALLBACK OsdProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT:
        Paint(h);
        return 0;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_TIMER:
        if (wp == TIMER_HOLD) {
            KillTimer(h, TIMER_HOLD);
            BOOL animate = TRUE;
            SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
            if (animate && !App_HighContrast()) SetTimer(h, TIMER_FADE, FADE_STEP_MS, NULL);
            else DestroyWindow(h);
        } else if (wp == TIMER_FADE) {
            g_alpha -= ALPHA_STEP;
            if (g_alpha <= 0) {
                DestroyWindow(h);
            } else {
                SetLayeredWindowAttributes(h, 0, (BYTE)g_alpha, LWA_ALPHA);
            }
        }
        return 0;
    case WM_DESTROY:
        g_osd = NULL;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void Osd_Show(int lock, BOOL on, const Settings *settings, BOOL preview)
{
    QUERY_USER_NOTIFICATION_STATE qs;
    if (!preview && SUCCEEDED(SHQueryUserNotificationState(&qs)) &&
        (qs == QUNS_BUSY || qs == QUNS_RUNNING_D3D_FULL_SCREEN || qs == QUNS_PRESENTATION_MODE))
        return;

    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.cbSize        = sizeof wc;
        wc.lpfnWndProc   = OsdProc;
        wc.hInstance     = g_hInst;
        wc.hCursor       = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = OSD_CLASS;
        if (!RegisterClassExW(&wc)) return;
        registered = TRUE;
    }
    if (!g_osd) {
        g_osd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED |
                                WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
                                (Lang_IsRtl() ? WS_EX_LAYOUTRTL : 0),
                                OSD_CLASS, L"", WS_POPUP, 0, 0, 1, 1,
                                NULL, NULL, g_hInst, NULL);
        if (!g_osd) return;
    }

    g_style = *settings;
    /* Settings' Test button passes the boxes as typed; tidy them as Apply
     * would, so a blank or padded text label previews as it will look. */
    Settings_Sanitize(&g_style);
    g_lock  = lock;
    g_on    = on;
    g_alpha = App_HighContrast() ? 255 : ALPHA_MAX;
    KillTimer(g_osd, TIMER_FADE);
    Layout();
    SetLayeredWindowAttributes(g_osd, 0, (BYTE)g_alpha, LWA_ALPHA);
    InvalidateRect(g_osd, NULL, TRUE);
    ShowWindow(g_osd, SW_SHOWNOACTIVATE);
    UINT seconds = 0;
    SystemParametersInfoW(SPI_GETMESSAGEDURATION, 0, &seconds, 0);
    SetTimer(g_osd, TIMER_HOLD, seconds ? min(seconds, 3600U) * 1000U : HOLD_MS, NULL);
}

void Osd_Close(void)
{
    if (g_osd) DestroyWindow(g_osd);
}
