// MIDI to the Tracker on the USB cable, through the kernel's raw MIDI device.
// The Tracker may come and go at any time.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef void (*midi_in_fn)(uint8_t byte);

// device "" = the first USB MIDI device. on_byte gets all that the Tracker sends.
void midi_out_init(const char *device, bool log, midi_in_fn on_byte);
// Looks for the Tracker if there is none. True if it has just appeared.
bool midi_out_find(void);
bool midi_out_connected(void);
int midi_out_fd(void); // for poll(), -1 if not connected
// Call when the fd is ready: reads what the Tracker sends (its firmware
// must not wait for a full buffer), and sees it go.
void midi_out_ready(void);
// Always a full 3-byte message. Dropped when there is no Tracker.
void midi_out_cc(uint8_t channel, uint8_t cc, uint8_t value);
// A whole message of another kind.
void midi_out_bytes(const uint8_t *data, size_t size);
