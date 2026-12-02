/* render-taskbar: draws the taskbar indicators as LockLights draws them
 * (src/band.c Measure and Paint, at 200% scaling) on dark and light
 * taskbar strips, beside a notification-area hint, into a BMP. Used for the
 * README's top image. Build and run with tools/render-taskbar.ps1.
 *
 * Mirrors band.c: keep the two in step when the band's geometry, fonts or
 * composition change. The label and light colours follow main.c's
 * App_LabelColor / App_DotColor, and the default labels are en.rc's. */
#include <windows.h>
#include <stdio.h>
#include "icons.h"

#define DPI   192            /* 200% scaling                              */
#define BAR_H 96             /* a 48 DIP taskbar                          */
#define NLOCK 3

enum { MODE_LABELS, MODE_ICONS };
enum { IND_DOT, IND_ICON };

/* What one variant shows: band.c's settings it reads. */
typedef struct {
    const wchar_t *caption;
    int  indicator;          /* IND_*: g_settings.indicatorStyle          */
    BOOL labels;             /* g_settings.textLabels                     */
} Variant;

/* The locks shown: Caps off; Num on in the default colour; Scroll on in
 * its own colour (per-lock colours). */
static const wchar_t *const LABEL[NLOCK] = { L"CAPS", L"NUM", L"SCRL" };  /* en.rc 378-380 */
static const wchar_t *const ONL[NLOCK]   = { L"A", L"1", L"S" };          /* locks.c */
static const wchar_t *const OFFL[NLOCK]  = { L"a", L"1", L"S" };
static const COLORREF COLOR[NLOCK] = { RGB(0x2E, 0xA0, 0x43), RGB(0x2E, 0xA0, 0x43), RGB(0xC9, 0x7A, 0x0A) };
static const BOOL     STATE[NLOCK] = { FALSE, TRUE, TRUE };

static const COLORREF OFF_COLOR  = RGB(0x6E, 0x76, 0x81); /* settings.h defaults */
static const COLORREF TEXT_COLOR = RGB(0xFF, 0xFF, 0xFF);

typedef struct {
    int mode, icon, gapIn, gapOut, fontPx, textW[NLOCK], width;
} Layout;

static int Scale(int dip) { return MulDiv(dip, DPI, 96); }

static HFONT MakeFont(int px, int weight, const wchar_t *face)
{
    return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, face);
}

static int TextWidth(HDC dc, const wchar_t *s)
{
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    return sz.cx;
}

/* band.c Measure, with App_TextScale() = 100. */
static int Measure(Layout *L, HDC dc, const Variant *v, int mode)
{
    BOOL dot  = v->indicator == IND_DOT;
    L->mode   = mode;
    L->fontPx = Scale(12);
    L->icon   = !dot ? GetSystemMetricsForDpi(SM_CXSMICON, DPI)
              : mode == MODE_LABELS ? MulDiv(L->fontPx, 5, 6) : Scale(12);
    L->icon   = max(4, min(L->icon, BAR_H - 2));
    L->gapIn  = Scale(dot ? 5 : 6);
    L->gapOut = Scale(mode == MODE_ICONS ? (dot ? 8 : 6) : 12);
    HFONT f = MakeFont(L->fontPx, FW_BOLD, L"Segoe UI Variable Text");
    HGDIOBJ of = SelectObject(dc, f);
    int w = Scale(4) * 2;
    for (int k = 0; k < NLOCK; k++) {
        int tw = mode == MODE_LABELS ? TextWidth(dc, LABEL[k]) : 0;
        L->textW[k] = tw;
        w += L->icon + (tw ? L->gapIn + tw : 0) + (k ? L->gapOut : 0);
    }
    SelectObject(dc, of);
    DeleteObject(f);
    return L->width = w;
}

/* band.c Paint (no hover), composed at (x0, y0) over the pixels already in
 * the canvas, as the layered window is over whatever the taskbar shows
 * there (so its top hairline runs on under the band). `tb` is the flat
 * taskbar colour band.c reads, used only to pick legible light colours. */
