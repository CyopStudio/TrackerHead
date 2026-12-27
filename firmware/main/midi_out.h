// MIDI out on UART2. One queue and one task send every message, so messages
// from different sources never interleave.
#pragma once
#include <stdint.h>

void midi_out_init(void);
// channel 1-16. Never blocks: if the queue is full the message is dropped.
void midi_out_cc(uint8_t channel, uint8_t cc, uint8_t value);
