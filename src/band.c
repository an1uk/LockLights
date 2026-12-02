/* Experimental: lock indicators drawn on the taskbar itself, beside the
 * notification area, each with an optional text label ("CAPS") in bold,
 * coloured like the lock while it is on and grey while it is off.
 *
 * Windows 11 has no supported way to add to the taskbar (Windows 10's
 * toolbars/deskbands are gone), so this uses the technique other tools
 * use: a layered child window of each of Explorer's taskbar windows
 * (Shell_TrayWnd, and Shell_SecondaryTrayWnd on other screens). If a
 * Windows update stops this working, the band simply doesn't show and the
 * tray icons come back.
 *
 * Where the band goes: beside the notification area (or a secondary
 * taskbar's clock), on the side facing the app buttons, so it also works
 * with right-to-left taskbars. Found in this order:
 *   1. a window: the main taskbar's legacy TrayNotifyWnd, or Windows 10's
 *      ClockButton on secondary taskbars (cheap, read on every layout);
 *   2. UI Automation, the accessibility interface screen readers use:
 *      Windows 11's taskbar is drawn with XAML and has no windows inside,
 *      but reports its clock and tray icons (AutomationId SystemTrayIcon /
 *      NotifyItemIcon) and app buttons with their positions. These are
 *      language-neutral IDs, not displayed names. Queried on a short-lived
 *      worker thread only when a taskbar changes (never for the main
 *      taskbar while its TrayNotifyWnd exists).
 *
 * Costs nothing while off: no windows, no hooks. While on, it redraws only
 * when a lock, a setting or a taskbar's layout changes.
 *
 * Every size comes from that taskbar's DPI and height, and each band steps
 * down to fit: labels, then indicators only, then hidden, rather than
 * overlap the taskbar's app buttons. */

#define COBJMACROS
#include <windows.h>
#include <ole2.h>
#include <uiautomationclient.h>
#include <string.h>
#include <strsafe.h>
#include "app.h"
#include "band.h"
#include "icons.h"
#include "lang.h"
#include "monitors.h"
#include "resource.h"

#define BAND_CLASS   L"LockLightsBand"
#define CTL_CLASS    L"LockLightsBandCtl"
#define MAX_BANDS    8
#define WM_BAND_LOCATED (WM_APP + 21)
#define TIMER_LAYOUT 1
#define TIMER_LOCATE 2
#define TIMER_RETRY_LOCATE 3
#define LAYOUT_DELAY_MS 60
#define LOCATE_DELAY_MS 300   /* let the taskbar finish animating buttons */
#define MAX_OBSTACLES 128

enum { MODE_LABELS, MODE_ICONS };

typedef struct {
    int  dpi, h;               /* taskbar DPI and height (pixels)       */
    int  mode;
    int  icon, gapIn, gapOut;  /* indicator size; gap to text; between locks */
    int  fontPx;
    int  lock[LOCK_COUNT], n;  /* locks to show, in order               */
    int  textW[LOCK_COUNT];    /* text column width per lock            */
    int  width;
} Layout;

/* Where a band may go on its taskbar, in screen pixels. */
typedef struct {
    BOOL ok;
    RECT anchor;       /* notification area or clock (may be zero-width)  */
    int  stopL, stopR; /* nearest app-button edges left/right of anchor  */
} Geo;

typedef struct {
    HWND wnd, host;    /* our window; the taskbar window it sits in     */
    BOOL viaUia;       /* placed using UI Automation (cached in geo)    */
    BOOL located;      /* geo is valid                                  */
    Geo  geo;
    BOOL shown;
    Layout lay;        /* as last drawn, for hover redraws          */
    int  w, h;
    int  hover;        /* index into hit[] under the mouse, or -1   */
    BOOL afterDouble;  /* the next button-up ends a double click    */
    struct { int lock, x0, x1; } hit[LOCK_COUNT];
    int  hitCount;
} Band;

static Band          g_band[MAX_BANDS];
static HWND          g_ctl;        /* hidden window: timers, shell hook  */
static HWINEVENTHOOK g_hookMove, g_hookShow;
static DWORD         g_hookPid;
static UINT          g_msgShellHook;
static BOOL          g_state[LOCK_COUNT];
static BOOL          g_shown;      /* all requested bands are visible    */
static int           g_expected, g_locateRetries;
static HMONITOR      g_target;     /* BANDON_MONITOR: its monitor now    */
static BOOL          g_busy, g_pending;
static BOOL          g_paintFailed;
static LONG          g_gen;        /* bumped on Band_Destroy             */

/* ---- measuring and drawing -------------------------------------------- */

static int Scale(int dip, int dpi) { return MulDiv(dip, dpi, 96); }

static HFONT MakeFont(int px, int weight)
{
    /* Segoe UI Variable is Windows 11's UI font; GDI falls back to Segoe UI. */
    return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, L"Segoe UI Variable Text");
}

static int TextWidth(HDC dc, const wchar_t *s)
{
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    return sz.cx;
}

/* Size everything for `mode`; returns the band's width. A label is the
 * same text on and off (only its colour changes), so the band never
 * changes size when a lock toggles. */
