#include "locks.h"

const LockDef LOCKS[LOCK_COUNT] = {
    { L"Caps",   L"Caps Lock",   VK_CAPITAL, L"A", L"a", TRUE  },
    { L"Num",    L"Num Lock",    VK_NUMLOCK, L"1", L"1", TRUE  },
    { L"Scroll", L"Scroll Lock", VK_SCROLL,  L"S", L"S", FALSE },
    { L"Insert", L"Insert",      VK_INSERT,  L"I", L"I", FALSE },
    { L"Kana",   L"Kana",        VK_KANA,    L"K", L"K", FALSE },
};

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
