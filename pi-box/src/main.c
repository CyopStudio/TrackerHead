// TrackerHead on a Raspberry Pi: a Bluetooth keyboard and eight encoders play
// the Tracker over its USB cable.
// Bluetooth service -> Linux keyboard -> keyboard -> key_typing (key_map) -> midi_out
// encoder unit -> encoders -> knobs -> midi_out
// One thread: everything waits in one poll().
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/signalfd.h>
#include <time.h>
#include <unistd.h>

#include "bluetooth.h"
#include "config.h"
#include "controllers.h"
#include "encoders.h"
#include "key_typing.h"
#include "keyboard.h"
#include "knobs.h"
#include "log.h"
#include "midi_out.h"
#include "tracker_link.h"

#define WIFI_PATH "/var/lib/trackerhead-box/wifi" // "off", or anything else for on
#define NETWORK_PATH "/run/trackerhead/network"   // from the settings page: what it is on
#define STATUS_PATH "/run/trackerhead/status" // for the settings page
#define CONFIG_PATH "/etc/trackerhead.conf"
#define FIND_MS 500 // how often missing hardware is looked for
#define LIGHT_MS 250
#define HOLD_MS 2000        // a knob held while starting turns Wi-Fi on
#define HOLD_WITHIN_MS 60000 // only when the knobs are found this soon after starting
#define FLASH_MS 1500

static config_t s_config;
static typing_t s_typing;
static knobs_t s_knobs;
static encoders_t s_encoders;
static const encoder_driver_t *s_driver;
static encoder_state_t s_encoder_state;
static bool s_encoders_open;
static bool s_wifi_on = true;
static link_t s_link;
static uint32_t s_started_at;
static uint32_t s_flash_until; // all lights white, if s_flash
static bool s_flash;

static uint32_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000);
}

static bool due(uint32_t now, uint32_t *at, uint32_t every)
{
    if ((int32_t)(now - *at) < 0) {
        return false;
    }
    *at = now + every;
    return true;
}

static void sooner(int *wait, uint32_t now, uint32_t at)
{
    const int32_t left = (int32_t)(at - now);
    if (left < *wait) {
        *wait = left < 0 ? 0 : left;
    }
}

static void send_key(key_cc_t msg)
{
    midi_out_cc(TYPING_CHANNEL, msg.cc, msg.value);
}

static void on_turn(int knob, int clicks, uint32_t now)
{
    knobs_turn(&s_knobs, knob, clicks, now);
}

static void on_push(int knob, bool down)
{
    knobs_push(&s_knobs, knob, down);
}

static void on_keys(const hid_keys_t *keys)
{
    if (s_config.mode == MODE_CYCLES) { // CE takes the typing messages for something else
        typing_keys(&s_typing, keys, now_ms());
    }
}

// Types "test" without a keyboard, to check the cable.
static void send_test(void)
{
    if (s_config.mode != MODE_CYCLES) {
        LOG("test message: only in Tracker Cycles mode, CE can't be typed to");
        return;
    }
    LOG("test message%s", midi_out_connected() ? "" : ", but there is no Tracker");
    for (const char *c = "test"; *c; c++) {
        send_key((key_cc_t) { CC_CHAR, (uint8_t)*c });
    }
}

static void first_line(const char *path, char *out, size_t size)
{
    out[0] = 0;
    FILE *f = fopen(path, "r");
    if (f) {
        if (!fgets(out, (int)size, f)) {
            out[0] = 0;
        }
        fclose(f);
    }
    out[strcspn(out, "\n")] = 0;
}

// The settings page's program sees it in the status file and does it.
static void set_wifi(bool on, const char *who)
{
    if (on == s_wifi_on) {
        return;
    }
    s_wifi_on = on;
    LOG("Wi-Fi %s, by %s", on ? "on" : "off", who);
    FILE *f = fopen(WIFI_PATH ".new", "w");
    if (!f) {
        LOG("can't keep that for the next start: %s", strerror(errno));
        return;
    }
    fputs(on ? "on\n" : "off\n", f);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(WIFI_PATH ".new", WIFI_PATH);
}

static void power_off(void)
{
    LOG("the Tracker's menu switches the box off");
    char *const args[] = { "systemctl", "poweroff", NULL };
    extern char **environ;
    pid_t pid;
    const int error = posix_spawnp(&pid, args[0], NULL, NULL, args, environ);
    if (error) {
        LOG("that failed: %s", strerror(error));
    }
}

static void answer_tracker(void)
{
    const char *keyboard = "Bluetooth is off";
    if (keyboard_connected()) {
        keyboard = "connected";
    } else if (bluetooth_status() == BLUETOOTH_SEARCHING) {
        keyboard = "searching";
    } else if (bluetooth_status() == BLUETOOTH_NO_KEYBOARD) {
        keyboard = "none";
    } else if (bluetooth_status() != BLUETOOTH_OFF) {
        keyboard = "off or asleep";
    }
    char network[64] = "-";
    if (s_wifi_on) {
        first_line(NETWORK_PATH, network, sizeof(network));
    }
    char controllers[64] = "searching";
    if (!bluetooth_adding()) {
        controllers_text(controllers, sizeof(controllers));
    }
    uint8_t message[LINK_ANSWER_MAX];
    midi_out_bytes(message, link_answer(message, s_wifi_on, BOX_VERSION, keyboard, network, controllers));
}

