#include "controllers.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "ble_midi.h"
#include "log.h"

#define BLUEZ "org.bluez"
#define CHARACTERISTIC "org.bluez.GattCharacteristic1"
#define RECONNECT_MS 10000
#define CONNECT_TIMEOUT_US (60 * 1000000ull)
#define SUSTAIN 64

typedef struct {
    char path[BT_PATH_MAX]; // empty: not used
    char name[64];
    int fd; // its MIDI comes in here; -1 if not connected
    bool asking;
    uint8_t notes[16][16]; // those that are down, a bit each
    uint16_t sustain;      // channels whose pedal is down
} controller_t;

static controller_t s_all[CONTROLLERS_MAX];
static controllers_fn s_send;
static bool s_own_cc;
static bool s_connecting; // one at a time
static uint32_t s_connect_at;
static int s_next;

void controllers_init(controllers_fn send, bool own_cc)
{
    s_send = send;
    s_own_cc = own_cc;
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        s_all[i].path[0] = 0;
        s_all[i].fd = -1;
    }
}

// ---------------------------------------------------------------- the messages

static bool ours(const uint8_t *m)
{
    return s_own_cc && m[0] == 0xBF && ((m[1] >= 20 && m[1] <= 22) || (m[1] >= 102 && m[1] <= 117));
}

void controllers_message(int i, const uint8_t *m, size_t size)
{
    controller_t *c = &s_all[i];
    const int channel = m[0] & 0x0F, kind = m[0] & 0xF0;
    if (m[0] >= 0xFE || (kind == 0xB0 && ours(m))) { // "I'm still here", reset
        return;
    }
    if (kind == 0x90 || kind == 0x80) {
        uint8_t *byte = &c->notes[channel][m[1] / 8];
        const uint8_t bit = (uint8_t)(1 << m[1] % 8);
        *byte = (uint8_t)(kind == 0x90 && m[2] ? *byte | bit : *byte & ~bit);
    } else if (kind == 0xB0 && m[1] == SUSTAIN) {
        c->sustain = (uint16_t)(m[2] >= 64 ? c->sustain | 1 << channel : c->sustain & ~(1 << channel));
    }
    s_send(m, size);
}

// Lets go of all that is still down, or it would sound for ever.
void controllers_release(int i)
{
    controller_t *c = &s_all[i];
    for (int channel = 0; channel < 16; channel++) {
        for (int note = 0; note < 128; note++) {
            if (c->notes[channel][note / 8] >> note % 8 & 1) {
                s_send((uint8_t[]) { (uint8_t)(0x80 | channel), (uint8_t)note, 0 }, 3);
            }
        }
        if (c->sustain >> channel & 1) {
            s_send((uint8_t[]) { (uint8_t)(0xB0 | channel), SUSTAIN, 0 }, 3);
        }
    }
    memset(c->notes, 0, sizeof(c->notes));
    c->sustain = 0;
}

static void on_message(void *user, const uint8_t *message, size_t size)
{
    controllers_message((int)(intptr_t)user, message, size);
}

static void end(int i)
{
    controller_t *c = &s_all[i];
    if (c->fd >= 0) {
        LOG("bluetooth: %s has gone", c->name);
        close(c->fd);
        c->fd = -1;
        controllers_release(i);
    }
}

int controllers_poll_fds(struct pollfd fds[CONTROLLERS_MAX])
{
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        fds[i] = (struct pollfd) { .fd = s_all[i].fd, .events = POLLIN };
    }
    return CONTROLLERS_MAX;
}

void controllers_ready(const struct pollfd *fds, int count)
{
    for (int i = 0; i < count; i++) {
        if (fds[i].fd < 0 || !fds[i].revents || fds[i].fd != s_all[i].fd) {
            continue;
        }
        uint8_t packet[512]; // one read is one packet
        ssize_t n;
        while ((n = read(s_all[i].fd, packet, sizeof(packet))) > 0) {
            ble_midi_packet(packet, (size_t)n, on_message, (void *)(intptr_t)i);
        }
        if (n == 0 || fds[i].revents & (POLLHUP | POLLERR)) {
            end(i);
        }
    }
}

// ---------------------------------------------------------------- connecting

static controller_t *find(const char *path)
{
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        if (!strcmp(s_all[i].path, path)) {
            return &s_all[i];
        }
    }
    return NULL;
}

