#include <stdio.h>
#include <string.h>

#include "key_typing.h"

static int s_failed;
#define EXPECT(cond)                                              \
    do {                                                          \
        if (!(cond)) {                                            \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            s_failed++;                                           \
        }                                                         \
    } while (0)

// The standard boot keyboard, without a report ID.
static const uint8_t kBoot[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
    0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01,
    0x75, 0x03, 0x91, 0x01, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07,
    0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0,
};

// Report 1: modifiers + a bitmap of usages 0x04-0x73. Report 2: media keys.
static const uint8_t kNkro[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x19, 0x04, 0x29, 0x73,
    0x95, 0x70, 0x81, 0x02, 0xC0, 0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x02, 0x19,
    0x00, 0x2A, 0x3C, 0x02, 0x15, 0x00, 0x26, 0x3C, 0x02, 0x95, 0x01, 0x75, 0x10, 0x81,
    0x00, 0xC0,
};

// The Redragon Pollux Pro over BLE ("BT5.0 Keyboard", logged 2026-12-27).
// Report 1: modifiers + five keys. Report 2: a bitmap of usages 0x00-0x9F.
static const uint8_t kPollux[] = {
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x05,
    0x75, 0x08, 0x15, 0x00, 0x26, 0xff, 0x00, 0x05, 0x07, 0x19, 0x00, 0x29, 0xff, 0x81, 0x00, 0x05,
    0xff, 0x09, 0x03, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02, 0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19,
    0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0xc0, 0x05, 0x01, 0x09, 0x06,
    0xa1, 0x01, 0x85, 0x02, 0x05, 0x07, 0x15, 0x00, 0x25, 0x01, 0x19, 0x00, 0x29, 0x9f, 0x95, 0xa0,
    0x75, 0x01, 0x81, 0x02, 0xc0, 0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01, 0x85, 0x03, 0x15, 0x00, 0x26,
    0x80, 0x03, 0x19, 0x00, 0x2a, 0x80, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00, 0xc0, 0x05, 0x01,
    0x09, 0x80, 0xa1, 0x01, 0x85, 0x04, 0x19, 0x81, 0x29, 0x83, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01,
    0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x01, 0xc0,
};

static key_cc_t s_sent[256];
static size_t s_count;

static void record(key_cc_t msg)
{
    if (s_count < 256) {
        s_sent[s_count++] = msg;
    }
}

static bool sent(size_t i, uint8_t cc, uint8_t value)
{
    return i < s_count && s_sent[i].cc == cc && s_sent[i].value == value;
}

static hid_keys_t keys(const char *usages)
{
    hid_keys_t k = { 0 };
    for (; *usages; usages++) {
        hid_keys_set(&k, (uint8_t)*usages);
    }
    return k;
}

static void test_boot_report(void)
{
    hid_layout_t l = { 0 };
    hid_keys_t k;
    hid_layout_add(&l, 0, kBoot, sizeof(kBoot));
    EXPECT(l.count == 2);
    const uint8_t report[8] = { 0x02, 0, 0x04, 0x1F, 0, 0, 0, 0 };
    EXPECT(hid_report_keys(&l, 0, 0, report, 8, &k) == HID_REPORT_KEYS);
    EXPECT(hid_keys_has(&k, 0xE1) && hid_keys_has(&k, 0x04) && hid_keys_has(&k, 0x1F));
    EXPECT(!hid_keys_has(&k, 0xE0) && !hid_keys_has(&k, 0x05) && !hid_keys_has(&k, 0));
    const uint8_t rollover[8] = { 0, 0, 1, 1, 1, 1, 1, 1 };
    EXPECT(hid_report_keys(&l, 0, 0, rollover, 8, &k) == HID_REPORT_ROLLOVER);
    EXPECT(hid_report_keys(&l, 0, 5, report, 8, &k) == HID_REPORT_NOT_KEYS);
    EXPECT(hid_report_keys(&l, 1, 0, report, 8, &k) == HID_REPORT_NOT_KEYS);
    EXPECT(hid_report_keys(&l, 0, 0, report, 3, &k) == HID_REPORT_KEYS); // short
    EXPECT(hid_keys_has(&k, 0x04) && !hid_keys_has(&k, 0x1F));
}

