/* On-screen pop-ups shown briefly when a lock changes: the lock's indicator
 * and its text label in bold ("CAPS"), coloured like the lock while it is
 * on and grey while it is off, as on the taskbar. Each window's text is the
 * full sentence ("Caps Lock On") for screen readers.
 *
 * Several can be on screen at once, at most one per lock, as a stack: the
 * newest always sits at the chosen position and older ones line up beside
 * it, away from the nearest screen edge. A lock that changes again updates
 * its own pop-up, which becomes the newest. Each keeps its own hold time,
 * then fades out, and the rest close the gap.
 *
 * Motion is subtle (a short ease-out slide, a quick fade) and none at all
 * while Windows' "Animation effects" is off or high contrast is on: the
 * setting is read again at every step, so changing it applies at once.
 *
 * Windows are created on demand and destroyed once they have faded out, so
 * they cost nothing while hidden. They never take focus, let the mouse
 * click through, and are skipped while a full-screen app, game or
 * presentation is running. */

#include <windows.h>
#include <shellapi.h>
#include <strsafe.h>
#include "app.h"
#include "osd.h"
#include "resource.h"
#include "lang.h"

#define OSD_CLASS    L"LockLightsOsd"
#define TIMER_HOLD   1
#define TIMER_ANIM   2
#define HOLD_MS      1100
#define ANIM_STEP_MS 16
#define ALPHA_MAX    240
#define GAP_DIP      8   /* between stacked pop-ups                     */
#define ENTER_DIP    6   /* a new pop-up rises (or drops) this far in   */
#define SLIDE_MS     180 /* moving to a new place in the stack          */
#define FADE_IN_MS   120
#define ENTER_DELAY_MS 90 /* new pop-up waits while the others slide clear */
#define FADE_OUT_MS  160

enum { PHASE_IN, PHASE_SHOWN, PHASE_OUT };

/* One pop-up: its window, what it shows, where it is and where it is going. */
typedef struct {
    HWND     hwnd;
    int      lock;
    BOOL     on;
    unsigned age;       /* larger is newer                               */
    Settings style;     /* includes unapplied choices for a preview      */
    HMONITOR monitor;
    UINT     dpi;
    int      w, h, x;
    int      y;         /* where it is now                               */
    int      fromY, toY;
    DWORD    slideStart;
    BOOL     sliding;
    int      phase;     /* PHASE_*                                       */
    int      alpha, fromAlpha;
    DWORD    fadeStart;
    int      rgnW, rgnH;
    BOOL     snap;      /* next layout: straight to its place, no slide  */
} Slot;

static Slot     g_slot[LOCK_COUNT];
static unsigned g_age;

/* Where the newest pop-up goes; the others are laid out from it. */
static struct {
    HMONITOR monitor;
    RECT     work;
    int      pos;
    UINT     dpi;
} g_anchor;

#ifdef LOCKLIGHTS_WINDOW_TEST
static int g_testAnimations = -1;
void Osd_TestAnimations(int mode) { g_testAnimations = mode; }
/* While a test forces animations on or off, they run ten times slower, so
 * a check made "during" one does not depend on the runner's scheduling. */
static DWORD Ms(DWORD ms) { return g_testAnimations >= 0 ? ms * 10 : ms; }
#else
static DWORD Ms(DWORD ms) { return ms; }
#endif

/* Read every time: the user may change it while pop-ups are up. */
static BOOL AnimationsOn(void)
{
#ifdef LOCKLIGHTS_WINDOW_TEST
    if (g_testAnimations >= 0) return g_testAnimations && !App_HighContrast();
#endif
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    return animate && !App_HighContrast();
}

static int AlphaMax(void) { return App_HighContrast() ? 255 : ALPHA_MAX; }

static int Px(const Slot *s, int dip) { return MulDiv(dip, (int)s->dpi, 96); }

static int FontPx(const Slot *s) { return MulDiv(Px(s, 16), (int)App_TextScale(), 100); }

