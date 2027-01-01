// Reads the keyboard from Linux (/dev/input), which the Bluetooth service has
// connected. The keys are taken for ourselves: the Pi's own login screen and
// power button handling never see them.
#pragma once
#include <poll.h>
#include <stdbool.h>

#include "hid_report.h"

#define KEYBOARD_MAX 16

// All the keys now held, on every keyboard together.
typedef void (*keyboard_keys_fn)(const hid_keys_t *keys);

void keyboard_init(keyboard_keys_fn on_keys);
void keyboard_scan(void); // opens new keyboards
bool keyboard_connected(void);
void keyboard_num_light(bool on); // remembered for keyboards that come later
// Fills in up to KEYBOARD_MAX entries and returns how many; pass the same ones
// to keyboard_ready() after poll().
int keyboard_poll_fds(struct pollfd *fds);
void keyboard_ready(const struct pollfd *fds, int count);
