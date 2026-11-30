#include "icons.h"
#include <string.h>
#include <stdlib.h>

/* Icons are drawn at runtime so labels, colours and DPI are all free.
 *
 * GDI text rendering ignores the alpha channel, so we draw the label in
 * white on black into a scratch bitmap and use the brightness as text
 * coverage. The final pixel is a blend of background and text colour,
 * with alpha taken from an anti-aliased rounded-square shape. */

typedef struct { int l, t, r, b; } Box; /* r/b exclusive; empty if r <= l */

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

/* Coverage (0..16) of pixel (x, y) by a size x size square with corner
 * radius r, using 4x4 supersampling. */
static int ShapeCoverage(int x, int y, int size, float r)
{
    int hits = 0;
    for (int sy = 0; sy < 4; sy++) {
        for (int sx = 0; sx < 4; sx++) {
            float px = x + (sx + 0.5f) / 4.0f;
            float py = y + (sy + 0.5f) / 4.0f;
            float qx = px < r ? r - px : (px > size - r ? px - (size - r) : 0.0f);
            float qy = py < r ? r - py : (py > size - r ? py - (size - r) : 0.0f);
            if (qx * qx + qy * qy <= r * r)
                hits++;
        }
    }
    return hits;
}

static BYTE Mix(BYTE a, BYTE b, unsigned t /* 0..255 */)
{
    return (BYTE)((a * (255 - t) + b * t + 127) / 255);
}

HICON Icon_Create(const wchar_t *label, COLORREF bg, COLORREF fg, int size)
{
    if (size < 8) size = 8;
    const int pad   = size >= 24 ? size / 10 : 1;
    const int inner = size - 2 * pad;
    const int sw    = size * 3, sh = size * 3; /* scratch canvas */
    const int ox    = size / 2, oy = size * 2; /* baseline origin */

    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) return NULL;

    DWORD *scratch = NULL;
    HBITMAP sbmp = MakeDib(dc, sw, sh, &scratch);
    if (!sbmp) { DeleteDC(dc); return NULL; }
    HGDIOBJ oldBmp = SelectObject(dc, sbmp);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    SetTextAlign(dc, TA_BASELINE | TA_LEFT);

    /* Find the largest font whose ink fits inside the padded square.
     * Height is judged on the label together with a capital "H", so a
     * lowercase "a" gets the same font size as "A" and still reads as
     * lowercase instead of being blown up to fill the icon. */
    Box ink = { 0, 0, 0, 0 };
    BOOL haveText = label && label[0];
    if (haveText) {
        for (int h = size * 3 / 2; h >= 5; h--) {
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
            if (ink.r - ink.l <= inner && bot - top <= inner)
                break;
        }
        if (ink.r <= ink.l) haveText = FALSE; /* nothing visible, e.g. spaces */
    }

    /* Offset that centres the label's ink in the icon. */
    int dx = 0, dy = 0;
    if (haveText) {
        dx = (size - (ink.r - ink.l)) / 2 - ink.l;
        dy = (size - (ink.b - ink.t)) / 2 - ink.t;
    }

    DWORD *px = NULL;
    HBITMAP color = MakeDib(dc, size, size, &px);
    HICON icon = NULL;
    if (color) {
        const float radius = size / 4.0f;
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                unsigned t = 0;
                if (haveText) {
                    int sx = x - dx, sy = y - dy;
                    if (sx >= 0 && sx < sw && sy >= 0 && sy < sh)
                        t = scratch[(size_t)sy * sw + sx] & 0xFF;
                }
                unsigned a = (unsigned)ShapeCoverage(x, y, size, radius) * 255 / 16;
                BYTE r = Mix(GetRValue(bg), GetRValue(fg), t);
                BYTE g = Mix(GetGValue(bg), GetGValue(fg), t);
                BYTE b = Mix(GetBValue(bg), GetBValue(fg), t);
                /* Icons take straight (non-premultiplied) alpha. */
                px[(size_t)y * size + x] = (a << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | b;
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
