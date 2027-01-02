#include "midi_out.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "log.h"

static char s_device[64];
static bool s_log;
static midi_in_fn s_on_byte;
static int s_fd = -1;
static int s_last_error;

void midi_out_init(const char *device, bool log, midi_in_fn on_byte)
{
    s_on_byte = on_byte;
    snprintf(s_device, sizeof(s_device), "%s", device);
    s_log = log;
}

bool midi_out_connected(void)
{
    return s_fd >= 0;
}

int midi_out_fd(void)
{
    return s_fd;
}

static void lost(void)
{
    LOG("MIDI: the Tracker has gone");
    close(s_fd);
    s_fd = -1;
}

static void read_line(const char *path, char *out, size_t size)
{
    FILE *f = fopen(path, "r");
    if (!f || !fgets(out, (int)size, f)) {
        snprintf(out, size, "?");
    }
    out[strcspn(out, "\n")] = 0;
    if (f) {
        fclose(f);
    }
}

static bool open_device(const char *path, const char *what)
{
    const int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (errno != s_last_error) { // tried twice a second: say it once
            s_last_error = errno;
            LOG("MIDI: can't open %s: %s", path, strerror(errno));
        }
        return false;
    }
    s_fd = fd;
    s_last_error = 0;
    LOG("MIDI: connected to %s (%s)", path, what);
    return true;
}

bool midi_out_find(void)
{
    if (s_fd >= 0) {
        return false;
    }
    if (s_device[0]) {
        return access(s_device, F_OK) == 0 && open_device(s_device, "set in the config");
    }
    DIR *dir = opendir("/dev/snd");
    if (!dir) {
        return false; // no sound or MIDI device at all
    }
    int best = INT_MAX;
    for (struct dirent *e; (e = readdir(dir));) {
        int card, device;
        char path[64];
        // Each USB card has its vendor and product number here; others don't.
        if (sscanf(e->d_name, "midiC%dD%d", &card, &device) == 2) {
            snprintf(path, sizeof(path), "/proc/asound/card%d/usbid", card);
            if (access(path, F_OK) == 0 && card * 100 + device < best) {
                best = card * 100 + device;
            }
        }
    }
    closedir(dir);
    if (best == INT_MAX) {
        return false;
    }
    char path[64], id[64], usb[32], what[128];
    snprintf(path, sizeof(path), "/proc/asound/card%d/id", best / 100);
    read_line(path, id, sizeof(id));
    snprintf(path, sizeof(path), "/proc/asound/card%d/usbid", best / 100);
    read_line(path, usb, sizeof(usb));
    snprintf(what, sizeof(what), "%s, USB %s", id, usb);
    snprintf(path, sizeof(path), "/dev/snd/midiC%dD%d", best / 100, best % 100);
    return open_device(path, what);
}

void midi_out_ready(void)
{
    uint8_t data[256];
    while (s_fd >= 0) {
        const ssize_t n = read(s_fd, data, sizeof(data));
        for (ssize_t i = 0; i < n; i++) {
            s_on_byte(data[i]);
        }
        if (n > 0 || (n < 0 && errno == EINTR)) {
            continue;
        }
        if (n < 0 && errno == EAGAIN) {
            return;
        }
        lost();
    }
}

void midi_out_cc(uint8_t channel, uint8_t cc, uint8_t value)
{
    const uint8_t msg[3] = { (uint8_t)(0xB0 | ((channel - 1) & 0x0F)), cc & 0x7F, value & 0x7F };
    if (s_log) {
        LOG("MIDI ch %u CC %u = %u%s", channel, msg[1], msg[2], s_fd < 0 ? " (no Tracker)" : "");
    }
    midi_out_bytes(msg, sizeof(msg));
}

void midi_out_bytes(const uint8_t *data, size_t size)
{
    if (s_fd < 0) {
        return;
    }
    const ssize_t n = write(s_fd, data, size);
    if (n == (ssize_t)size) {
        return;
    }
    if (n < 0 && (errno == ENODEV || errno == EIO || errno == EBADFD)) {
        lost();
    } else if (n >= 0 || errno == EAGAIN) {
        // Full: the Tracker isn't reading. Half a message must not stay behind.
        LOG("MIDI: the Tracker isn't taking messages, one dropped");
        if (n > 0) {
            lost(); // closing empties the buffer; it is opened again at once
        }
    } else {
        LOG("MIDI: %s", strerror(errno));
    }
}
