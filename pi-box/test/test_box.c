#include <linux/input-event-codes.h>
#include <stdio.h>
#include <string.h>

#include "bluetooth_pick.h"
#include "ble_midi.h"
#include "config.h"
#include "controllers.h"
#include "encoder_m5stack.h"
#include "encoders.h"
#include "evdev_keys.h"
#include "key_typing.h"
#include "knobs.h"
#include "tracker_link.h"

static int s_failed;
#define EXPECT(cond)                                              \
    do {                                                          \
        if (!(cond)) {                                            \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            s_failed++;                                           \
        }                                                         \
    } while (0)

static uint8_t s_sent[256][2];
static int s_count;

static void record(uint8_t cc, uint8_t value)
{
    if (s_count < 256) {
        s_sent[s_count][0] = cc;
        s_sent[s_count++][1] = value;
    }
}

static void record_key(key_cc_t msg)
{
    record(msg.cc, msg.value);
}

static bool sent(int i, uint8_t cc, uint8_t value)
{
    return i < s_count && s_sent[i][0] == cc && s_sent[i][1] == value;
}

// ---------------------------------------------------------------- keys

// Every key the ESP32 box sends must be reachable from Linux, once.
static void test_keys(void)
{
    int seen[256] = { 0 };
    for (unsigned code = 0; code < 1024; code++) {
        seen[evdev_usage(code)]++;
    }
    for (int usage = 1; usage < 256; usage++) {
        key_cc_t msg;
        const bool used = key_map((uint8_t)usage, 0, false, false, &msg) || usage == 0x39 ||
                          usage == 0x53 || usage >= 0xE0;
        // 0x32 is the other name of the \ key: Linux gives both the same code.
        const bool wanted = used && usage != 0x32 && usage <= 0xE7;
        if (seen[usage] != wanted) {
            printf("usage 0x%02x: %d codes\n", usage, seen[usage]);
            s_failed++;
        }
    }
    EXPECT(evdev_usage(KEY_POWER) == 0 && evdev_usage(100000) == 0);

    typing_t t;
    typing_init(&t, record_key, 400, 30);
    hid_keys_t k = { 0 };
    hid_keys_set(&k, evdev_usage(KEY_LEFTSHIFT));
    hid_keys_set(&k, evdev_usage(KEY_2));
    s_count = 0;
    typing_keys(&t, &k, 0);
    EXPECT(s_count == 2 && sent(0, 22, 8) && sent(1, 20, '@'));
}

// ---------------------------------------------------------------- encoders

static uint8_t s_channel;
static knobs_t s_knobs;

static void record_knob(uint8_t channel, uint8_t cc, uint8_t value)
{
    s_channel = channel;
    record(cc, value);
}

static void on_turn(int knob, int clicks, uint32_t now)
{
    knobs_turn(&s_knobs, knob, clicks, now);
}

static void on_push(int knob, bool down)
{
    knobs_push(&s_knobs, knob, down);
}

static void test_ce(void)
{
    config_t c;
    config_defaults(&c);
    knobs_t k;
    knobs_init(&k, record_knob, true, 3, c.ce_banks);
    s_count = 0;
    knobs_turn(&k, 0, 1, 1000);
    knobs_turn(&k, 0, -2, 2000);
    EXPECT(s_count == 2 && s_channel == 3 && sent(0, 7, 65) && sent(1, 7, 63));
    knobs_turn(&k, 0, -1, 2020); // fast
    knobs_turn(&k, 0, -20, 2040);
    EXPECT(sent(2, 7, 58) && sent(3, 7, 0));
    knobs_turn(&k, 3, 1, 3000); // at the end already
    EXPECT(s_count == 5 && sent(4, 1, 127));

    s_count = 0;
    EXPECT(knobs_light(&k, 0) && !knobs_light(&k, 3));
    knobs_push(&k, 3, true);
    knobs_push(&k, 3, false);
    EXPECT(s_count == 0 && k.bank == 3 && knobs_light(&k, 3) && !knobs_light(&k, 0));
    knobs_push(&k, 7, true); // an empty bank
    EXPECT(k.bank == 3);
    knobs_turn(&k, 7, -1, 4000);
    EXPECT(s_count == 1 && sent(0, 78, 109));
    knobs_push(&k, 0, true); // values are kept
    knobs_turn(&k, 0, 1, 5000);
    EXPECT(sent(1, 7, 1));

    // Choices of a few, and a knob that does nothing
    EXPECT(config_line(&c, "ce_bank1 =") && config_line(&c, "ce_bank2 = My own: 9 - 41"));
    knobs_init(&k, record_knob, true, 1, c.ce_banks);
    EXPECT(k.bank == 1);
    s_count = 0;
    knobs_turn(&k, 0, 1, 10);
    knobs_turn(&k, 0, 1, 20);
    knobs_turn(&k, 1, 1, 30);
    knobs_turn(&k, 2, 1, 40);
    knobs_turn(&k, 2, 1, 50);
    EXPECT(s_count == 4 && sent(0, 9, 32) && sent(1, 9, 64) && sent(3, 41, 2));

    for (int i = 0; i < BANKS; i++) {
        memset(c.ce_banks[i].cc, CC_NONE, KNOBS);
    }
    knobs_init(&k, record_knob, true, 1, c.ce_banks);
    knobs_turn(&k, 0, 1, 10);
    EXPECT(s_count == 4);
}

