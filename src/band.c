/* Experimental: lock indicators drawn on the taskbar itself, just left of
 * the notification area, with room for words ("Caps Lock / On").
 *
 * Windows 11 has no supported way to add to the taskbar (Windows 10's
 * toolbars/deskbands are gone), so this uses the technique other tools
 * use: a layered child window of Explorer's taskbar window (Shell_TrayWnd),
 * placed using the legacy TrayNotifyWnd, which Windows still keeps sized
 * to the notification area. If a Windows update changes that, the band
 * simply doesn't show; the tray icons are unaffected.
 *
 * Costs nothing while off: no window, no hook. While on, it redraws only
 * when a lock, a setting or the taskbar's layout changes.
 *
 * Every size comes from the taskbar's DPI and height, and the band steps
 * down to fit: two lines, then one line, then icons only, then hidden,
 * rather than overlap the taskbar's app buttons. */

#include <windows.h>
#include <string.h>
#include <strsafe.h>
#include "app.h"
#include "band.h"
#include "icons.h"
#include "lang.h"
#include "resource.h"

#define BAND_CLASS   L"LockLightsBand"
#define WM_BAND_LAYOUT (WM_APP + 20)
#define TIMER_LAYOUT 1
#define LAYOUT_DELAY_MS 60

enum { MODE_TWO_LINES, MODE_ONE_LINE, MODE_ICONS };

/* Taskbar height (in 96-dpi units) from which there's room for two lines.
 * Windows 11's default taskbar is 48; its smaller-buttons option, 32. */
#ifndef LOCKLIGHTS_BAND_TWO_LINE_DIP
#define LOCKLIGHTS_BAND_TWO_LINE_DIP 40
#endif

static HWND          g_band;      /* our window (child of the taskbar)   */
static HWND          g_tray;      /* Shell_TrayWnd                        */
static HWINEVENTHOOK g_hook;
static DWORD         g_hookPid;
static BOOL          g_state[LOCK_COUNT];
static BOOL          g_shown;
static struct { int lock, x0, x1; } g_hit[LOCK_COUNT];
static int           g_hitCount;

/* ---- measuring and drawing -------------------------------------------- */

typedef struct {
    int  dpi, h;               /* taskbar DPI and height (pixels)       */
    int  mode;
    int  icon, gapIn, gapOut;  /* icon size; gap icon-text; between locks */
    int  fontPx;
    int  lock[LOCK_COUNT], n;  /* locks to show, in order               */
    int  textW[LOCK_COUNT];    /* text column width per lock            */
    int  width;
} Layout;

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

static void LineText(wchar_t *buf, size_t cch, int i, BOOL on)
{
    StringCchPrintfW(buf, cch, App_Str(IDS_OSD_FMT), Locks_ShortName(i), App_Str(on ? IDS_ON : IDS_OFF));
}

/* Size everything for `mode`; returns the band's width. Text widths use the
 * wider of on/off, so the band never changes size when a lock toggles. */
static int Measure(Layout *L, HDC dc, int mode)
{
    L->mode   = mode;
    L->icon   = App_TrayIconSize();
    L->gapIn  = Scale(6, L->dpi);
    L->gapOut = Scale(mode == MODE_ICONS ? 6 : 14, L->dpi);
    L->fontPx = Scale(12, L->dpi);
    HFONT f = MakeFont(L->fontPx, FW_NORMAL);
    HGDIOBJ of = SelectObject(dc, f);
    int w = Scale(4, L->dpi) * 2; /* side padding */
    for (int k = 0; k < L->n; k++) {
        int i = L->lock[k], tw = 0;
        if (mode == MODE_TWO_LINES) {
            tw = max(TextWidth(dc, Locks_ShortName(i)),
                     max(TextWidth(dc, App_Str(IDS_ON)), TextWidth(dc, App_Str(IDS_OFF))));
        } else if (mode == MODE_ONE_LINE) {
            wchar_t a[64], b[64];
            LineText(a, ARRAYSIZE(a), i, TRUE);
            LineText(b, ARRAYSIZE(b), i, FALSE);
            tw = max(TextWidth(dc, a), TextWidth(dc, b));
        }
        L->textW[k] = tw;
        w += L->icon + (tw ? L->gapIn + tw : 0) + (k ? L->gapOut : 0);
    }
    SelectObject(dc, of);
    DeleteObject(f);
    return L->width = w;
}

