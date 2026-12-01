/* render-preview: draws every icon look, magnified, on dark and light
 * taskbars into a BMP. Used for the README image and as a renderer smoke
 * test in CI. Build and run with tools/render-preview.ps1. */
#include <windows.h>
#include <stdio.h>
#include "icons.h"

#define CELL 150
#define LEFT 150
#define TOP  70
#define COLS 7   /* 3 on looks + OFF_COUNT off looks */

static const COLORREF ON  = RGB(0x2E, 0xA0, 0x43);
static const COLORREF OFF = RGB(0x6E, 0x76, 0x81);
static const COLORREF TXT = RGB(0xFF, 0xFF, 0xFF);

/* Draw an icon on a taskbar-coloured square and copy it magnified. */
static int Blit(DWORD *canvas, int W, HICON ic, int s, COLORREF bg,
                int x0, int y0, int zoom, HDC dc)
{
    if (!ic) return 0;
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), s, -s, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    DWORD *px;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    if (!bm) return 0;
    HGDIOBJ old = SelectObject(dc, bm);
    HBRUSH br = CreateSolidBrush(bg);
    RECT r = { 0, 0, s, s };
    FillRect(dc, &r, br);
    DeleteObject(br);
    DrawIconEx(dc, 0, 0, ic, s, s, 0, NULL, DI_NORMAL);
    GdiFlush();
    for (int y = 0; y < s * zoom; y++)
        for (int x = 0; x < s * zoom; x++)
            canvas[(size_t)(y0 + y) * W + x0 + x] = px[(y / zoom) * s + x / zoom] & 0xFFFFFF;
    SelectObject(dc, old);
    DeleteObject(bm);
    return 1;
}

int wmain(int argc, wchar_t **argv)
{
    const wchar_t *cols[] = { L"On: Flat", L"On: Lit", L"On: Glow",
                              L"Off: Flat", L"Off: Unlit", L"Off: Outline", L"Off: Struck" };
    const COLORREF bars[]  = { RGB(0x20, 0x20, 0x20), RGB(0xEE, 0xEE, 0xEE) };
    const wchar_t *names[] = { L"Dark taskbar", L"Light taskbar" };
    /* One icon size (32 px, as at 200% scaling), magnified 3x. */
    enum { SIZES = 1 };
    const int sizes[SIZES] = { 32 }, zooms[SIZES] = { 3 };
    const int rowH = 32 * 3 + 40;
    const int W = LEFT + COLS * CELL + 20, H = TOP + 2 * SIZES * rowH + 20;

    HDC dc  = CreateCompatibleDC(NULL);
    HDC cdc = CreateCompatibleDC(NULL);
    BITMAPINFO cbi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    DWORD *canvas;
    HBITMAP cbm = CreateDIBSection(dc, &cbi, DIB_RGB_COLORS, (void **)&canvas, NULL, 0);
    if (!dc || !cdc || !cbm) { fwprintf(stderr, L"GDI setup failed\n"); return 1; }
    SelectObject(cdc, cbm);
    RECT all = { 0, 0, W, H };
    FillRect(cdc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    HFONT font = CreateFontW(-18, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                             CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SelectObject(cdc, font);
    SetBkMode(cdc, TRANSPARENT);
    for (int c = 0; c < COLS; c++) TextOutW(cdc, LEFT + c * CELL, 30, cols[c], (int)wcslen(cols[c]));

    int drawn = 0;
    for (int b = 0; b < 2; b++) {
        for (int si = 0; si < SIZES; si++) {
            int y0 = TOP + (b * SIZES + si) * rowH;
            RECT band = { 0, y0, W, y0 + rowH - 8 };
            HBRUSH br = CreateSolidBrush(bars[b]);
            FillRect(cdc, &band, br);
            DeleteObject(br);
            SetTextColor(cdc, b == 0 ? RGB(230, 230, 230) : RGB(30, 30, 30));
            wchar_t cap[32];
            TextOutW(cdc, 12, y0 + 30, names[b], (int)wcslen(names[b]));
            swprintf(cap, 32, L"%d px", sizes[si]);
            TextOutW(cdc, 12, y0 + 56, cap, (int)wcslen(cap));
            GdiFlush();
            for (int c = 0; c < COLS; c++) {
                IconLook lk = { ON, OFF, TXT, c < 3 ? c : STYLE_FLAT,
                                c < 3 ? OFF_FLAT : c - 3, b == 0, FALSE };
                HICON on = NULL, off = NULL;
                Icon_CreatePair(&lk, L"A", L"a", sizes[si], &on, &off);
                drawn += Blit(canvas, W, c < 3 ? on : off, sizes[si], bars[b],
                              LEFT + c * CELL, y0 + 16, zooms[si], dc);
                if (on)  DestroyIcon(on);
                if (off) DestroyIcon(off);
            }
        }
    }
    GdiFlush();
    const int expected = 2 * SIZES * COLS; /* 2 taskbars x sizes x looks */
    if (drawn != expected) { fwprintf(stderr, L"only %d of %d icons rendered\n", drawn, expected); return 1; }

    const wchar_t *out = argc > 1 ? argv[1] : L"looks.bmp";
    FILE *f = _wfopen(out, L"wb");
    if (!f) { fwprintf(stderr, L"cannot write %ls\n", out); return 1; }
    BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(sizeof fh + sizeof(BITMAPINFOHEADER) + (size_t)W * H * 4),
                            0, 0, sizeof fh + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER ih = { sizeof ih, W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&ih, sizeof ih, 1, f);
    fwrite(canvas, 4, (size_t)W * H, f);
    fclose(f);
    wprintf(L"Rendered %d icons to %ls\n", drawn, out);
    return 0;
}