static void test_encoders(void)
{
    config_t c;
    config_defaults(&c);
    knobs_init(&s_knobs, record_knob, false, 1, c.ce_banks);
    encoders_t e;
    encoder_state_t st = { .count = { 100, -5 } };
    encoders_init(&e, on_turn, on_push, 2, false);
    s_count = 0;
    encoders_update(&e, &st, 0); // the totals it starts with are no turns
    EXPECT(s_count == 0);

    st.count[0] += 1; // half a click, then the other half
    encoders_update(&e, &st, 10);
    EXPECT(s_count == 0);
    st.count[0] += 1;
    encoders_update(&e, &st, 20);
    EXPECT(s_count == 1 && sent(0, 102, 65) && s_channel == 16);
    st.count[7] -= 6;
    encoders_update(&e, &st, 30);
    EXPECT(s_count == 2 && sent(1, 109, 61));
    encoders_update(&e, &st, 200);
    EXPECT(s_count == 2);

    // A click with a count missing is a click, once it rests.
    s_count = 0;
    st.count[1] += 1;
    encoders_update(&e, &st, 300);
    encoders_update(&e, &st, 399);
    EXPECT(s_count == 0);
    encoders_update(&e, &st, 400);
    EXPECT(s_count == 1 && sent(0, 103, 65));
    encoders_update(&e, &st, 600);
    EXPECT(s_count == 1);
    // A count missing in a longer turn adds nothing, and doesn't shift the next click.
    st.count[1] -= 5;
    encoders_update(&e, &st, 700);
    encoders_update(&e, &st, 900);
    EXPECT(s_count == 2 && sent(1, 103, 62));
    st.count[1] += 2;
    encoders_update(&e, &st, 1000);
    EXPECT(s_count == 3 && sent(2, 103, 65));
    // A knob that is only nudged and falls back
    st.count[1] += 1;
    encoders_update(&e, &st, 1200);
    st.count[1] -= 1;
    encoders_update(&e, &st, 1210);
    encoders_update(&e, &st, 1400);
    EXPECT(s_count == 3);

    // Push, turn, let go: in that order, though read together.
    s_count = 0;
    st.pushed = 1 << 2;
    encoders_update(&e, &st, 2000);
    EXPECT(s_count == 0); // a contact that bounces isn't a push
    st.count[2] += 2;
    encoders_update(&e, &st, 2010);
    EXPECT(s_count == 2 && sent(0, 112, 127) && sent(1, 104, 65));
    st.pushed = 0;
    encoders_update(&e, &st, 2020);
    st.pushed = 1 << 2;
    encoders_update(&e, &st, 2030);
    st.pushed = 0;
    encoders_update(&e, &st, 2040);
    EXPECT(s_count == 2);
    st.count[2] -= 2;
    encoders_update(&e, &st, 2050);
    EXPECT(s_count == 4 && sent(2, 104, 63) && sent(3, 112, 0));

    // The unit restarts: its total is 0 again. Nothing turns.
    st.count[3] = 5000;
    encoders_init(&e, on_turn, on_push, 2, true);
    encoders_update(&e, &st, 3000);
    st.count[3] = 0;
    s_count = 0;
    encoders_update(&e, &st, 3010);
    EXPECT(s_count == 0);
    st.count[3] = INT32_MIN; // and a total that wraps
    encoders_update(&e, &st, 3020);
    st.count[3] = INT32_MAX - 1;
    encoders_update(&e, &st, 3030);
    EXPECT(s_count == 1 && sent(0, 105, 65)); // -2, reversed

    // Held since the start: counted, not sent, until it is let go
    st.pushed = 0x02;
    encoders_init(&e, on_turn, on_push, 2, false);
    s_count = 0;
    encoders_update(&e, &st, 100);
    st.count[1] += 4;
    encoders_update(&e, &st, 110);
    encoders_update(&e, &st, 2200);
    EXPECT(s_count == 0 && encoders_held_ms(&e, 2200) > 2000);
    st.pushed = 0;
    encoders_update(&e, &st, 2210);
    EXPECT(s_count == 0 && encoders_held_ms(&e, 2210) == 0);
    st.pushed = 0x02;
    encoders_update(&e, &st, 2220);
    encoders_update(&e, &st, 2230);
    EXPECT(s_count == 1 && sent(0, 111, 127) && encoders_held_ms(&e, 2230) == 0);
    st.pushed = 0;
    encoders_update(&e, &st, 2240);
    encoders_update(&e, &st, 2250);
    EXPECT(s_count == 2);

    st.pushed = 0x81;
    encoders_update(&e, &st, 3040);
    encoders_update(&e, &st, 3050);
    s_count = 0;
    encoders_lost(&e);
    EXPECT(s_count == 2 && sent(0, 110, 0) && sent(1, 117, 0));
}

