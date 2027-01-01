#pragma once
#include <windows.h>
#include <stdbool.h>

enum {
    SELECTED = 1, KEEP_TAB = 2, KEEP_F4 = 4, PAUSED = 8
};

#define LETTER(k) (1u << ((k) - 'A'))
#define DEFAULT_LETTERS (LETTER('A') | LETTER('C') | LETTER('F') | LETTER('H') | \
                         LETTER('P') | LETTER('S') | LETTER('V') | LETTER('X') | \
                         LETTER('Y') | LETTER('Z'))

typedef struct {
    DWORD flags, letters;
} Options;

typedef struct {
    bool altHeld, asCtrl, leftCtrl, releasePending;
} Remap;

// Return true only if the physical event should be suppressed.
bool translate(Remap *state, const Options *options, const KBDLLHOOKSTRUCT *key);
void release_ctrl(Remap *state);

// One short batch per transition. The tests supply a recording implementation.
UINT emit_keys(UINT count, INPUT *keys);