static int Measure(Layout *L, HDC dc, int mode)
{
    BOOL dot  = g_settings.indicatorStyle == INDICATOR_DOT;
    L->mode   = mode;
    L->fontPx = MulDiv(Scale(12, L->dpi), (int)App_TextScale(), 100);
    /* A round light about the height of the capitals beside it, or a
     * little larger on its own; the tray-style icon at its usual size. */
    L->icon   = !dot ? GetSystemMetricsForDpi(SM_CXSMICON, (UINT)L->dpi)
              : mode == MODE_LABELS ? MulDiv(L->fontPx, 5, 6) : Scale(12, L->dpi);
    L->icon   = max(4, min(L->icon, L->h - 2));
    L->gapIn  = Scale(dot ? 5 : 6, L->dpi);
    L->gapOut = Scale(mode == MODE_ICONS ? (dot ? 8 : 6) : 12, L->dpi);
    HFONT f = MakeFont(L->fontPx, FW_BOLD);
    HGDIOBJ of = SelectObject(dc, f);
    int w = Scale(4, L->dpi) * 2; /* side padding */
    for (int k = 0; k < L->n; k++) {
        int i = L->lock[k], tw = 0;
        if (mode == MODE_LABELS) tw = TextWidth(dc, Settings_LockLabel(&g_settings, i));
        L->textW[k] = tw;
        w += L->icon + (tw ? L->gapIn + tw : 0) + (k ? L->gapOut : 0);
    }
    SelectObject(dc, of);
    DeleteObject(f);
    return L->width = w;
}

/* Render band b into a premultiplied ARGB bitmap and show it. */
static BOOL Paint(Band *b, const Layout *L, int w, int h)
{
    HDC screen = GetDC(NULL);
    if (!screen) return FALSE;
    HDC dc = CreateCompatibleDC(screen);
    if (!dc) { ReleaseDC(NULL, screen); return FALSE; }
    BOOL rendered = FALSE;
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    DWORD *px = NULL, *ink = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    HBITMAP inkBmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&ink, NULL, 0);
    if (!bmp || !inkBmp) goto done;
    memset(px, 0, (size_t)w * h * 4);
    memset(ink, 0, (size_t)w * h * 4);

    /* Text goes into a separate white-on-black canvas whose brightness is
     * coverage (GDI text has no alpha); each label's colour is applied when
     * composing, from colFg (one colour per column: labels never share
     * one). */
    COLORREF *colFg = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)w * sizeof *colFg);
    if (!colFg) goto done;
    HGDIOBJ oldBmp = SelectObject(dc, inkBmp);
    HFONT f = MakeFont(L->fontPx, FW_BOLD);
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    /* Centre the capitals, not the font's line box (which includes room
     * for descenders), so "CAPS" lines up with the middle of its light. */
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    OUTLINETEXTMETRICW otm;
    otm.otmSize = sizeof otm;
    int capH = GetOutlineTextMetricsW(dc, sizeof otm, &otm) && otm.otmsCapEmHeight > 0
             ? (int)otm.otmsCapEmHeight : tm.tmAscent - tm.tmInternalLeading;
    int textTop = (h + capH + 1) / 2 - tm.tmAscent;

    BOOL dark = App_TaskbarIsDark();
    COLORREF tb = App_TaskbarColor();

    int x = Scale(4, L->dpi);
    b->hitCount = 0;
    for (int k = 0; k < L->n; k++) {
        int i = L->lock[k];
        if (k) x += L->gapOut;
        int x0 = x;
        if (g_settings.indicatorStyle == INDICATOR_DOT) {
            Icon_PaintDot(px, w, x, (h - L->icon) / 2, L->icon,
                          App_DotColor(&g_settings, i, g_state[i], tb), g_state[i]);
        } else {
            IconLook lk;
            App_GetLockLook(&g_settings, i, &lk);
            Icon_PaintIndicator(px, w, x, (h - L->icon) / 2, L->icon, &lk,
                                g_settings.lock[i].on, g_settings.lock[i].off, g_state[i]);
        }
        x += L->icon;
        /* Gap only beside text that has width, exactly as Measure counts it,
         * or later locks would be drawn past the bitmap's edge. */
        if (L->mode == MODE_LABELS && L->textW[k]) {
            x += L->gapIn;
            RECT r = { x, textTop, x + L->textW[k], textTop + tm.tmHeight };
            DrawTextW(dc, Settings_LockLabel(&g_settings, i), -1, &r,
                      DT_SINGLELINE | DT_LEFT | DT_NOPREFIX | DT_NOCLIP | Lang_DrawTextFlags());
            x += L->textW[k];
        }
        /* The label's colour covers the lock's whole slot (out to the
         * padding at the ends), so anti-aliased or overhanging glyph
         * pixels outside the measured text never compose as black. */
        if (L->mode == MODE_LABELS) {
            COLORREF c = App_LabelColor(&g_settings, i, g_state[i], tb);
            int c0 = k ? x0 - L->gapOut / 2 : 0;
            int c1 = k + 1 < L->n ? x + L->gapOut - L->gapOut / 2 : w;
            for (int cx = max(0, c0); cx < min(w, c1); cx++) colFg[cx] = c;
        }
        b->hit[b->hitCount].lock = i;
        b->hit[b->hitCount].x0 = x0 - L->gapOut / 2;
        b->hit[b->hitCount].x1 = x + L->gapOut / 2;
        b->hitCount++;
    }
    GdiFlush();
    SelectObject(dc, of);
    DeleteObject(f);

    /* Hover: a soft rounded highlight behind the lock under the mouse,
     * like the taskbar's own buttons (light on dark, dark on light). */
    int hx0 = 0, hx1 = 0, hy0 = 0, hy1 = 0, rad = Scale(4, L->dpi);
    unsigned hc = dark ? 255 : 0, ha = App_HighContrast() ? 0 : dark ? 0x1C : 0x14;
    if (b->hover >= 0 && b->hover < b->hitCount && ha) {
        hx0 = max(0, b->hit[b->hover].x0 + Scale(2, L->dpi));
        hx1 = min(w, b->hit[b->hover].x1 - Scale(2, L->dpi));
        hy0 = Scale(3, L->dpi);
        hy1 = h - Scale(3, L->dpi);
    }

    /* Compose text over the icons, the two over the hover highlight, then
     * premultiply for the layered window. Alpha is at least 1 everywhere,
     * so clicks between the letters still reach the band instead of
     * falling through to the taskbar. */
    for (size_t p = 0; p < (size_t)w * h; p++) {
        unsigned t = ink[p] & 0xFF;            /* grey text: coverage */
        DWORD v = px[p];
        unsigned a = v >> 24, r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, bl = v & 0xFF;
        if (t) {   /* text over whatever is below (icons don't overlap text) */
            COLORREF fg = colFg[p % (size_t)w];
            unsigned fr = GetRValue(fg), fgc = GetGValue(fg), fb = GetBValue(fg);
            unsigned na = t + a * (255 - t) / 255;
            if (na) {
                r  = (fr * t + r * a * (255 - t) / 255) / na;
                g  = (fgc * t + g * a * (255 - t) / 255) / na;
                bl = (fb * t + bl * a * (255 - t) / 255) / na;
            }
            a = na;
        }
        int px_ = (int)(p % (size_t)w), py_ = (int)(p / (size_t)w);
        if (px_ >= hx0 && px_ < hx1 && py_ >= hy0 && py_ < hy1) {
            /* Rounded corners: distance from the inner rectangle. */
            int dx = max(max(hx0 + rad - px_, px_ - (hx1 - 1 - rad)), 0);
            int dy = max(max(hy0 + rad - py_, py_ - (hy1 - 1 - rad)), 0);
            unsigned cov = dx * dx + dy * dy <= rad * rad ? 255 : 0;
            unsigned bga = ha * cov / 255;
            if (bga) {   /* src (icon/text) over the highlight */
                unsigned na = a + bga * (255 - a) / 255;
                r  = (r * a + hc * bga * (255 - a) / 255) / na;
                g  = (g * a + hc * bga * (255 - a) / 255) / na;
                bl = (bl * a + hc * bga * (255 - a) / 255) / na;
                a = na;
            }
        }
        if (a == 0) a = 1;
        px[p] = (a << 24) | ((r * a / 255) << 16) | ((g * a / 255) << 8) | (bl * a / 255);
    }

    SelectObject(dc, bmp);
    SIZE sz = { w, h };
    POINT src = { 0, 0 };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    rendered = UpdateLayeredWindow(b->wnd, NULL, NULL, &sz, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, oldBmp);
    HeapFree(GetProcessHeap(), 0, colFg);
