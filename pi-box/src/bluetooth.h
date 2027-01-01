// Pairs a keyboard and keeps it connected, by asking the Bluetooth service
// (BlueZ) over D-Bus. Its keys then arrive through keyboard.h.
//
// With no keyboard paired it searches, and takes the first one in pairing mode.
#pragma once
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BLUETOOTH_OFF,       // no Bluetooth service or hardware
    BLUETOOTH_SEARCHING, // no keyboard yet: put it in pairing mode
    BLUETOOTH_WAITING,   // paired, but not here
    BLUETOOTH_CONNECTED,
} bluetooth_status_t;

// Does what is due. Returns the ms until it wants to be called again.
uint32_t bluetooth_run(uint32_t now_ms);
struct pollfd bluetooth_poll_fd(void); // .fd is -1 if there is nothing to wait for
bluetooth_status_t bluetooth_status(void);
void bluetooth_forget(void); // the paired keyboard, then search again