static HFONT MakeFont(const Slot *s)
{
    return CreateFontW(-FontPx(s), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

/* The indicator's size: large either way. The dot fills its square while
 * the tray-style icon has a margin inside, so a slightly smaller dot looks
 * the same size. */
static int IndicatorPx(const Slot *s)
{
    return s->style.indicatorStyle == INDICATOR_DOT ? Px(s, 28) : Px(s, 32);
}

/* What the pop-up shows: the lock's text label (always, even with labels
 * off on the taskbar, since it must say which lock changed). */
static void Label(const Slot *s, wchar_t *buf, size_t cch)
{
    StringCchCopyW(buf, cch, Settings_LockLabel(&s->style, s->lock));
    Lang_Embed(buf, cch);
}

/* What it says to screen readers: the full sentence. */
static void Sentence(const Slot *s, wchar_t *buf, size_t cch)
{
    Lang_LockState(buf, cch, IDS_OSD_FMT, Locks_Name(s->lock), s->on);
    Lang_Embed(buf, cch);
}

static COLORREF Background(void)
{
    return App_HighContrast() ? GetSysColor(COLOR_WINDOW)
         : App_TaskbarIsDark() ? RGB(0x2B, 0x2B, 0x2B) : RGB(0xF9, 0xF9, 0xF9);
}

static Slot *SlotOf(HWND h)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        if (g_slot[i].hwnd && g_slot[i].hwnd == h) return &g_slot[i];
    return NULL;
}

static Slot *SlotFor(int lock)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        if (g_slot[i].hwnd && g_slot[i].lock == lock) return &g_slot[i];
    return NULL;
}

/* Size for the slot's text at its DPI, and its accessible text. */
static void Measure(Slot *s)
{
    wchar_t text[96];
    Sentence(s, text, ARRAYSIZE(text));
    SetWindowTextW(s->hwnd, text);
    Label(s, text, ARRAYSIZE(text));
    HDC dc = GetDC(s->hwnd);
    HFONT f = MakeFont(s);
    HGDIOBJ of = SelectObject(dc, f);
    SIZE ts = { 0, 0 };
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &ts);
    SelectObject(dc, of);
    DeleteObject(f);
    ReleaseDC(s->hwnd, dc);

    int isz = IndicatorPx(s);
    s->w = Px(s, 20) + isz + Px(s, 12) + ts.cx + Px(s, 24);
    s->h = max(Px(s, 56), max(ts.cy, isz) + Px(s, 20));
}

/* Older pop-ups stack away from the nearest edge: down from the top
 * position, up from all the others. */
static BOOL StacksUp(void) { return g_anchor.pos != POS_TOP; }

/* The newest pop-up's top edge. The work area excludes taskbars. The top
 * sits a little below the edge, clear of title bars' buttons; the bottom
 * leaves room above the taskbar; the others centre it on their line. */
static int AnchorY(int h)
{
    const RECT *wa = &g_anchor.work;
    int wh = wa->bottom - wa->top;
    int px48 = MulDiv(48, (int)g_anchor.dpi, 96), px72 = MulDiv(72, (int)g_anchor.dpi, 96);
    switch (g_anchor.pos) {
    case POS_TOP:       return wa->top + px48;
    case POS_THIRD:     return wa->top + wh / 3 - h / 2;
    case POS_CENTRE:    return wa->top + (wh - h) / 2;
    case POS_TWOTHIRDS: return wa->top + wh * 2 / 3 - h / 2;
    default:            return wa->bottom - h - px72;
    }
}

/* Put the window where the slot says, with its alpha. The stacking order
 * is left to Layout, so windows crossing mid-slide never swap. */
static void Place(Slot *s)
{
    SetWindowPos(s->hwnd, NULL, s->x, s->y, s->w, s->h, SWP_NOZORDER | SWP_NOACTIVATE);
    if (s->rgnW != s->w || s->rgnH != s->h) {
        SetWindowRgn(s->hwnd, CreateRoundRectRgn(0, 0, s->w + 1, s->h + 1, Px(s, 16), Px(s, 16)), TRUE);
        s->rgnW = s->w;
        s->rgnH = s->h;
    }
    SetLayeredWindowAttributes(s->hwnd, 0, (BYTE)s->alpha, LWA_ALPHA);
}

static BOOL Animating(const Slot *s) { return s->sliding || s->phase != PHASE_SHOWN; }

/* Send the slot towards y: a short slide, or straight there. */
static void MoveTo(Slot *s, int y, BOOL animate)
{
    if (!animate) {
        s->y = s->fromY = s->toY = y;
        s->sliding = FALSE;
    } else if (y != s->toY) {
        s->fromY = s->y;
        s->toY = y;
        s->slideStart = GetTickCount();
        s->sliding = s->y != y;
    }
}