static void on_tracker_byte(uint8_t byte)
{
    switch (link_feed(&s_link, byte)) {
    case LINK_ASK: answer_tracker(); break;
    case LINK_WIFI_OFF: set_wifi(false, "the Tracker's menu"); break;
    case LINK_WIFI_ON: set_wifi(true, "the Tracker's menu"); break;
    case LINK_PAIR: bluetooth_forget(); break;
    case LINK_POWER_OFF: power_off(); break;
    case LINK_ADD_CONTROLLER: bluetooth_add_controller(); break;
    case LINK_FORGET_CONTROLLERS: bluetooth_forget_controllers(); break;
    case LINK_NOTHING: break;
    }
}

// Red: no Tracker. Blinking blue: searching for a keyboard. Blue: the keyboard
// isn't here. Green: ready, which only takes a keyboard for Tracker Cycles. Off: the program isn't running.
static uint32_t light_colour(uint32_t now)
{
    if (!midi_out_connected()) {
        return 0x200000;
    }
    if (s_config.mode != MODE_CYCLES || keyboard_connected()) {
        return 0x001000;
    }
    return bluetooth_status() == BLUETOOTH_SEARCHING && now / LIGHT_MS % 2 ? 0 : 0x000020;
}

static void run_encoders(uint32_t now)
{
    static uint32_t find_at, poll_at;
    static uint32_t lights[LIGHTS];
    if (!s_driver) {
        return;
    }
    if (!s_encoders_open) {
        if (!due(now, &find_at, FIND_MS) || !s_driver->open(s_config.i2c_device, s_config.i2c_address)) {
            return;
        }
        s_encoders_open = true;
        poll_at = now;
        memset(lights, 0xFF, sizeof(lights)); // no colour: all are set
        memset(&s_encoder_state, 0, sizeof(s_encoder_state));
        encoders_init(&s_encoders, on_turn, on_push, s_config.counts_per_click,
                      s_config.encoder_reverse);
    }
    if (!due(now, &poll_at, ENCODER_POLL_MS)) {
        return;
    }
    if (!s_driver->read(&s_encoder_state)) {
        LOG("encoders: the unit doesn't answer any more");
        encoders_lost(&s_encoders);
        s_driver->close();
        s_encoders_open = false;
        find_at = now + FIND_MS;
        return;
    }
    encoders_update(&s_encoders, &s_encoder_state, now);
    static bool hold_done;
    if (!hold_done && now - s_started_at > HOLD_WITHIN_MS) {
        hold_done = true;
    }
    if (!hold_done && encoders_held_ms(&s_encoders, now) > HOLD_MS) {
        hold_done = true;
        set_wifi(true, "a knob held at the start");
        s_flash = true;
        s_flash_until = now + FLASH_MS;
    }
    if (s_flash && (int32_t)(now - s_flash_until) >= 0) {
        s_flash = false;
    }
    // One light per reading, so that the knobs never wait for all nine.
    for (int i = 0; s_driver->light && i < LIGHTS; i++) {
        const uint32_t colour = s_flash ? 0x202020 : i == STATUS_LIGHT ? light_colour(now) : knobs_light(&s_knobs, i);
        if (colour != lights[i]) {
            if (s_driver->light(i, colour)) {
                lights[i] = colour;
            }
            break;
        }
    }
}

static void write_status(void)
{
    static const char *const kKeyboard[] = { "off", "searching", "waiting", "connected", "none" };
    static char last[384];
    char text[384], controllers[64];
    controllers_text(controllers, sizeof(controllers));
    for (char *c = controllers; *c; c++) {
        *c = (unsigned char)*c < ' ' ? '?' : *c;
    }
    snprintf(text, sizeof(text), "mode = %s\ntracker = %d\nkeyboard = %s\nencoders = %d\nbank = %d\nwifi = %s\n"
             "controllers = %s\nadding = %d\n",
             config_mode_name(s_config.mode), midi_out_connected(),
             keyboard_connected() ? "connected" : kKeyboard[bluetooth_status()], s_encoders_open,
             s_knobs.bank + 1, s_wifi_on ? "on" : "off", controllers, bluetooth_adding());
    if (!strcmp(text, last)) {
        return;
    }
    strcpy(last, text);
    FILE *f = fopen(STATUS_PATH ".new", "w");
    if (f) {
        fputs(text, f);
        fclose(f);
        rename(STATUS_PATH ".new", STATUS_PATH);
    }
}