/* Render the band into a premultiplied ARGB bitmap and show it. */
static void Paint(const Layout *L, int w, int h)
{
    HDC screen = GetDC(NULL);
    HDC dc = CreateCompatibleDC(screen);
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
     * coverage (GDI text has no alpha). The second line is drawn in grey,
     * so it comes out dimmer, like the clock's date. */
    HGDIOBJ oldBmp = SelectObject(dc, inkBmp);
    HFONT f = MakeFont(L->fontPx, FW_NORMAL);
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    int lineH = tm.tmHeight;

    BOOL dark = App_TaskbarIsDark();
    COLORREF fg = App_HighContrast() ? GetSysColor(COLOR_WINDOWTEXT)
                : dark ? RGB(0xFF, 0xFF, 0xFF) : RGB(0x1A, 0x1A, 0x1A);

    int x = Scale(4, L->dpi);
    g_hitCount = 0;
    for (int k = 0; k < L->n; k++) {
        int i = L->lock[k];
        if (k) x += L->gapOut;
        int x0 = x;
        IconLook lk;
        App_GetLockLook(&g_settings, i, &lk);
        Icon_PaintIndicator(px, w, x, (h - L->icon) / 2, L->icon, &lk,
                            g_settings.lock[i].on, g_settings.lock[i].off, g_state[i]);
        x += L->icon;
        if (L->mode != MODE_ICONS) {
            x += L->gapIn;
            UINT flags = Lang_DrawTextFlags();
            if (L->mode == MODE_TWO_LINES) {
                int top = (h - 2 * lineH) / 2;
                SetTextColor(dc, RGB(255, 255, 255));
                RECT r1 = { x, top, x + L->textW[k], top + lineH };
                DrawTextW(dc, Locks_ShortName(i), -1, &r1, DT_SINGLELINE | DT_LEFT | DT_NOPREFIX | flags);
                SetTextColor(dc, RGB(0xB8, 0xB8, 0xB8));
                RECT r2 = { x, top + lineH, x + L->textW[k], top + 2 * lineH };
                DrawTextW(dc, App_Str(g_state[i] ? IDS_ON : IDS_OFF), -1, &r2,
                          DT_SINGLELINE | DT_LEFT | DT_NOPREFIX | flags);
            } else {
                wchar_t t[64];
                LineText(t, ARRAYSIZE(t), i, g_state[i]);
                SetTextColor(dc, RGB(255, 255, 255));
                RECT r = { x, 0, x + L->textW[k], h };
                DrawTextW(dc, t, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | flags);
            }
            x += L->textW[k];
        }
        g_hit[g_hitCount].lock = i;
        g_hit[g_hitCount].x0 = x0 - L->gapOut / 2;
        g_hit[g_hitCount].x1 = x + L->gapOut / 2;
        g_hitCount++;
    }
    GdiFlush();
    SelectObject(dc, of);
    DeleteObject(f);

    /* Compose text over the icons, then premultiply for the layered window.
     * Alpha is at least 1 everywhere, so clicks between the letters still
     * reach the band instead of falling through to the taskbar. */
    const unsigned fr = GetRValue(fg), fgc = GetGValue(fg), fb = GetBValue(fg);
    for (size_t p = 0; p < (size_t)w * h; p++) {
        unsigned t = ink[p] & 0xFF;            /* grey text: coverage */
        DWORD v = px[p];
        unsigned a = v >> 24, r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, b = v & 0xFF;
        if (t) {   /* text over whatever is below (icons don't overlap text) */
            unsigned na = t + a * (255 - t) / 255;
            if (na) {
                r = (fr * t + r * a * (255 - t) / 255) / na;
                g = (fgc * t + g * a * (255 - t) / 255) / na;
                b = (fb * t + b * a * (255 - t) / 255) / na;
            }
            a = na;
        }
        if (a == 0) a = 1;
        px[p] = (a << 24) | ((r * a / 255) << 16) | ((g * a / 255) << 8) | (b * a / 255);
    }

    SelectObject(dc, bmp);
    SIZE sz = { w, h };
    POINT src = { 0, 0 };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(g_band, NULL, NULL, &sz, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, oldBmp);
done:
    if (inkBmp) DeleteObject(inkBmp);
    if (bmp) DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
}

/* ---- placement ---------------------------------------------------------- */

static void SetShown(BOOL shown)
{
    if (shown == g_shown) return;
    g_shown = shown;
    App_BandShown(shown);
}

static void Hide(void)
{
    if (g_band) ShowWindow(g_band, SW_HIDE);
    SetShown(FALSE);
}

