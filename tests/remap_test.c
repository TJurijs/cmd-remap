#include "remap.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s failed (step at line %d)\n", \
            __FILE__, __LINE__, #expr, stepLine); \
    exit(EXIT_FAILURE); \
} } while (0)

enum { PASS, BLOCK };
enum { ALT = VK_LMENU, CTRL = VK_LCONTROL, UP = LLKHF_UP, EXT = LLKHF_EXTENDED };
static Remap state;
static Options options;
static KBDLLHOOKSTRUCT physical;
static int stepLine, output[8];
static unsigned used, limit = UINT_MAX;

// Simulate successful, failed and partial batches. Never call SendInput.
UINT emit_keys(UINT count, INPUT *keys) {
    UINT sent = count < limit ? count : limit;
    limit = UINT_MAX;
    CHECK(count > 0 && count <= 3);
    for (UINT i = 0; i < sent; i++) {
        const KEYBDINPUT *k = &keys[i].ki;
        CHECK(keys[i].type == INPUT_KEYBOARD);
        if (k->wVk == CTRL || k->wVk == ALT) {
            CHECK(k->wScan == (k->wVk == CTRL ? 0x1d : 0x38));
            CHECK((k->dwFlags & ~KEYEVENTF_KEYUP) == KEYEVENTF_SCANCODE);
        } else {
            CHECK(k->wVk == physical.vkCode && k->wScan == physical.scanCode);
            CHECK(k->dwFlags == ((physical.flags & EXT) ? KEYEVENTF_EXTENDEDKEY : 0));
        }
        CHECK(used < sizeof output / sizeof output[0]);
        output[used++] = (k->dwFlags & KEYEVENTF_KEYUP) ? -k->wVk : k->wVk;
    }
    return sent;
}

static void check_output(const int *expected) {
    // Positive virtual keys are presses, negative ones are releases.
    for (unsigned i = 0; i < used; i++) CHECK(expected[i] && output[i] == expected[i]);
    CHECK(expected[used] == 0);
    CHECK(limit == UINT_MAX);
    used = 0;
}

static void step(DWORD vk, DWORD scan, DWORD flags, int line, const int *expected) {
    stepLine = line;
    physical = (KBDLLHOOKSTRUCT){ .vkCode = vk, .scanCode = scan, .flags = flags };
    CHECK(translate(&state, &options, &physical) == expected[0]);
    check_output(expected + 1);
}

// Each physical event specifies PASS or BLOCK, then all expected synthetic keys.
#define KEY(vk, scan, bits, ...) step(vk, scan, bits, __LINE__, (int[]){__VA_ARGS__, 0})
#define LALT(bits, ...) KEY(ALT, 0x38, bits, __VA_ARGS__)
#define LCTRL(bits, ...) KEY(CTRL, 0x1d, bits, __VA_ARGS__)

static void start(DWORD flags) {
    CHECK(!state.leftCtrl && !state.altHeld && !state.asCtrl && !state.releasePending);
    state = (Remap){0};
    options = (Options){ flags, DEFAULT_LETTERS };
}

static void all_shortcuts(void) {
    start(0);
    LALT(UP, PASS); // Started while Alt was already down.
    LALT(0, BLOCK, CTRL);
    LALT(0, BLOCK);
    KEY(VK_LSHIFT, 0x2a, 0, PASS);
    KEY('C', 0x2e, 0, PASS);
    KEY('C', 0x2e, 0, PASS);
    KEY('C', 0x2e, UP, PASS);
    KEY(VK_LSHIFT, 0x2a, UP, PASS);
    KEY(VK_TAB, 0x0f, 0, PASS);
    KEY(VK_TAB, 0x0f, UP, PASS);
    KEY(VK_F4, 0x3e, 0, PASS);
    KEY(VK_F4, 0x3e, UP, PASS);
    CHECK(state.asCtrl && state.altHeld);
    LALT(UP, BLOCK, -CTRL);
}

static void overlapping_control(void) {
    for (int ctrlFirst = 0; ctrlFirst <= 1; ctrlFirst++) {
        for (int ctrlReleasedFirst = 0; ctrlReleasedFirst <= 1; ctrlReleasedFirst++) {
            start(0);
            if (ctrlFirst) {
                LCTRL(0, PASS);
                LALT(0, BLOCK);
            } else {
                LALT(0, BLOCK, CTRL);
                LCTRL(0, PASS);
            }
            if (ctrlReleasedFirst) {
                LCTRL(UP, BLOCK);
                LALT(UP, BLOCK, -CTRL);
            } else {
                LALT(UP, BLOCK);
                LCTRL(UP, PASS);
            }
        }
    }
}

static void unrelated_input(void) {
    start(0);
    LALT(LLKHF_INJECTED, PASS);
    LCTRL(LLKHF_INJECTED, PASS);
    KEY(VK_RCONTROL, 0x1d, EXT, PASS);
    KEY(VK_RCONTROL, 0x1d, EXT | UP, PASS);
    KEY(CTRL, 0x21d, 0, PASS); // AltGr's extra Ctrl must not become an owner.
    KEY(VK_RMENU, 0x38, EXT, PASS);
    CHECK(!state.leftCtrl && !state.altHeld);
    KEY(VK_RMENU, 0x38, EXT | UP, PASS);
    KEY(CTRL, 0x21d, UP, PASS);
    LALT(0, BLOCK, CTRL);
    LALT(LLKHF_INJECTED | UP, PASS);
    LALT(UP, BLOCK, -CTRL);
}