static void test_nkro_report(void)
{
    hid_layout_t l = { 0 };
    hid_keys_t k;
    hid_layout_add(&l, 0, kNkro, sizeof(kNkro));
    EXPECT(l.count == 2);
    uint8_t report[15] = { 0x01 }; // left Ctrl
    report[1] = 0x01;              // 0x04, a
    report[1 + (0x52 - 4) / 8] |= 1 << ((0x52 - 4) % 8);
    EXPECT(hid_report_keys(&l, 0, 1, report, sizeof(report), &k) == HID_REPORT_KEYS);
    EXPECT(hid_keys_has(&k, 0xE0) && hid_keys_has(&k, 0x04) && hid_keys_has(&k, 0x52));
    EXPECT(!hid_keys_has(&k, 0x05));
    EXPECT(hid_report_keys(&l, 0, 2, report, 2, &k) == HID_REPORT_NOT_KEYS);
}

static void test_merged_reports(void)
{
    hid_layout_t l = { 0 };
    hid_state_t state = { 0 };
    hid_keys_t all;
    hid_layout_add(&l, 0, kBoot, sizeof(kBoot));
    hid_layout_add(&l, 1, kNkro, sizeof(kNkro));
    const uint8_t boot[8] = { 0x02, 0, 0x04 };
    const uint8_t nkro[15] = { 0, 0x02 }; // b
    const uint8_t none[15] = { 0 };
    EXPECT(hid_state_update(&state, &l, 0, 0, boot, 8, &all));
    EXPECT(hid_state_update(&state, &l, 1, 1, nkro, 15, &all));
    EXPECT(hid_keys_has(&all, 0xE1) && hid_keys_has(&all, 0x04) && hid_keys_has(&all, 0x05));
    EXPECT(!hid_state_update(&state, &l, 1, 2, none, 2, &all)); // media keys
    EXPECT(hid_state_update(&state, &l, 0, 0, none, 8, &all));
    EXPECT(!hid_keys_has(&all, 0x04) && hid_keys_has(&all, 0x05));
}

static void test_pollux(void)
{
    hid_layout_t l = { 0 };
    hid_state_t state = { 0 };
    hid_keys_t all;
    typing_t t;
    typing_init(&t, record, 400, 30);
    s_count = 0;
    hid_layout_add(&l, 0, kPollux, sizeof(kPollux));
    EXPECT(sizeof(kPollux) == 153 && l.count == 3);
    // As logged: g, then "01" (rollover) reports that type nothing, then u.
    const uint8_t usages[] = { 0x0A, 0, 1, 0, 1, 0, 1, 0, 0x18 };
    for (size_t i = 0; i < sizeof(usages); i++) {
        const uint8_t report[8] = { 0, 0, usages[i] };
        const bool ok = hid_state_update(&state, &l, 0, 1, report, 8, &all);
        EXPECT(ok == (usages[i] != 1));
        if (ok) {
            typing_keys(&t, &all, (uint32_t)i);
        }
    }
    EXPECT(s_count == 2 && sent(0, CC_CHAR, 'g') && sent(1, CC_CHAR, 'u'));
    // A sixth key arrives in the bitmap.
    const uint8_t extra[20] = { 0x10 };
    EXPECT(hid_state_update(&state, &l, 0, 2, extra, 20, &all));
    EXPECT(hid_keys_has(&all, 0x18) && hid_keys_has(&all, 0x04));
}

// Cut-off and random descriptors must not read out of bounds (run with ASan).
static void test_bad_descriptors(void)
{
    uint32_t seed = 1;
    const uint8_t report[64] = { 0xFF, 0x55 };
    for (int n = 0; n < 200000; n++) {
        uint8_t desc[48];
        const size_t len = n % (sizeof(desc) + 1);
        for (size_t i = 0; i < len; i++) {
            seed = seed * 1664525u + 1013904223u;
            desc[i] = (n & 1) ? kNkro[i] : (uint8_t)(seed >> 24);
            if ((seed >> 16 & 15) == 0) {
                desc[i] = (uint8_t)(seed >> 8);
            }
        }
        hid_layout_t l = { 0 };
        hid_keys_t k;
        hid_layout_add(&l, 0, desc, len);
        EXPECT(l.count <= HID_MAX_FIELDS);
        for (size_t f = 0; f < l.count; f++) {
            hid_report_keys(&l, 0, l.fields[f].report_id, report, n % 65, &k);
        }
    }
}

