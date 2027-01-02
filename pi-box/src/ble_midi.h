// Takes the MIDI messages out of Bluetooth LE MIDI packets. Timestamps are
// dropped: a message goes on as soon as it is here. So are SysEx messages.
#pragma once
#include <stddef.h>
#include <stdint.h>

// message is complete, with its status byte; size is 1 to 3.
typedef void (*ble_midi_fn)(void *user, const uint8_t *message, size_t size);

void ble_midi_packet(const uint8_t *data, size_t size, ble_midi_fn fn, void *user);