static void Kick(Slot *s)
{
    if (Animating(s)) SetTimer(s->hwnd, TIMER_ANIM, ANIM_STEP_MS, NULL);
    else KillTimer(s->hwnd, TIMER_ANIM);
}

/* Newest first. */
static int Ordered(Slot *out[LOCK_COUNT])
{
    int n = 0;
    for (int i = 0; i < LOCK_COUNT && n < LOCK_COUNT; i++)
        if (g_slot[i].hwnd) out[n++] = &g_slot[i];
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && out[j]->age > out[j - 1]->age; j--) {
            Slot *t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
        }
    return n;
}

/* Work out every pop-up's place from the anchor and their order, closing
 * the oldest ones that no longer fit on the screen, and stack them with the
 * newest on top. The newest's place never changes here. */
static void Layout(BOOL animate)
{
    Slot *order[LOCK_COUNT];
    int n = Ordered(order);
    if (n <= 0 || n > LOCK_COUNT) return;   /* at most one pop-up per lock */
    const RECT *wa = &g_anchor.work;
    BOOL up = StacksUp();
    int gap = MulDiv(GAP_DIP, (int)g_anchor.dpi, 96);
    int edge = 0; /* the stack's far edge so far */
    for (int i = 0; i < n; i++) {
        Slot *s = order[i];
        BOOL jump = !animate || s->snap;
        s->snap = FALSE;
        if (s->monitor != g_anchor.monitor || s->dpi != g_anchor.dpi) {
            /* Joined from another screen: re-size for this one, no slide. */
            s->monitor = g_anchor.monitor;
            s->dpi = g_anchor.dpi;
            Measure(s);
            InvalidateRect(s->hwnd, NULL, TRUE);
            jump = TRUE;
        }
        int y = i == 0 ? AnchorY(s->h) : up ? edge - gap - s->h : edge + gap;
        if (i > 0 && (up ? y < wa->top : y + s->h > wa->bottom)) {
            for (int k = i; k < n; k++) DestroyWindow(order[k]->hwnd);
            n = i;
            break;
        }
        s->x = (wa->left + wa->right - s->w) / 2;
        MoveTo(s, y, !jump);
        edge = up ? y : y + s->h;
        Place(s);
        Kick(s);
    }
    /* Oldest first, so the newest ends up on top. */
    for (int i = n - 1; i >= 0; i--)
        SetWindowPos(order[i]->hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

/* One animation step for one pop-up: ease-out slide, linear fade. With
 * animations turned off it finishes at once. */
static void Step(Slot *s)
{
    BOOL animate = AnimationsOn();
    DWORD now = GetTickCount();
    if (s->sliding) {
        DWORD t = now - s->slideStart;
        long long d = Ms(SLIDE_MS);
        if (!animate || t >= d) {
            s->y = s->toY;
            s->sliding = FALSE;
        } else {
            long long u = d - (long long)t; /* 1 - t, cubed: ease out */
            long long eased = 1000 - u * u * u * 1000 / (d * d * d);
            s->y = s->fromY + (int)((s->toY - s->fromY) * eased / 1000);
        }
    }
    if (s->phase == PHASE_IN) {
        /* Signed: fadeStart may still be ahead (a delayed fade-in). */
        long t = (long)(now - s->fadeStart);
        int top = AlphaMax();
        long d = (long)Ms(FADE_IN_MS);
        if (!animate || t >= d) {
            s->alpha = top;
            s->phase = PHASE_SHOWN;
        } else if (t <= 0) {
            s->alpha = s->fromAlpha;   /* not started yet */
        } else {
            s->alpha = s->fromAlpha + (int)((top - s->fromAlpha) * t / d);
        }
    } else if (s->phase == PHASE_OUT) {
        DWORD t = now - s->fadeStart;
        DWORD d = Ms(FADE_OUT_MS);
        if (!animate || t >= d) {
            DestroyWindow(s->hwnd);
            Layout(animate);
            return;
        }
        s->alpha = s->fromAlpha - s->fromAlpha * (int)t / (int)d;
    }
    Place(s);
    Kick(s);
}

static void Paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    const Slot *s = SlotOf(h);
    if (!s) { EndPaint(h, &ps); return; }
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
    Label(s, text, ARRAYSIZE(text));
    HFONT f = MakeFont(s);
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, App_LabelColor(&s->style, s->lock, s->on, bg));
    /* Centre the capitals (not the line box) on the indicator. */
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    OUTLINETEXTMETRICW otm;
    otm.otmSize = sizeof otm;
    int capH = GetOutlineTextMetricsW(dc, sizeof otm, &otm) && otm.otmsCapEmHeight > 0
             ? (int)otm.otmsCapEmHeight : tm.tmAscent - tm.tmInternalLeading;
    int top = (rc.bottom + capH + 1) / 2 - tm.tmAscent;

    /* The indicator: a round light, or the lock's own tray icon, large. */
    int isz = IndicatorPx(s);
    HICON ic = NULL;
    if (s->style.indicatorStyle == INDICATOR_DOT) {
        ic = Icon_CreateDot(isz, App_DotColor(&s->style, s->lock, s->on, bg), s->on);
    } else {
        IconLook lk;
        App_GetLockLook(&s->style, s->lock, &lk);
        HICON on = NULL, off = NULL;
        Icon_CreatePair(&lk, s->style.lock[s->lock].on, s->style.lock[s->lock].off, isz, &on, &off);
        ic = s->on ? on : off;
        if (on && on != ic)   DestroyIcon(on);
        if (off && off != ic) DestroyIcon(off);
    }
    if (ic) {
        DrawIconEx(dc, Px(s, 20), (rc.bottom - isz) / 2, ic, isz, isz, 0, NULL, DI_NORMAL);
        DestroyIcon(ic);
    }

    RECT tr = { Px(s, 20) + isz + Px(s, 12), top, rc.right, top + tm.tmHeight };
    DrawTextW(dc, text, -1, &tr, DT_SINGLELINE | DT_LEFT | DT_NOPREFIX | DT_NOCLIP |
              Lang_DrawTextFlags());
    SelectObject(dc, of);
    DeleteObject(f);

    /* Hairline border so a light pop-up stands out on light windows. */
    HRGN rgn = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, Px(s, 16), Px(s, 16));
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
    case WM_TIMER: {
        Slot *s = SlotOf(h);
        if (!s) { KillTimer(h, wp); return 0; }
        if (wp == TIMER_HOLD) {
            KillTimer(h, TIMER_HOLD);
            if (AnimationsOn()) {
                s->phase = PHASE_OUT;
                s->fromAlpha = s->alpha;
                s->fadeStart = GetTickCount();
                Kick(s);
            } else {
                DestroyWindow(h);
                Layout(FALSE);
            }
        } else if (wp == TIMER_ANIM) {
            Step(s);
        }
        return 0;
    }
    case WM_DESTROY: {
        Slot *s = SlotOf(h);
        if (s) ZeroMemory(s, sizeof *s);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* The monitor chosen in Settings: the active window's, or the pointer's. */
static HMONITOR ChooseMonitor(const Settings *style, RECT *work)
{
    HWND foreground = style->popupActiveWindow ? GetForegroundWindow() : NULL;
    HMONITOR monitor = foreground ? MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL) : NULL;
    if (!monitor) {
        POINT pt = {0};
        GetCursorPos(&pt);
        monitor = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    }
    MONITORINFO mi = { sizeof mi, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, 0 };
    if (!GetMonitorInfoW(monitor, &mi)) return NULL;
    *work = mi.rcWork;
    return monitor;
}

