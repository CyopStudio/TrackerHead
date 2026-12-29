// The Bluetooth keyboard: finds it, keeps it connected, reports its keys.
#pragma once
#include "hid_report.h"

typedef enum {
    HID_INPUT_PAIRING,   // no keyboard known yet: searching
    HID_INPUT_WAITING,   // the known keyboard is off or asleep
    HID_INPUT_CONNECTED,
} hid_input_status_t;

// Called with every change of the held keys, and with NULL when the keyboard
// disconnects. Runs on the Bluetooth event task: don't block.
typedef void (*hid_input_cb_t)(const hid_keys_t *keys);

void hid_input_start(hid_input_cb_t cb);
hid_input_status_t hid_input_status(void);
// The keyboard's Num Lock light (off until told). The keyboard leaves it to the
// host: without an answer it goes out again.
void hid_input_num_light(bool on);
// Forgets the paired keyboard and restarts.
void hid_input_forget(void);
