#pragma once
#include <windows.h>

/* Render a size x size icon: a rounded square in `bg` with `label`
 * centred in `fg`. Caller owns the returned icon (DestroyIcon). */
HICON Icon_Create(const wchar_t *label, COLORREF bg, COLORREF fg, int size);
