// What the box needs from encoder hardware. One file per kind of hardware
// fills this in (encoder_m5stack.c); everything else is in encoders.c. For
// other encoders, such as Adafruit's quad boards: write another one and add
// it to encoders_driver().
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define ENCODERS 8

typedef struct {
    int32_t count[ENCODERS]; // running totals, up = clockwise
    uint8_t pushed;          // bit 0 = encoder 1
} encoder_state_t;

typedef struct {
    const char *name;
    bool (*open)(const char *i2c_device, int address); // quiet if nothing is there
    void (*close)(void);
    // Called every ENCODER_POLL_MS. Only what was read well may change. False
    // if the hardware doesn't answer.
    bool (*read)(encoder_state_t *state);
    // The status light, 0xRRGGBB. NULL if there is none.
    bool (*light)(uint32_t rgb);
} encoder_driver_t;

extern const encoder_driver_t encoder_m5stack;
