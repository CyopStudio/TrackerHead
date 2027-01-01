// Linux key codes -> USB keyboard usages, the input of key_map() and
// key_typing (../../firmware/main), so both boxes type exactly the same.
#pragma once
#include <stdint.h>

// 0 = a key that sends nothing.
uint8_t evdev_usage(unsigned code);