/* A hidden window for a new pop-up, already on its monitor so that it
 * takes on that monitor's DPI. */
static Slot *NewSlot(HMONITOR monitor, const RECT *work)
{
    Slot *s = NULL;
    for (int i = 0; i < LOCK_COUNT && !s; i++)
        if (!g_slot[i].hwnd) s = &g_slot[i];
    if (!s) return NULL;
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED |
                             WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
                             (Lang_IsRtl() ? WS_EX_LAYOUTRTL : 0),
                             OSD_CLASS, L"", WS_POPUP, 0, 0, 1, 1,
                             NULL, NULL, g_hInst, NULL);
    if (!h) return NULL;
    ZeroMemory(s, sizeof *s);
    s->hwnd = h;
    s->monitor = monitor;
    SetWindowPos(h, NULL, (work->left + work->right) / 2, (work->top + work->bottom) / 2, 1, 1,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    s->dpi = GetDpiForWindow(h);
    if (!s->dpi) s->dpi = 96;
    return s;
}

void Osd_Show(int lock, BOOL on, const Settings *settings, BOOL preview)
{
    QUERY_USER_NOTIFICATION_STATE qs;
    if (!preview && SUCCEEDED(SHQueryUserNotificationState(&qs)) &&
        (qs == QUNS_BUSY || qs == QUNS_RUNNING_D3D_FULL_SCREEN || qs == QUNS_PRESENTATION_MODE))
        return;
    if (lock < 0 || lock >= LOCK_COUNT) return;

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

    Settings style = *settings;
    /* Settings' Test button passes the boxes as typed; tidy them as Apply
     * would, so a blank or padded text label previews as it will look. */
    Settings_Sanitize(&style);
    RECT work;
    HMONITOR monitor = ChooseMonitor(&style, &work);
    if (!monitor) return;

    BOOL animate = AnimationsOn();
    Slot *s = SlotFor(lock);
    /* A pop-up moving to another screen starts afresh there. */
    if (s && s->monitor != monitor) { DestroyWindow(s->hwnd); s = NULL; }
    BOOL fresh = s == NULL;
    if (fresh) {
        s = NewSlot(monitor, &work);
        if (!s) return;
    }
    if (!fresh) {
        /* Display scaling may have changed while it was up. */
        UINT dpi = GetDpiForWindow(s->hwnd);
        if (dpi) s->dpi = dpi;
    }

    s->style = style;
    s->lock  = lock;
    s->on    = on;
    s->age   = ++g_age;
    Measure(s);

    /* A new position (a Test pop-up with an unapplied one) or work area
     * (the taskbar moved) would send the pop-ups already up a long way:
     * they go straight to their new places instead, and a new one still
     * fades in. A change of monitor is handled in Layout. */
    if (g_anchor.monitor == monitor &&
        (g_anchor.pos != style.popupPos || !EqualRect(&g_anchor.work, &work)))
        for (int i = 0; i < LOCK_COUNT; i++)
            if (g_slot[i].hwnd && (!fresh || &g_slot[i] != s)) g_slot[i].snap = TRUE;
    g_anchor.monitor = monitor;
    g_anchor.work    = work;
    g_anchor.pos     = style.popupPos;
    g_anchor.dpi     = s->dpi;

    if (fresh) {
        /* Starts just off its place, on the side away from the stack, and
         * fades in as it settles. */
        int y = AnchorY(s->h);
        int enter = animate ? Px(s, ENTER_DIP) : 0;
        s->y = s->fromY = s->toY = StacksUp() ? y + enter : y - enter;
        s->alpha = 0;
    }
    if (animate && (fresh || s->phase == PHASE_OUT || s->alpha < AlphaMax())) {
        s->phase = PHASE_IN;
        s->fromAlpha = s->alpha;
        s->fadeStart = GetTickCount();
    } else {
        s->phase = PHASE_SHOWN;
        s->alpha = AlphaMax();
    }

    Layout(animate);
    /* If older pop-ups are sliding out of the way, start fading in once
     * they are mostly clear, so the two never seem to overlap. */
    if (s->phase == PHASE_IN) {
        BOOL othersMove = FALSE;
        for (int i = 0; i < LOCK_COUNT; i++)
            if (&g_slot[i] != s && g_slot[i].hwnd && g_slot[i].sliding) othersMove = TRUE;
        if (othersMove) s->fadeStart = GetTickCount() + Ms(ENTER_DELAY_MS);
    }
    InvalidateRect(s->hwnd, NULL, TRUE);
    ShowWindow(s->hwnd, SW_SHOWNOACTIVATE);
    UINT seconds = 0;
    SystemParametersInfoW(SPI_GETMESSAGEDURATION, 0, &seconds, 0);
    SetTimer(s->hwnd, TIMER_HOLD, seconds ? min(seconds, 3600U) * 1000U : HOLD_MS, NULL);
}

void Osd_Close(void)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        if (g_slot[i].hwnd) DestroyWindow(g_slot[i].hwnd);
}