static void preserve_alt_shortcuts(void) {
    start(KEEP_TAB);
    LALT(0, BLOCK, CTRL);
    KEY(VK_F4, 0x3e, 0, PASS);
    KEY(VK_F4, 0x3e, UP, PASS);
    KEY(VK_TAB, 0x0f, 0, BLOCK, -CTRL, ALT, VK_TAB);
    KEY(VK_TAB, 0x0f, 0, PASS);
    KEY(VK_TAB, 0x0f, UP, PASS);
    KEY(VK_RSHIFT, 0x36, 0, PASS);
    KEY(VK_TAB, 0x0f, 0, PASS);
    KEY(VK_TAB, 0x0f, UP, PASS);
    KEY(VK_RSHIFT, 0x36, UP, PASS);
    KEY('C', 0x2e, LLKHF_ALTDOWN, BLOCK, CTRL, -ALT, 'C');
    KEY('C', 0x2e, UP, PASS);
    KEY(VK_TAB, 0x0f, 0, BLOCK, -CTRL, ALT, VK_TAB);
    KEY(VK_TAB, 0x0f, UP, PASS);
    LALT(UP, PASS);

    start(KEEP_F4);
    LALT(0, BLOCK, CTRL);
    KEY(VK_TAB, 0x0f, 0, PASS);
    KEY(VK_TAB, 0x0f, UP, PASS);
    KEY(VK_F4, 0x3e, 0, BLOCK, -CTRL, ALT, VK_F4);
    KEY(VK_F4, 0x3e, UP, PASS);
    KEY(VK_RIGHT, 0x4d, EXT, BLOCK, CTRL, -ALT, VK_RIGHT);
    KEY(VK_RIGHT, 0x4d, EXT | UP, PASS);
    LALT(UP, BLOCK, -CTRL);
}

static void selected_letters(void) {
    start(SELECTED);
    LALT(0, PASS);
    KEY('Q', 0x10, 0, PASS);
    KEY('Q', 0x10, UP, PASS);
    KEY('C', 0x2e, 0, BLOCK, CTRL, -ALT, 'C');
    KEY('C', 0x2e, 0, PASS);
    KEY('C', 0x2e, UP, PASS);
    KEY('V', 0x2f, 0, PASS);
    KEY('V', 0x2f, UP, PASS);
    KEY('B', 0x30, 0, BLOCK, -CTRL, ALT, 'B');
    KEY('B', 0x30, UP, PASS);
    LALT(UP, PASS);

    start(SELECTED);
    options.letters = LETTER('Q');
    LCTRL(0, PASS);
    LALT(0, PASS);
    KEY('C', 0x2e, 0, PASS);
    KEY('C', 0x2e, UP, PASS);
    KEY('Q', 0x10, 0, BLOCK, -ALT, 'Q');
    LALT(UP, BLOCK);
    KEY('Q', 0x10, UP, PASS);
    LCTRL(UP, PASS);
}

static void pause_and_shutdown(void) {
    start(0);
    LALT(0, BLOCK, CTRL);
    release_ctrl(&state);
    check_output((int[]){ -CTRL, 0 });
    options.flags = PAUSED;
    LALT(UP, PASS);
    LALT(0, PASS);
    KEY('A', 0x1e, 0, PASS);
    KEY('A', 0x1e, UP, PASS);
    LALT(UP, PASS);
    LCTRL(0, PASS);
    options.flags = 0;
    LALT(0, BLOCK);
    release_ctrl(&state); // Physical Ctrl still held.
    release_ctrl(&state);
    check_output((int[]){ 0 });
    LCTRL(UP, PASS);
}

static void injection_failure(void) {
    start(0);
    limit = 0;
    LALT(0, PASS);
    LALT(UP, PASS);
    LALT(0, BLOCK, CTRL);
    limit = 0;
    LALT(UP, BLOCK);
    CHECK(state.releasePending);
    KEY('A', 0x1e, 0, PASS, -CTRL);
    KEY('A', 0x1e, UP, PASS);

    start(SELECTED);
    LALT(0, PASS);
    limit = 1; // Only Ctrl-down accepted. Roll back to Alt.
    KEY('C', 0x2e, 0, PASS, CTRL, -CTRL);
    KEY('C', 0x2e, UP, PASS);
    limit = 2; // Modifiers changed. Let the original letter through.
    KEY('V', 0x2f, 0, PASS, CTRL, -ALT);
    KEY('V', 0x2f, UP, PASS);
    LALT(UP, BLOCK, -CTRL);
}

int main(void) {
    all_shortcuts();
    overlapping_control();
    unrelated_input();
    preserve_alt_shortcuts();
    selected_letters();
    pause_and_shutdown();
    injection_failure();
    CHECK(!state.leftCtrl && !state.altHeld && !state.asCtrl && !state.releasePending);
    puts("Cmd Remap keyboard tests passed.");
    return EXIT_SUCCESS;
}
