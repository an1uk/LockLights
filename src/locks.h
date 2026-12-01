#pragma once
#include <windows.h>

#define LOCK_COUNT 5

typedef struct {
    const wchar_t *key;      /* INI section name          */
    UINT           vk;       /* virtual-key code          */
    const wchar_t *defOn;    /* default label when on     */
    const wchar_t *defOff;   /* default label when off    */
    BOOL           defShow;  /* shown on first run        */
    BOOL           canKeep;  /* may be held on or off     */
} LockDef;

extern const LockDef LOCKS[LOCK_COUNT];

/* Display name of lock i (from the string table, so it can be translated). */
const wchar_t *Locks_Name(int i);

/* Short name ("Caps", "Num"), where space is tight and the indicator
 * beside it already says it's a lock. */
const wchar_t *Locks_ShortName(int i);

/* TRUE if vk is one of the tracked lock keys. */
BOOL Locks_IsTracked(UINT vk);

/* Read the current toggle state of every lock into out[]. */
void Locks_Read(BOOL out[LOCK_COUNT]);

/* Toggle lock i by sending its key press (ignores a second request within
 * 300 ms, as clicks can arrive twice). */
void Locks_Toggle(int i);

/* Send lock i's key press now, with no debounce. */
BOOL Locks_Press(int i);
