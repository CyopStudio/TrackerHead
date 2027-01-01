// The M5Stack unit without the I2C bus, for the tests.
#pragma once
#include "encoder_driver.h"

// One message to or from the unit, ending in a STOP. False if it failed.
typedef struct {
    bool (*write)(const uint8_t *data, int size);
    bool (*read)(uint8_t *data, int size);
} m5_bus_t;

bool m5_start(const m5_bus_t *bus);
bool m5_read(encoder_state_t *state);
bool m5_light(int light, uint32_t rgb);
