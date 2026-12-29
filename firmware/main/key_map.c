#include "key_map.h"

// Usages 0x1E-0x38, unshifted and shifted. 0x28-0x2C are handled in key_map().
static const char kPlain[] = "1234567890\r\x1b\b\t -=[]\\\\;'`,./";
static const char kShifted[] = "!@#$%^&*()\r\x1b\b\t _+{}||:\"~<>?";

// Usages 0x54-0x63: / * - + Enter 1-9 0 .
static bool key_map_pad(uint8_t usage, uint8_t mods, bool num_lock, key_cc_t *out)
{
    static const char kNumbers[] = "/*-+\r1234567890.";
    static const uint8_t kTracks[] = {
        NAV_PAD_SLASH, NAV_PAD_STAR, NAV_PAD_MINUS, NAV_PAD_PLUS, 0,
        NAV_PAD + 1, NAV_PAD + 2, NAV_PAD + 3, NAV_PAD + 4, NAV_PAD + 5,
        NAV_PAD + 6, NAV_PAD + 7, NAV_PAD + 8, NAV_PAD + 9, NAV_PAD, NAV_PAD_DOT,
    };
    const uint8_t track = kTracks[usage - 0x54];
    // With Ctrl or Alt it is the track pad either way.
    const bool chars = !track || (num_lock && !(mods & (MOD_CTRL | MOD_ALT)));
    out->cc = chars ? CC_CHAR : CC_NAV;
    out->value = chars ? (uint8_t)kNumbers[usage - 0x54] : track;
    return true;
}

bool key_map(uint8_t usage, uint8_t mods, bool caps_lock, bool num_lock, key_cc_t *out)
{
    const bool shift = mods & MOD_SHIFT;
    out->cc = CC_CHAR;

    if (usage >= 0x04 && usage <= 0x1D) { // a-z
        out->value = (uint8_t)((shift != caps_lock ? 'A' : 'a') + usage - 0x04);
        return true;
    }
    if (usage >= 0x1E && usage <= 0x38) {
        out->value = (uint8_t)(shift ? kShifted : kPlain)[usage - 0x1E];
        return true;
    }
    if (usage >= 0x54 && usage <= 0x63) {
        return key_map_pad(usage, mods, num_lock, out);
    }
    if (usage == 0x4C) { // Delete
        out->value = 127;
        return true;
    }

    out->cc = CC_NAV;
    if (usage >= 0x3A && usage <= 0x45) { // F1-F12
        out->value = (uint8_t)(16 + usage - 0x3A);
        return true;
    }
    switch (usage) {
    case 0x52: out->value = 1; return true; // Up
    case 0x51: out->value = 2; return true; // Down
    case 0x50: out->value = 3; return true; // Left
    case 0x4F: out->value = 4; return true; // Right
    case 0x4A: out->value = 5; return true; // Home
    case 0x4D: out->value = 6; return true; // End
    case 0x4B: out->value = 7; return true; // Page Up
    case 0x4E: out->value = 8; return true; // Page Down
    case 0x49: out->value = 9; return true; // Insert
    default: return false;
    }
}

uint8_t key_map_modifiers(uint8_t mods)
{
    return (uint8_t)((mods & MOD_CTRL ? 1 : 0) | (mods & MOD_ALT ? 2 : 0) |
                     (mods & MOD_META ? 4 : 0) | (mods & MOD_SHIFT ? KEY_MOD_SHIFT : 0));
}
