#include "keyboard.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "evdev_keys.h"
#include "log.h"

typedef struct {
    int fd;
    char node[32]; // event3
    char uniq[64]; // the Bluetooth address
    bool keyboard; // has letters; else a media key part of one
    bool lost;     // events were missed: read the keys again
    hid_keys_t keys;
} input_t;

static input_t s_inputs[KEYBOARD_MAX];
static int s_count;
static bool s_num;
static keyboard_keys_fn s_on_keys;

void keyboard_init(keyboard_keys_fn on_keys)
{
    s_on_keys = on_keys;
}

bool keyboard_connected(void)
{
    for (int i = 0; i < s_count; i++) {
        if (s_inputs[i].keyboard) {
            return true;
        }
    }
    return false;
}

static void report(void)
{
    hid_keys_t all = { 0 };
    for (int i = 0; i < s_count; i++) {
        for (size_t b = 0; b < sizeof(all.bits); b++) {
            all.bits[b] |= s_inputs[i].keys.bits[b];
        }
    }
    s_on_keys(&all);
}

static bool test_bit(const uint8_t *bits, unsigned n)
{
    return bits[n >> 3] >> (n & 7) & 1;
}

static void read_held(input_t *in)
{
    uint8_t held[KEY_MAX / 8 + 1] = { 0 };
    memset(&in->keys, 0, sizeof(in->keys));
    if (ioctl(in->fd, EVIOCGKEY(sizeof(held)), held) < 0) {
        return;
    }
    for (unsigned code = 0; code <= KEY_MAX; code++) {
        if (test_bit(held, code) && evdev_usage(code)) {
            hid_keys_set(&in->keys, evdev_usage(code));
        }
    }
}

static void set_light(const input_t *in)
{
    const struct input_event ev[2] = {
        { .type = EV_LED, .code = LED_NUML, .value = s_num },
        { .type = EV_SYN, .code = SYN_REPORT },
    };
    if (in->keyboard && write(in->fd, ev, sizeof(ev)) < 0 && errno != EINVAL) {
        LOG("keyboard: can't set the Num light: %s", strerror(errno));
    }
}

void keyboard_num_light(bool on)
{
    s_num = on;
    for (int i = 0; i < s_count; i++) {
        set_light(&s_inputs[i]);
    }
}

static bool known(const char *node)
{
    for (int i = 0; i < s_count; i++) {
        if (!strcmp(s_inputs[i].node, node)) {
            return true;
        }
    }
    return false;
}

static bool part_of_known(const char *uniq)
{
    for (int i = 0; i < s_count; i++) {
        if (uniq[0] && s_inputs[i].keyboard && !strcmp(s_inputs[i].uniq, uniq)) {
            return true;
        }
    }
    return false;
}

static bool has_letters(int fd)
{
    uint8_t keys[KEY_MAX / 8 + 1] = { 0 };
    return ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) >= 0 && test_bit(keys, KEY_A) &&
           test_bit(keys, KEY_Z) && test_bit(keys, KEY_SPACE) && test_bit(keys, KEY_ENTER);
}

static bool try_open(const char *node, bool parts)
{
    char path[64], name[128] = "?";
    snprintf(path, sizeof(path), "/dev/input/%.31s", node);
    input_t in = { .fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC) };
    if (in.fd < 0) {
        return false;
    }
    snprintf(in.node, sizeof(in.node), "%.31s", node);
    if (ioctl(in.fd, EVIOCGUNIQ(sizeof(in.uniq) - 1), in.uniq) < 0) {
        in.uniq[0] = 0;
    }
    in.keyboard = has_letters(in.fd);
    if (parts ? !part_of_known(in.uniq) : !in.keyboard) {
        close(in.fd);
        return false;
    }
    if (ioctl(in.fd, EVIOCGRAB, 1) < 0) {
        LOG("keyboard: %s is used by another program: %s", path, strerror(errno));
        close(in.fd);
        return false;
    }
    ioctl(in.fd, EVIOCGNAME(sizeof(name) - 1), name);
    LOG("keyboard: %s connected (%s%s)", name, node, in.keyboard ? "" : ", extra keys");
    // The key that woke it may be down already: it counts as a press.
    read_held(&in);
    s_inputs[s_count++] = in;
    set_light(&in);
    return true;
}

void keyboard_scan(void)
{
    bool found = false;
    // First the keyboards, then their other parts (media keys, power key).
    for (int parts = 0; parts < 2; parts++) {
        DIR *dir = opendir("/dev/input");
        if (!dir) {
            break;
        }
        for (struct dirent *e; (e = readdir(dir)) && s_count < KEYBOARD_MAX;) {
            if (!strncmp(e->d_name, "event", 5) && !known(e->d_name)) {
                found |= try_open(e->d_name, parts);
            }
        }
        closedir(dir);
    }
    if (found) {
        report();
    }
}

int keyboard_poll_fds(struct pollfd *fds)
{
    for (int i = 0; i < s_count; i++) {
        fds[i] = (struct pollfd) { .fd = s_inputs[i].fd, .events = POLLIN };
    }
    return s_count;
}

static void handle(input_t *in, const struct input_event *ev)
{
    if (ev->type == EV_SYN && ev->code == SYN_DROPPED) {
        in->lost = true;
    } else if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
        if (in->lost) {
            in->lost = false;
            read_held(in);
        }
        report(); // once per report, so Ctrl and its key arrive together
    } else if (ev->type == EV_KEY && ev->value != 2 && !in->lost) { // 2 = the kernel's repeat
        const uint8_t usage = evdev_usage(ev->code);
        if (usage && ev->value) {
            hid_keys_set(&in->keys, usage);
        } else if (usage) {
            in->keys.bits[usage >> 3] &= (uint8_t)~(1u << (usage & 7));
        }
    }
}

// False if the device has gone.
static bool read_events(input_t *in)
{
    for (;;) {
        struct input_event ev[32];
        const ssize_t n = read(in->fd, ev, sizeof(ev));
        if (n <= 0) {
            return n < 0 && (errno == EAGAIN || errno == EINTR);
        }
        for (size_t i = 0; i < (size_t)n / sizeof(ev[0]); i++) {
            handle(in, &ev[i]);
        }
    }
}

void keyboard_ready(const struct pollfd *fds, int count)
{
    bool gone = false;
    for (int i = count - 1; i >= 0; i--) { // backwards: removing moves the later ones
        if (fds[i].revents && !read_events(&s_inputs[i])) {
            LOG("keyboard: %s disconnected", s_inputs[i].node);
            close(s_inputs[i].fd);
            s_inputs[i] = s_inputs[--s_count];
            gone = true;
        }
    }
    if (gone) {
        report(); // its keys are up now
    }
}