// ---------------------------------------------------------------- the M5Stack unit
// Behaves as its firmware source does: the answer is prepared when a write has
// ended, one counter at a time, and 0x61 is cleared by reading it.

static struct {
    uint8_t version;
    int32_t count[8];
    uint8_t up[8];
    uint8_t changed;
    uint8_t out[16];
    int out_size;
    uint8_t light[LIGHTS][3];
    int messages;
    bool gone;
    int misread; // the so-manieth counter read from now on is wrong
} s_unit;

static void prepare(const void *data, int size)
{
    memcpy(s_unit.out, data, (size_t)size);
    s_unit.out_size = size;
}

static bool unit_write(const uint8_t *data, int size)
{
    s_unit.messages++;
    if (s_unit.gone) {
        return false;
    }
    const uint8_t reg = data[0];
    if (size == 1 && reg < 0x20) {
        prepare(&s_unit.count[reg / 4], 4);
        if (s_unit.misread && --s_unit.misread == 0) {
            s_unit.out[0] ^= 0x10;
        }
    } else if (size == 1 && reg >= 0x50 && reg < 0x58) {
        prepare(&s_unit.up[reg - 0x50], s_unit.version >= 2 ? 0x58 - reg : 1);
    } else if (size == 1 && reg == 0x61 && s_unit.version >= 2) {
        prepare(&s_unit.changed, 1);
        s_unit.changed = 0;
    } else if (size == 4 && reg >= 0x70 && reg <= 0x88) {
        memcpy(s_unit.light[(reg - 0x70) / 3], data + 1, 3);
    } else if (size == 1 && reg == 0xFE) {
        prepare(&s_unit.version, 1);
    } else {
        EXPECT(!"a message the unit doesn't know");
    }
    return true;
}

static bool unit_read(uint8_t *data, int size)
{
    s_unit.messages++;
    if (s_unit.gone) {
        return false;
    }
    EXPECT(size <= s_unit.out_size);
    memcpy(data, s_unit.out, (size_t)size);
    return true;
}

static void test_m5stack(uint8_t version)
{
    static const m5_bus_t bus = { unit_write, unit_read };
    encoder_state_t st = { 0 };
    memset(&s_unit, 0, sizeof(s_unit));
    memset(s_unit.up, 1, sizeof(s_unit.up));
    s_unit.version = version;
    s_unit.count[6] = -300;
    EXPECT(m5_start(&bus));
    EXPECT(m5_read(&st) && st.count[6] == -300 && st.pushed == 0);

    s_unit.count[1] += 3;
    s_unit.changed = 1 << 1;
    s_unit.up[0] = s_unit.up[7] = 0;
    EXPECT(m5_read(&st) && st.count[1] == 3 && st.pushed == 0x81);

    s_unit.count[4] = 2; // the change flag got lost
    for (int i = 0; i < 8; i++) {
        EXPECT(m5_read(&st));
    }
    EXPECT(st.count[4] == 2);

    for (int i = 1; i <= 10; i++) { // a counter misread on the bus never shows
        s_unit.changed = 0xFF;
        s_unit.misread = i;
        EXPECT(m5_read(&st));
        EXPECT(!memcmp(st.count, s_unit.count, sizeof(st.count)));
    }
    s_unit.misread = 0;

    s_unit.messages = 0;
    EXPECT(m5_read(&st));
    EXPECT(version < 2 || s_unit.messages == 6); // about 2.5 ms at 100 kHz

    EXPECT(m5_light(STATUS_LIGHT, 0x102030) && s_unit.light[8][0] == 0x10 && s_unit.light[8][2] == 0x30);
    EXPECT(m5_light(1, 0x405060) && s_unit.light[1][1] == 0x50 && !s_unit.light[0][0]);

    s_unit.gone = true;
    int reads = 0;
    while (m5_read(&st) && reads < 100) {
        reads++;
    }
    EXPECT(reads == 9 && st.count[6] == -300 && st.pushed == 0x81);
    EXPECT(!m5_start(&bus));
}