static void LayoutNow(void)
{
    if (!g_band || !IsWindow(g_tray)) return;
    HWND notify = FindWindowExW(g_tray, NULL, L"TrayNotifyWnd", NULL);
    RECT tr, nr;
    if (!notify || !GetWindowRect(g_tray, &tr) || !GetWindowRect(notify, &nr)) { Hide(); return; }
    int trayW = tr.right - tr.left, trayH = tr.bottom - tr.top;
    /* Horizontal taskbars only (a vertical one has no room for words). */
    if (trayW <= trayH || nr.right - nr.left <= 0) { Hide(); return; }

    Layout L;
    memset(&L, 0, sizeof L);
    L.dpi = (int)GetDpiForWindow(g_tray);
    if (L.dpi <= 0) L.dpi = 96;
    L.h = trayH;
    for (int i = 0; i < LOCK_COUNT; i++)
        if (g_settings.lock[i].show && !(g_settings.lock[i].hideOff && !g_state[i]))
            L.lock[L.n++] = i;
    if (!L.n) { Hide(); return; }

    /* The free stretch: from the app buttons' right edge (if they're on
     * this side) to the notification area, less a margin. */
    int right = nr.left - tr.left - Scale(8, L.dpi);
    int limit = Scale(8, L.dpi);
    HWND rebar = FindWindowExW(g_tray, NULL, L"ReBarWindow32", NULL);
    HWND tasks = rebar ? FindWindowExW(rebar, NULL, L"MSTaskSwWClass", NULL) : NULL;
    RECT sr;
    if (tasks && IsWindowVisible(tasks) && GetWindowRect(tasks, &sr) && sr.right <= nr.left)
        limit = max(limit, sr.right - tr.left + Scale(8, L.dpi));

    /* Two lines on taskbars tall enough, otherwise one line; icons only if
     * words don't fit across. */
    HDC dc = GetDC(NULL);
    int heightDip = MulDiv(trayH, 96, L.dpi);
    int mode = heightDip >= LOCKLIGHTS_BAND_TWO_LINE_DIP ? MODE_TWO_LINES : MODE_ONE_LINE;
    int w = Measure(&L, dc, mode);
    if (right - w < limit && mode == MODE_TWO_LINES) w = Measure(&L, dc, mode = MODE_ONE_LINE);
    if (right - w < limit) w = Measure(&L, dc, mode = MODE_ICONS);
    ReleaseDC(NULL, dc);
    if (right - w < limit) { Hide(); return; }

    SetWindowPos(g_band, HWND_TOP, right - w, 0, w, trayH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Paint(&L, w, trayH);
    SetShown(TRUE);
}

/* Explorer moved or resized something: re-place the band shortly after
 * (several events arrive together when the tray changes). */
static void CALLBACK TrayMoved(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG idObject,
                               LONG idChild, DWORD thread, DWORD time)
{
    (void)hook; (void)event; (void)idChild; (void)thread; (void)time;
    if (idObject != OBJID_WINDOW || !g_band || !hwnd) return;
    if (hwnd == g_tray || GetParent(hwnd) == g_tray)
        SetTimer(g_band, TIMER_LAYOUT, LAYOUT_DELAY_MS, NULL);
}

/* ---- window ------------------------------------------------------------- */

static int HitLock(int x)
{
    for (int k = 0; k < g_hitCount; k++)
        if (x >= g_hit[k].x0 && x < g_hit[k].x1) return g_hit[k].lock;
    return -1;
}

static LRESULT CALLBACK BandProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_LAYOUT) { KillTimer(h, TIMER_LAYOUT); LayoutNow(); }
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_LBUTTONUP:
        App_IndicatorClick(HitLock((short)LOWORD(lp)));
        return 0;
    case WM_RBUTTONUP: {
        POINT pt;
        GetCursorPos(&pt);
        App_IndicatorMenu(pt.x, pt.y);
        return 0;
    }
    case WM_NCDESTROY:
        /* Also sent when Explorer exits and takes its windows with it. */
        if (h == g_band) { g_band = NULL; SetShown(FALSE); }
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void Unhook(void)
{
    if (g_hook) { UnhookWinEvent(g_hook); g_hook = NULL; }
    g_hookPid = 0;
}

void Band_Update(const BOOL *states)
{
    memcpy(g_state, states, sizeof g_state);
    HWND tray = FindWindowW(L"Shell_TrayWnd", NULL);
    if (!tray) { Band_Destroy(); return; }

    if (g_band && (tray != g_tray || GetParent(g_band) != tray)) Band_Destroy();
    g_tray = tray;
    if (!g_band) {
        static BOOL registered;
        if (!registered) {
            WNDCLASSEXW wc;
            ZeroMemory(&wc, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = BandProc;
            wc.hInstance = g_hInst;
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = BAND_CLASS;
            if (!RegisterClassExW(&wc)) return;
            registered = TRUE;
        }
        g_band = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                 BAND_CLASS, L"", WS_CHILD | WS_CLIPSIBLINGS,
                                 0, 0, 1, 1, tray, NULL, g_hInst, NULL);
        if (!g_band) return;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(tray, &pid);
    if (pid != g_hookPid) {
        Unhook();
        /* Only Explorer's own windows, delivered to our thread. */
        g_hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
                                 NULL, TrayMoved, pid, 0, WINEVENT_OUTOFCONTEXT);
        g_hookPid = pid;
    }
    LayoutNow();
}

void Band_Destroy(void)
{
    Unhook();
    if (g_band) {
        HWND b = g_band;
        g_band = NULL;
        DestroyWindow(b);
    }
    SetShown(FALSE);
}