done:
    if (inkBmp) DeleteObject(inkBmp);
    if (bmp) DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
    return rendered;
}

/* ---- finding the notification area ------------------------------------- */

static BOOL Vertical(const RECT *r) { return r->right - r->left <= r->bottom - r->top; }

/* Nearest edges of `obst` on either side of g->anchor (within taskbar tb). */
static void AddObstacle(Geo *g, const RECT *o)
{
    if (o->right <= o->left) return;
    if (o->right <= g->anchor.left)      g->stopL = max(g->stopL, (int)o->right);
    else if (o->left >= g->anchor.right) g->stopR = min(g->stopR, (int)o->left);
}

typedef struct { const wchar_t *cls; HWND found; } FindCtx;

static BOOL CALLBACK FindChild(HWND h, LPARAM lp)
{
    FindCtx *c = (FindCtx *)lp;
    wchar_t cls[64];
    if (GetClassNameW(h, cls, ARRAYSIZE(cls)) && lstrcmpW(cls, c->cls) == 0 && IsWindowVisible(h)) {
        c->found = h;
        return FALSE;
    }
    return TRUE;
}

static HWND FindDescendant(HWND parent, const wchar_t *cls)
{
    FindCtx c = { cls, NULL };
    EnumChildWindows(parent, FindChild, (LPARAM)&c);
    return c.found;
}