// True when it is time to stop.
static bool handle_signal(int fd)
{
    struct signalfd_siginfo info;
    while (read(fd, &info, sizeof(info)) == sizeof(info)) {
        // From the settings page; these two aren't constants, so not in the switch.
        if ((int)info.ssi_signo == SIGRTMIN + 1) {
            bluetooth_add_controller();
            continue;
        }
        if ((int)info.ssi_signo == SIGRTMIN + 2) {
            bluetooth_forget_controllers();
            continue;
        }
        switch (info.ssi_signo) {
        case SIGUSR1: send_test(); break;
        case SIGUSR2: bluetooth_forget(); break;
        default: return true;
        }
    }
    return false;
}

static int open_signals(void)
{
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGTERM);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGUSR1);
    sigaddset(&set, SIGUSR2);
    sigaddset(&set, SIGRTMIN + 1);
    sigaddset(&set, SIGRTMIN + 2);
    sigprocmask(SIG_BLOCK, &set, NULL);
    return signalfd(-1, &set, SFD_NONBLOCK | SFD_CLOEXEC);
}

int main(int argc, char **argv)
{
    config_defaults(&s_config);
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        puts(BOX_VERSION);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--settings")) {
        // For the settings page: prints them all, fails if the file has a mistake.
        const int wrong = config_load(&s_config, argv[2]);
        config_print(&s_config, stdout);
        return wrong > 0;
    }
    const char *path = argc > 1 ? argv[1] : CONFIG_PATH;
    LOG("TrackerHead box %s", BOX_VERSION);
    if (config_load(&s_config, path) < 0) {
        LOG("no %s, using the defaults", path);
    }
    char wifi[8];
    first_line(WIFI_PATH, wifi, sizeof(wifi));
    s_wifi_on = strcmp(wifi, "off") != 0;
    s_started_at = now_ms();
    const int signals = open_signals();
    const int folder = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (signals < 0 || folder < 0) {
        LOG("can't start: %s", strerror(errno));
        return 1;
    }
    inotify_add_watch(folder, "/dev/input", IN_CREATE | IN_ATTRIB);

    midi_out_init(s_config.midi_device, s_config.log_midi, on_tracker_byte);
    typing_init(&s_typing, send_key, (uint32_t)s_config.repeat_delay_ms,
                (uint32_t)s_config.repeat_interval_ms);
    s_typing.num_changed = keyboard_num_light;
    keyboard_init(on_keys);
    controllers_init(midi_out_bytes, s_config.mode != MODE_CE);
    bluetooth_init(s_config.mode == MODE_CYCLES);
    knobs_init(&s_knobs, midi_out_cc, s_config.mode == MODE_CE, s_config.ce_channel, s_config.ce_banks);
    s_driver = encoders_driver(s_config.encoders);
    uint32_t midi_at = now_ms(), scan_at = midi_at;

    for (bool stop = false; !stop;) {
        const uint32_t now = now_ms();
        if (!midi_out_connected() && due(now, &midi_at, FIND_MS) && midi_out_find() &&
            s_config.mode == MODE_CYCLES) {
            // Ctrl may have gone up or down while nobody was listening.
            send_key((key_cc_t) { CC_MODIFIERS, s_typing.sent_modifiers });
        }
        if (!keyboard_connected() && due(now, &scan_at, 4 * FIND_MS)) {
            keyboard_scan();
        }
        run_encoders(now);
        int wait = (int)bluetooth_run(now);
        write_status();
        const uint32_t repeat = typing_poll(&s_typing, now);
        if (repeat != TYPING_IDLE) {
            sooner(&wait, now, now + repeat);
        }
        if (!midi_out_connected()) {
            sooner(&wait, now, midi_at);
        }
        if (!keyboard_connected()) {
            sooner(&wait, now, scan_at);
        }
        if (s_driver) {
            sooner(&wait, now, now + (s_encoders_open ? ENCODER_POLL_MS : FIND_MS));
        }

        struct pollfd fds[4 + KEYBOARD_MAX + CONTROLLERS_MAX] = {
            { .fd = signals, .events = POLLIN },
            { .fd = folder, .events = POLLIN },
            { .fd = midi_out_fd(), .events = POLLIN }, // -1 is skipped
            bluetooth_poll_fd(),
        };
        const int keyboards = keyboard_poll_fds(fds + 4);
        const int controllers = controllers_poll_fds(fds + 4 + keyboards);
        if (poll(fds, (nfds_t)(4 + keyboards + controllers), wait) < 0 && errno != EINTR) {
            LOG("poll: %s", strerror(errno));
            return 1;
        }
        keyboard_ready(fds + 4, keyboards);
        controllers_ready(fds + 4 + keyboards, controllers);
        if (fds[2].revents) {
            midi_out_ready();
        }
        if (fds[1].revents) {
            char events[4096];
            while (read(folder, events, sizeof(events)) > 0) {
            }
            keyboard_scan();
        }
        stop = fds[0].revents && handle_signal(signals);
    }
    LOG("stopping");
    typing_release_all(&s_typing);
    if (s_encoders_open) {
        encoders_lost(&s_encoders);
        if (s_driver->light) {
            for (int i = 0; i < LIGHTS; i++) {
                s_driver->light(i, 0);
            }
        }
        s_driver->close();
    }
    return 0;
}