static BOOL Paint(DWORD *canvas, int CW, int x0, int y0, const Variant *v,
                  const Layout *L, COLORREF tb, BOOL dark, HDC dc)
{
    int w = L->width, h = BAR_H;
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
    COLORREF colFg[2048];
    if (!bmp || !inkBmp || w > (int)ARRAYSIZE(colFg)) return FALSE;
    memset(px, 0, (size_t)w * h * 4);
    memset(ink, 0, (size_t)w * h * 4);
    memset(colFg, 0, sizeof colFg);

    HGDIOBJ oldBmp = SelectObject(dc, inkBmp);
    HFONT f = MakeFont(L->fontPx, FW_BOLD, L"Segoe UI Variable Text");
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    OUTLINETEXTMETRICW otm;
    otm.otmSize = sizeof otm;
    int capH = GetOutlineTextMetricsW(dc, sizeof otm, &otm) && otm.otmsCapEmHeight > 0
             ? (int)otm.otmsCapEmHeight : tm.tmAscent - tm.tmInternalLeading;
    int textTop = (h + capH + 1) / 2 - tm.tmAscent;

    int x = Scale(4);
    for (int k = 0; k < NLOCK; k++) {
        if (k) x += L->gapOut;
        int xs = x;
        if (v->indicator == IND_DOT) {
            COLORREF c = STATE[k] ? Icon_LegibleColor(COLOR[k], tb, 3.0f) : Icon_DimColor(tb);
            Icon_PaintDot(px, w, x, (h - L->icon) / 2, L->icon, c, STATE[k]);
        } else {
            IconLook lk = { COLOR[k], OFF_COLOR, TEXT_COLOR, STYLE_LIT, OFF_UNLIT, dark, FALSE };
            Icon_PaintIndicator(px, w, x, (h - L->icon) / 2, L->icon, &lk, ONL[k], OFFL[k], STATE[k]);
        }
        x += L->icon;
        if (L->mode == MODE_LABELS && L->textW[k]) {
            x += L->gapIn;
            RECT r = { x, textTop, x + L->textW[k], textTop + tm.tmHeight };
            DrawTextW(dc, LABEL[k], -1, &r, DT_SINGLELINE | DT_LEFT | DT_NOPREFIX | DT_NOCLIP);
            x += L->textW[k];
        }
        if (L->mode == MODE_LABELS) {
            COLORREF c = STATE[k] ? Icon_LegibleColor(COLOR[k], tb, 3.0f) : Icon_DimColor(tb);
            int c0 = k ? xs - L->gapOut / 2 : 0;
            int c1 = k + 1 < NLOCK ? x + L->gapOut - L->gapOut / 2 : w;
            for (int cx = max(0, c0); cx < min(w, c1); cx++) colFg[cx] = c;
        }
    }
    GdiFlush();
    SelectObject(dc, of);
    DeleteObject(f);
    SelectObject(dc, oldBmp);

    /* Compose text over the icons as band.c does, then the layered window
     * over the canvas beneath it (alpha at least 1, as there). */
    for (size_t p = 0; p < (size_t)w * h; p++) {
        unsigned t = ink[p] & 0xFF;
        DWORD v_ = px[p];
        unsigned a = v_ >> 24, r = (v_ >> 16) & 0xFF, g = (v_ >> 8) & 0xFF, bl = v_ & 0xFF;
        if (t) {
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
        if (a == 0) a = 1;
        int cx = x0 + (int)(p % (size_t)w), cy = y0 + (int)(p / (size_t)w);
        DWORD under = canvas[(size_t)cy * CW + cx];
        unsigned ur = (under >> 16) & 0xFF, ug = (under >> 8) & 0xFF, ub = under & 0xFF;
        unsigned R = (r * a + ur * (255 - a) + 127) / 255;
        unsigned G = (g * a + ug * (255 - a) + 127) / 255;
        unsigned B = (bl * a + ub * (255 - a) + 127) / 255;
        canvas[(size_t)cy * CW + cx] = (R << 16) | (G << 8) | B;
    }
    DeleteObject(inkBmp);
    DeleteObject(bmp);
    return TRUE;
}

static void Fill(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    RECT rc = { l, t, r, b };
    HBRUSH br = CreateSolidBrush(c);
    FillRect(dc, &rc, br);
    DeleteObject(br);
}

/* A hint of Windows 11's notification area, right-aligned at `right`:
 * tray chevron, network and volume, then the clock. Returns its left edge. */
static int DrawTray(HDC dc, int right, int top, BOOL dark)
{
    COLORREF fg = dark ? RGB(0xFF, 0xFF, 0xFF) : RGB(0x1A, 0x1A, 0x1A);
    SetTextColor(dc, fg);
    SetBkMode(dc, TRANSPARENT);

    /* Clock: two right-aligned lines, centred on the bar. */
    const wchar_t *t1 = L"12:34", *t2 = L"02/12/2026";
    HFONT cf = MakeFont(Scale(12), FW_NORMAL, L"Segoe UI Variable Text");
    HGDIOBJ of = SelectObject(dc, cf);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    int lineH = tm.tmHeight, cw = max(TextWidth(dc, t1), TextWidth(dc, t2));
    int cr = right - Scale(12), cl = cr - cw;
    int cy = top + (BAR_H - 2 * lineH) / 2;
    RECT r1 = { cl, cy, cr, cy + lineH }, r2 = { cl, cy + lineH, cr, cy + 2 * lineH };
    DrawTextW(dc, t1, -1, &r1, DT_SINGLELINE | DT_RIGHT | DT_NOPREFIX);
    DrawTextW(dc, t2, -1, &r2, DT_SINGLELINE | DT_RIGHT | DT_NOPREFIX);
    SelectObject(dc, of);
    DeleteObject(cf);

    /* Glyphs from Segoe MDL2 Assets: ChevronUp, Network, Volume. */
    HFONT gf = MakeFont(Scale(16), FW_NORMAL, L"Segoe MDL2 Assets");
    of = SelectObject(dc, gf);
    const wchar_t *glyph[] = { L"\xE767", L"\xE701", L"\xE70E" };
    int x = cl - Scale(8), cell = Scale(24);
    for (int k = 0; k < 3; k++) {
        if (k == 2) x -= Scale(4);   /* the chevron sits apart */
        RECT r = { x - cell, top, x, top + BAR_H };
        DrawTextW(dc, glyph[k], 1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
        x -= cell;
    }
    SelectObject(dc, of);
    DeleteObject(gf);
    return x;
}

int wmain(int argc, wchar_t **argv)
{
    const Variant vars[] = {
        { L"Dot with labels (default)", IND_DOT,  TRUE  },
        { L"Icon with labels",          IND_ICON, TRUE  },
        { L"Lights only",               IND_DOT,  FALSE },
    };
    enum { NV = ARRAYSIZE(vars) };
    const COLORREF bars[] = { RGB(0x20, 0x20, 0x20), RGB(0xEE, 0xEE, 0xEE) };

    HDC dc  = CreateCompatibleDC(NULL);
    HDC cdc = CreateCompatibleDC(NULL);
    if (!dc || !cdc) { fwprintf(stderr, L"GDI setup failed\n"); return 1; }

    /* Each strip: some empty taskbar, the widest band, the gap band.c
     * leaves, then the notification area. */
    int bandW = 0;
    for (int v = 0; v < NV; v++) {
        Layout L;
        int w = Measure(&L, dc, &vars[v], vars[v].labels ? MODE_LABELS : MODE_ICONS);
        bandW = max(bandW, w);
    }
    const int trayW = 10000 - DrawTray(dc, 10000, 0, TRUE);
    /* One column: each variant's caption, then its dark and light strips. */
    const int M = 24, CAP = 44, SGAP = 8, ROWGAP = 24;
    const int STRIP_W = Scale(16) + bandW + Scale(8) + trayW;
    const int W = M * 2 + STRIP_W;
    const int H = M + NV * (CAP + 2 * BAR_H + SGAP) + (NV - 1) * ROWGAP + M;

    BITMAPINFO cbi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    DWORD *canvas;
    HBITMAP cbm = CreateDIBSection(dc, &cbi, DIB_RGB_COLORS, (void **)&canvas, NULL, 0);
    if (!cbm) { fwprintf(stderr, L"GDI setup failed\n"); return 1; }
    SelectObject(cdc, cbm);
    Fill(cdc, 0, 0, W, H, RGB(0xFF, 0xFF, 0xFF));
    SetBkMode(cdc, TRANSPARENT);
    HFONT capf = MakeFont(24, FW_SEMIBOLD, L"Segoe UI Variable Text");

    int drawn = 0;
    for (int v = 0; v < NV; v++) {
        int y = M + v * (CAP + 2 * BAR_H + SGAP + ROWGAP);
        SelectObject(cdc, capf);
        SetTextColor(cdc, RGB(0x1F, 0x23, 0x28));
        TextOutW(cdc, M, y + 4, vars[v].caption, (int)wcslen(vars[v].caption));
        for (int b = 0; b < 2; b++) {
            int sx = M, sy = y + CAP + b * (BAR_H + SGAP);
            BOOL dark = b == 0;
            Fill(cdc, sx, sy, sx + STRIP_W, sy + BAR_H, bars[b]);
            /* Windows 11's hairline along the taskbar's top edge. */
            Fill(cdc, sx, sy, sx + STRIP_W, sy + 2, dark ? RGB(0x33, 0x33, 0x33) : RGB(0xD8, 0xD8, 0xD8));
            int anchor = DrawTray(cdc, sx + STRIP_W, sy, dark);
            GdiFlush();
            Layout L;
            memset(&L, 0, sizeof L);
            int w = Measure(&L, dc, &vars[v], vars[v].labels ? MODE_LABELS : MODE_ICONS);
            int bx = anchor - Scale(8) - w;   /* band.c LayoutBand: gap, then the band */
            drawn += Paint(canvas, W, bx, sy, &vars[v], &L, bars[b], dark, dc);
        }
    }
    DeleteObject(capf);
    GdiFlush();
    if (drawn != NV * 2) { fwprintf(stderr, L"only %d of %d bands rendered\n", drawn, NV * 2); return 1; }
    for (size_t p = 0; p < (size_t)W * H; p++) canvas[p] |= 0xFF000000;

    const wchar_t *out = argc > 1 ? argv[1] : L"taskbar.bmp";
    FILE *f = _wfopen(out, L"wb");
    if (!f) { fwprintf(stderr, L"cannot write %ls\n", out); return 1; }
    BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(sizeof fh + sizeof(BITMAPINFOHEADER) + (size_t)W * H * 4),
                            0, 0, sizeof fh + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER ih = { sizeof ih, W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&ih, sizeof ih, 1, f);
    fwrite(canvas, 4, (size_t)W * H, f);
    fclose(f);
    wprintf(L"Rendered %d bands (%dx%d) to %ls\n", drawn, W, H, out);
    return 0;
}