/* Way 1: from windows. TRUE if this taskbar has them. */
static BOOL LocateFromWindows(HWND host, BOOL isMain, Geo *g)
{
    RECT tr, ar, sr;
    if (!GetWindowRect(host, &tr)) return FALSE;
    HWND anchor = isMain ? FindWindowExW(host, NULL, L"TrayNotifyWnd", NULL)
                         : FindDescendant(host, L"ClockButton");      /* Windows 10 */
    if (!anchor || !IsWindowVisible(anchor) || !GetWindowRect(anchor, &ar) || ar.right <= ar.left)
        return FALSE;
    g->anchor = ar;
    g->stopL = tr.left;
    g->stopR = tr.right;
    HWND tasks = NULL;
    if (isMain) {
        HWND rebar = FindWindowExW(host, NULL, L"ReBarWindow32", NULL);
        tasks = rebar ? FindWindowExW(rebar, NULL, L"MSTaskSwWClass", NULL) : NULL;
    } else {
        tasks = FindDescendant(host, L"MSTaskListWClass");
    }
    /* XAML taskbars may expose a container spanning the whole button
     * area, or omit the child HWND. Measure individual buttons via UIA. */
    if (!tasks || !IsWindowVisible(tasks) || !GetWindowRect(tasks, &sr)) return FALSE;
    AddObstacle(g, &sr);
    if (max(ar.left - g->stopL, g->stopR - ar.right) < Scale(36, (int)GetDpiForWindow(host)))
        return FALSE;
    g->ok = TRUE;
    return TRUE;
}

/* Way 2: UI Automation (on the worker thread). */

/* {ff48dba4-60ef-4201-aa87-54103eef594e}, {30cbe57d-d9d0-452a-ab13-7ac5ac4825ee} */
static const CLSID kClsidCUIAutomation =
    { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } };
static const IID kIidIUIAutomation =
    { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } };

typedef struct { HWND host; RECT bounds; Geo geo; } Found;
typedef struct { HWND ctl; LONG gen; int n; Found f[MAX_BANDS]; } Job;

static BOOL IsTrayItem(BSTR id, BSTR cls)
{
    if (id && (lstrcmpW(id, L"SystemTrayIcon") == 0 || lstrcmpW(id, L"NotifyItemIcon") == 0))
        return TRUE;
    return cls && wcsncmp(cls, L"SystemTray.", 11) == 0;
}

