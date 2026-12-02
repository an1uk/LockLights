#include "icons.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

/* Icons are drawn at runtime so labels, colours, looks and DPI are free.
 *
 * GDI text rendering ignores the alpha channel, so a label is drawn in
 * white on black into a scratch bitmap and its brightness is used as text
 * coverage. Every output pixel is then built by hand from:
 *   - a signed distance to the cell's rounded rectangle (anti-aliased
 *     edge, outline ring, Glow's edge bloom),
 *   - the fill colour (flat, lit LED or unlit LED shading),
 *   - the text coverage blended on top.
 * An icon is one cell (a single indicator) or several (combined icon). */

enum { KIND_FLAT, KIND_LIT, KIND_GLOW, KIND_UNLIT, KIND_OUTLINE, KIND_STRUCK };

typedef struct { int l, t, r, b; } Box; /* r/b exclusive; empty if r <= l */
typedef struct { float r, g, b; } Rgb;  /* 0..255 */

/* ---- scratch canvas for measuring and drawing labels ------------------- */

typedef struct {
    HDC     dc;
    HBITMAP bmp;
    HGDIOBJ old;
    DWORD  *bits;
    int     w, h;      /* canvas size              */
    int     ox, oy;    /* label baseline origin    */
} Scratch;

static HBITMAP MakeDib(HDC dc, int w, int h, DWORD **bits)
{
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = w;
    bi.bmiHeader.biHeight      = -h; /* top-down */
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)bits, NULL, 0);
}

static BOOL Scratch_Open(Scratch *s, int size)
{
    memset(s, 0, sizeof *s);
    s->w = s->h = size * 3;
    s->ox = size / 2;
    s->oy = size * 2;
    s->dc = CreateCompatibleDC(NULL);
    if (!s->dc) return FALSE;
    s->bmp = MakeDib(s->dc, s->w, s->h, &s->bits);
    if (!s->bmp) { DeleteDC(s->dc); s->dc = NULL; return FALSE; }
    s->old = SelectObject(s->dc, s->bmp);
    SetBkMode(s->dc, TRANSPARENT);
    SetTextColor(s->dc, RGB(255, 255, 255));
    SetTextAlign(s->dc, TA_BASELINE | TA_LEFT);
    return TRUE;
}

static void Scratch_Close(Scratch *s)
{
    if (!s->dc) return;
    SelectObject(s->dc, s->old);
    DeleteObject(s->bmp);
    DeleteDC(s->dc);
    s->dc = NULL;
}

/* Clear the canvas, draw text at the baseline origin and return the box
 * of the pixels it actually touched. */
static Box DrawInk(Scratch *s, const wchar_t *text)
{
    Box b = { s->w, s->h, 0, 0 };
    memset(s->bits, 0, (size_t)s->w * s->h * 4);
    TextOutW(s->dc, s->ox, s->oy, text, (int)wcslen(text));
    GdiFlush();
    for (int py = 0; py < s->h; py++) {
        const DWORD *row = s->bits + (size_t)py * s->w;
        for (int px = 0; px < s->w; px++) {
            if (row[px] & 0xFF) {
                if (px < b.l) b.l = px;
                if (px >= b.r) b.r = px + 1;
                if (py < b.t) b.t = py;
                if (py >= b.b) b.b = py + 1;
            }
        }
    }
    return b;
}

/* Draw `label` at font height h; optionally also measure a capital "H"
 * (drawn first, so the label is what stays on the canvas). */
