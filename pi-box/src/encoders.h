// Encoder totals -> clicks and pushes. What they send is in knobs.c.
#pragma once
#include "encoder_driver.h"

#define ENCODER_POLL_MS 10
#define ENCODER_REST_MS 100 // no movement for this long = between two clicks

typedef void (*encoder_turn_fn)(int knob, int clicks, uint32_t now_ms); // above 0 = clockwise
typedef void (*encoder_push_fn)(int knob, bool down);

typedef struct {
    encoder_turn_fn turn;
    encoder_push_fn push;
    int counts_per_click;
    bool reverse;
    bool started; // the first totals are only a starting point
    encoder_state_t last;
    uint8_t sent_pushed;
    uint8_t held; // pushed since the start: these do nothing until they are let go
    uint32_t started_at;
    struct {
        int rest;     // counts that don't make a click yet
        bool moving;
        bool clicked; // since it started to move
        uint32_t moved_at;
    } knob[ENCODERS];
} encoders_t;

const encoder_driver_t *encoders_driver(const char *name); // NULL = none

void encoders_init(encoders_t *e, encoder_turn_fn turn, encoder_push_fn push,
                   int counts_per_click, bool reverse);
void encoders_update(encoders_t *e, const encoder_state_t *now, uint32_t now_ms);
// How long a knob has been held that was already down at the start. 0 = none.
uint32_t encoders_held_ms(const encoders_t *e, uint32_t now_ms);
// The hardware has gone: lets go of what was pushed.
void encoders_lost(encoders_t *e);
