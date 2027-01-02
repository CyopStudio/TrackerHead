#include "config.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"

static const char *const kModes[] = { [MODE_CYCLES] = "cycles", [MODE_303] = "303", [MODE_CE] = "ce" };

const char *config_mode_name(box_mode_t mode)
{
    return kModes[mode];
}

#define NO_BANK { "", { -1, -1, -1, -1, -1, -1, -1, -1 } }

void config_defaults(config_t *c)
{
    *c = (config_t) {
        .ce_channel = 1,
        .ce_banks = {
            // volume, pan, tune, cutoff, resonance, overdrive, delay, reverb
            { "Samples", { 7, 10, 5, 1, 11, 12, 15, 14 } },
            // macros 1-6, delay, reverb
            { "Synths", { 110, 111, 112, 113, 114, 115, 116, 117 } },
            // effects 1-8 of the performance screen
            { "Performance", { 51, 52, 53, 54, 55, 56, 57, 58 } },
            // track volumes
            { "Mixer", { 71, 72, 73, 74, 75, 76, 77, 78 } },
            NO_BANK, NO_BANK, NO_BANK, NO_BANK,
        },
        .repeat_delay_ms = 400,
        .repeat_interval_ms = 30,
        .encoders = "m5stack",
        .i2c_device = "/dev/i2c-1",
        .i2c_address = 0x41,
        .counts_per_click = 2,
    };
}

static bool number(const char *text, int min, int max, int *out)
{
    char *end;
    errno = 0;
    const long v = strtol(text, &end, 0);
    if (end == text || *end || errno || v < min || v > max) {
        return false;
    }
    *out = (int)v;
    return true;
}

static bool yes_no(const char *text, bool *out)
{
    int v;
    if (!number(text, 0, 1, &v)) {
        return false;
    }
    *out = v;
    return true;
}

static bool string(const char *text, char *out, size_t size)
{
    return snprintf(out, size, "%s", text) < (int)size;
}

// "Name: 7 10 - 1 ..." with a CC number or - for each knob, or nothing.
static bool bank(char *text, bank_t *out)
{
    bank_t b = NO_BANK;
    if (*text) {
        char *list = strchr(text, ':');
        if (!list) {
            return false;
        }
        *list++ = 0;
        if (!string(text, b.name, sizeof(b.name))) {
            return false;
        }
        int knob = 0;
        char *rest;
        for (char *word = strtok_r(list, " \t", &rest); word; word = strtok_r(NULL, " \t", &rest)) {
            int cc = CC_NONE;
            // 120 and up aren't controls: "all notes off" and such
            if (knob == KNOBS || (strcmp(word, "-") && !number(word, 0, 119, &cc))) {
                return false;
            }
            b.cc[knob++] = (int8_t)cc;
        }
    }
    *out = b;
    return true;
}

bool config_line(config_t *c, const char *line)
{
    char copy[256];
    if (!string(line, copy, sizeof(copy))) {
        return false;
    }
    copy[strcspn(copy, "#\r\n")] = 0;
    char *name = copy + strspn(copy, " \t");
    if (!*name) {
        return true;
    }
    char *value = strchr(name, '=');
    if (!value) {
        return false;
    }
    *value++ = 0;
    name[strcspn(name, " \t")] = 0;
    value += strspn(value, " \t");
    for (size_t n = strlen(value); n && strchr(" \t", value[n - 1]); n--) {
        value[n - 1] = 0;
    }

    if (!strcmp(name, "mode")) {
        for (int i = 0; i < (int)(sizeof(kModes) / sizeof(kModes[0])); i++) {
            if (!strcmp(value, kModes[i])) {
                c->mode = (box_mode_t)i;
                return true;
            }
        }
        return false;
    }
    if (!strcmp(name, "ce_channel")) {
        return number(value, 1, 16, &c->ce_channel);
    }
    if (!strncmp(name, "ce_bank", 7) && name[7] >= '1' && name[7] < '1' + BANKS && !name[8]) {
        return bank(value, &c->ce_banks[name[7] - '1']);
    }
    if (!strcmp(name, "repeat_delay_ms")) {
        return number(value, 100, 2000, &c->repeat_delay_ms);
    }
    if (!strcmp(name, "repeat_interval_ms")) {
        return number(value, 5, 1000, &c->repeat_interval_ms);
    }
    if (!strcmp(name, "midi_device")) {
        return string(value, c->midi_device, sizeof(c->midi_device));
    }
    if (!strcmp(name, "encoders")) {
        return (!strcmp(value, "m5stack") || !strcmp(value, "none")) &&
               string(value, c->encoders, sizeof(c->encoders));
    }
    if (!strcmp(name, "i2c_device")) {
        return string(value, c->i2c_device, sizeof(c->i2c_device));
    }
    if (!strcmp(name, "i2c_address")) {
        return number(value, 0x08, 0x77, &c->i2c_address);
    }
    if (!strcmp(name, "encoder_counts_per_click")) {
        return number(value, 1, 8, &c->counts_per_click);
    }
    if (!strcmp(name, "encoder_reverse")) {
        return yes_no(value, &c->encoder_reverse);
    }
    if (!strcmp(name, "log_midi")) {
        return yes_no(value, &c->log_midi);
    }
    return false;
}

int config_load(config_t *c, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return -1;
    }
    int wrong = 0;
    char line[256];
    for (int n = 1; fgets(line, sizeof(line), f); n++) {
        if (!config_line(c, line)) {
            wrong++;
            line[strcspn(line, "\r\n")] = 0;
            LOG("%s line %d is wrong, skipped: %s", path, n, line);
        }
    }
    fclose(f);
    return wrong;
}

void config_print(const config_t *c, FILE *out)
{
    fprintf(out, "mode = %s\nce_channel = %d\n", config_mode_name(c->mode), c->ce_channel);
    for (int i = 0; i < BANKS; i++) {
        const bank_t *b = &c->ce_banks[i];
        fprintf(out, "ce_bank%d =", i + 1);
        if (b->name[0] || bank_used(b)) {
            fprintf(out, " %s:", b->name);
            for (int k = 0; k < KNOBS; k++) {
                b->cc[k] == CC_NONE ? fprintf(out, " -") : fprintf(out, " %d", b->cc[k]);
            }
        }
        fprintf(out, "\n");
    }
    fprintf(out, "repeat_delay_ms = %d\nrepeat_interval_ms = %d\n", c->repeat_delay_ms,
            c->repeat_interval_ms);
    fprintf(out, "midi_device = %s\nencoders = %s\n", c->midi_device, c->encoders);
    fprintf(out, "i2c_device = %s\ni2c_address = 0x%02x\n", c->i2c_device, c->i2c_address);
    fprintf(out, "encoder_counts_per_click = %d\nencoder_reverse = %d\nlog_midi = %d\n",
            c->counts_per_click, c->encoder_reverse, c->log_midi);
}
