#pragma once
#include <windows.h>

#define LOCK_COUNT 5

typedef struct {
    const wchar_t *key;      /* INI section name          */
    const wchar_t *name;     /* human-readable name       */
    UINT           vk;       /* virtual-key code          */
    const wchar_t *defOn;    /* default label when on     */
    const wchar_t *defOff;   /* default label when off    */
    BOOL           defShow;  /* shown on first run        */
} LockDef;

extern const LockDef LOCKS[LOCK_COUNT];

/* TRUE if vk is one of the tracked lock keys. */
BOOL Locks_IsTracked(UINT vk);

/* Read the current toggle state of every lock into out[]. */
void Locks_Read(BOOL out[LOCK_COUNT]);