// ---------------------------------------------------------------- settings, Bluetooth

static void test_config(void)
{
    config_t c;
    config_defaults(&c);
    EXPECT(config_line(&c, "\r\n") && config_line(&c, "  # a comment\n"));
    EXPECT(config_line(&c, "repeat_delay_ms = 250   # faster\r\n") && c.repeat_delay_ms == 250);
    EXPECT(config_line(&c, "i2c_address=0x42") && c.i2c_address == 0x42);
    EXPECT(config_line(&c, "midi_device = /dev/snd/midiC2D0 ") && !strcmp(c.midi_device, "/dev/snd/midiC2D0"));
    EXPECT(config_line(&c, "midi_device =") && !c.midi_device[0]);
    EXPECT(config_line(&c, "encoder_reverse = 1") && c.encoder_reverse);
    EXPECT(!config_line(&c, "repeat_delay_ms = fast") && !config_line(&c, "repeat_delay_ms = 1"));
    EXPECT(!config_line(&c, "encoders = adafruit") && !strcmp(c.encoders, "m5stack"));
    EXPECT(!config_line(&c, "colour = 1") && !config_line(&c, "hello"));
    EXPECT(c.repeat_delay_ms == 250);

    config_t shipped, defaults; // the file that is installed says what the defaults are
    config_defaults(&defaults);
    memset(&shipped, 0, sizeof(shipped));
    EXPECT(config_load(&shipped, "../install/trackerhead.conf") == 0);
    EXPECT(!memcmp(&shipped, &defaults, sizeof(shipped)));

    // What is printed is read back the same.
    EXPECT(config_line(&c, "mode = ce") && c.mode == MODE_CE && config_line(&c, "ce_channel = 16"));
    EXPECT(config_line(&c, "ce_bank5 = Two words: 0 - 119") && c.ce_banks[4].cc[2] == 119);
    EXPECT(!strcmp(c.ce_banks[4].name, "Two words") && c.ce_banks[4].cc[1] == CC_NONE);
    EXPECT(!config_line(&c, "ce_bank5 = X: 120") && !config_line(&c, "ce_bank5 = X 1"));
    EXPECT(!config_line(&c, "ce_bank5 = X: 1 2 3 4 5 6 7 8 9") && !config_line(&c, "ce_bank9 ="));
    EXPECT(c.ce_banks[4].cc[0] == 0 && !config_line(&c, "mode = mk2") && !config_line(&c, "ce_channel = 0"));
    EXPECT(config_line(&c, "mode = 303") && c.mode == MODE_303);
    EXPECT(!strcmp(config_mode_name(c.mode), "303") && config_line(&c, "mode = ce"));
    FILE *f = fopen("build.conf", "w");
    config_print(&c, f);
    fclose(f);
    config_t again;
    config_defaults(&again);
    EXPECT(config_load(&again, "build.conf") == 0);
    remove("build.conf");
    for (int i = 0; i < BANKS; i++) {
        EXPECT(!strcmp(c.ce_banks[i].name, again.ce_banks[i].name));
        EXPECT(!memcmp(c.ce_banks[i].cc, again.ce_banks[i].cc, KNOBS));
    }
    EXPECT(again.mode == MODE_CE && again.ce_channel == 16 && again.repeat_delay_ms == 250);
}

static link_command_t feed(link_t *l, const char *bytes, int size)
{
    link_command_t got = LINK_NOTHING;
    for (int i = 0; i < size; i++) {
        const link_command_t c = link_feed(l, (uint8_t)bytes[i]);
        got = c ? c : got;
    }
    return got;
}
#define FEED(text) feed(&l, text, sizeof(text) - 1)

