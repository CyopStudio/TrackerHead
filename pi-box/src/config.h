// Settings from /etc/trackerhead.conf ("name = value" lines, # comments).
#pragma once
#include <stdbool.h>
#include <stdio.h>

#include "knobs.h"

typedef enum {
    MODE_CYCLES, // Tracker Cycles: typing and relative knobs
    MODE_303,    // CE303 and Polix 303: the same knobs, no typing. The Tracker learns
    MODE_CE,     // Tracker CE: CCs 0-127 in banks, no typing
} box_mode_t;

const char *config_mode_name(box_mode_t mode);

typedef struct {
    box_mode_t mode;
    int ce_channel;
    bank_t ce_banks[BANKS];
    int repeat_delay_ms;
    int repeat_interval_ms;
    char midi_device[64]; // empty: the first USB MIDI device (the Tracker)
    char encoders[16];    // "m5stack" or "none"
    char i2c_device[64];
    int i2c_address;
    int counts_per_click;
    bool encoder_reverse;
    bool log_midi;
} config_t;

void config_defaults(config_t *c);
// Wrong lines are logged and skipped. Returns how many, or -1 if the file can't be read.
int config_load(config_t *c, const char *path);
void config_print(const config_t *c, FILE *out); // in the same form as the file
// One line. False if it is wrong.
bool config_line(config_t *c, const char *line);
