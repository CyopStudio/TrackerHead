#include "ble_midi.h"

void ble_midi_packet(const uint8_t *data, size_t size, ble_midi_fn fn, void *user)
{
    if (size < 2 || !(data[0] & 0x80)) { // the header: the time's upper bits
        return;
    }
    uint8_t status = 0; // running status ends with the packet
    size_t i = 1;
    while (i < size) {
        if (data[i] & 0x80) { // the time's lower bits, then a status or data
            if (++i == size) {
                return;
            }
            const uint8_t s = data[i];
            if (s >= 0xF8) { // clock, start, stop: may come inside anything
                fn(user, &s, 1);
                i++;
                continue;
            }
            if (s & 0x80) {
                i++;
                status = s < 0xF0 ? s : 0; // SysEx and the like are dropped
            }
        }
        if (!status) { // data of something that is dropped
            while (i < size && !(data[i] & 0x80)) {
                i++;
            }
            continue;
        }
        const size_t need = (status & 0xE0) == 0xC0 ? 1 : 2; // program, channel pressure: 1
        uint8_t message[3] = { status };
        for (size_t d = 1; d <= need; d++, i++) {
            if (i == size || (data[i] & 0x80)) {
                return; // broken
            }
            message[d] = data[i];
        }
        fn(user, message, 1 + need);
    }
}