static void test_link(void)
{
    link_t l = { 0 };
    EXPECT(FEED("\xF0\x7DTH\x01\xF7") == LINK_ASK);
    EXPECT(FEED("\x90\x40\x7F\xF0\x7DT\xF8H\x02\x01\xFE\x00\xF7") == LINK_WIFI_OFF);
    EXPECT(FEED("\xF0\x7DTH\x02\x01\x01\xF7") == LINK_WIFI_ON);
    EXPECT(FEED("\xF0\x7DTH\x02\x02\x01\xF7") == LINK_PAIR);
    EXPECT(FEED("\xF0\x7DTH\x02\x03\x01\xF7") == LINK_POWER_OFF);
    EXPECT(FEED("\xF0\x7DTH\x02\x04\x01\xF7") == LINK_ADD_CONTROLLER);
    EXPECT(FEED("\xF0\x7DTH\x02\x04\x00\xF7") == LINK_FORGET_CONTROLLERS);
    // cut, mixed with notes, too long, someone else's, unknown
    EXPECT(FEED("\xF0\x7DTH\x02\x03\x90\x01\xF7") == LINK_NOTHING);
    EXPECT(FEED("\x7DTH\x01\xF7") == LINK_NOTHING);
    EXPECT(FEED("\xF0\x7DTH\x02\x03\x01\x01\xF7") == LINK_NOTHING);
    EXPECT(FEED("\xF0\x7DTH\x02\x03\x01\x01\x01\x01\xF7") == LINK_NOTHING);
    EXPECT(FEED("\xF0\x7ETH\x01\xF7") == LINK_NOTHING);
    EXPECT(FEED("\xF0\x7DTH\x02\x03\x00\xF7\xF0\x7DTH\x02\x09\x01\xF7") == LINK_NOTHING);
    EXPECT(FEED("\xF0\x7D\xF0\x7DTH\x01\xF7") == LINK_ASK);

    uint8_t out[LINK_ANSWER_MAX];
    const char want[] = "\xF0\x7DTH\x41\x01" "1.0\0on\0Caf??\0none\0\xF7";
    EXPECT(link_answer(out, true, "1.0", "on", "Caf\xC3\xA9", "none") == sizeof(want) - 1);
    EXPECT(!memcmp(out, want, sizeof(want) - 1));
    const char *all = "123456789012345678901234567890";
    EXPECT(link_answer(out, false, all, all, all, all) == 6 + 4 * 24 + 1);
}

static void test_pick(void)
{
    static bt_objects_t o = {
        .devices = {
            { .path = "mouse", .appearance = 0x03C2, .icon = "input-mouse", .hid = true, .rssi = -20 },
            { .path = "phone", .icon = "phone", .rssi = -30 },
            { .path = "unseen", .appearance = 0x03C1, .rssi = BT_NO_SIGNAL },
            { .path = "classic", .icon = "input-keyboard", .rssi = -30 },
            { .path = "le", .appearance = 0x03C1, .hid = true, .rssi = -80 },
            { .path = "bare", .hid = true, .rssi = -20 },
        },
        .count = 6,
    };
    EXPECT(!strcmp(bt_pick_keyboard(&o)->path, "le"));
    o.devices[4].rssi = BT_NO_SIGNAL;
    EXPECT(!strcmp(bt_pick_keyboard(&o)->path, "bare"));
    o.devices[5].paired = true;
    EXPECT(!strcmp(bt_pick_keyboard(&o)->path, "classic"));
    EXPECT(!strcmp(bt_paired_keyboard(&o)->path, "bare"));
    o.devices[3].paired = o.devices[3].connected = true;
    EXPECT(!strcmp(bt_paired_keyboard(&o)->path, "classic"));
    EXPECT(!bt_pick_keyboard(&o));
}

static uint8_t s_midi[256];
static size_t s_midi_size;

static void take(const uint8_t *m, size_t size)
{
    EXPECT(s_midi_size + size <= sizeof(s_midi));
    memcpy(s_midi + s_midi_size, m, size);
    s_midi_size += size;
}

static void take_ble(void *user, const uint8_t *m, size_t size)
{
    (void)user;
    take(m, size);
}

static bool took(const char *bytes, size_t size)
{
    const bool same = s_midi_size == size && !memcmp(s_midi, bytes, size);
    s_midi_size = 0;
    return same;
}
#define TOOK(text) took(text, sizeof(text) - 1)
#define PACKET(text) ble_midi_packet((const uint8_t *)text, sizeof(text) - 1, take_ble, NULL)