static int nothing(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)m;
    (void)data;
    (void)err;
    return 0;
}

static int got_notify(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)err;
    controller_t *c = data;
    c->asking = false;
    int fd = -1;
    uint16_t mtu;
    const sd_bus_error *e = sd_bus_message_get_error(m);
    if (e || sd_bus_message_read(m, "hq", &fd, &mtu) < 0 || fd < 0) {
        LOG("bluetooth: no MIDI from %s: %s", c->name, e && e->message ? e->message : "?");
        return 0; // the next look tries again
    }
    end((int)(c - s_all));
    c->fd = c->path[0] ? fcntl(fd, F_DUPFD_CLOEXEC, 3) : -1; // the message closes its own
    if (c->fd >= 0) {
        fcntl(c->fd, F_SETFL, O_NONBLOCK);
        LOG("bluetooth: %s connected", c->name);
    }
    return 0;
}

static void open_midi(sd_bus *bus, controller_t *c, const char *path)
{
    // Reading it once tells the controller that somebody is listening.
    sd_bus_call_method_async(bus, NULL, BLUEZ, path, CHARACTERISTIC, "ReadValue", nothing, NULL, "a{sv}", 0);
    c->asking = sd_bus_call_method_async(bus, NULL, BLUEZ, path, CHARACTERISTIC, "AcquireNotify",
                                         got_notify, c, "a{sv}", 0) >= 0;
}

static int connected(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)m;
    (void)data;
    (void)err;
    s_connecting = false; // one that is off ends here too, so nothing is logged
    return 0;
}

static void connect_to(sd_bus *bus, const char *path)
{
    sd_bus_message *m = NULL;
    int r = sd_bus_message_new_method_call(bus, &m, BLUEZ, path, "org.bluez.Device1", "Connect");
    if (r >= 0) {
        r = sd_bus_call_async(bus, NULL, m, connected, NULL, CONNECT_TIMEOUT_US);
    }
    sd_bus_message_unref(m);
    s_connecting = r >= 0;
}

void controllers_look(sd_bus *bus, const bt_objects_t *o, uint32_t now)
{
    bool here[CONTROLLERS_MAX] = { false };
    const bt_device_t *away[CONTROLLERS_MAX];
    int away_count = 0;
    for (int i = 0; i < o->count; i++) {
        const bt_device_t *d = &o->devices[i];
        if (!bt_known_controller(d)) {
            continue;
        }
        controller_t *c = find(d->path);
        if (!c) {
            c = find("");
            if (!c || c->asking) {
                continue;
            }
            snprintf(c->path, sizeof(c->path), "%s", d->path);
        }
        here[c - s_all] = true;
        snprintf(c->name, sizeof(c->name), "%s", d->name);
        const char *midi = bt_midi_path(o, d);
        if (d->connected && midi && c->fd < 0 && !c->asking) {
            open_midi(bus, c, midi);
        } else if (!d->connected) {
            away[away_count++] = d;
        }
    }
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        if (s_all[i].path[0] && !here[i]) { // forgotten
            end(i);
            s_all[i].path[0] = 0;
        }
    }
    if (away_count && !s_connecting && (int32_t)(now - s_connect_at) >= 0) {
        s_connect_at = now + RECONNECT_MS / (uint32_t)away_count;
        connect_to(bus, away[s_next++ % away_count]->path);
    }
}

void controllers_lost_bus(void)
{
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        end(i);
        s_all[i].asking = false;
        s_all[i].path[0] = 0;
    }
    s_connecting = false;
}

// ---------------------------------------------------------------- what there is

int controllers_known(void)
{
    int n = 0;
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        n += s_all[i].path[0] != 0;
    }
    return n;
}

bool controllers_connected(void)
{
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        if (s_all[i].fd >= 0) {
            return true;
        }
    }
    return false;
}

void controllers_text(char *out, size_t size)
{
    int n = 0;
    const char *name = "";
    for (int i = 0; i < CONTROLLERS_MAX; i++) {
        if (s_all[i].fd >= 0) {
            n++;
            name = s_all[i].name;
        }
    }
    if (n == 1) {
        snprintf(out, size, "%s", name);
    } else if (n) {
        snprintf(out, size, "%d connected", n);
    } else {
        snprintf(out, size, "%s", controllers_known() ? "off or asleep" : "none");
    }
}