static void LocateFromUia(IUIAutomation *uia, Found *f)
{
    Geo *g = &f->geo;
    g->ok = FALSE;
    RECT tb;
    if (!GetWindowRect(f->host, &tb) || Vertical(&tb)) return;

    IUIAutomationElement *root = NULL;
    IUIAutomationCacheRequest *cr = NULL;
    IUIAutomationCondition *all = NULL;
    IUIAutomationElementArray *arr = NULL;
    f->bounds = tb;
    RECT obst[MAX_OBSTACLES];
    BOOL incomplete = FALSE;
    int nObst = 0;
    BOOL haveTray = FALSE;
    RECT tray = { 0, 0, 0, 0 };

    if (FAILED(IUIAutomation_ElementFromHandle(uia, f->host, &root)) || !root) goto out;
    if (FAILED(IUIAutomation_CreateCacheRequest(uia, &cr)) || !cr) goto out;
    IUIAutomationCacheRequest_AddProperty(cr, UIA_AutomationIdPropertyId);
    IUIAutomationCacheRequest_AddProperty(cr, UIA_ClassNamePropertyId);
    IUIAutomationCacheRequest_AddProperty(cr, UIA_ControlTypePropertyId);
    IUIAutomationCacheRequest_AddProperty(cr, UIA_BoundingRectanglePropertyId);
    if (FAILED(IUIAutomation_CreateTrueCondition(uia, &all)) || !all) goto out;
    /* One round trip to Explorer for the whole taskbar. */
    if (FAILED(IUIAutomationElement_FindAllBuildCache(root, TreeScope_Descendants, all, cr, &arr)) || !arr)
        goto out;

    int len = 0;
    IUIAutomationElementArray_get_Length(arr, &len);
    for (int k = 0; k < len; k++) {
        IUIAutomationElement *e = NULL;
        if (FAILED(IUIAutomationElementArray_GetElement(arr, k, &e)) || !e) goto out;
        RECT r;
        BSTR id = NULL, cls = NULL;
        CONTROLTYPEID ct = 0;
        if (SUCCEEDED(IUIAutomationElement_get_CachedBoundingRectangle(e, &r)) &&
            r.right > r.left && r.bottom > tb.top && r.top < tb.bottom &&
            r.left >= tb.left - 1 && r.right <= tb.right + 1) {
            IUIAutomationElement_get_CachedAutomationId(e, &id);
            IUIAutomationElement_get_CachedClassName(e, &cls);
            IUIAutomationElement_get_CachedControlType(e, &ct);
            if (IsTrayItem(id, cls)) {
                if (!haveTray) tray = r; else UnionRect(&tray, &tray, &r);
                haveTray = TRUE;
            } else if ((ct == UIA_ButtonControlTypeId || ct == UIA_SplitButtonControlTypeId ||
                        ct == UIA_EditControlTypeId) &&
                       r.right - r.left < (tb.right - tb.left) / 2) {
                if (nObst == MAX_OBSTACLES) incomplete = TRUE;
                else obst[nObst++] = r;   /* an app button, Start, search... */
            }
        }
        if (id) SysFreeString(id);
        if (cls) SysFreeString(cls);
        IUIAutomationElement_Release(e);
    }

    if (incomplete || !nObst) goto out;
    HWND notify = FindWindowExW(f->host, NULL, L"TrayNotifyWnd", NULL);
    RECT nativeTray;
    if (notify && IsWindowVisible(notify) && GetWindowRect(notify, &nativeTray) &&
        nativeTray.right > nativeTray.left) {
        g->anchor = nativeTray;
    } else if (haveTray) {
        g->anchor = tray;
    } else {
        /* No clock or tray (hidden by the user): the far end of the
         * taskbar, past Windows 11's show-desktop strip. */
        int dpi = (int)GetDpiForWindow(f->host);
        int edge = Scale(12, dpi > 0 ? dpi : 96);
        BOOL rtl = (GetWindowLongW(f->host, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
        g->anchor.left = g->anchor.right = rtl ? tb.left + edge : tb.right - edge;
        g->anchor.top = tb.top;
        g->anchor.bottom = tb.bottom;
    }
    g->stopL = tb.left;
    g->stopR = tb.right;
    for (int k = 0; k < nObst; k++) AddObstacle(g, &obst[k]);
    g->ok = TRUE;
out:
    if (arr) IUIAutomationElementArray_Release(arr);
    if (all) IUIAutomationCondition_Release(all);
    if (cr) IUIAutomationCacheRequest_Release(cr);
    if (root) IUIAutomationElement_Release(root);
}

static DWORD WINAPI LocateThread(LPVOID p)
{
    Job *j = (Job *)p;
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IUIAutomation *uia = NULL;
    if (SUCCEEDED(hr) &&
        SUCCEEDED(CoCreateInstance(&kClsidCUIAutomation, NULL, CLSCTX_INPROC_SERVER,
                                   &kIidIUIAutomation, (void **)&uia)) && uia) {
        for (int k = 0; k < j->n; k++) LocateFromUia(uia, &j->f[k]);
        IUIAutomation_Release(uia);
    }
    if (SUCCEEDED(hr)) CoUninitialize();
    if (!PostMessageW(j->ctl, WM_BAND_LOCATED, 0, (LPARAM)j))
        HeapFree(GetProcessHeap(), 0, j);
    return 0;
}

/* Explorer can expose a taskbar before its accessibility tree is ready.
 * Retry transient measurements for a bounded interval, then wait for a
 * shell/display event. A crowded but valid layout needs no polling. */
static void RetryLocate(void)
{
    if (g_ctl && g_locateRetries < 5) {
        SetTimer(g_ctl, TIMER_RETRY_LOCATE, 200U << g_locateRetries, NULL);
        g_locateRetries++;
    }
}

/* Ask the worker to (re)locate every band that needs UI Automation. */
static void RequestLocate(void)
{
    if (!g_ctl) return;
    if (g_busy) { g_pending = TRUE; return; }
    Job *j = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *j);
    if (!j) { RetryLocate(); return; }
    j->ctl = g_ctl;
    j->gen = g_gen;
    for (int k = 0; k < MAX_BANDS; k++)
        if (g_band[k].wnd && g_band[k].viaUia) j->f[j->n++].host = g_band[k].host;
    if (!j->n) { HeapFree(GetProcessHeap(), 0, j); return; }
    /* UI Automation and its providers use the calling thread's stack.
     * Reserve the executable default and let Windows commit pages on demand. */
    HANDLE t = CreateThread(NULL, 0, LocateThread, j, 0, NULL);
    if (!t) { HeapFree(GetProcessHeap(), 0, j); RetryLocate(); return; }
    CloseHandle(t);
    g_busy = TRUE;
}

/* ---- placement ---------------------------------------------------------- */

static void UpdateShown(void)
{
    int visible = 0;
    for (int k = 0; k < MAX_BANDS; k++)
        if (g_band[k].wnd && g_band[k].shown) visible++;
    BOOL complete = g_expected > 0 && visible == g_expected;
    if (complete != g_shown) {
        g_shown = complete;
        App_BandShown(complete);
    }
}

static void HideBand(Band *b)
{
    if (b->wnd) ShowWindow(b->wnd, SW_HIDE);
    b->shown = FALSE;
}

static void LayoutBand(Band *b)
{
    if (!b->wnd) return;
    RECT tr;
    if (!IsWindow(b->host) || !GetWindowRect(b->host, &tr) || Vertical(&tr)) { HideBand(b); return; }
    BOOL isMain = b->host == FindWindowW(L"Shell_TrayWnd", NULL);

    /* Explorer can regain usable native geometry after a crowded or
     * incomplete layout, even while an older UIA request is pending. */
    Geo native = { 0 };
    if (LocateFromWindows(b->host, isMain, &native)) {
        b->viaUia = FALSE;
        b->geo = native;
        b->located = TRUE;
    } else if (!b->viaUia) {
        b->viaUia = TRUE;
        b->located = FALSE;
    }
    if (!b->located) { HideBand(b); RequestLocate(); return; }
    if (!b->geo.ok) { HideBand(b); return; }

    Layout L;
    memset(&L, 0, sizeof L);
    L.dpi = (int)GetDpiForWindow(b->host);
    if (L.dpi <= 0) L.dpi = 96;
    int trayH = tr.bottom - tr.top;
    L.h = trayH;
    for (int i = 0; i < LOCK_COUNT; i++)
        if (g_settings.lock[i].show && !(g_settings.lock[i].hideOff && !g_state[i]))
            L.lock[L.n++] = i;
    if (!L.n) { HideBand(b); return; }

    /* The free stretch between the app buttons and the notification area,
     * on whichever side of it faces the middle of the taskbar. */
    const Geo *g = &b->geo;
    int gap = Scale(8, L.dpi);
    BOOL leftOf = (g->anchor.left + g->anchor.right) / 2 >= (tr.left + tr.right) / 2;
    int lo = leftOf ? g->stopL + gap : (int)g->anchor.right + gap;
    int hi = leftOf ? (int)g->anchor.left - gap : g->stopR - gap;
    int room = hi - lo;

    /* One row of labels when they're on and fit (in height and across),
     * otherwise indicators only. */
    HDC dc = GetDC(NULL);
    if (!dc) { g_paintFailed = TRUE; HideBand(b); return; }
    int heightDip = MulDiv(MulDiv(trayH, 96, L.dpi), 100, (int)App_TextScale());
    int mode = g_settings.textLabels && heightDip >= 16 ? MODE_LABELS : MODE_ICONS;
    int w = Measure(&L, dc, mode);
    if (w > room && mode == MODE_LABELS) w = Measure(&L, dc, mode = MODE_ICONS);
    ReleaseDC(NULL, dc);
    if (w > room) { HideBand(b); return; }

    /* Screen position to the taskbar's client coordinates (this also
     * handles a mirrored, right-to-left taskbar). */
    int x = leftOf ? hi - w : lo;
    POINT pt[2] = { { x, tr.top }, { x + w, tr.bottom } };
    MapWindowPoints(NULL, b->host, pt, 2);
    if (!SetWindowPos(b->wnd, HWND_TOP, min(pt[0].x, pt[1].x), min(pt[0].y, pt[1].y), w, trayH,
                      SWP_NOACTIVATE) ||
        !Paint(b, &L, w, trayH) ||
        !SetWindowPos(b->wnd, NULL, 0, 0, 0, 0,
                      SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
        g_paintFailed = TRUE;
        HideBand(b);
        return;
    }
    b->lay = L;
    b->w = w;
    b->h = trayH;
    b->shown = TRUE;
    wchar_t state[384], previous[384];
    App_StatusText(state, ARRAYSIZE(state), TRUE);
    GetWindowTextW(b->wnd, previous, ARRAYSIZE(previous));
    if (lstrcmpW(state, previous)) SetWindowTextW(b->wnd, state);
}

static void LayoutAll(void)
{
    g_paintFailed = FALSE;
    for (int k = 0; k < MAX_BANDS; k++)
        if (g_band[k].wnd) LayoutBand(&g_band[k]);
    UpdateShown();
}

/* ---- which taskbars ----------------------------------------------------- */

static void FindTarget(void)
{
    g_target = NULL;
    if (g_settings.bandOn != BANDON_MONITOR) return;
    MonInfo list[MON_MAX];
    int n = Mon_List(list, MON_MAX);
    int k = Mon_Find(list, n, g_settings.bandMonitor, g_settings.bandMonitorName);
    if (k >= 0) g_target = list[k].mon;
}

static BOOL IsHost(HWND h)
{
    for (int k = 0; k < MAX_BANDS; k++)
        if (g_band[k].wnd && g_band[k].host == h) return TRUE;
    return FALSE;
}

static void RemoveBand(Band *b)
{
    HWND w = b->wnd;
    if (w) DestroyWindow(w);  /* WM_NCDESTROY clears the slot */
    memset(b, 0, sizeof *b);
}

static void AddBand(HWND host)
{
    for (int k = 0; k < MAX_BANDS; k++) {
        Band *b = &g_band[k];
        if (b->wnd) continue;
        memset(b, 0, sizeof *b);
        b->host = host;
        b->hover = -1;
        /* NOINHERITLAYOUT: draw left-to-right even on a mirrored taskbar. */
        b->wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOINHERITLAYOUT,
                                 BAND_CLASS, L"", WS_CHILD | WS_CLIPSIBLINGS,
                                 0, 0, 1, 1, host, NULL, g_hInst, NULL);
        if (b->wnd) SetWindowLongPtrW(b->wnd, GWLP_USERDATA, (LONG_PTR)b);
        else memset(b, 0, sizeof *b);
        return;
    }
}

/* Make the set of bands match the settings and the taskbars there are. */
static void Reconcile(void)
{
    HWND want[MAX_BANDS];
    int n = 0;
    HWND mainBar = FindWindowW(L"Shell_TrayWnd", NULL);
    if (mainBar) {
        BOOL all = g_settings.bandOn == BANDON_ALL;
        if (all || g_settings.bandOn == BANDON_MAIN || !g_target ||
            MonitorFromWindow(mainBar, MONITOR_DEFAULTTONEAREST) == g_target)
            want[n++] = mainBar;
        if (all || (g_settings.bandOn == BANDON_MONITOR && g_target && n == 0)) {
            HWND s = NULL;
            while (n < MAX_BANDS && (s = FindWindowExW(NULL, s, L"Shell_SecondaryTrayWnd", NULL)) != NULL) {
                if (!IsWindowVisible(s)) continue;
                if (all || MonitorFromWindow(s, MONITOR_DEFAULTTONEAREST) == g_target) want[n++] = s;
            }
        }
        /* The chosen screen has no taskbar of its own: use the main one. */
        if (n == 0) want[n++] = mainBar;
    }
    g_expected = n;

    for (int k = 0; k < MAX_BANDS; k++) {
        Band *b = &g_band[k];
        if (!b->wnd) continue;
        BOOL keep = IsWindow(b->wnd) && GetParent(b->wnd) == b->host;
        if (keep) {
            keep = FALSE;
            for (int j = 0; j < n; j++) if (want[j] == b->host) keep = TRUE;
        }
        if (!keep) RemoveBand(b);
    }
    for (int j = 0; j < n; j++)
        if (!IsHost(want[j])) AddBand(want[j]);
}

/* ---- events ------------------------------------------------------------- */

static void ScheduleLayout(void)
{
    if (g_ctl) SetTimer(g_ctl, TIMER_LAYOUT, LAYOUT_DELAY_MS, NULL);
}

static BOOL IsTaskbarClass(HWND h)
{
    wchar_t cls[32];
    return GetClassNameW(h, cls, ARRAYSIZE(cls)) &&
           (lstrcmpW(cls, L"Shell_TrayWnd") == 0 || lstrcmpW(cls, L"Shell_SecondaryTrayWnd") == 0);
}

/* Explorer moved, showed or removed a window: if it's a taskbar or part of
 * one, re-place the bands shortly after (events arrive in bursts). */
static void CALLBACK TaskbarEvent(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG idObject,
                                  LONG idChild, DWORD thread, DWORD time)
{
    (void)hook; (void)idChild; (void)thread; (void)time;
    if (idObject != OBJID_WINDOW || !hwnd || !g_ctl) return;
    if (IsHost(GetAncestor(hwnd, GA_ROOT))) { ScheduleLayout(); return; }
    /* A taskbar appearing, e.g. a screen was connected. */
    if (event == EVENT_OBJECT_SHOW && GetParent(hwnd) == NULL && IsTaskbarClass(hwnd))
        ScheduleLayout();
}

static BOOL AnyViaUia(void)
{
    for (int k = 0; k < MAX_BANDS; k++)
        if (g_band[k].wnd && g_band[k].viaUia) return TRUE;
    return FALSE;
}

static LRESULT CALLBACK CtlProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == g_msgShellHook && g_msgShellHook) {
        /* App buttons come and go on XAML taskbars without any window of
         * the taskbar moving; the shell hook says when. */
        switch (wp & 0x7FFF) {
        case HSHELL_WINDOWCREATED: case HSHELL_WINDOWDESTROYED:
        case HSHELL_WINDOWREPLACED: case 16 /* HSHELL_MONITORCHANGED */:
            ScheduleLayout();
            break;
        }
        return 0;
    }
    switch (msg) {
    case WM_TIMER:
        KillTimer(h, wp);
        if (wp == TIMER_LAYOUT) {
            FindTarget();
            Reconcile();
            LayoutAll();
            if (AnyViaUia()) SetTimer(h, TIMER_LOCATE, LOCATE_DELAY_MS, NULL);
        } else if (wp == TIMER_LOCATE || wp == TIMER_RETRY_LOCATE) {
            if (wp == TIMER_LOCATE) g_locateRetries = 0;
            RequestLocate();
        }
        return 0;
    case WM_BAND_LOCATED: {
        Job *j = (Job *)lp;
        if (j->gen == g_gen) {
            g_busy = FALSE;
            BOOL failed = FALSE;
            for (int f = 0; f < j->n; f++)
                for (int k = 0; k < MAX_BANDS; k++) {
                    Band *b = &g_band[k];
                    if (b->wnd && b->viaUia && b->host == j->f[f].host) {
                        RECT bounds;
                        b->geo = j->f[f].geo;
                        if (!GetWindowRect(b->host, &bounds) || !EqualRect(&bounds, &j->f[f].bounds))
                            b->geo.ok = FALSE;
                        if (!b->geo.ok) failed = TRUE;
                        b->located = TRUE;
                        LayoutBand(b);
                    }
                }
            UpdateShown();
            if (!failed) { g_locateRetries = 0; KillTimer(h, TIMER_RETRY_LOCATE); }
            if (g_pending) { g_pending = FALSE; RequestLocate(); }
            else if (failed) RetryLocate();
        }
        HeapFree(GetProcessHeap(), 0, j);
        App_Trim();
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---- band window -------------------------------------------------------- */

/* Index into b->hit[] at x, or -1. */
static int HitIndex(const Band *b, int x)
{
    for (int k = 0; k < b->hitCount; k++)
        if (x >= b->hit[k].x0 && x < b->hit[k].x1) return k;
    return -1;
}

static void SetHover(Band *b, int k)
{
    if (!b || k == b->hover) return;
    b->hover = k;
    if (b->shown && b->w > 0 && !Paint(b, &b->lay, b->w, b->h)) {
        HideBand(b);
        UpdateShown();
    }
}

static LRESULT CALLBACK BandProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    Band *b = (Band *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
        if (b && b->hover < 0) {
            TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
            TrackMouseEvent(&t);
        }
        SetHover(b, b ? HitIndex(b, (short)LOWORD(lp)) : -1);
        return 0;
    case WM_MOUSELEAVE:
        SetHover(b, -1);
        return 0;
    /* Clicks: down, up, DBLCLK, up (CS_DBLCLKS). main.c holds a single
     * click back until it knows no double click follows. */
    case WM_LBUTTONDOWN:
        if (b) b->afterDouble = FALSE; /* in case that button-up went elsewhere */
        return 0;
    case WM_LBUTTONDBLCLK:
        if (b) b->afterDouble = TRUE;  /* set first: Settings may open now */
        App_IndicatorDoubleClick();
        return 0;
    case WM_LBUTTONUP: {
        if (b && b->afterDouble) {
            b->afterDouble = FALSE;
            return 0;
        }
        int k = b ? HitIndex(b, (short)LOWORD(lp)) : -1;
        App_IndicatorClick(k >= 0 ? b->hit[k].lock : -1);
        return 0;
    }
    case WM_RBUTTONUP: {
        POINT pt;
        GetCursorPos(&pt);
        App_IndicatorMenu(pt.x, pt.y);
        return 0;
    }
    case WM_NCDESTROY:
        /* Also sent when Explorer exits and takes its windows with it. */
        if (b && b->wnd == h) {
            memset(b, 0, sizeof *b);
            UpdateShown();
            ScheduleLayout();   /* e.g. a screen went: maybe fall back */
        }
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---- set-up and tear-down ------------------------------------------------ */

static BOOL Register(void)
{
    static BOOL done;
    if (done) return TRUE;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = BandProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = BAND_CLASS;
    if (!RegisterClassExW(&wc)) return FALSE;
    wc.style = 0;
    wc.lpfnWndProc = CtlProc;
    wc.hCursor = NULL;
    wc.lpszClassName = CTL_CLASS;
    if (!RegisterClassExW(&wc)) return FALSE;
    done = TRUE;
    return TRUE;
}

static void Unhook(void)
{
    if (g_hookMove) { UnhookWinEvent(g_hookMove); g_hookMove = NULL; }
    if (g_hookShow) { UnhookWinEvent(g_hookShow); g_hookShow = NULL; }
    g_hookPid = 0;
}

/* Start up: controller window, shell hook and Explorer's window events. */
static BOOL EnsureRunning(void)
{
    HWND mainBar = FindWindowW(L"Shell_TrayWnd", NULL);
    if (!mainBar || !Register()) return FALSE;
    if (!g_ctl) {
        /* A hidden top-level window: the shell hook needs one. */
        g_ctl = CreateWindowExW(WS_EX_TOOLWINDOW, CTL_CLASS, L"", WS_POPUP,
                                0, 0, 0, 0, NULL, NULL, g_hInst, NULL);
        if (!g_ctl) return FALSE;
        if (!g_msgShellHook) g_msgShellHook = RegisterWindowMessageW(L"SHELLHOOK");
        RegisterShellHookWindow(g_ctl);
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(mainBar, &pid);
    if (pid != g_hookPid) {
        Unhook();
        /* Only Explorer's own windows, delivered to our thread. */
        g_hookMove = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
                                     NULL, TaskbarEvent, pid, 0, WINEVENT_OUTOFCONTEXT);
        g_hookShow = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE,
                                     NULL, TaskbarEvent, pid, 0, WINEVENT_OUTOFCONTEXT);
        g_hookPid = pid;
    }
    return TRUE;
}

BOOL Band_Sync(const BOOL *states)
{
    memcpy(g_state, states, sizeof g_state);
    if (!EnsureRunning()) { Band_Destroy(); return FALSE; }
    FindTarget();
    Reconcile();
    LayoutAll();
    /* Settings or the display changed: look again where UIA is used
     * (bands stay where they are meanwhile). */
    g_locateRetries = 0;
    if (AnyViaUia()) RequestLocate();
    int created = 0;
    for (int k = 0; k < MAX_BANDS; k++)
        if (g_band[k].wnd) created++;
    return g_expected > 0 && created == g_expected && !g_paintFailed;
}

void Band_Update(const BOOL *states)
{
    if (!g_ctl) { Band_Sync(states); return; }
    memcpy(g_state, states, sizeof g_state);
    Reconcile();
    LayoutAll();
}

void Band_Destroy(void)
{
    Unhook();
    InterlockedIncrement(&g_gen);   /* ignore any locate still running */
    g_busy = g_pending = FALSE;
    g_expected = g_locateRetries = 0;
    for (int k = 0; k < MAX_BANDS; k++) RemoveBand(&g_band[k]);
    if (g_ctl) {
        DeregisterShellHookWindow(g_ctl);
        DestroyWindow(g_ctl);
        g_ctl = NULL;
    }
    UpdateShown();
}