static void test_ble_midi(void)
{
    PACKET("\x80\x81\x90\x40\x7F"); // one note
    EXPECT(TOOK("\x90\x40\x7F"));
    // running status without and with a time, program change, two messages
    PACKET("\x80\x81\x90\x40\x7F\x41\x7E\x82\x42\x7D\x83\xC1\x05\x84\xB0\x01\x02");
    EXPECT(TOOK("\x90\x40\x7F\x90\x41\x7E\x90\x42\x7D\xC1\x05\xB0\x01\x02"));
    PACKET("\x80\x81\x90\x40\x7F\x82\xF8\x83\x41\x01"); // clock doesn't end running status
    EXPECT(TOOK("\x90\x40\x7F\xF8\x90\x41\x01"));
    // SysEx over two packets, with a clock inside, then a note
    PACKET("\x80\x81\xF0\x7E\x01\x02\x82\xF8");
    PACKET("\x80\x03\x04\x83\xF7\x84\x80\x40\x00");
    EXPECT(TOOK("\xF8\x80\x40\x00"));
    PACKET("\x80\x81\xF2\x01\x02\x82\xE0\x00\x40"); // song position is dropped
    EXPECT(TOOK("\xE0\x00\x40"));
    // cut and broken ones
    PACKET("\x80");
    PACKET("\x80\x81");
    PACKET("\x80\x81\x90\x40");
    PACKET("\x80\x81\x90\x40\x91\x40\x01");
    PACKET("\x01\x81\x90\x40\x7F");
    PACKET("\x80\x40\x41\x42");
    EXPECT(TOOK(""));
}

static void play(const char *m, size_t size)
{
    controllers_message(1, (const uint8_t *)m, size);
}
#define PLAY(text) play(text, sizeof(text) - 1)

static void test_controllers(void)
{
    controllers_init(take, true);
    PLAY("\xBF\x14\x41"); // could type
    PLAY("\xBF\x66\x41"); // could turn a knob
    PLAY("\xFE");
    EXPECT(TOOK(""));
    PLAY("\xBF\x17\x41");
    PLAY("\xB0\x14\x41");
    PLAY("\xF8");
    EXPECT(TOOK("\xBF\x17\x41\xB0\x14\x41\xF8"));
    PLAY("\x92\x40\x7F");
    PLAY("\x92\x41\x7F");
    PLAY("\x92\x41\x00");
    PLAY("\x93\x7F\x01");
    PLAY("\xB3\x40\x7F");
    s_midi_size = 0;
    controllers_release(1); // what is down when it goes
    EXPECT(TOOK("\x82\x40\x00\x83\x7F\x00\xB3\x40\x00"));
    controllers_release(1);
    EXPECT(TOOK(""));
    controllers_init(take, false); // CE has no typing
    PLAY("\xBF\x14\x41");
    EXPECT(TOOK("\xBF\x14\x41"));
    char text[16];
    controllers_text(text, sizeof(text));
    EXPECT(!strcmp(text, "none"));
}

static void test_pick_controller(void)
{
    static bt_objects_t o = {
        .devices = {
            { .path = "/a/kb", .appearance = 0x03C1, .hid = true, .midi = true, .rssi = -10 },
            { .path = "/a/dev_1", .midi = true, .rssi = -60 },
            { .path = "/a/dev_12", .midi = true, .hid = true, .rssi = -40 },
        },
        .count = 3,
        .midi = { "/a/dev_12/service1/char2" },
        .midi_count = 1,
    };
    EXPECT(!strcmp(bt_pick_controller(&o)->path, "/a/dev_12"));
    o.devices[2].trusted = true;
    EXPECT(bt_known_controller(&o.devices[2]) && !bt_known_controller(&o.devices[1]));
    EXPECT(!strcmp(bt_pick_controller(&o)->path, "/a/dev_1"));
    EXPECT(!strcmp(bt_pick_keyboard(&o)->path, "/a/kb"));
    EXPECT(bt_midi_path(&o, &o.devices[2]) && !bt_midi_path(&o, &o.devices[1]));
}

int main(void)
{
    test_ble_midi();
    test_controllers();
    test_pick_controller();
    test_keys();
    test_encoders();
    test_ce();
    test_m5stack(1);
    test_m5stack(3);
    test_config();
    test_link();
    test_pick();
    printf(s_failed ? "%d checks FAILED\n" : "all tests passed\n", s_failed);
    return s_failed != 0;
}
