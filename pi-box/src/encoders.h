// Encoder totals -> clicks and pushes -> MIDI. The messages are the DRAFT in
// ../../pi-box.md ("What the Tracker firmware needs"), as tracker-cycles reads
// them: change both or neither.
#pragma once
#include "encoder_driver.h"

#define ENCODER_CHANNEL 16
#define CC_ENCODER_TURN 102 // 102-109: 64 + clicks, above = clockwise
#define CC_ENCODER_PUSH 110 // 110-117: 127 down, 0 up

#define ENCODER_POLL_MS 10
#define ENCODER_REST_MS 100 // no movement for this long = between two clicks

typedef void (*encoder_send_fn)(uint8_t cc, uint8_t value);

typedef struct {
    encoder_send_fn send;
    int counts_per_click;
    bool reverse;
    bool started; // the first totals are only a starting point
    encoder_state_t last;
    uint8_t sent_pushed;
    struct {
        int rest;     // counts that don't make a click yet
        bool moving;
        bool clicked; // since it started to move
        uint32_t moved_at;
    } knob[ENCODERS];
} encoders_t;

const encoder_driver_t *encoders_driver(const char *name); // NULL = none

void encoders_init(encoders_t *e, encoder_send_fn send, int counts_per_click, bool reverse);
void encoders_update(encoders_t *e, const encoder_state_t *now, uint32_t now_ms);
// The hardware has gone: lets go of what was pushed.
void encoders_lost(encoders_t *e);
