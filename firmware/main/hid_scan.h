// Bluetooth start-up, pairing and the search for a keyboard, Classic and BLE.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "esp_hid_common.h"

typedef struct {
    uint8_t bda[6];
    uint8_t addr_type; // BLE only
    uint8_t transport; // esp_hid_transport_t
} hid_peer_t;

void hid_scan_init(void);
// Searches for a few seconds. True if a keyboard in pairing mode was found
// (BLE preferred to Classic, then the strongest signal).
bool hid_scan_find(hid_peer_t *peer);
