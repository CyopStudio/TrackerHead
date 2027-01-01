#include "knobs.h"

#include <string.h>

// Two clicks this close together are a fast turn.
#define FAST_MS 60
#define FASTER_MS 30

// Where CE's settings start in a new project, and how far apart the choices
// are when there are only a few. Other values start in the middle and go by
// ones, or faster in a fast turn. From CE's source: getControlChangeDelta(),
// mtStructs.h.
static const struct {
    uint8_t first, last, start, step;
} kCe[] = {
    { 1, 1, 127, 0 },     // cutoff: open
    { 9, 9, 0, 32 },      // filter type: off and three kinds
    { 11, 12, 0, 0 },     // resonance, overdrive
    { 13, 13, 127, 0 },   // bit depth: 16
    { 14, 15, 0, 0 },     // reverb and delay send
    { 20, 20, 0, 64 },    // kind of envelope: off, envelope, LFO
    { 26, 26, 0, 64 },
    { 83, 83, 0, 64 },
    { 102, 102, 0, 64 },
    { 108, 108, 0, 64 },  // not 114, which is also a synth's macro 5
    { 41, 48, 0, 1 },     // performance: pattern of a track, one by one
    { 71, 82, 110, 0 },   // mixer levels: 86 of 100
    // Synths, and CE303's CP303. 110-115 start in the middle, which is where
    // its cutoff, resonance, env mod and octave leave the patch alone, and where
    // one click turns slide (113) and accent (114) on or off.
    { 116, 117, 0, 0 },   // delay and reverb send
    { 119, 119, 113, 0 }, // level: 0 dB
};

static int find(uint8_t cc)
{
    for (int i = 0; i < (int)(sizeof(kCe) / sizeof(kCe[0])); i++) {
        if (cc >= kCe[i].first && cc <= kCe[i].last) {
            return i;
        }
    }
    return -1;
}

bool bank_used(const bank_t *bank)
{
    for (int i = 0; i < KNOBS; i++) {
        if (bank->cc[i] != CC_NONE) {
            return true;
        }
    }
    return false;
}

void knobs_init(knobs_t *k, knobs_send_fn send, bool ce, int channel, const bank_t banks[BANKS])
{
    memset(k, 0, sizeof(*k));
    k->send = send;
    k->ce = ce;
    k->channel = (uint8_t)channel;
    memcpy(k->banks, banks, sizeof(k->banks));
    while (k->bank < BANKS - 1 && !bank_used(&k->banks[k->bank])) {
        k->bank++;
    }
    for (int cc = 0; cc < 128; cc++) {
        const int i = find((uint8_t)cc);
        k->value[cc] = i < 0 ? 64 : kCe[i].start;
    }
}

static void turn_ce(knobs_t *k, int knob, int clicks, uint32_t now_ms)
{
    const uint32_t gap = now_ms - k->turned_at[knob];
    k->turned_at[knob] = now_ms;
    const int cc = k->banks[k->bank].cc[knob];
    if (cc == CC_NONE) {
        return;
    }
    const int i = find((uint8_t)cc);
    const int step = i >= 0 && kCe[i].step ? kCe[i].step : gap <= FASTER_MS ? 5 : gap <= FAST_MS ? 2 : 1;
    int value = k->value[cc] + clicks * step;
    value = value < 0 ? 0 : value > 127 ? 127 : value;
    // At the end of the range it is sent again: CE may be somewhere else.
    k->value[cc] = (uint8_t)value;
    k->send(k->channel, (uint8_t)cc, (uint8_t)value);
}

void knobs_turn(knobs_t *k, int knob, int clicks, uint32_t now_ms)
{
    if (k->ce) {
        turn_ce(k, knob, clicks, now_ms);
        return;
    }
    while (clicks) {
        const int part = clicks > 63 ? 63 : clicks < -63 ? -63 : clicks;
        k->send(CYCLES_CHANNEL, (uint8_t)(CC_KNOB_TURN + knob), (uint8_t)(64 + part));
        clicks -= part;
    }
}

void knobs_push(knobs_t *k, int knob, bool down)
{
    if (!k->ce) {
        k->send(CYCLES_CHANNEL, (uint8_t)(CC_KNOB_PUSH + knob), down ? 127 : 0);
    } else if (down && bank_used(&k->banks[knob])) {
        k->bank = knob;
    }
}

uint32_t knobs_light(const knobs_t *k, int knob)
{
    static const uint32_t kColours[BANKS] = { 0x002810, 0x200028, 0x281400, 0x001028,
                                              0x280000, 0x202000, 0x002020, 0x181818 };
    return k->ce && knob == k->bank ? kColours[knob] : 0;
}