static uint8_t value_of(uint8_t usage, uint8_t mods, bool caps, uint8_t cc)
{
    key_cc_t m;
    return key_map(usage, mods, caps, false, &m) && m.cc == cc ? m.value : 0;
}

static void test_map(void)
{
    // Every key of a US keyboard, in usage order.
    const char *plain = "abcdefghijklmnopqrstuvwxyz1234567890\r\x1b\b\t -=[]\\\\;'`,./";
    const char *shifted = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x1b\b\t _+{}||:\"~<>?";
    EXPECT(strlen(plain) == 0x38 - 0x04 + 1 && strlen(shifted) == strlen(plain));
    for (int i = 0; plain[i]; i++) {
        EXPECT(value_of((uint8_t)(4 + i), 0, false, CC_CHAR) == plain[i]);
        EXPECT(value_of((uint8_t)(4 + i), 0x20, false, CC_CHAR) == shifted[i]);
    }
    EXPECT(value_of(0x1F, 0x02, false, CC_CHAR) == 64); // Shift+2 = @
    EXPECT(value_of(0x04, 0, true, CC_CHAR) == 'A');    // Caps Lock
    EXPECT(value_of(0x04, 0x02, true, CC_CHAR) == 'a');
    EXPECT(value_of(0x1E, 0, true, CC_CHAR) == '1');
    EXPECT(value_of(0x06, 0x01, false, CC_CHAR) == 'c'); // Ctrl+C
    EXPECT(value_of(0x4C, 0, false, CC_CHAR) == 127);
    const uint8_t nav[] = { 0x52, 0x51, 0x50, 0x4F, 0x4A, 0x4D, 0x4B, 0x4E };
    for (int i = 0; i < 8; i++) {
        EXPECT(value_of(nav[i], 0, false, CC_NAV) == i + 1);
    }
    EXPECT(value_of(0x3A, 0, false, CC_NAV) == 16 && value_of(0x45, 0, false, CC_NAV) == 27);
    EXPECT(value_of(0x49, 0, false, CC_NAV) == 9); // Insert
    EXPECT(key_map_modifiers(0x02) == 8 && key_map_modifiers(0x21) == 9); // Shift, Ctrl+Shift
    EXPECT(key_map_modifiers(0x01) == 1 && key_map_modifiers(0x40) == 2);
    EXPECT(key_map_modifiers(0x88) == 4 && key_map_modifiers(0x22) == 8);
}

static bool s_light;
static void light(bool on)
{
    s_light = on;
}

static void test_numpad(void)
{
    typing_t t;
    typing_init(&t, record, 400, 30);
    t.num_changed = light;
    const char *pad = "\x54\x55\x56\x57\x59\x5A\x5B\x5C\x5D\x5E\x5F\x60\x61\x62\x63";
    const uint8_t tracks[] = { 43, 44, 45, 46, 33, 34, 35, 36, 37, 38, 39, 40, 41, 32, 42 };
    const char *numbers = "/*-+1234567890.";
    for (int num = 0; num < 2; num++) {
        for (int i = 0; pad[i]; i++) {
            const char one[] = { pad[i], 0 }, ctrl[] = { (char)0xE0, pad[i], 0 };
            hid_keys_t k = keys(one);
            s_count = 0;
            typing_keys(&t, &k, 0);
            EXPECT(s_count == 1 && sent(0, num ? CC_CHAR : CC_NAV, num ? (uint8_t)numbers[i] : tracks[i]));
            const bool jog = tracks[i] == 45 || tracks[i] == 46;
            EXPECT((typing_poll(&t, 1) != TYPING_IDLE) == (num || jog));
            typing_release_all(&t);
            k = keys(ctrl); // with Ctrl always the track pad
            s_count = 0;
            typing_keys(&t, &k, 0);
            EXPECT(sent(1, CC_NAV, tracks[i]));
            typing_release_all(&t);
        }
        hid_keys_t k = keys("\x58"); // its Enter
        s_count = 0;
        typing_keys(&t, &k, 0);
        EXPECT(s_count == 1 && sent(0, CC_CHAR, 13));
        typing_release_all(&t);
        k = keys("\x53"); // Num: sends nothing, sets the light
        s_count = 0;
        typing_keys(&t, &k, 0);
        typing_release_all(&t);
        EXPECT(s_count == 0 && s_light == !num);
    }
}