static Box DrawLabel(Scratch *s, const wchar_t *label, int h, Box *refH)
{
    HFONT f = CreateFontW(-h, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                          ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HGDIOBJ of = SelectObject(s->dc, f);
    if (refH) *refH = DrawInk(s, L"H");
    Box ink = DrawInk(s, label);
    SelectObject(s->dc, of);
    DeleteObject(f);
    return ink;
}

/* Largest font height whose ink fits innerW x innerH, or 0 for no label.
 * Height is judged on the label together with a capital "H", so a
 * lowercase "a" gets the same font size as "A" and still reads as
 * lowercase instead of being blown up to fill the icon. */
static int FitFont(Scratch *s, const wchar_t *label, int innerW, int innerH)
{
    if (!label || !label[0]) return 0;
    int h;
    for (h = innerH * 3 / 2 + 2; h > 5; h--) {
        Box ref, ink = DrawLabel(s, label, h, &ref);
        int top = min(ref.t, ink.t), bot = max(ref.b, ink.b);
        if (ink.r - ink.l <= innerW && bot - top <= innerH)
            break;
    }
    return h;
}

/* Label area of a cell: everything but a small padding. */
static void InnerArea(int cw, int ch, int *iw, int *ih)
{
    int m = min(cw, ch), pad = m >= 24 ? m / 10 : 1;
    *iw = cw - 2 * pad;
    *ih = ch - 2 * pad;
}

/* ---- colour helpers ---------------------------------------------------- */

static float Clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

/* Signed distance from (px, py) to a rounded rectangle centred on
 * (cx, cy) with half-sizes hw, hh and corner radius r: negative inside. */
static float RoundedRectDist(float px, float py, float cx, float cy,
                             float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - (hw - r);
    float qy = fabsf(py - cy) - (hh - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float inside = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (inside < 0 ? inside : 0) - r;
}

static Rgb ToRgb(COLORREF c) { Rgb v = { GetRValue(c), GetGValue(c), GetBValue(c) }; return v; }

static Rgb MixRgb(Rgb a, Rgb b, float t)
{
    Rgb v = { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
    return v;
}

/* Scale brightness while keeping the hue saturated (unlike mixing with
 * white, which turns colours pastel). */
static Rgb Brighten(Rgb a, float f)
{
    Rgb v = { a.r * f, a.g * f, a.b * f };
    if (v.r > 255) v.r = 255;
    if (v.g > 255) v.g = 255;
    if (v.b > 255) v.b = 255;
    return v;
}

static const Rgb WHITE = { 255, 255, 255 };
static const Rgb BLACK = { 0, 0, 0 };

/* Composite (c, a) over (under, ua); returns the combined alpha. */
static float Over(Rgb *c, float a, Rgb under, float ua)
{
    float outA = a + ua * (1 - a);
    if (outA > 0) *c = MixRgb(under, *c, a / outA);
    return outA;
}

/* ---- painting one cell ------------------------------------------------- */

typedef struct {
    const wchar_t *label;
    COLORREF       bg, fg;
    int            kind;
} CellLook;

/* Paint a cw x ch cell at (x0, y0) of a 32-bpp top-down buffer. */
static void PaintCell(DWORD *dst, int stride, int x0, int y0, int cw, int ch,
                      Scratch *s, int fontH, const CellLook *lk,
                      BOOL dark, BOOL hc)
{
    const int   kind   = lk->kind;
    const int   m      = min(cw, ch);
    const float hw     = cw / 2.0f, hh = ch / 2.0f;
    const float radius = m / 4.0f;
    const float ringW  = m >= 32 ? 2.0f : (m >= 24 ? 1.5f : 1.0f);
    const float bloomW = m >= 24 ? m / 7.0f : (m >= 12 ? 2.0f : 1.0f);

    /* Label: draw at the shared font height and centre it. Horizontally
     * it is optically centred: shifted towards the ink's weighted centre,
     * where the eye puts the middle (otherwise a "1", with its flag to
     * the left and heavy stem to the right, looks a pixel right). The
     * shift is rounded once to whole pixels so strokes stay crisp. */
    BOOL haveText = lk->label && lk->label[0] && fontH > 0;
    Box ink = { 0, 0, 0, 0 };
    int dx = 0, dy = 0;
    if (haveText) {
        ink = DrawLabel(s, lk->label, fontH, NULL);
        if (ink.r <= ink.l) haveText = FALSE; /* nothing visible, e.g. spaces */
    }
    if (haveText) {
        dy = (ch - (ink.b - ink.t)) / 2 - ink.t;
        double mass = 0, moment = 0;
        for (int y = ink.t; y < ink.b; y++)
            for (int x = ink.l; x < ink.r; x++) {
                unsigned t = s->bits[(size_t)y * s->w + x] & 0xFF;
                mass   += t;
                moment += t * (x + 0.5);
            }
        double boxCentre = (ink.l + ink.r) / 2.0;
        double centre    = mass > 0 ? boxCentre + 0.75 * (moment / mass - boxCentre)
                                    : boxCentre;
        /* Exact ties go left, as plain centring did. */
        dx = (int)floor(cw / 2.0 - centre + 0.5 - 1e-3);
    }

    const Rgb bg = ToRgb(lk->bg), fg = ToRgb(lk->fg);

    /* Palette per look. */
    Rgb fill = bg, text = fg, core = bg, rim = bg, halo = bg;
    switch (kind) {
    case KIND_LIT:
    case KIND_GLOW:
        core = MixRgb(Brighten(bg, 1.30f), WHITE, 0.08f);
        /* Glow keeps a bright rim so the edge reads as light, not as a
         * dark outline. */
        rim  = kind == KIND_GLOW ? Brighten(bg, 1.10f) : MixRgb(bg, BLACK, 0.25f);
        halo = MixRgb(Brighten(bg, 1.45f), WHITE, 0.15f);
        break;
    case KIND_UNLIT:
        /* A dark lens on a dark taskbar, a pale one on a light taskbar,
         * with a low-contrast label so it recedes. */
        fill = dark ? MixRgb(bg, BLACK, 0.40f) : MixRgb(bg, WHITE, 0.45f);
        text = dark ? MixRgb(fill, WHITE, 0.38f) : MixRgb(fill, BLACK, 0.38f);
        break;
    case KIND_OUTLINE:
        /* Ring and label in a grey that contrasts with the taskbar, or the
         * exact system colour in high-contrast mode. */
        fill = hc ? bg : dark ? MixRgb(bg, WHITE, 0.40f) : MixRgb(bg, BLACK, 0.10f);
        text = fill;
        break;
    }

    /* Struck: a slash from corner to corner, like a muted-microphone icon,
     * with a thin gap in the background colour either side so it stays
     * distinct from the label. (A horizontal strike merges into letters
     * at tray sizes: it turns "1" into a cross.) */
    float sHalf = 0, sGap = 0, sLen = 1;
    if (kind == KIND_STRUCK) {
        sHalf = max(0.7f, m / 18.0f);
        sGap  = max(0.8f, m / 20.0f);
        sLen  = sqrtf((float)cw * cw + (float)ch * ch);
    }

    for (int y = 0; y < ch; y++) {
        for (int x = 0; x < cw; x++) {
            const float fx = x + 0.5f, fy = y + 0.5f;
            const float d  = RoundedRectDist(fx, fy, hw, hh, hw, hh, radius);
            const float v  = fy / ch; /* 0 top .. 1 bottom */

            float a = Clamp01(0.5f - d);  /* rectangle, 1 px anti-aliased edge */
            Rgb   c = fill;

            if (kind == KIND_LIT || kind == KIND_GLOW) {
                float nx = (fx - hw) / hw, ny = (fy - hh) / hh;
                float t  = Clamp01(sqrtf(nx * nx + ny * ny) / 1.25f);
                c = MixRgb(core, rim, t * t);
                if (v < 0.35f) c = MixRgb(c, WHITE, 0.15f * (1 - v / 0.35f));
                if (kind == KIND_GLOW && d < 0 && d > -bloomW) {
                    /* Bloom: light gathers along the inside of the edge. */
                    float b = 1 + d / bloomW;
                    c = MixRgb(c, halo, 0.70f * b * b);
                }
            } else if (kind == KIND_UNLIT) {
                /* Recessed: darker towards the top edge. */
                c = MixRgb(c, BLACK, (dark ? 0.30f : 0.12f) * Clamp01(1 - v * 1.6f));
                /* Small glassy reflection, upper left. */
                float rx = fx - hw * 0.58f, ry = fy - hh * 0.55f;
                float rr = min(hw, hh) * 0.32f;
                float g  = 1 - sqrtf(rx * rx + ry * ry) / rr;
                if (g > 0) c = MixRgb(c, WHITE, (dark ? 0.22f : 0.45f) * g * g);
            } else if (kind == KIND_OUTLINE) {
                /* Ring only: the shape minus the shape inset by ringW. */
                a = a - Clamp01(0.5f - (d + ringW));
            }

            /* Label. */
            if (haveText) {
                int sx = x - dx, sy = y - dy;
                if (sx >= 0 && sx < s->w && sy >= 0 && sy < s->h) {
                    float t = (s->bits[(size_t)sy * s->w + sx] & 0xFF) / 255.0f;
                    if (kind == KIND_OUTLINE)
                        a = Over(&c, t, c, a); /* label is opaque ink on clear */
                    else
                        c = MixRgb(c, text, t);
                }
            }

            if (kind == KIND_STRUCK) {   /* bottom-left to top-right */
                float dist = fabsf(fx * ch + fy * cw - (float)cw * ch) / sLen;
                float gap  = Clamp01(sHalf + sGap + 0.5f - dist);
                float line = Clamp01(sHalf + 0.5f - dist);
                c = MixRgb(MixRgb(c, fill, gap), text, line);
            }

            /* Glow spills softly into the rounded corners, the only space
             * outside a full-size rectangle. */
            if (kind == KIND_GLOW && d > 0) {
                float g  = 1 - d / bloomW;
                float ga = g > 0 ? (dark ? 0.85f : 0.55f) * g * g : 0;
                a = Over(&c, a, halo, ga);
            }

            unsigned A = (unsigned)(Clamp01(a) * 255 + 0.5f);
            /* Icons take straight (non-premultiplied) alpha. */
            dst[(size_t)(y0 + y) * stride + x0 + x] = (A << 24) |
                ((DWORD)(c.r + 0.5f) << 16) | ((DWORD)(c.g + 0.5f) << 8) | (DWORD)(c.b + 0.5f);
        }
    }
}

/* Turn a 32-bpp DIB section into an icon (consumes the bitmap). */
static HICON IconFromDib(HBITMAP color, int size)
{
    HICON icon = NULL;
    /* Monochrome AND mask: all zero (the alpha channel does the work). */
    int stride = ((size + 15) / 16) * 2;
    void *zeros = calloc((size_t)stride, (size_t)size);
    HBITMAP mask = zeros ? CreateBitmap(size, size, 1, 1, zeros) : NULL;
    free(zeros);
    if (mask) {
        ICONINFO ii = { TRUE, 0, 0, mask, color };
        icon = CreateIconIndirect(&ii);
        DeleteObject(mask);
    }
    DeleteObject(color);
    return icon;
}

static int OnKind(const IconLook *lk)
{
    if (lk->highContrast) return KIND_FLAT;
    return lk->onStyle == STYLE_LIT ? KIND_LIT
         : lk->onStyle == STYLE_GLOW ? KIND_GLOW : KIND_FLAT;
}

static int OffKind(const IconLook *lk)
{
    if (lk->highContrast) return KIND_OUTLINE;
    return lk->offStyle == OFF_UNLIT ? KIND_UNLIT
         : lk->offStyle == OFF_OUTLINE ? KIND_OUTLINE
         : lk->offStyle == OFF_STRUCK ? KIND_STRUCK : KIND_FLAT;
}

/* Smallest positive of a and b (0 if neither). */
static int MinFont(int a, int b)
{
    if (a > 0 && b > 0) return min(a, b);
    return a > 0 ? a : b;
}

/* ---- public API -------------------------------------------------------- */

void Icon_CreatePair(const IconLook *lk, const wchar_t *onLabel,
                     const wchar_t *offLabel, int size, HICON *on, HICON *off)
{
    *on = *off = NULL;
    if (size < 8) size = 8;
    Scratch s;
    if (!Scratch_Open(&s, size)) return;

    int iw, ih;
    InnerArea(size, size, &iw, &ih);
    int fontH = MinFont(FitFont(&s, onLabel, iw, ih), FitFont(&s, offLabel, iw, ih));

    CellLook cells[2] = {
        { onLabel,  lk->onColor,  lk->textColor, OnKind(lk)  },
        { offLabel, lk->offColor, lk->textColor, OffKind(lk) },
    };
    HICON *out[2] = { on, off };
    for (int k = 0; k < 2; k++) {
        DWORD *px = NULL;
        HBITMAP bmp = MakeDib(s.dc, size, size, &px);
        if (!bmp) continue;
        PaintCell(px, size, 0, 0, size, size, &s, fontH, &cells[k],
                  lk->darkTaskbar, lk->highContrast);
        *out[k] = IconFromDib(bmp, size);
    }
    Scratch_Close(&s);
}

void Icon_CombinedGrid(int n, int *cols, int *rows)
{
    if (n <= 2) { *cols = n > 0 ? n : 1; *rows = 1; return; }
    *cols = 2;
    while (*cols * *cols < n) (*cols)++;
    *rows = (n + *cols - 1) / *cols;
}

HICON Icon_CreateCombined(const IconLook *lk, int n,
                          const wchar_t *const *onLabels,
                          const wchar_t *const *offLabels,
                          const COLORREF *onColors,
                          const BOOL *states, int size)
{
    if (n <= 0) return NULL;
    if (size < 8) size = 8;
    Scratch s;
    if (!Scratch_Open(&s, size)) return NULL;

    int cols, rows;
    Icon_CombinedGrid(n, &cols, &rows);
    const int gap = size >= 24 ? 2 : 1;
    const int cw  = (size - (cols - 1) * gap) / cols;
    const int ch  = (size - (rows - 1) * gap) / rows;
    const int ox  = (size - (cols * cw + (cols - 1) * gap)) / 2;
    const int oy  = (size - (rows * ch + (rows - 1) * gap)) / 2;

    /* One font for every cell and state, so nothing jumps on toggle. */
    int iw, ih, fontH = 0;
    InnerArea(cw, ch, &iw, &ih);
    for (int k = 0; k < n; k++) {
        fontH = MinFont(fontH, FitFont(&s, onLabels[k], iw, ih));
        fontH = MinFont(fontH, FitFont(&s, offLabels[k], iw, ih));
    }

    DWORD *px = NULL;
    HBITMAP bmp = MakeDib(s.dc, size, size, &px);
    HICON icon = NULL;
    if (bmp) {
        memset(px, 0, (size_t)size * size * 4); /* transparent gaps */
        for (int k = 0; k < n; k++) {
            CellLook c = states[k]
                ? (CellLook){ onLabels[k], onColors ? onColors[k] : lk->onColor,
                              lk->textColor, OnKind(lk) }
                : (CellLook){ offLabels[k], lk->offColor, lk->textColor, OffKind(lk) };
            int x0 = ox + (k % cols) * (cw + gap);
            int y0 = oy + (k / cols) * (ch + gap);
            PaintCell(px, size, x0, y0, cw, ch, &s, fontH, &c,
                      lk->darkTaskbar, lk->highContrast);
        }
        icon = IconFromDib(bmp, size);
    }
    Scratch_Close(&s);
    return icon;
}

void Icon_PaintIndicator(DWORD *dst, int stride, int x, int y, int size,
                         const IconLook *lk, const wchar_t *onLabel,
                         const wchar_t *offLabel, BOOL on)
{
    if (size < 8) return;
    Scratch s;
    if (!Scratch_Open(&s, size)) return;
    int iw, ih;
    InnerArea(size, size, &iw, &ih);
    /* Same font for on and off, as in the tray, so the letter never jumps. */
    int fontH = MinFont(FitFont(&s, onLabel, iw, ih), FitFont(&s, offLabel, iw, ih));
    CellLook cell = on ? (CellLook){ onLabel,  lk->onColor,  lk->textColor, OnKind(lk)  }
                       : (CellLook){ offLabel, lk->offColor, lk->textColor, OffKind(lk) };
    PaintCell(dst, stride, x, y, size, size, &s, fontH, &cell, lk->darkTaskbar, lk->highContrast);
    Scratch_Close(&s);
}

/* ---- round indicator lights ---------------------------------------------- */

void Icon_PaintDot(DWORD *dst, int stride, int x0, int y0, int size,
                   COLORREF color, BOOL lit)
{
    if (size < 2) return;
    const float c = size / 2.0f, r = size / 2.0f - 0.5f;
    const float ringW = size >= 24 ? size / 9.0f : (size >= 10 ? 1.5f : 1.0f);
    const DWORD rgb = ((DWORD)GetRValue(color) << 16) | ((DWORD)GetGValue(color) << 8) | GetBValue(color);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float dx = x + 0.5f - c, dy = y + 0.5f - c;
            float d  = sqrtf(dx * dx + dy * dy) - r;   /* negative inside */
            float a  = Clamp01(0.5f - d);
            if (!lit) {
                /* Ring plus a faint fill: an unlit lamp, not a hole. */
                float ring = a - Clamp01(0.5f - (d + ringW));
                a = ring + (a - ring) * 0.22f;
            }
            unsigned A = (unsigned)(Clamp01(a) * 255 + 0.5f);
            dst[(size_t)(y0 + y) * stride + x0 + x] = (A << 24) | rgb;
        }
}

HICON Icon_CreateDot(int size, COLORREF color, BOOL lit)
{
    if (size < 2) return NULL;
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) return NULL;
    DWORD *bits = NULL;
    HBITMAP bmp = MakeDib(dc, size, size, &bits);
    DeleteDC(dc);
    if (!bmp) return NULL;
    Icon_PaintDot(bits, size, 0, 0, size, color, lit);
    GdiFlush();
    return IconFromDib(bmp, size);
}

/* WCAG relative luminance of an sRGB colour. */
static float Luminance(Rgb c)
{
    float v[3] = { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f };
    for (int k = 0; k < 3; k++)
        v[k] = v[k] <= 0.03928f ? v[k] / 12.92f : powf((v[k] + 0.055f) / 1.055f, 2.4f);
    return 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2];
}

