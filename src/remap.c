#include "remap.h"

static INPUT key_event(WORD vk, WORD scan, DWORD flags) {
    INPUT input = { .type = INPUT_KEYBOARD };
    input.ki.wVk = vk;
    input.ki.wScan = scan;
    input.ki.dwFlags = flags;
    return input;
}

static INPUT modifier(bool ctrl, bool up) {
    return key_event(ctrl ? VK_LCONTROL : VK_LMENU, ctrl ? 0x1d : 0x38,
                     KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0));
}

static bool send_ctrl(bool up) {
    INPUT event = modifier(true, up);
    return emit_keys(1, &event) == 1;
}

void release_ctrl(Remap *s) {
    // Both physical keys share a single logical Ctrl. Its last owner releases it.
    bool release = (s->asCtrl || s->releasePending) && !s->leftCtrl;
    s->altHeld = s->asCtrl = false;
    s->releasePending = release && !send_ctrl(true);
}

static bool wants_ctrl(const Options *o, DWORD vk) {
    if (o->flags & SELECTED)
        return vk >= 'A' && vk <= 'Z' && (o->letters & LETTER(vk));
    if (vk == VK_TAB && (o->flags & KEEP_TAB)) return false;
    if (vk == VK_F4 && (o->flags & KEEP_F4)) return false;
    return true;
}

static bool is_modifier(DWORD vk) {
    return (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_LWIN || vk == VK_RWIN
        || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU;
}

// Change modifiers and replay the triggering down in order. The physical key-up
// passes through. Retain the current modifier across repeats and Alt+Tab cycles.
static bool switch_modifier(Remap *s, const KBDLLHOOKSTRUCT *key) {
    INPUT batch[3];
    UINT n = 0;
    if (!s->leftCtrl) batch[n++] = modifier(true, s->asCtrl);
    // When leaving Alt, Ctrl-down above prevents a bare Alt-up activating menus.
    batch[n++] = modifier(false, !s->asCtrl);
    batch[n++] = key_event((WORD)key->vkCode, (WORD)key->scanCode,
                           (key->flags & LLKHF_EXTENDED) ? KEYEVENTF_EXTENDEDKEY : 0);
    UINT sent = emit_keys(n, batch);
    if (sent >= n - 1) s->asCtrl = !s->asCtrl;
    else if (sent == 1) {
        // Only the Ctrl change was accepted. Undo it before falling through.
        if (!send_ctrl(!s->asCtrl) && !s->asCtrl) s->releasePending = true;
    }
    return sent == n;
}

bool translate(Remap *s, const Options *o, const KBDLLHOOKSTRUCT *key) {
    if (key->flags & LLKHF_INJECTED) return false;
    bool up = (key->flags & LLKHF_UP) != 0;
    DWORD vk = key->vkCode;
    if (s->releasePending && !s->leftCtrl) s->releasePending = !send_ctrl(true);

    // Leave extended right-side keys and the extra Ctrl event from AltGr alone.
    if (vk == VK_LCONTROL && !(key->flags & LLKHF_EXTENDED) && key->scanCode == 0x1d) {
        s->leftCtrl = !up;
        s->releasePending = false;
        return up && s->asCtrl;
    }
    if (o->flags & PAUSED) return false;
    if (vk == VK_LMENU && !(key->flags & LLKHF_EXTENDED)) {
        if (up) {
            bool mapped = s->asCtrl;
            release_ctrl(s);
            return mapped;
        }
        if (s->altHeld) return s->asCtrl;
        if (!(o->flags & SELECTED)) {
            if (!s->leftCtrl && !send_ctrl(false)) return false;
            s->asCtrl = true;
        }
        s->altHeld = true;
        return s->asCtrl;
    }

    if (!s->altHeld || up || is_modifier(vk) || s->asCtrl == wants_ctrl(o, vk))
        return false;
    return switch_modifier(s, key);
}
