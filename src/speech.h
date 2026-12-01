#pragma once
#include <windows.h>

/* Called on the window thread. The system voice loads on first use. */
HRESULT Speech_Say(const wchar_t *text);
void Speech_Close(void);
