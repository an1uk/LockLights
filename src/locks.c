#include "locks.h"
#include "app.h"
#include "resource.h"

const LockDef LOCKS[LOCK_COUNT] = {
    { L"Caps",   VK_CAPITAL, L"A", L"a", TRUE,  TRUE  },
    { L"Num",    VK_NUMLOCK, L"1", L"1", TRUE,  TRUE  },
    { L"Scroll", VK_SCROLL,  L"S", L"S", FALSE, TRUE  },
    /* Insert and Kana can't be held: pressing them also reaches the app in
     * front (overtype mode, the IME), so only the user should do that. */
    { L"Insert", VK_INSERT,  L"I", L"I", FALSE, FALSE },
    { L"Kana",   VK_KANA,    L"K", L"K", FALSE, FALSE },
};

const wchar_t *Locks_Name(int i)
{
    return App_Str(IDS_LOCK_BASE + (UINT)i);
}

const wchar_t *Locks_ShortName(int i)
{
    return App_Str(IDS_LOCK_SHORT_BASE + (UINT)i);
}

BOOL Locks_IsTracked(UINT vk)
{
    for (int i = 0; i < LOCK_COUNT; i++)
        if (LOCKS[i].vk == vk)
            return TRUE;
    return FALSE;
}

void Locks_Read(BOOL out[LOCK_COUNT])
{
    /* This thread never receives keyboard messages itself (it only gets
     * WM_INPUT), so its per-thread key state can go stale. Calling
     * GetKeyState first makes Windows sync this thread's key state with
     * the global one before we snapshot it with GetKeyboardState. */
    BYTE ks[256];
    GetKeyState(0);
    if (GetKeyboardState(ks)) {
        for (int i = 0; i < LOCK_COUNT; i++)
            out[i] = (ks[LOCKS[i].vk] & 1) != 0;
    } else {
        for (int i = 0; i < LOCK_COUNT; i++)
            out[i] = (GetKeyState((int)LOCKS[i].vk) & 1) != 0;
    }
}

void Locks_Toggle(int i)
{
    /* Requests can arrive twice in quick succession (Enter on a focused
     * tray icon, or a double click on the Dock's button), which would
     * toggle straight back. */
    static DWORD last[LOCK_COUNT];
    DWORD now = GetTickCount();
    if (last[i] && now - last[i] < 300) return;
    last[i] = now;
    Locks_Press(i);
}

BOOL Locks_Press(int i)
{
    UINT vk = LOCKS[i].vk;
    INPUT in[2];
    ZeroMemory(in, sizeof in);
    in[0].type       = INPUT_KEYBOARD;
    in[0].ki.wVk     = (WORD)vk;
    in[0].ki.wScan   = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    /* Num Lock and Insert are extended keys; without the flag Num Lock
     * can be read as Pause. */
    if (vk == VK_NUMLOCK || vk == VK_INSERT)
        in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    in[1] = in[0];
    in[1].ki.dwFlags |= KEYEVENTF_KEYUP;
    return SendInput(2, in, sizeof(INPUT)) == 2;
}