static float Contrast(Rgb a, Rgb b)
{
    float la = Luminance(a), lb = Luminance(b);
    return la > lb ? (la + 0.05f) / (lb + 0.05f) : (lb + 0.05f) / (la + 0.05f);
}

static COLORREF ToColor(Rgb c)
{
    return RGB((BYTE)(c.r + 0.5f), (BYTE)(c.g + 0.5f), (BYTE)(c.b + 0.5f));
}

COLORREF Icon_LegibleColor(COLORREF fg, COLORREF bg, float ratio)
{
    Rgb f = ToRgb(fg), b = ToRgb(bg);
    if (Contrast(f, b) >= ratio) return fg;
    BOOL darkBg = Luminance(b) < 0.18f;
    /* Scale the channels first (keeps the hue exactly), then, on a dark
     * background once a channel saturates, mix towards white. */
    for (int step = 1; step <= 40; step++) {
        float t = step / 40.0f;
        Rgb v = darkBg ? MixRgb(Brighten(f, 1 + 2 * t), WHITE, t * t) : Brighten(f, 1 - t);
        if (Contrast(v, b) >= ratio) return ToColor(v);
    }
    return darkBg ? RGB(255, 255, 255) : RGB(0, 0, 0);
}

COLORREF Icon_DimColor(COLORREF bg)
{
    Rgb b = ToRgb(bg);
    return Luminance(b) < 0.18f ? ToColor(MixRgb(b, WHITE, 0.42f)) : ToColor(MixRgb(b, BLACK, 0.48f));
}
