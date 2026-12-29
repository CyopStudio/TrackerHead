// Turns key states into typing: new presses, Caps Lock, modifier changes and
// auto-repeat. No ESP-IDF dependencies (tested on the host).
#pragma once
#include "hid_report.h"
#include "key_map.h"

typedef void (*typing_send_fn)(key_cc_t msg);

typedef struct {
    typing_send_fn send;
    uint32_t delay_ms;
    uint32_t interval_ms;
    hid_keys_t keys;
    bool caps_lock;
    bool num_lock;
    void (*num_changed)(bool on); // sets the keyboard's light; may be NULL
    uint8_t sent_modifiers;
    uint8_t repeat_usage; // 0 = nothing repeats
    uint32_t repeat_at;
} typing_t;

#define TYPING_IDLE UINT32_MAX

void typing_init(typing_t *t, typing_send_fn send, uint32_t delay_ms, uint32_t interval_ms);
// The keys now held. now_ms may wrap.
void typing_keys(typing_t *t, const hid_keys_t *keys, uint32_t now_ms);
// Sends a due repeat. Returns the ms until the next one, or TYPING_IDLE.
uint32_t typing_poll(typing_t *t, uint32_t now_ms);
// The keyboard has gone: everything is released.
void typing_release_all(typing_t *t);
