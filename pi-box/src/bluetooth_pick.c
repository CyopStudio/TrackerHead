#include "bluetooth_pick.h"

#include <stdio.h>
#include <string.h>

#define APPEARANCE_KEYBOARD 0x03C1

static bool is(const char *a, const char *b)
{
    return !strcmp(a, b);
}

static int read_string(sd_bus_message *m, char *out, size_t size)
{
    const char *s;
    const int r = sd_bus_message_read(m, "v", "s", &s);
    if (r >= 0) {
        snprintf(out, size, "%s", s);
    }
    return r;
}

static int read_bool(sd_bus_message *m, bool *out)
{
    int v = 0;
    const int r = sd_bus_message_read(m, "v", "b", &v);
    *out = v;
    return r;
}

static int read_uuids(sd_bus_message *m, bool *hid)
{
    int r = sd_bus_message_enter_container(m, 'v', "as");
    if (r < 0 || (r = sd_bus_message_enter_container(m, 'a', "s")) < 0) {
        return r;
    }
    const char *uuid;
    while ((r = sd_bus_message_read(m, "s", &uuid)) > 0) {
        // Human Interface Device: Bluetooth LE, Classic
        *hid |= !strncmp(uuid, "00001812-", 9) || !strncmp(uuid, "00001124-", 9);
    }
    if (r < 0 || (r = sd_bus_message_exit_container(m)) < 0) {
        return r;
    }
    return sd_bus_message_exit_container(m);
}

static int read_device(sd_bus_message *m, const char *key, bt_device_t *d)
{
    if (is(key, "Alias")) {
        return read_string(m, d->name, sizeof(d->name));
    }
    if (is(key, "Icon")) {
        return read_string(m, d->icon, sizeof(d->icon));
    }
    if (is(key, "Paired")) {
        return read_bool(m, &d->paired);
    }
    if (is(key, "Trusted")) {
        return read_bool(m, &d->trusted);
    }
    if (is(key, "Connected")) {
        return read_bool(m, &d->connected);
    }
    if (is(key, "Appearance")) {
        return sd_bus_message_read(m, "v", "q", &d->appearance);
    }
    if (is(key, "RSSI")) {
        int16_t v;
        const int r = sd_bus_message_read(m, "v", "n", &v);
        d->rssi = v;
        return r;
    }
    if (is(key, "UUIDs")) {
        return read_uuids(m, &d->hid);
    }
    return sd_bus_message_skip(m, "v");
}

static int read_adapter(sd_bus_message *m, const char *key, bt_objects_t *o)
{
    if (is(key, "Powered")) {
        return read_bool(m, &o->powered);
    }
    if (is(key, "Discovering")) {
        return read_bool(m, &o->discovering);
    }
    return sd_bus_message_skip(m, "v");
}

// a{sv} of one interface
static int read_properties(sd_bus_message *m, bt_objects_t *o, bool adapter, bt_device_t *d)
{
    int r = sd_bus_message_enter_container(m, 'a', "{sv}");
    while (r >= 0 && (r = sd_bus_message_enter_container(m, 'e', "sv")) > 0) {
        const char *key;
        if ((r = sd_bus_message_read(m, "s", &key)) < 0) {
            return r;
        }
        r = adapter ? read_adapter(m, key, o) : d ? read_device(m, key, d) : sd_bus_message_skip(m, "v");
        if (r >= 0) {
            r = sd_bus_message_exit_container(m);
        }
    }
    return r < 0 ? r : sd_bus_message_exit_container(m);
}

int bt_read_objects(sd_bus_message *m, bt_objects_t *o)
{
    memset(o, 0, sizeof(*o));
    int r = sd_bus_message_enter_container(m, 'a', "{oa{sa{sv}}}");
    while (r >= 0 && (r = sd_bus_message_enter_container(m, 'e', "oa{sa{sv}}")) > 0) {
        const char *path;
        if ((r = sd_bus_message_read(m, "o", &path)) < 0 ||
            (r = sd_bus_message_enter_container(m, 'a', "{sa{sv}}")) < 0) {
            return r;
        }
        while ((r = sd_bus_message_enter_container(m, 'e', "sa{sv}")) > 0) {
            const char *interface;
            if ((r = sd_bus_message_read(m, "s", &interface)) < 0) {
                return r;
            }
            bool adapter = false;
            bt_device_t *d = NULL;
            if (is(interface, "org.bluez.Adapter1") && !o->adapter[0]) {
                adapter = true;
                snprintf(o->adapter, sizeof(o->adapter), "%s", path);
            } else if (is(interface, "org.bluez.Device1") && o->count < BT_MAX_DEVICES) {
                d = &o->devices[o->count++];
                snprintf(d->path, sizeof(d->path), "%s", path);
                d->rssi = BT_NO_SIGNAL;
            }
            if ((r = read_properties(m, o, adapter, d)) < 0 ||
                (r = sd_bus_message_exit_container(m)) < 0) {
                return r;
            }
        }
        if (r < 0 || (r = sd_bus_message_exit_container(m)) < 0 ||
            (r = sd_bus_message_exit_container(m)) < 0) {
            return r;
        }
    }
    return r < 0 ? r : sd_bus_message_exit_container(m);
}

bool bt_is_keyboard(const bt_device_t *d)
{
    if (d->appearance == APPEARANCE_KEYBOARD || is(d->icon, "input-keyboard")) {
        return true;
    }
    // Some only say that they are an input device: fine, unless it's a mouse.
    return d->hid && d->appearance == 0 && !d->icon[0];
}

const bt_device_t *bt_paired_keyboard(const bt_objects_t *o)
{
    const bt_device_t *best = NULL;
    for (int i = 0; i < o->count; i++) {
        const bt_device_t *d = &o->devices[i];
        if (d->paired && bt_is_keyboard(d) && (!best || (d->connected && !best->connected))) {
            best = d;
        }
    }
    return best;
}

const bt_device_t *bt_pick_keyboard(const bt_objects_t *o)
{
    const bt_device_t *best = NULL;
    int best_score = 0;
    for (int i = 0; i < o->count; i++) {
        const bt_device_t *d = &o->devices[i];
        if (d->paired || d->rssi == BT_NO_SIGNAL || !bt_is_keyboard(d)) {
            continue;
        }
        // Bluetooth LE first, then the nearest (as the ESP32 box).
        const int score = d->rssi + (d->appearance ? 2000 : 1000);
        if (!best || score > best_score) {
            best = d;
            best_score = score;
        }
    }
    return best;
}
