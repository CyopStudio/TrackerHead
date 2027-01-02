// Bluetooth LE MIDI controllers that are added: keeps them connected and passes
// what they play to the Tracker. bluetooth.c finds and adds them.
#pragma once
#include <poll.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <systemd/sd-bus.h>

#include "bluetooth_pick.h"

#define CONTROLLERS_MAX 3

typedef void (*controllers_fn)(const uint8_t *message, size_t size);

// own_cc: channel 16 has the box's own messages (typing and knobs), so a
// controller's CCs with the same numbers are dropped.
void controllers_init(controllers_fn send, bool own_cc);
// With every new device list.
void controllers_look(sd_bus *bus, const bt_objects_t *o, uint32_t now);
void controllers_lost_bus(void);
int controllers_known(void);
bool controllers_connected(void);
// "none", a name, "2 connected" or "off or asleep"
void controllers_text(char *out, size_t size);

int controllers_poll_fds(struct pollfd fds[CONTROLLERS_MAX]);
void controllers_ready(const struct pollfd *fds, int count);

// For the tests: one message from controller i, and its going away.
void controllers_message(int i, const uint8_t *message, size_t size);
void controllers_release(int i);
