#include "encoders.h"

#include <string.h>

// More than a hand can turn between two readings: the unit has restarted.
#define MAX_COUNTS 60

const encoder_driver_t *encoders_driver(const char *name)
{
    return strcmp(name, "m5stack") ? NULL : &encoder_m5stack;
}

void encoders_init(encoders_t *e, encoder_send_fn send, int counts_per_click, bool reverse)
{
    memset(e, 0, sizeof(*e));
    e->send = send;
    e->counts_per_click = counts_per_click;
    e->reverse = reverse;
}

static void send_clicks(const encoders_t *e, int i, int clicks)
{
    if (e->reverse) {
        clicks = -clicks;
    }
    while (clicks) {
        const int part = clicks > 63 ? 63 : clicks < -63 ? -63 : clicks;
        e->send((uint8_t)(CC_ENCODER_TURN + i), (uint8_t)(64 + part));
        clicks -= part;
    }
}

// The M5Stack unit mostly counts 2 per click, and sometimes misses one. So
// leftovers are cleared whenever the knob rests: a slow click with a count
// missing still is one click, and a missed count never shifts later clicks.
static void turn(encoders_t *e, int i, int counts, uint32_t now_ms)
{
    if (counts) {
        e->knob[i].rest += counts;
        e->knob[i].moved_at = now_ms;
        e->knob[i].moving = true;
        const int clicks = e->knob[i].rest / e->counts_per_click;
        if (clicks) {
            e->knob[i].rest -= clicks * e->counts_per_click;
            e->knob[i].clicked = true;
            send_clicks(e, i, clicks);
        }
    } else if (e->knob[i].moving && now_ms - e->knob[i].moved_at >= ENCODER_REST_MS) {
        const int rest = e->knob[i].rest;
        if (!e->knob[i].clicked && rest && 2 * (rest < 0 ? -rest : rest) >= e->counts_per_click) {
            send_clicks(e, i, rest < 0 ? -1 : 1);
        }
        e->knob[i].rest = 0;
        e->knob[i].moving = false;
        e->knob[i].clicked = false;
    }
}

void encoders_update(encoders_t *e, const encoder_state_t *now, uint32_t now_ms)
{
    if (!e->started) {
        e->started = true;
        e->last = *now;
        e->last.pushed = 0;
    }
    // Two readings must agree, so that a bouncing contact is one push.
    const uint8_t same = (uint8_t)~(now->pushed ^ e->last.pushed);
    const uint8_t pushed = (uint8_t)((now->pushed & same) | (e->sent_pushed & ~same));
    for (int i = 0; i < ENCODERS; i++) {
        const uint8_t bit = (uint8_t)(1u << i);
        int counts = (int)((uint32_t)now->count[i] - (uint32_t)e->last.count[i]);
        if (counts > MAX_COUNTS || counts < -MAX_COUNTS) {
            counts = 0;
        }
        // A turn belongs to the push it was made in: push first, let go last.
        if (pushed & ~e->sent_pushed & bit) {
            e->send((uint8_t)(CC_ENCODER_PUSH + i), 127);
        }
        turn(e, i, counts, now_ms);
        if (e->sent_pushed & ~pushed & bit) {
            e->send((uint8_t)(CC_ENCODER_PUSH + i), 0);
        }
    }
    e->sent_pushed = pushed;
    e->last = *now;
}

void encoders_lost(encoders_t *e)
{
    for (int i = 0; i < ENCODERS; i++) {
        if (e->sent_pushed & (1u << i)) {
            e->send((uint8_t)(CC_ENCODER_PUSH + i), 0);
        }
    }
    encoders_init(e, e->send, e->counts_per_click, e->reverse);
}
