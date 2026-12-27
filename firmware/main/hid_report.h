// Finds the keyboard keys inside HID input reports, using the keyboard's own
// report descriptor. Handles the 6-key array format and NKRO bitmaps. No
// ESP-IDF dependencies, so it is tested on the host (test/).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HID_MAX_FIELDS 12

typedef struct {
    uint8_t map_index;   // which report descriptor (BLE can have several)
    uint8_t report_id;   // 0 = the device doesn't use report IDs
    bool is_array;       // true: each element holds a usage; false: one bit per usage
    uint8_t bit_size;    // size of one element
    uint16_t bit_offset; // from the start of the report, after the report ID
    uint16_t count;      // elements
    uint16_t usage_min;  // usage of the first bit / of logical minimum
    int32_t logical_min; // arrays only
} hid_key_field_t;

typedef struct {
    hid_key_field_t fields[HID_MAX_FIELDS];
    size_t count;
} hid_layout_t;

// The keys held down: one bit per keyboard-page usage (0x00-0xFF).
typedef struct {
    uint8_t bits[32];
} hid_keys_t;

static inline bool hid_keys_has(const hid_keys_t *k, uint8_t usage)
{
    return k->bits[usage >> 3] & (1u << (usage & 7));
}

static inline void hid_keys_set(hid_keys_t *k, uint8_t usage)
{
    k->bits[usage >> 3] |= (uint8_t)(1u << (usage & 7));
}

// Adds the keyboard fields of one report descriptor to the layout.
void hid_layout_add(hid_layout_t *layout, uint8_t map_index, const uint8_t *desc, size_t len);

typedef enum {
    HID_REPORT_NOT_KEYS, // the report has no keyboard fields (media keys, mouse ...)
    HID_REPORT_KEYS,     // keys filled in
    HID_REPORT_ROLLOVER, // too many keys held: keep the previous state
} hid_report_result_t;

// Reads one input report (without its report ID byte).
hid_report_result_t hid_report_keys(const hid_layout_t *layout, uint8_t map_index,
                                    uint8_t report_id, const uint8_t *data, size_t len,
                                    hid_keys_t *keys);

// Some keyboards spread their keys over several reports (six keys in one, the
// rest in another). This keeps the last state of each and merges them.
#define HID_MAX_KEY_REPORTS 4

typedef struct {
    struct {
        uint8_t map_index;
        uint8_t report_id;
        hid_keys_t keys;
    } reports[HID_MAX_KEY_REPORTS];
    size_t count;
} hid_state_t;

// True if the report held keys: *all is then every key down on the keyboard.
bool hid_state_update(hid_state_t *state, const hid_layout_t *layout, uint8_t map_index,
                      uint8_t report_id, const uint8_t *data, size_t len, hid_keys_t *all);
