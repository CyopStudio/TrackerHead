#include "key_map.h"

// Usages 0x1E-0x38, unshifted and shifted. 0x28-0x2C are handled in key_map().
static const char kPlain[] = "1234567890\r\x1b\b\t -=[]\\\\;'`,./";
static const char kShifted[] = "!@#$%^&*()\r\x1b\b\t _+{}||:\"~<>?";

bool key_map(uint8_t usage, uint8_t mods, bool caps_lock, key_cc_t *out)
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
