// What the knobs do: clicks and pushes -> MIDI.
//
// Tracker Cycles: the DRAFT messages in ../../pi-box.md ("What the Tracker
// firmware needs"), as tracker-cycles reads them: change both or neither.
//
// CE303 and Polix 303: the same messages. There a push gives the knob whatever is
// selected on the Tracker, which holds the assignments and the values.
//
// CE: values 0-127 on the CC numbers that CE listens to. They come
// in banks of eight, and pushing knob N chooses bank N. CE never says what a
// value is now, so each starts at a guess and the first click can make it jump.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define KNOBS 8
#define BANKS 8

#define CYCLES_CHANNEL 16
#define CC_KNOB_TURN 102 // 102-109: 64 + clicks, above = clockwise
#define CC_KNOB_PUSH 110 // 110-117: 127 down, 0 up

#define CC_NONE (-1)

typedef struct {
    char name[24];
    int8_t cc[KNOBS]; // CC_NONE = does nothing
} bank_t;

typedef void (*knobs_send_fn)(uint8_t channel, uint8_t cc, uint8_t value);

typedef struct {
    knobs_send_fn send;
    bool ce;
    uint8_t channel; // for CE
    bank_t banks[BANKS];
    int bank;
    uint8_t value[128]; // by CC, so that banks can share one
    uint32_t turned_at[KNOBS];
} knobs_t;

bool bank_used(const bank_t *bank);
void knobs_init(knobs_t *k, knobs_send_fn send, bool ce, int channel, const bank_t banks[BANKS]);
void knobs_turn(knobs_t *k, int knob, int clicks, uint32_t now_ms);
void knobs_push(knobs_t *k, int knob, bool down);
// The colour of a knob's light, 0xRRGGBB: the bank's knob is lit.
uint32_t knobs_light(const knobs_t *k, int knob);
