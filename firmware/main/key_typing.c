#include "key_typing.h"

#include <string.h>

#define USAGE_CAPS_LOCK 0x39
#define USAGE_NUM_LOCK 0x53
#define USAGE_FIRST_MODIFIER 0xE0

static uint8_t modifiers(const typing_t *t)
{
    return t->keys.bits[USAGE_FIRST_MODIFIER >> 3];
}

// Text and movement keys repeat (on the numpad + and -, the jog wheel). Enter, Esc, Insert, F keys and shortcuts don't: held
// a little too long, they would run an action many times. Shift is no shortcut.
static bool repeats(key_cc_t msg, uint8_t mods)
{
    if (key_map_modifiers(mods) & ~KEY_MOD_SHIFT) {
        return false;
    }
    return msg.cc == CC_NAV ? msg.value < 9 || msg.value == NAV_PAD_MINUS || msg.value == NAV_PAD_PLUS : msg.value != '\r' && msg.value != 0x1B;
}

void typing_init(typing_t *t, typing_send_fn send, uint32_t delay_ms, uint32_t interval_ms)
{
    memset(t, 0, sizeof(*t));
    t->send = send;
    t->delay_ms = delay_ms;
    t->interval_ms = interval_ms;
}

void typing_keys(typing_t *t, const hid_keys_t *keys, uint32_t now_ms)
{
    const hid_keys_t before = t->keys;
    t->keys = *keys;
    const uint8_t mods = modifiers(t);

    // Modifiers first, so a shortcut's Ctrl arrives before its key.
    const uint8_t mod_value = key_map_modifiers(mods);
    if (mod_value != t->sent_modifiers) {
        if ((mod_value ^ t->sent_modifiers) & ~KEY_MOD_SHIFT) {
            t->repeat_usage = 0; // Shift alone doesn't stop a held key
        }
        t->sent_modifiers = mod_value;
        t->send((key_cc_t) { CC_MODIFIERS, mod_value });
    }

    if (t->repeat_usage && !hid_keys_has(keys, t->repeat_usage)) {
        t->repeat_usage = 0;
    }

    for (int usage = 0x04; usage < USAGE_FIRST_MODIFIER; usage++) {
        if (!hid_keys_has(keys, (uint8_t)usage) || hid_keys_has(&before, (uint8_t)usage)) {
            continue;
        }
        if (usage == USAGE_CAPS_LOCK) {
            t->caps_lock = !t->caps_lock;
            continue;
        }
        if (usage == USAGE_NUM_LOCK) {
            t->num_lock = !t->num_lock;
            t->repeat_usage = 0; // a held numpad key would change its meaning
            if (t->num_changed) {
                t->num_changed(t->num_lock);
            }
            continue;
        }
        key_cc_t msg;
        if (!key_map((uint8_t)usage, mods, t->caps_lock, t->num_lock, &msg)) {
            continue;
        }
        t->send(msg);
        // The newest key repeats, as on a PC.
        t->repeat_usage = repeats(msg, mods) ? (uint8_t)usage : 0;
        t->repeat_at = now_ms + t->delay_ms;
    }
}

uint32_t typing_poll(typing_t *t, uint32_t now_ms)
{
    if (!t->repeat_usage) {
        return TYPING_IDLE;
    }
    const int32_t left = (int32_t)(t->repeat_at - now_ms);
    if (left > 0) {
        return (uint32_t)left;
    }
    key_cc_t msg;
    if (key_map(t->repeat_usage, modifiers(t), t->caps_lock, t->num_lock, &msg)) {
        t->send(msg);
    }
    t->repeat_at = now_ms + t->interval_ms; // from now: never a burst to catch up
    return t->interval_ms;
}

void typing_release_all(typing_t *t)
{
    const hid_keys_t none = { 0 };
    typing_keys(t, &none, 0);
}
