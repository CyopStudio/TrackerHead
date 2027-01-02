#include "tracker_link.h"

#include <string.h>

#define TEXT_MAX 23

static const uint8_t kHead[4] = { 0xF0, 0x7D, 'T', 'H' }; // 7D is the id for private use

static link_command_t command(const uint8_t *m, int size)
{
    if (size == 6 && m[4] == 0x01) {
        return LINK_ASK;
    }
    if (size == 8 && m[4] == 0x02) {
        if (m[5] == 1 && m[6] <= 1) {
            return m[6] ? LINK_WIFI_ON : LINK_WIFI_OFF;
        }
        if (m[5] == 2 && m[6] == 1) {
            return LINK_PAIR;
        }
        if (m[5] == 3 && m[6] == 1) {
            return LINK_POWER_OFF;
        }
        if (m[5] == 4 && m[6] <= 1) {
            return m[6] ? LINK_ADD_CONTROLLER : LINK_FORGET_CONTROLLERS;
        }
    }
    return LINK_NOTHING;
}

link_command_t link_feed(link_t *l, uint8_t byte)
{
    if (byte >= 0xF8) {
        return LINK_NOTHING; // clock and such may come anywhere
    }
    if (byte == 0xF0) {
        l->size = 0;
    } else if (!l->size || (byte >= 0x80 && byte != 0xF7) || l->size == sizeof(l->message)) {
        l->size = 0;
        return LINK_NOTHING;
    }
    l->message[l->size++] = byte;
    if (l->size <= (int)sizeof(kHead) && byte != kHead[l->size - 1]) {
        l->size = 0;
    } else if (byte == 0xF7) {
        const link_command_t c = command(l->message, l->size);
        l->size = 0;
        return c;
    }
    return LINK_NOTHING;
}

size_t link_answer(uint8_t out[LINK_ANSWER_MAX], bool wifi, const char *version, const char *keyboard,
                   const char *network, const char *controllers)
{
    memcpy(out, kHead, sizeof(kHead));
    size_t n = sizeof(kHead);
    out[n++] = 0x41;
    out[n++] = wifi;
    const char *const texts[] = { version, keyboard, network, controllers };
    for (int t = 0; t < 4; t++) {
        for (int i = 0; texts[t][i] && i < TEXT_MAX; i++) {
            const unsigned char c = (unsigned char)texts[t][i];
            out[n++] = c >= ' ' && c < 127 ? c : '?';
        }
        out[n++] = 0;
    }
    out[n++] = 0xF7;
    return n;
}