static void test_typing(void)
{
    typing_t t;
    typing_init(&t, record, 400, 30);
    hid_keys_t k = keys("\x04");
    const uint32_t t0 = UINT32_MAX - 100; // the clock wraps during the repeat
    s_count = 0;
    typing_keys(&t, &k, t0);
    typing_keys(&t, &k, t0 + 5); // the same report again
    EXPECT(s_count == 1 && sent(0, CC_CHAR, 'a'));
    EXPECT(typing_poll(&t, t0 + 5) == 395 && s_count == 1);
    EXPECT(typing_poll(&t, t0 + 400) == 30 && s_count == 2);
    EXPECT(typing_poll(&t, t0 + 429) == 1 && s_count == 2);
    EXPECT(typing_poll(&t, t0 + 430) == 30 && sent(2, CC_CHAR, 'a'));

    k = keys("\x04\x05"); // b as well: b takes over
    typing_keys(&t, &k, 1000);
    EXPECT(sent(3, CC_CHAR, 'b'));
    typing_poll(&t, 1400);
    EXPECT(sent(4, CC_CHAR, 'b'));
    k = keys("\x04"); // b up: nothing repeats
    typing_keys(&t, &k, 1500);
    EXPECT(typing_poll(&t, 5000) == TYPING_IDLE && s_count == 5);

    typing_release_all(&t);
    s_count = 0;
    k = keys("\xE0\x06"); // Ctrl+C in one report: modifier first, no repeat
    typing_keys(&t, &k, 0);
    EXPECT(s_count == 2 && sent(0, CC_MODIFIERS, 1) && sent(1, CC_CHAR, 'c'));
    EXPECT(typing_poll(&t, 5000) == TYPING_IDLE);
    typing_release_all(&t); // the keyboard drops out with Ctrl held
    EXPECT(s_count == 3 && sent(2, CC_MODIFIERS, 0));

    s_count = 0;
    k = keys("\x39");
    typing_keys(&t, &k, 0);
    typing_release_all(&t);
    k = keys("\x04");
    typing_keys(&t, &k, 0);
    EXPECT(s_count == 1 && sent(0, CC_CHAR, 'A'));

    typing_release_all(&t); // Shift + Right repeats, and letting go of Shift doesn't stop it
    s_count = 0;
    k = keys("\xE1\x4F");
    typing_keys(&t, &k, 0);
    EXPECT(s_count == 2 && sent(0, CC_MODIFIERS, 8) && sent(1, CC_NAV, 4));
    EXPECT(typing_poll(&t, 400) == 30 && sent(2, CC_NAV, 4));
    k = keys("\x4F");
    typing_keys(&t, &k, 410);
    EXPECT(sent(3, CC_MODIFIERS, 0) && typing_poll(&t, 430) == 30 && sent(4, CC_NAV, 4));
    typing_release_all(&t);
    s_count = 1;

    k = keys("\x28"); // Enter doesn't repeat
    typing_keys(&t, &k, 0);
    EXPECT(sent(1, CC_CHAR, 13) && typing_poll(&t, 5000) == TYPING_IDLE);
}

int main(void)
{
    test_boot_report();
    test_nkro_report();
    test_merged_reports();
    test_pollux();
    test_bad_descriptors();
    test_map();
    test_typing();
    test_numpad();
    printf(s_failed ? "%d checks FAILED\n" : "all tests passed\n", s_failed);
    return s_failed != 0;
}
