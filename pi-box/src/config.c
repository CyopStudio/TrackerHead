#include "config.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"

void config_defaults(config_t *c)
{
    *c = (config_t) {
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

bool config_load(config_t *c, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return false;
    }
    char line[256];
    for (int n = 1; fgets(line, sizeof(line), f); n++) {
        if (!config_line(c, line)) {
            line[strcspn(line, "\r\n")] = 0;
            LOG("%s line %d is wrong, skipped: %s", path, n, line);
        }
    }
    fclose(f);
    return true;
}
