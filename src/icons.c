#include "icons.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

/* Icons are drawn at runtime so labels, colours, looks and DPI are free.
 *
 * GDI text rendering ignores the alpha channel, so the label is drawn in
 * white on black into a scratch bitmap and its brightness is used as text
 * coverage. Every output pixel is then built by hand from:
 *   - a signed distance to the rounded square (anti-aliased edge, outline
 *     ring, halo or shadow),
 *   - the fill colour (flat, lit LED or unlit LED shading),
 *   - the text coverage blended on top. */

enum { KIND_FLAT, KIND_LIT, KIND_GLOW, KIND_UNLIT, KIND_OUTLINE };

typedef struct { int l, t, r, b; } Box; /* r/b exclusive; empty if r <= l */
typedef struct { float r, g, b; } Rgb;  /* 0..255 */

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

/* Clear the scratch bitmap, draw text with its baseline at (x, y) and
 * return the bounding box of the pixels it actually touched. */
static Box DrawInk(HDC dc, DWORD *bits, int w, int h,
                   const wchar_t *text, int x, int y)
{
    Box b = { w, h, 0, 0 };
    memset(bits, 0, (size_t)w * h * 4);
    TextOutW(dc, x, y, text, (int)wcslen(text));
    GdiFlush();
    for (int py = 0; py < h; py++) {
        const DWORD *row = bits + (size_t)py * w;
        for (int px = 0; px < w; px++) {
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

static float Clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

/* Signed distance from (px, py) to a rounded square centred on (c, c)
 * with half-size `half` and corner radius `r`: negative inside. */
static float RoundedSquareDist(float px, float py, float c, float half, float r)
{
    float qx = fabsf(px - c) - (half - r);
    float qy = fabsf(py - c) - (half - r);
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

/* fontH: in, 0 to fit the label or a height to use as is; out, the
 * height used. */
static HICON Render(const wchar_t *label, COLORREF bgColor, COLORREF fgColor,
                    int size, int kind, BOOL dark, int *fontH)
{
    if (size < 8) size = 8;

    /* Glow reserves a margin around the square for the halo or shadow. */
    const int   margin = kind == KIND_GLOW ? (size >= 24 ? size / 8 : 2) : 0;
    const int   box    = size - 2 * margin;        /* square's side      */
    const float half   = box / 2.0f;
    const float centre = size / 2.0f;
    const float radius = box / 4.0f;
    const float ringW  = size >= 32 ? 2.0f : (size >= 24 ? 1.5f : 1.0f);

    int pad = box >= 24 ? box / 10 : 1;
    if (kind == KIND_OUTLINE) pad += (int)ceilf(ringW);
    const int inner = box - 2 * pad;               /* room for the label */
    const int sw    = size * 3, sh = size * 3;     /* scratch canvas     */
    const int ox    = size / 2, oy = size * 2;     /* baseline origin    */

    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) return NULL;

    DWORD *scratch = NULL;
    HBITMAP sbmp = MakeDib(dc, sw, sh, &scratch);
    if (!sbmp) { DeleteDC(dc); return NULL; }
    HGDIOBJ oldBmp = SelectObject(dc, sbmp);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    SetTextAlign(dc, TA_BASELINE | TA_LEFT);

    /* Find the largest font whose ink fits inside the padded square, or
     * use the caller's height (*fontH > 0) so a pair of icons can share
     * one label size. Height is judged on the label together with a
     * capital "H", so a lowercase "a" gets the same font size as "A" and
     * still reads as lowercase instead of being blown up to fill the icon. */
    Box ink = { 0, 0, 0, 0 };
    BOOL haveText = label && label[0];
    const int fixedH = *fontH;
    if (haveText) {
        for (int h = fixedH > 0 ? fixedH : box * 3 / 2; h >= 5; h--) {
            *fontH = h;
            HFONT f = CreateFontW(-h, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_TT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                  DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            HGDIOBJ of = SelectObject(dc, f);
            Box ref = DrawInk(dc, scratch, sw, sh, L"H", ox, oy);
            ink = DrawInk(dc, scratch, sw, sh, label, ox, oy); /* stays in scratch */
            SelectObject(dc, of);
            DeleteObject(f);

            int top = min(ref.t, ink.t), bot = max(ref.b, ink.b);
            if (fixedH > 0 || (ink.r - ink.l <= inner && bot - top <= inner))
                break;
        }
        if (ink.r <= ink.l) haveText = FALSE; /* nothing visible, e.g. spaces */
    }

    /* Offset that centres the label's ink in the icon. Horizontally it is
     * optically centred: shifted towards the ink's weighted centre, where
     * the eye puts the middle. Without this a "1" (flag sticking out left,
     * heavy stem on the right) looks a pixel right of centre and a "K"
     * looks left. Symmetric glyphs are unaffected. The shift is rounded
     * to whole pixels so strokes stay crisp. */
    int dx = 0, dy = 0;
    if (haveText) {
        dy = (size - (ink.b - ink.t)) / 2 - ink.t;

        double mass = 0, moment = 0;
        for (int y = ink.t; y < ink.b; y++)
            for (int x = ink.l; x < ink.r; x++) {
                unsigned t = scratch[(size_t)y * sw + x] & 0xFF;
                mass   += t;
                moment += t * (x + 0.5);
            }
        double boxCentre = (ink.l + ink.r) / 2.0;
        double centre    = mass > 0 ? boxCentre + 0.75 * (moment / mass - boxCentre)
                                    : boxCentre;
        /* One rounding step; exact ties go left, as plain centring did. */
        dx = (int)floor(size / 2.0 - centre + 0.5 - 1e-3);
    }

    const Rgb bg = ToRgb(bgColor), fg = ToRgb(fgColor);

    /* Palette per look. */
    Rgb fill = bg, text = fg, core = bg, rim = bg, halo = bg;
    switch (kind) {
    case KIND_LIT:
    case KIND_GLOW:
        core = MixRgb(Brighten(bg, 1.30f), WHITE, 0.08f);
        /* With a halo the rim stays bright so the square melts into the
         * glow; a dark rim there would read as an outline instead. */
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
        /* Ring and label in a grey that contrasts with the taskbar. */
        fill = dark ? MixRgb(bg, WHITE, 0.40f) : MixRgb(bg, BLACK, 0.10f);
        text = fill;
        break;
    }

    /* Glow on a light taskbar: a soft drop shadow instead of a halo,
     * because a light halo is invisible against a light background. */
    const BOOL  shadow  = kind == KIND_GLOW && !dark;
    const float shadowY = shadow ? margin * 0.5f : 0;

    DWORD *px = NULL;
    HBITMAP color = MakeDib(dc, size, size, &px);
    HICON icon = NULL;
    if (color) {
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                const float fx = x + 0.5f, fy = y + 0.5f;
                const float d  = RoundedSquareDist(fx, fy, centre, half, radius);
                const float v  = (fy - (centre - half)) / (float)box; /* 0 top .. 1 bottom */

                float a = Clamp01(0.5f - d);  /* square, 1 px anti-aliased edge */
                Rgb   c = fill;

                if (kind == KIND_LIT || kind == KIND_GLOW) {
                    float nx = (fx - centre) / half, ny = (fy - centre) / half;
                    float t  = Clamp01(sqrtf(nx * nx + ny * ny) / 1.25f);
                    c = MixRgb(core, rim, t * t);
                    if (v < 0.35f) c = MixRgb(c, WHITE, 0.15f * (1 - v / 0.35f));
                } else if (kind == KIND_UNLIT) {
                    /* Recessed: darker towards the top edge. */
                    c = MixRgb(c, BLACK, (dark ? 0.30f : 0.12f) * Clamp01(1 - v * 1.6f));
                    /* Small glassy reflection, upper left. */
                    float rx = fx - (centre - half * 0.42f), ry = fy - (centre - half * 0.45f);
                    float rr = half * 0.32f;
                    float s  = 1 - sqrtf(rx * rx + ry * ry) / rr;
                    if (s > 0) c = MixRgb(c, WHITE, (dark ? 0.22f : 0.45f) * s * s);
                } else if (kind == KIND_OUTLINE) {
                    /* Ring only: the shape minus the shape inset by ringW. */
                    a = a - Clamp01(0.5f - (d + ringW));
                }

                /* Label. */
                if (haveText) {
                    int sx = x - dx, sy = y - dy;
                    if (sx >= 0 && sx < sw && sy >= 0 && sy < sh) {
                        float t = (scratch[(size_t)sy * sw + sx] & 0xFF) / 255.0f;
                        if (kind == KIND_OUTLINE) {
                            a = Over(&c, t, c, a); /* label is opaque ink on clear */
                        } else {
                            c = MixRgb(c, text, t);
                        }
                    }
                }

                /* Halo or shadow underneath the square. */
                if (kind == KIND_GLOW) {
                    float dd = shadow
                        ? RoundedSquareDist(fx, fy - shadowY, centre, half, radius)
                        : d;
                    /* Inside the (shifted) shape the falloff is at full
                     * strength; it is hidden by the square except where
                     * an offset shadow peeks out below it. */
                    float g  = 1 - (dd > 0 ? dd : 0) / (margin + 0.5f);
                    float ga = g > 0 ? (shadow ? 0.30f : 0.9f) * g * g : 0;
                    a = Over(&c, a, shadow ? BLACK : halo, ga);
                }

                unsigned A = (unsigned)(Clamp01(a) * 255 + 0.5f);
                /* Icons take straight (non-premultiplied) alpha. */
                px[(size_t)y * size + x] = (A << 24) |
                    ((DWORD)(c.r + 0.5f) << 16) | ((DWORD)(c.g + 0.5f) << 8) | (DWORD)(c.b + 0.5f);
            }
        }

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
    }

    SelectObject(dc, oldBmp);
    DeleteObject(sbmp);
    DeleteDC(dc);
    return icon;
}

void Icon_CreatePair(const IconPairSpec *p, int size, HICON *on, HICON *off)
{
    int onKind  = p->onStyle == STYLE_LIT ? KIND_LIT
                : p->onStyle == STYLE_GLOW ? KIND_GLOW : KIND_FLAT;
    int offKind = p->offStyle == OFF_UNLIT ? KIND_UNLIT
                : p->offStyle == OFF_OUTLINE ? KIND_OUTLINE : KIND_FLAT;

    int onH = 0, offH = 0;
    *on  = Render(p->onLabel,  p->onColor,  p->textColor, size, onKind,  p->darkTaskbar, &onH);
    *off = Render(p->offLabel, p->offColor, p->textColor, size, offKind, p->darkTaskbar, &offH);

    /* Same label size: redraw whichever got the bigger font at the
     * smaller one, so the letter does not jump when the lock toggles. */
    if (p->matchSize && onH > 0 && offH > 0 && onH != offH) {
        if (onH > offH) {
            if (*on) DestroyIcon(*on);
            *on = Render(p->onLabel, p->onColor, p->textColor, size, onKind, p->darkTaskbar, &offH);
        } else {
            if (*off) DestroyIcon(*off);
            *off = Render(p->offLabel, p->offColor, p->textColor, size, offKind, p->darkTaskbar, &onH);
        }
    }
}
