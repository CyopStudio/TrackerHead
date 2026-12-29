// Keyboard usage + modifiers -> MIDI control change (US layout). The numbers
// are the mapping in firmware-plan.md: change them there first.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TYPING_CHANNEL 16
#define CC_CHAR 20
#define CC_NAV 21
#define CC_MODIFIERS 22

// Modifiers as in a HID report: bit 0 = usage 0xE0 (left Ctrl) ... bit 7 = 0xE7.
#define MOD_CTRL 0x11
#define MOD_SHIFT 0x22
#define MOD_ALT 0x44
#define MOD_META 0x88

typedef struct {
    uint8_t cc;
    uint8_t value;
} key_cc_t;

// The numpad with Num Lock off (tracks): CC_NAV values. With it on, or for
// Enter, it types characters.
#define NAV_PAD 32       // 0-9 = 32-41
#define NAV_PAD_DOT 42
#define NAV_PAD_SLASH 43
#define NAV_PAD_STAR 44
#define NAV_PAD_MINUS 45
#define NAV_PAD_PLUS 46

// False if the key sends nothing. Ctrl / Alt / Meta don't change the
// character: they go out on their own, as CC_MODIFIERS. Shift does both.
bool key_map(uint8_t usage, uint8_t mods, bool caps_lock, bool num_lock, key_cc_t *out);

// CC_MODIFIERS value: 1 Ctrl, 2 Alt, 4 Meta, 8 Shift.
#define KEY_MOD_SHIFT 8
uint8_t key_map_modifiers(uint8_t mods);
