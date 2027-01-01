// Settings from /etc/trackerhead.conf ("name = value" lines, # comments).
#pragma once
#include <stdbool.h>

typedef struct {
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
// Wrong lines are logged and skipped. False if the file can't be read.
bool config_load(config_t *c, const char *path);
// One line. False if it is wrong.
bool config_line(config_t *c, const char *line);
